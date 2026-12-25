# Hand-off: GPU page step 4a, Intel readings from the apps

Written 2026-12-12 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request, and corrected on 2026-12-13 after Gemini's audit
(#249–#254). Step 4 of `docs/PLAN-GPU-PAGE.md` (Intel) is split in two:

- **4a, this file:** App usage, added up from the apps we can read, for
  `i915` and `xe`, shown on the page.
- **4b, later:** KDE's helper and the Intel Usage switch in the Settings
  menu. Don't build any of it now, and don't leave hooks for it.

Build 4a only, then stop and hand back. If something can't work as written,
stop and ask. Steps 1 to 3 are committed (`d69f4ef`), which is the base for
paired measurements.

## Read first

1. `AGENTS.md`: Performance rules, Accuracy rules, Reference projects,
   Checks, Legal.
2. `docs/PLAN-GPU-PAGE.md`: sections **4.2** and **4.3**, then 3, 5, 7
   and 9. Skip 3.1 and 4.5.
3. `AUDIT.md`: #249–#254 with my reply, then #198, #202, #203, #215, #225, #227, #229, #232.
4. htop-gpu `342dcaf9`, `linux/IntelGPU.c` (read only): parsing, counting
   each client once, stalled counters and xe's read spacing. It's
   GPL-2.0-or-later. If you adapt code, follow Legal in `AGENTS.md`.
   Differences from it are listed below.
5. Kernel sources in `build/gpu-plan-audit/linux/`: `i915_drm_client.c`,
   `xe_drm_client.c`, `drm_file.c`, `drm-usage-stats.rst`.
6. `gpudata.cpp` (`Device`, `GpuCollector::sample()`), `gpupage.cpp`
   (`apply()`, `translate()`, `display()`), and the `/proc` scans in
   `procdata.cpp`.

## Checked on this machine, 2026-12-12

- **Reading `fdinfo` doesn't wake the `i915` GPU.** Four 50 s runs: awake
  55 and 59% without reads, 50 and 59% with ten reads a second. The counters
  never moved while it was suspended.
- **It sleeps and wakes about every 20 s** by itself. Its autosuspend delay
  is 10 s, but other machines can use much less.
- **`power/runtime_active_time`** stands still while it's suspended. It shows
  whether the GPU ran since we last looked.
- **Client numbers only go up.** `drm_file.c` takes them from one counter
  for the whole boot.
- **Sandboxed apps** (tested with `bwrap`) show the same link text and
  device number as others.
- **A plain C++ scan** took 8.6 ms CPU on a P-core and 11.3 ms on an E-core,
  for 112 processes and 4,900 open files. 47 were GPU files, 10 of them
  Intel.

## The readings

**One scan** finds every open file of the selected card:
- For each readable process, read each link in `/proc/<pid>/fd`. Only go on
  if its last part is `cardN` or `renderDN`.
- Then `statx()` it with `AT_STATX_DONT_SYNC`. It must be a character device
  whose `rdev` is one of the card's own nodes (`dev` under `drm/cardN` and
  `drm/renderDN`). Names alone aren't enough. Never look at other files:
  that can hang on a network drive.
- Only then read its `fdinfo`. On `xe` that read can wake the GPU, so the
  check must come first.
- In the text, `drm-driver`, `drm-pdev` and `drm-client-id` must match.
- A client counts once, however many files or processes share it.
- Check for cancellation between files. A scan that's cut short publishes
  nothing and changes no baseline.

**Usage** is render plus compute, capped at 100%. **Video** is the average
over the card's video engines. Fields and units are in plan 4.2.
- **The interval** runs from the last scan to this one, or from the last
  sleeping tick if that's later (see Sleep on `i915`). Every client uses the
  same one, except after a counter went back, below.
- On `xe`, divide by the change in `drm-total-cycles-*` of the same engine
  type instead. It's the card's own clock, so keep the last scan's value once
  per type, from any client.
- **A new client doesn't make a hole.** Keep the highest client number seen
  since the last fresh start. It never goes down. A higher number is taken as
  new and counted from zero over the interval. A lower one was hidden before:
  take a baseline and add nothing this time. htop-gpu shows no reading in
  both cases.
  - A higher number can also be an old client that just became readable. If
    its total is more than the GPU could have done in the interval, only
    take a baseline. A smaller one is counted once too much. Known limit.
  - On `xe`, with no `drm-total-cycles-*` from the last scan, only take a
    baseline.
- **An unchanged busy counter is an idle app:** 0%, and the baseline moves on.
- **A busy counter that goes back,** or `drm-total-cycles-*` that doesn't move,
  keeps its old baseline together with that baseline's time, and adds nothing.
- **An impossible jump** of a known client (htop-gpu's limit, using each engine
  type's capacity) drops its baseline, and that value has no reading this time.
- **A known client we suddenly can't read** means no reading for that one
  scan, unless it was read through another process. Then forget it (#257).
- A client that's gone is forgotten.
- A scan that found no client is 0%, not "no reading".
- `/proc` unreadable: the card stays `Active`. Usage, video and memory are
  `Failed` with the reason, and the clock still works.

**Video engines:** the card's engine folder says whether it has any:
`engine/vcs0`, `vcs1` on `i915`, `tile0/gt*/engines/vcs` on `xe`. None means
`Absent`. A folder that's missing or can't be read isn't proof, so go by
whether clients report a video field. Divide by `drm-engine-capacity-video`
(`i915`) or `drm-engine-capacity-vcs` (`xe`), or 1 without it. If clients
disagree about it, video has no reading. `GpuSnapshot` gets a field with the
number of video engines, for the tooltip.

**Memory** is the sum over clients, in `sharedUsed`.

**Clock** is in `gpuHz`:
- `i915`: `gt/gt0/rps_act_freq_mhz`, or `gt_act_freq_mhz` on kernels without
  the `gt` folder. 0 when idle is real.
- `xe`: `freq0/act_freq` of the GT that has the render or compute engine.

**Everything else** is `Absent`: temperatures, power, limit, fan, memory
clock and dedicated memory, used and total. Set these on `Asleep` too, so
the page drops those rows at once and the memory graph never appears.

**Older kernels and GPUs** give no engine fields. If clients were found and
none has a render or compute field, the state is `Unsupported` until the
generation changes or such a field appears. Every tick returns it, also
between scans and while asleep, or the page would flicker.

## When to read

**Scan about every 2 s, at every interval.**
- A scan is due **1.7 s after the last one started.** Ticks can come 5% early
  or late, so a limit of 2 s would skip every other scan. 1.7 s is still
  more than three ticks at 0.5 s. After a delayed tick one scan can still be
  skipped. The next one covers 4 s, which is fine.
- At 5 s, scan on every tick.
- **A tick where no scan is due is `Quiet`:** status only, the values of the
  last result kept, whatever state that was. After a sleeping tick that
  means 0%, never the values from before the sleep. Read the clock and
  memory only together with a scan.
- **`GpuSnapshot` gets the source's spacing:** 2,000 ms here, or the `xe`
  window if that's longer, and 0 for AMD. In `apply()`, use the longer of
  the spacing and the interval for the point's `cadenceMs` and for the
  on-time check. Otherwise the hover misses most of the graph's right end at
  0.5 s, and one late `Quiet` tick breaks the line (#251). AMD mustn't
  change.

**On entry** (page entry, card switch, resume, interval change):
- Keep the baselines if the last scan, or on `i915` the last sleeping tick,
  is at most 7.5 s old, on `xe` plus the length of its window. Else start
  fresh, which also forgets the highest client number.
- An interval change also counts as an entry, and must not cost a reading.
- Entry doesn't make a scan due early. On `xe` that would undo the window.
- A scan without baselines gives no reading for usage and video, but does
  give memory and clock.

**Sleep on `i915`:** scans don't wake it, so the baselines survive. At each
tick that finds it `suspended`, the state is `Asleep` with 0%, and:
1. Read `power/runtime_active_time`. If it differs from its value at the last
   scan, the GPU ran since then. Scan once when due, to bring the baselines
   up to date. Nothing of that scan is shown. Always read this value before
   a scan, never after, so a wake during the scan isn't missed.
2. If it's the same, nothing has run since the last scan. This tick is the
   new start of the interval.

On waking, scan when due, and not within 0.4 s of that start, so a tiny
interval can't blow up a small burst. Until then the ticks are `Quiet`.
- `suspending` and `resuming` show `Asleep` too, but do neither step.
- If `runtime_active_time` can't be read, start fresh after sleep.
- I simulated this with sleep delays of 0.2, 1 and 10 s at every interval:
  no wrong reading in 31,000. My first version, which just used the last
  sleeping tick, was wrong in 26% of readings at 1 s.

**Sleep on `xe`:** plan 4.3 applies.
- Check the status right before **each** `fdinfo` read and before the clock.
  If it isn't awake anymore, drop the whole scan and return `Asleep`.
- Leave the GPU alone between scans for at least `autosuspend_delay_ms`
  plus a quarter plus 50 ms, counted from the end of the last read. Nothing
  shortens that. A scan that was cancelled or dropped counts too, once it
  has read one `fdinfo` or the clock.
- A delay that can't be read counts as 1,000 ms, which is `xe`'s own default.
- No window if `control` is `on`, the delay is negative, or the status is
  `unsupported` or missing.
- At the default delay the window is 1.3 s, shorter than the 1.7 s rule. Test
  it with 5,000 ms.
- Its counters may restart, so start fresh after sleep.

**Suspending the computer,** an error status, or a new generation: start
fresh.

**Card identity:** use the same `verify()` as AMD, so a replaced card gets a
new generation. It reads only folder and link data. `resolve()` accepts only
`amdgpu` and finds only `cardN` today, so it needs the card's own driver name
and the render node.

## The page

- Intel cards are shown like AMD cards: graphs and details, with `Absent`
  hiding what they don't have. Usage and Video engine take the memory
  graph's height.
- Remove the message for `i915` and `xe`. It stays for `Unsupported`.
- **Caption:** "App usage" instead of "Usage" on Intel, for the graph, the
  details and the hover text. `translate()` sets it once today, so it has to
  follow the selected card. Tooltip: "Added up from the apps Platinum Task
  Manager can read. The desktop itself isn't included."
- **Video tooltip** with more than one engine: "Average of the card's %n
  video engines."
- **Shared memory tooltip:** "Approximate. Memory that apps share can count
  more than once."
- Nothing changes for AMD cards.

## Traps

- **No work on other pages,** and nothing on the GUI thread.
- **No allocations** on a steady scan with the same clients. Reuse buffers.
- **Never open a `/dev/dri` file.** `stat` through `/proc` doesn't.
- **Numbers from other processes** are untrusted text: overflow, missing
  units, half lines, huge files. Cap what's read.
- **Our own process counts** like any other.
- **Two Intel cards** keep separate clients and baselines.
- **Baselines age by real time,** not by ticks.
- **Tests change on purpose, never loosened.** Tests that expect the message
  on Intel change, with the reason given.

## Tests

- **Fixtures need no root.** A link named `renderD128` that points to
  `/dev/null` has the real device number 1:3. Put `1:3` in the card's `dev`
  file and it matches.
- **Scan:** the Intel list in plan section 7, plus: a regular file named
  `renderD128`; a matching name with another device number; `fdinfo` never
  read for another card; denied, vanished and cut-short files; cancellation
  at every file.
- **Counting:** new clients with higher and lower numbers; an idle app followed by a
  burst; a backward counter; `xe` total cycles that stand still; an impossible jump; a client moving between processes;
  one of two video engines busy is 50%; render plus compute over 100%; no
  clients; no engine fields; units and overflow.
- **Timing with a fake clock:** every interval, with ticks 50 ms early and
  late; interval changes; leaving and returning after 3 and 30 s;
  suspending the computer.
- **Sleep on `i915`:** delays of 200, 1,000 and 10,000 ms; work between the
  last scan and sleep; waking and sleeping again between two ticks; an
  interval change 10 ms after a sleeping tick; `suspending` and `resuming`;
  no `runtime_active_time`. Compare with the true usage each time.
- **Sleep on `xe`:** delays of 1,000, 5,000 and 10,000 ms, `on`, negative and
  unreadable; falling asleep between two `fdinfo` reads; a scan cancelled
  after one read.
- **Page:** both drivers awake, asleep, first seen asleep, gone, failed and
  unsupported, also between scans; switching AMD to Intel and back; captions,
  tooltips and hover text; hover every 100 ms at 0.5 s, across joined points and up to 1.2 s past
  the newest one (later than that shows nothing, as on AMD); one tick 800 ms
  late; 10 and 14 pt at the minimum size; a joined line across a sleep.
- **Window:** no reads off the page, none while Paused, and CPU and Memory
  histories undisturbed by a slow scan.

**Mutations.** Show each failing its test, then restore and byte-compare:
- skip the device number check;
- read `fdinfo` before checking the link;
- count a shared client twice;
- treat a new client as a baseline only;
- drop the `i915` baselines on sleep;
- move the interval's start at every sleeping tick without checking
  `runtime_active_time`;
- require a full 2,000 ms between scans;
- let an entry make an `xe` scan due (with a 5,000 ms delay);
- use the page's interval instead of the source's spacing;
- add the video engines up instead of averaging;
- return no reading instead of 0% without clients.

## Measure

Paired Release runs against `d69f4ef`, host state noted, in
`docs/PERFORMANCE.md`:
- **The scan:** CPU per scan on a P-core and an E-core, with process and file
  counts. My plain version took 8.6 and 11.3 ms. Being clearly slower needs
  a reason.
- **GPU page idle with the Intel card** at each interval, Paused and hidden.
  Expect about 0.45% of one core at 2 s, 0.2% at 5 s, and at 0.5 s about the
  same as at 2 s. The user accepted this cost in the plan.
- **AMD card, other pages and startup:** unchanged.
- **Leaving the page and quitting during a scan.**
- **Steady allocations:** zero.
- **Sleep, live:** how much of the time the Intel GPU is awake with the page
  open against closed, in alternating runs of at least two minutes. Use
  `runtime_active_time` and `runtime_suspended_time`.

**Live comparison on `i915`,** offscreen, read-only, with whatever load is
already there: our numbers against Mission Center or nvtop if the user has
one open, and KDE's helper
(`/usr/lib/ksystemstats_intel_helper` with the card's address), which the
user has approved running. It sees the desktop too, so it can read higher.
Ask the user before creating load on the Intel GPU.

## Check

- Release with `-Wall -Wextra -DPTM_BENCHMARKS=ON`, ASan/UBSan with leak
  checking, and the no-libudev build: no warnings, all suites.
- **Screenshots** from `ptm-gpu-mockup`, with an Intel preset awake and one
  asleep, in Breeze Light, Breeze Dark and `--theme current`, at 100% and
  150%.
- **Nothing here runs on `xe`.** Say "fixtures only" wherever that applies.

## Claims

Take `data` (`gpudata.*`, or a new `gpuclients.*` if that keeps it
clearer), `ui` (`gpupage.*`, `aboutwindow.*` only if needed), `tests` and
`shared`. Clear them when you hand back.

## Your sandbox

- Open the Codex chat on the project folder. No network access.
- Never wake the Intel GPU on purpose, and our code never opens `/dev/dri`.
- Never signal the user's processes. No `pkill` or `killall`.
- The sandbox may hide other processes in `/proc`. If the scan finds far
  fewer than expected, write "not measured: sandbox" with the exact command
  for the user.

## Hand back

- Update `CHANGELOG.md`, `PLAN.md` status with Claims cleared,
  `docs/PERFORMANCE.md`, `AUDIT.md`, and the Layout list in `AGENTS.md` if
  files were added.
- Leave `README.md` to Claude Code.
- List the screenshot paths, and give the user steps to try it.
- Don't commit, push or install unless the user asks. Stop after 4a.
