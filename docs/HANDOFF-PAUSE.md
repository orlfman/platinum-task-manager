# Hand-off: Paused only affects its own page

Written 2026-12-14 by Claude Code (Claude Opus 5.5) for Codex, at the user's
request, and corrected the same day after Gemini's audit (#274–#277).
Decision 36, finding #273.

Today the app has one timer, and Paused on the shown page stops it. So CPU, Memory
and GPU all get a gap while the user stays on one paused page. From now on,
**Paused freezes the page it was set on, and everything else goes on.** Build only
this, then stop and hand back. If something can't work as written, stop and ask.
The base for paired measurements is `937378d`.

## Read first

1. `AGENTS.md`: Performance rules, Checks.
2. `PLAN.md` decision 36, and `AUDIT.md` #273–#277 with my reply, #93, #94 and
   #113.
3. `docs/PLAN-UPDATE-INTERVAL.md` section 2, and `docs/PLAN-GPU-PAGE.md`
   section 11.
4. `aboutwindow.cpp`: `setPageInterval()`, `updateSampling()`,
   `restartSampling()`, `refresh()`, `drainSamples()`, `applyResult()`,
   `selectPage()`. `cpupage.cpp` and `mempage.cpp`: `showHistoryThrough()` and
   the graphs, which draw from the window's live histories.

Where an older document says that Paused stops all sampling, this file counts.

## What the user gets

| Page, while its Paused is on | While it's shown | While another page is shown |
| --- | --- | --- |
| **CPU, Memory** | Details and graph stand still. Their history goes on behind the scenes. | History goes on, as today. Coming back shows the graph up to now, standing still again. |
| **GPU** | Details and graph stand still. The GPU isn't read. | The GPU isn't read, as today. |
| **Network** | Details and graph stand still. No network reads and no watcher. | As today. |

- **While any paused page is shown,** CPU and Memory get a point every 2 s, as on
  Applications. The GPU is recorded by the rules in plan section 11, unless its own
  page is Paused.
- **Resuming CPU or Memory** has no gap anymore, because nothing was missed.
  Resuming GPU or Network still has one.
- **Hidden, minimized or not exposed** stops everything, as today, also with a
  paused page.

## How

**Keep "this page updates" and "something is recorded" apart.**
- Leave `m_samplingCadence` empty while the shown page is Paused. Much of the code
  relies on that: core temperatures, the network watcher, GPU source changes,
  Application actions. Add a second state for recording behind a paused page, and
  let the one timer run at 2 s for it. Don't add a second timer.
- **`updateSampling()` needs both, now and before** (#274). Its early return has to
  compare both, or hiding a paused page would stop nothing and showing it would
  start nothing.

  | What | Depends on |
  | --- | --- |
  | Breaks and resets for CPU, Memory and GPU when the window is hidden | Anything was running before, also behind a paused page |
  | Network resync, clearing Processes' CPU, the power reset | This page wasn't updating before |
  | The GPU page's own break | Pausing it while it's shown, however short |

- `refresh()`, `restartSampling()`, `drainSamples()` and `gpuDue()` use whichever of
  the two is active. So does a helper failure on another page: Apps only is applied
  and the graphs are cleared at once.
- **KDE's helper** (#275) stops when the window isn't visible, when the GPU page is
  shown and Paused, or when another page is shown and the card isn't recorded. It
  may start from a recording behind a paused page too, for example when the GPU
  wakes, or when the window is shown again.

**The background reading** is a flag on the existing `Regular` and `Seed` tasks, not
a new `SampleKind`. Then everything that looks for a `Seed` keeps working: the new
baselines, resets that are still owed (#94), and the GPU reading after a restart
(#276).
- The worker handles the flag before it looks at the page, but after the first
  machine information and the resets.
- In `refresh()`, skip the parts that belong to the page. A background reading must
  not use up `m_gpuPending` or `m_networkResyncPending`, which the page still needs
  on resuming.
- `/proc/stat`, `/proc/meminfo`, and the usage calculation that Network and GPU
  updates already share. Nothing else: no clocks, temperatures, power, load,
  modules, network or processes.
- It adds one CPU and one Memory point with a 2 s cadence. After that, the GPU
  recording runs as its own task, as on any other page.
- **It must not touch what the page shows.** None of the page updates run:
  `updateCpuPage()`, `setSnapshot()`, and `updateNetworkPage()`, which would crash
  if Network was paused before its first reading. Nothing is drawn, laid out or
  translated.
- A result is dropped if its task was stopped, the page changed, or recording
  behind a paused page has ended. Going from one paused page to another restarts
  it like any page change.

**Changing over:**
- **Pausing** works like a change of interval to 2 s: one reading at once for new
  baselines, no point, no break. Results still on their way are dropped, as today.
- **Resuming** is a change of interval back, with a power reset, since power
  wasn't read. `m_cpuResumeBreak` and `m_memoryPauseBreak` no longer break
  anything. Memory still reopens its readers.
- **Pausing or resuming Network or the GPU** must not break the CPU and Memory
  lines anymore. Their own breaks stay. `m_networkPauseBreak` works through
  `resetUsage` today, which breaks all three. Separate them: Network's break is
  owed until its first accepted reading after resuming.
- Breaks for hiding, suspending the computer and missed updates stay as they are.

**The graph that stands still:**
- The CPU and Memory graphs draw from the live histories. With points still
  coming in, the oldest ones drop out, and the next repaint would show a graph
  that's being eaten from the left. Someone who pauses to look at a spike must
  keep it.
- So the page gets **its own copy of the history** when it starts to stand still,
  and draws and hovers from that. About 12 KB per page. Make it when needed, and
  free it on resuming or leaving the page. Keep the end time, the scale and the
  text as they were.
- Coming back to a page that's still Paused takes a new copy, up to the newest
  point.
- **An empty history gets a copy too,** or the first background point would show up
  on a paused page. A page that's paused while the window is hidden gets its copy
  when it's shown. Hiding the window keeps the copy.
- **On resuming, go back to the live history first** (#277), before anything moves
  the graph's end to now.

## Traps

- **Paused before the first result,** for example right after opening a page, and
  Paused on the first page after launch.
- **Hover, resize, theme, font and language changes,** and Total / Per core while
  Paused all repaint. They must use the copy, and read nothing.
- **Quick changes:** Paused and back within one interval, Paused during a running
  reading, and changing pages while Paused. No lost and no doubled readings.
- **A change of interval on the way out of Paused,** for example from Paused to
  5 s, must not leave a late-update gap.
- **KDE's helper** keeps running on a paused page while the Intel card is recorded,
  with the same process, and stops when the GPU page itself is Paused.
- **Network Paused** still means no socket, no watcher and no wakeups from it.
- **No allocations** on steady background readings.
- **Tests change on purpose, never loosened.** Many expect that Paused stops the
  timer and adds no points. Change each with the reason given, and keep what's
  still true: no reads by the paused page itself, frozen details, dropped late
  results.

## Tests

- **Each of the four pages,** Paused for 10 s with a fake clock while shown: points
  and spacing of CPU, Memory and GPU, exactly which files are read, and nothing
  drawn.
- **Every pair of pages Paused,** and all four: CPU and Memory go on, GPU and
  Network only when they aren't Paused.
- **The table above,** each cell, with AMD, `i915` on Whole card and on Apps only.
- **The copy:** Paused for more than 2 minutes, then hover, resize and a theme change:
  the same points as at the start. After resuming: no gap, newest points. Freed
  after resuming and leaving.
- **Changing over:** from and to every interval, at once and late in an interval,
  with ticks 50 ms early and 200 ms late. No false gaps.
- **Short stops** well under 1.5 intervals: the GPU page paused and resumed, Network
  paused and resumed, hidden and shown behind a paused page. The gap is there, and
  only where the table says so.
- **Network paused before its first reading,** and CPU 2 s to Paused and back to 2 s
  with a power reset.
- **The helper:** the GPU wakes behind a paused page; hidden and shown again; failure
  behind a paused page; the GPU page paused, also on `xe`.
- **Hidden while Paused,** minimized, suspending the computer: the gap is there, and
  nothing runs while hidden.
- **Menu:** the settings of the four pages stay independent.

**Mutations.** Show each failing its test, then restore and byte-compare:
- stop the timer while Paused;
- break CPU and Memory when Network is paused;
- break them when resuming;
- draw from the live history while Paused;
- skip the baseline reading when pausing;
- read the GPU while its page is Paused;
- call `updateCpuPage()` from a background reading;
- keep recording while hidden;
- leave the early return as it is;
- keep the helper while the GPU page is shown and Paused;
- don't treat the first background reading as a `Seed`;
- point an empty paused page at the live history;
- stop the helper when the CPU page is Paused.

## Measure

Paired Release runs against `937378d`, host state noted, in
`docs/PERFORMANCE.md`:
- **Each of the four pages Paused,** with the GPU page never opened, with AMD
  recorded, and with `i915` on Whole card: CPU, context switches, RSS and PSS over
  at least two minutes. Today it's 0.0001% of one core. Expect 0.01–0.02% for CPU and
  Memory, about 0.03% more with AMD and 0.01% with `i915`. Being clearly higher
  needs a reason. The helper's PSS isn't available to an ordinary user. Mark it
  so.
- **Hidden while Paused:** still 0.0001%.
- **Pages that aren't Paused:** unchanged, with their tick to screen times.
- **Pausing, resuming and leaving a paused page,** in µs on the GUI thread, with the
  copy.

## Check

- Release with `-Wall -Wextra -DPTM_BENCHMARKS=ON`, ASan/UBSan with leak checking,
  and the no-libudev build: no warnings, all suites.
- No screenshots needed, the pages look the same.

## Claims, sandbox and hand-back

- Take `ui`, `data`, `tests` and `shared`. Clear them when you hand back.
- Never wake the Intel GPU on purpose. Never signal the user's processes. No
  `pkill` or `killall`.
- Update `CHANGELOG.md`, `PLAN.md` status, `docs/PERFORMANCE.md` and `AUDIT.md`.
  `README.md` needs no change.
- Give the user steps to try it.
- Don't commit, push or install unless the user asks.
