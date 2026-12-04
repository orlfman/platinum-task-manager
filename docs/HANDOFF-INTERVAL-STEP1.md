# Hand-off: update interval step 1, the interval plumbing

Written 2026-12-04 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request. Build **step 1 only** of `docs/PLAN-UPDATE-INTERVAL.md`,
then stop and hand back to the user. Step 2 (the Settings submenu) comes
later.

The plan is decided (PLAN decision 25) and audited (`AUDIT.md` #93–#104,
written into the plan at `f17b494`). Step 1 makes the CPU page able to
run at 0.5 s, 1 s, 2 s, 5 s or Paused, with no menu yet: tests and
benches set the preference directly. **What the user sees doesn't change
in this step** (the app still starts and stays at 2 s), except the
fixes the plan asks for along the way (language changes, hover, static
texts). If something can't work as written, stop and ask.

## Read first

1. `AGENTS.md`: **Performance rules**, **Accuracy rules**, **Checks**.
2. `docs/PLAN-UPDATE-INTERVAL.md`, all of it; sections **2**, **3**, **4**
   and **6** step 1 are the work.
3. `AUDIT.md` #93–#104 (the reasons behind each rule), and the earlier
   sampling findings the plan builds on: #44, #67, #70, #72–#74.
4. `docs/PLAN-CPU-TAB.md` 3.1–3.3 (ticks, immediate samples, pausing,
   history).
5. Code: `aboutwindow.cpp` `selectPage()` (`:1258`), `updateSampling()`
   (`:1801`), `restartSampling()` (`:1829`), `refresh()` (`:2168`),
   `changeCpuView()` (`:2238`), `refreshCoreTemperatures()` (`:2253`),
   `updateCpuPage()` (`:2270`), `updateDisplay()` (`:2292`);
   `cpudata.cpp` `readUsage()` (`:397`), `readPower()` (`:704`),
   `sample()` (`:845`), `finishCapturedUsage()` (`:859`); `cpupage.cpp`
   `CpuGraph::tip()` (`:248`), `CpuCoresView::sync()` (`:608`),
   `CpuHistory::append()` (`:859`), `cpuPageView()` (`:921`),
   `CpuPage::changeEvent()` (`:1217`), `apply()` (`:1231`).

## What to build (plan section 6, step 1)

- **Sampling state (#93):** a CPU-page interval preference (0.5 / 1 / 2 /
  5 s or Paused, default 2 s, not saved) kept apart from the timer.
  Whether and how fast to sample is worked out from visibility, minimize
  and expose, the page, and that preference. Applications always 2 s
  (PSS 4 s). Paused behaves as plan section 2 says, including the frozen
  view, hover on it, Total / Per core while Paused, leaving and returning,
  and the break on resume.
- **Per-task state (#94):** each worker task carries page, cadence in ms,
  kind, reset intent and stop token by value; resets and owed breaks stay
  owed until a seed's result is accepted; superseded results are dropped
  even if the page matches again. Interval change while running: seed, no
  break. Resume from Paused or hide: reset and break.
- **Collector (#95):** cadence in milliseconds into `sample()` and
  `finishCapturedUsage()`; gap above 1.5× and power through 3× per the
  plan's table; #67, #70 and suspend rules unchanged; the sensor-only read
  touches no baseline.
- **Ordering (#96):** the seed, deferred-tick and sensor-read rules in
  plan section 3; measure actual capture spacing.
- **History (#97):** half-open 2-minute window used everywhere, capacity
  241, cutoff and wrap tests.
- **Hover (#98):** per-point cadence (stored with the point), 60% snap,
  no snapping across a missing point or break, age shown at the cadence's
  resolution.
- **Texts (#102):** Speed tooltip wording per plan; the CPU plan's 2 s
  notes in `docs/PLAN-CPU-TAB.md` updated (that file is `shared`).
- **Static and live texts (#100, #101):** the built-once set, the live
  Threads tooltip and online-unknown state, row visibility set with the
  static texts, `LanguageChange` handling and retranslation, widget
  locale formatting, refresh from cached readings (also while Paused),
  and the other repeated per-update work listed in the plan, measured
  separately for Details and Per core.
- **Tests and tools (#104):** keep the 2 s / 4 s Applications assertions;
  add interval cases per the audit's list (page switch both ways; changes
  while queued, running and finished-before-delivery; Paused and resume
  during each; hidden and minimized changes; late sensor completion; a
  new window starts at 2 s); collector limits at equality and +1 ms with
  the injected clock; 0.5 s graph with real timestamps and hover;
  `fixedHistory` updated; a dense preset for `ptm-resize-bench`; the
  sample bench told its cadence.

## Traps

- **Don't break what works:** the Applications page's sampling, PSS
  schedule, End Task safety, the right-click menu, the #72 seed path and
  the #70 gap behavior at 2 s must behave exactly as at `f17b494`.
- **Ownership:** the GUI never touches the collector; the worker never
  reads GUI state. Everything goes by value in the task.
- **No new idle work at 2 s:** the default must cost no more than today
  (the static-text work should make it a little cheaper).
- **Tests change on purpose, never loosened.**

## Measure (plan section 7)

Paired Release runs against `f17b494`, host load, affinity, theme and
scale matched, commands logged in `docs/PERFORMANCE.md`. Every interval
plus Paused and hidden, Total and Per core: idle CPU (process, GUI,
worker), wakeups, worker CPU and wall per tick, actual tick spacing,
late or skipped deadlines, sample-to-paint latency, Details / graph /
Per core update costs, graph sync, paint, hover and resize with a full
history, RSS and PSS after several minutes; startup and first CPU page
open; Applications still 2 s / 4 s in the same runs; cold and cached
sensor reads separately. The 2 s default must not regress.

## Check

- Release `-Wall -Wextra`, no warnings, `ctest --test-dir build/release`
  passes; `ctest --test-dir build/asan` with leak checking on.
- Screenshots (light, dark, `--theme current`, 100% and 150%) of the CPU
  page at 2 s with a full history, and of hover on a 0.5 s history set by
  a test or probe build (no menu yet).

## Claims

Take `ui` (`aboutwindow.*`, `cpupage.*`, tests), `data` (`cpudata.*`,
`systemdata.*` if touched) and `shared` (`tools/`,
`docs/PLAN-CPU-TAB.md`) in `PLAN.md`'s Claims table; clear them when you
hand back.

## Your sandbox

- Open the Codex chat on the project folder. **Never enable network
  access in the sandbox.** Nested KWin needs commands the user approves.
- **Never signal or kill the user's real processes.**
- If a measurement or screenshot can't run, write "not measured: sandbox"
  with the exact commands for the user. Never present unmeasured work as
  done.
- Check `pgrep -af "platinum-task-manager|ptm-"` before you finish.

## Hand back

- `CHANGELOG.md` entry, `PLAN.md` status, Claims cleared,
  `docs/PERFORMANCE.md` and `AUDIT.md` (#93–#98, #100–#104 status)
  updated, screenshot paths listed.
- Any regression with numbers and a reason; it needs the user's OK.
- Don't commit, push or install unless the user asks. Stop after step 1;
  don't build the submenu.
