# Hand-off: GPU page step 4b, KDE's helper and the Intel Usage menu

Written 2026-12-13 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request, and corrected the same day after Gemini's audit
(#260–#264). Second half of step 4 of `docs/PLAN-GPU-PAGE.md`. Three parts:

1. **GPU clock on Intel** stops reading 0 MHz during video (#259), follows the
   Update Interval on `i915`, and moves under usage.
2. **Whole card** readings from KDE's helper.
3. **Intel Usage** in the Settings menu, to switch between them.

Build 4b only, then stop and hand back. If something can't work as written,
stop and ask. Step 4a is committed (`fdc0957`), which is the base for paired
measurements.

## Read first

1. `AGENTS.md`: Performance rules, Accuracy rules, Checks, Legal.
2. `docs/PLAN-GPU-PAGE.md`: **3.1**, the clock in **4.2**, **4.5**, then 4.3
   for `xe`, and the helper tests in 7.
3. `AUDIT.md`: #260–#264 with my reply, #259, then #198, #201, #212, #213,
   #214, #217 with my replies, and #99 and #126 for the menu. Where they differ
   from this file, this file counts.
4. KDE's source in `build/gpu-plan-audit/ref/ksystemstats/plugins/gpu/`:
   `IntelHelper.cpp`, `XeHelper.cpp`, `LinuxIntelGpu.cpp`. Read only.
5. `gpudata.cpp` (`sampleIntel()`), `aboutwindow.cpp` (`SettingsMenu`,
   `updateSampling()`, `refresh()`, `refreshGpu()`, `collect()`).

## Checked on this machine, 2026-12-13

With `build/claude-gpu-review/helper4b.py` on the real `i915` helper:
- First line 1–4 ms after starting. It ends 0.6 ms after `SIGTERM`.
- One line every 1.000 s. 7 ms of CPU in 60 s.
- **While the GPU sleeps,** lines keep coming, time keeps running, and the
  totals stand still (30 of 60 lines were asleep).
- When its pipe closes, it ends at the next line.

With `clock2.py`, during a video: the actual clock was 0 in 73% of 1,774
samples, the requested clock never. Whenever the actual one wasn't 0, they were
equal.

## Part 1: the clock

- Read the actual clock as now. **If it's 0, read the requested one** next to
  it and show that:
  - `i915`: `gt/gt0/rps_cur_freq_mhz`, or `gt_cur_freq_mhz` where the actual one
    is `gt_act_freq_mhz`.
  - `xe`: `cur_freq` in the same folder, after another status check.
- Both 0 means idle: 0 MHz. If the requested one can't be read, show 0 too.
  If the actual one can't be read, the clock has failed, as now.
- Don't use the top-level `gt_cur_freq_mhz` where `gt/gt0` exists. It takes the
  higher of the graphics and video parts and jumps around.
- **On `i915`, read it at every awake tick,** with either source, also when no
  scan or helper line is due. Such a tick stays `Quiet` with a `Fresh` clock, so
  it adds no graph point. This doesn't keep the GPU awake.
- **On `xe` with Apps only,** it's still read only together with a scan.
- **Layout:** on Intel cards, GPU clock goes directly under usage, in the left
  column. Today there's a gap, because the rows before it are hidden. AMD cards
  don't change. It must also be right after switching cards while Paused.

## Part 2: Whole card

### Who does what

- **A helper owner on the GUI thread** (new files, for example
  `gpuhelper.{h,cpp}`). It starts and stops the process, reads lines and keeps
  running totals. It knows nothing about sleep or the page.
- **`GpuCollector` on the worker** does the rest: sleep, baselines, percentages,
  clock, memory. Each sample gets the card's source and, if there is one, a copy
  of the owner's totals, taken when the sample is dispatched.
- The snapshot says which source it used, whether a helper was found for this
  card, and where, and whether the helper may be started now.

### Totals

Use one form for both drivers, so the worker needs one formula. For usage and
for video: a running `value`, a running `base`, and usage is
100 × change in `value` ÷ change in `base`, capped at 100. Calculate it in
`double` and round like Apps only does.
- **`i915`:** `value` is the `Render` or `Video` total, `base` is `time`.
- **`xe`:** the lines already are percentages. Add each to `value` and 100 to
  `base`, separately for each name. A name that's missing adds nothing.
- Along with them: the start's number, whether this start has sent any line yet
  (an empty one counts), and the start's first totals, so the first reading
  doesn't have to wait for a second tick. Those are the first line on `i915` and
  zero on `xe`.
- **The worker's baseline is the start's number plus the totals.** A "new line"
  means that a `base` has grown since the baseline. Don't count lines: the first
  one is only a baseline on `i915`, but a full reading on `xe`.

### Lines

- Two parsers, picked by the driver. Formats and what makes a failed line are in
  plan 4.5. An empty first line on `xe` is fine.
- Unknown names are ignored. `Frequency` isn't used.
- A failed line changes no totals. Three in a row is a failure.
- **An `xe` line without `Render`** isn't a failed line: its `Video` still counts.
  But it counts towards the three in a row, and so does an empty line after the
  first. Only a good line with `Render` starts that count over.
- An unfinished line over 4 KB, or over 64 KB waiting at once, is a failure.

### Starting

- **Find it** on the worker, when the card is first sampled, not at startup:
  `ksystemstats_intel_helper` or `ksystemstats_xe_helper`, a regular file that
  we can run, in this order:
  `PTM_KDE_LIBEXECDIR` if set at build time (new CMake cache variable, empty by
  default), `/usr/lib`, `/usr/libexec`,
  `/usr/lib/<CMAKE_LIBRARY_ARCHITECTURE>/libexec`, `/usr/lib64/libexec`.
  Skip the one with the architecture where that's empty, as on Arch. Go through
  `SystemPaths`, so tests can use a fake one, and drop the leading `/` first:
  `path()` ignores its root for an absolute path. Never search `PATH`.
- **Start only an awake GPU,** which includes a status that's `unsupported` or
  missing, as in plan 4.3. The worker reads the status again at the very end of
  the sample (`verify()` doesn't always do that). Then the GUI starts it if the
  card, visit and source are still the same, sampling is on, and it isn't
  running yet.
- Argument: the card's PCI address. No shell. Input and error output are
  `/dev/null`. Set `ResetSignalHandlers`.
- On `i915` it stays running while the GPU sleeps and when the interval changes.
- On `xe` it's never started unless the user picked it. After that it may start
  again on returning to the page, resuming, or when the GPU wakes by itself.

### Stopping

- Stop on: leaving the page, hiding, minimizing, not exposed, Paused, another
  card, another source, quitting. Also while it's still starting.
- Ask it to end, kill it after 1 s, and keep the object until it has ended.
  Nothing on the GUI thread waits, except on quit: then at most 1 s, kill, and
  at most 1 s more. That's for **all** helpers that haven't ended yet together,
  also ones stopped just before. If one still hasn't ended, don't delete its
  `QProcess`, because that would wait up to 30 s.
- Starting again while an old one is ending uses a new process. Everything from
  the old one is ignored, including its timers.
- **Failed:** no line for 5 s (also the first), an exit, a failed start, or bad
  lines as above. When the 5 s are up, allow one more second in the event loop
  before failing, and start over if a line comes in. After a busy GUI thread, Qt
  may run the timer before it has read the waiting lines, and
  `readAllStandardOutput()` alone doesn't get them. A stop we asked for is never
  a failure. `QTimer` is right for this, since it stands still while the
  computer sleeps.
- **On failure, switch to Apps only at once,** exactly like picking it in the
  menu, and don't wait for the next tick.

### Readings on the worker

| Tick | Result |
| --- | --- |
| Asleep | `Asleep`, 0%. The newest totals become the baseline. |
| Awake, no totals yet | `Active`. Usage and video have no reading. |
| Awake, new line since the baseline | `Active` with usage and video. The newest totals become the baseline. |
| Awake, no new line | `Quiet`, last values kept, clock read. |

- A new start number begins at that start's first line.
- After suspending the computer, the newest totals become the baseline and the
  graph breaks.
- `spacingMs` is 1,000. At 0.5 s, every other tick is `Quiet`. At 2 and 5 s,
  the reading covers the whole interval.
- A value whose `base` didn't change has no reading.
- **Video** is `Absent` if the card has no video engines, as in 4a.
- **Memory** still needs the scan. Run it when it's 9.7 s since the last one
  started, and on the first awake tick that has no memory value, but never
  within 1.7 s of the last, and never while asleep. It doesn't depend on the
  helper's lines, so it can run on a `Quiet` tick too. Remember the new value
  then, so the next `Active` tick doesn't lose it. On other ticks, keep the
  value. Nothing else from that scan is shown.
  - "No memory value" means **once** after an entry, a wake or suspending the
    computer. A scan that finds no memory counts as done, or a card that never
    reports any would be scanned every 2 s.
- **Old cards** that 4a calls `Unsupported` do work here. Only Apps only may
  return that state.
- **On `xe`,** keep to the 4a windows until the helper has sent its first line,
  the empty one included: it opens its counters before that, and they hold the
  GPU awake. From then on, clock and memory can be read normally. Keep recording
  when the last read was, because after the helper stops, the window counts from
  it.
- **No helper found,** or it failed: the worker uses Apps only, in that same
  tick where it can.
- **A change of source counts as an entry.** Apps only always starts fresh after
  Whole card, so the memory scans don't have to keep its baselines right. Its
  first reading comes with the second scan.

## Part 3: Intel Usage in the Settings menu

Plan 3.1 has the rules. In short:
- A submenu below Update Interval, only on the GPU page with an Intel card
  selected: **Whole card (KDE helper)** and **Apps only**. On `xe` the first one
  reads **Whole card (KDE helper, keeps this GPU awake)**.
- Default Whole card on `i915`, Apps only on `xe`. Kept per card for the
  window's life, not saved.
- **No helper found:** Whole card is greyed out and reads **Whole card (KDE
  helper not installed)**. Not known yet, for example when the card was first
  selected while Paused: leave it enabled.
- **After a failure,** Apps only is checked and Whole card stays enabled.
  Picking it tries once more. Nothing else does.
- **Switching** clears the card's graphs and details at once and reads at once,
  without moving the regular update, like switching cards. CPU and Memory
  histories aren't touched. Picking the checked item does nothing.
- **While Paused,** only the check mark changes. Graphs, values and captions stay
  until updates resume, also after switching to another card and back. So captions
  follow the source of what's shown, not the menu. If the choice is back to the
  shown source on resume, nothing is cleared. Picking Whole card after a failure
  tries again on resume.
- It behaves exactly like Update Interval for hover, keyboard, Escape, clicks
  outside and page shortcuts. The choice must not reach another card or page if
  one of them changes while the menu closes. Make `SettingsMenu` handle two
  submenus instead of copying it, `containsFocus()` included.

**Captions and tooltips:**

| | Whole card | Apps only |
| --- | --- | --- |
| Usage | "Usage" | "App usage", as now |
| Tooltip | "The whole card, read by KDE's helper. Compute work isn't included." | As now |
| After a failure | | As now, plus a line: "KDE's helper stopped working. You can pick Whole card again in the Settings menu." |
| No helper | | As now, plus a line: "KDE's helper isn't installed, so the whole card can't be shown." Only on `i915`, where it's the default. |
| Shared memory | As now, plus "Updates every 10 seconds." | As now |

## Traps

- **A late result** from before a switch must not draw, start the helper or
  change the caption. Switching there and back quickly is the hard case, so a
  change of source must raise `m_gpuVisit`, as a change of card does. Pausing
  and hiding already drop late results through the stop token.
- **No timers or wakeups** from the owner while nothing runs.
- **A busy GUI thread** for 6 s must not look like a dead helper.
- **Nothing on the GUI thread touches files.** Starting the process is the one
  exception. Measure it.
- **No helper left over,** ever. Never signal anything but our own child.
- **AMD cards, other pages and startup** don't change. No helper, no search for
  one, no owner object until an Intel card is selected.
- **No allocations on steady worker ticks,** as before. Reading the pipe may
  allocate.
- **Tests change on purpose, never loosened.** 4a tests that expect App usage by
  default on `i915` without choosing a source change, with the reason given.

## Tests

**A fake helper** is a small compiled test program with modes, run from the
fixture's `usr/lib`. A shell script won't do: `sh` reacts late to being asked to
end.

- **Clock:** actual above 0 (the requested one isn't opened); 0 and 550; both 0;
  requested missing or denied; actual failing; both kernel layouts; `xe` falling
  asleep between the two reads; a `Quiet` tick with a new clock adds no point.
- **Lines, both formats:** real lines, each kind of failed line, one or two
  failed then a good one, three failed, an `xe` line to the `i915` parser and the
  other way round, several at once, halves, no line end, a missing name, `xe`
  without `Render` once and three times, the empty line first and later, totals
  near the 64-bit limit.
- **Readings with a fake clock and made-up totals,** at 0.5, 1, 2 and 5 s:
  compare with the true usage. First reading on the second tick; sleep and
  waking; work just before sleep; a restart with smaller totals; suspending the
  computer; an interval change; `xe` averages over 1, 2 and 5 lines; a line
  that's 50 ms late at 1 s must not break the graph.
- **Memory:** scans at 10 s, after waking, after returning; never two within
  1.7 s; waking at 0.5 s with no new line, and the value still there on the next
  tick; a client that never reports memory isn't scanned more often.
- **Owner:** missing, not runnable, silent, stalled after a few lines, exits
  early, exits with an error, floods, ignores `SIGTERM`; each way of stopping,
  also during the start; stop and start at once; old output after a switch; quit
  with a helper that ignores `SIGTERM` (under 2.5 s, none left), also with two
  of them still ending.
- **Finding it:** each folder, the order, a folder with that name, a file that
  isn't executable, an absolute CMake path inside the fixture.
- **Source:** defaults for both drivers; two Intel cards with different choices;
  failure remembered across page visits; one retry on picking it, also while
  Paused; a failure at a 5 s interval falls back at once; there and back while
  Paused, and within one read; an `Unsupported` card; AMD to Intel and back.
- **`xe`:** no helper started at launch, on entry or on resume until picked; none
  while asleep; started on waking; windows before its first line and after it
  stops.
- **Menu:** extend the tests for navigation, page switch, hover back, mouse
  movement, dismissal and teardown with the new submenu, in all three rail
  states. Hidden for AMD and on other pages.
- **Page:** captions, tooltips and hover text for each case in the table; the
  clock's place on Intel and AMD, at 10 and 14 pt and the minimum size.

**Mutations.** Show each failing its test, then restore and byte-compare:
- show the actual clock without the fallback;
- use the top-level clock file;
- no new baseline while asleep;
- keep the old baseline after a restart;
- count lines instead of comparing `base`;
- scan again whenever there's no memory value;
- divide by the tick's interval instead of `base`;
- take differences of the `xe` percentages;
- count a stop we asked for as a failure;
- retry after a failure on returning to the page;
- start the `xe` helper without the user's choice;
- start it while the GPU is asleep;
- accept a result from before a switch;
- mix both sources in one graph.

## Measure

Paired Release runs against `fdc0957`, host state noted, in
`docs/PERFORMANCE.md`:
- **GPU page idle with the Intel card,** both sources, every interval, Paused and
  hidden. Include the helper's own CPU, memory and wakeups. Expect Whole card at
  about 0.15% of one core at 2 s, against 0.37% for Apps only.
- **Apps only, AMD, other pages and startup:** unchanged, apart from the extra
  clock reads.
- **Starting the helper on the GUI thread,** in ms. Leaving the page and quitting
  while it runs.
- **Opening the Settings menu** the first time and again, time and memory.
- **Sleep, live:** how much of the time the Intel GPU is awake with the page on
  Whole card, on Apps only, and closed. Same method as 4a, each run starting at
  the same point after the GPU woke by itself (#217).

**Your sandbox can't run the real helper** (`NoNewPrivs`, found in 4a). Do all of
it with the fake one, write "not measured: sandbox" for the rest, and list the
commands. Claude Code then runs them: the real helper's cost, the sleep
comparison, and our numbers against the helper's during a video.

## Check

- Release with `-Wall -Wextra -DPTM_BENCHMARKS=ON`, ASan/UBSan with leak
  checking, and the no-libudev build: no warnings, all suites.
- **Screenshots** from `ptm-gpu-mockup`: Intel on Whole card and on Apps only,
  and the open menu, in Breeze Light, Breeze Dark and `--theme current`, at 100%
  and 150%.
- **Nothing here runs on `xe`.** Say "fixtures only" wherever that applies.

## Claims

Take `data`, `ui`, `tests`, `packaging` (for `CMakeLists.txt`) and `shared`.
Clear them when you hand back.

## Your sandbox

- Open the Codex chat on the project folder. No network access.
- Never wake the Intel GPU on purpose, and our code never opens `/dev/dri`.
- Never signal the user's processes. No `pkill` or `killall`. KDE's own copy of
  the helper may be running too.

## Hand back

- Update `CHANGELOG.md`, `PLAN.md` status with Claims cleared,
  `docs/PERFORMANCE.md`, `AUDIT.md`, and the Layout list in `AGENTS.md` for new
  files.
- Leave `README.md` to Claude Code.
- List the screenshot paths, and give the user steps to try it.
- Don't commit, push or install unless the user asks. Stop after 4b.
