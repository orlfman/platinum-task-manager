# Hand-off: CPU page step 4, Total graph, details and pausing

Written 2026-12-03 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request. Build **step 4 only** of `docs/PLAN-CPU-TAB.md`, then
stop and hand back to the user. Step 5 (the Per core view) comes later.

Steps 1–3 are committed (`794ff33`): the rail, the CPU page's layout fed
by `CpuPageView` (`cpupage.*`, empty in the app), and the data layer
(`cpudata.*`: `CpuCollector`, `CpuSnapshot`; per-CPU topology in
`MachineInfo`), which nothing calls yet. This step connects them. The
design is decided (PLAN decisions 12–22); if something can't work as
written, stop and ask.

## Read first

1. `AGENTS.md`, all of it: **Performance rules** (idle cost, "Do no work
   nobody sees", no filesystem on the GUI thread), **Accuracy rules**,
   **Checks**. This step touches the sampling path every user runs, so
   the before/after numbers matter more than in any step so far.
2. `docs/PLAN-CPU-TAB.md` sections **1.2**, **1.3** (details: Usage,
   Speed, Temperature, Power, right column), **1.3.1** (G3 graph),
   **1.3.2** (power), **1.5** (tooltips), and all of **3** (sampling:
   3.1 ticks and immediate samples, 3.2 Applications pauses, 3.3 graph
   history, 3.4 cost rules).
3. `AUDIT.md` #44 (sampling traps), #65 and #66 (view mapping gaps Codex
   found in step 3; fix them here), #67/#70 (how gaps re-baseline).
4. `cpudata.h`, `cpupage.h`, `aboutwindow.h`, and in `aboutwindow.cpp`:
   `refresh()` (`:1853`), `updateDisplay()` (`:1875`), `updateSampling()`
   (`:1506`), `updateApplicationActions()` (`:1281`), `selectPage()` (`:1043`);
   `MemoryCollector::read()` (`systemdata.cpp:1989`, its system CPU read
   at `:2046`).
5. `docs/PERFORMANCE.md`: how to measure, and the current numbers.

## What to build

### Sampling (plan 3)

- **One 2 s timer, one worker task per tick**, as today. The worker owns
  a `CpuCollector` (created on the worker once `MachineInfo` exists, used
  only there, like `MemoryCollector`).
- **Regular ticks on either page** run `CpuCollector` with `Usage` and
  append one point (timestamp, P share, E share, break flag) to the graph
  history. On the **Applications** page that's all the CPU collector
  does. On the **CPU** page also `Clocks`, `PackageTemperatures`,
  `Power` and `Load` (not `CoreTemperatures`: that's step 5).
- **One `/proc/stat` read per tick (3.3).** Today `MemoryCollector`
  reads the aggregate line itself (`readSystemCpu()`); after this step it
  takes the aggregate from the CPU collector's read
  (`CpuSnapshot::aggregateTicks`), so the file is read once per tick on
  either page. Keep the Applications CPU column's accuracy: the
  aggregate must still be read together with the process CPU reads (the
  comment at `systemdata.cpp:2043`), not milliseconds apart. One way:
  `MemoryCollector::read()` takes a callable that the worker binds to
  `CpuCollector::sample(Usage)` and calls at the point where it reads
  `/proc/stat` today. Choose, explain, and show that the CPU column's
  values don't change (fixture test plus a live comparison).
- **The CPU page pauses Applications (3.2):** no `MemoryCollector::read()`
  while the CPU page is shown: no process or cgroup walk, no `stat`, no
  `smaps_rollup`, no `meminfo` or swaps. Switching back: an immediate
  sample with `PssMode::Refresh` (`m_refreshPssOnNextSample`, which drops
  the per-app CPU baselines); the CPU column and Share of CPU show "—"
  until the next regular tick. Dropping those baselines must not touch
  the CPU collector's baseline (#44).
- **LibTaskManager (3.2, #44):** leaving Applications releases `m_tasks`
  (the teardown `updateApplicationActions()` already does); Close
  Application and End Task are disabled on the CPU page; the selection is
  kept; the model loads again on return if a row is selected.
- **Page switches (3.1, #44):** a switch cancels an in-flight sample
  through `m_stop` (`updateDisplay()` already re-runs `refresh()` when a
  sample was stopped), restarts the 2 s timer and runs an **immediate
  sample** for the new page. Immediate samples never produce usage or
  graph points (`CpuSamplePart::Online`, not `Usage`); on the CPU page
  they fill clocks, package temperature and load, and set the power
  baseline.
- **Page-tagged results (3.1):** the worker's result says which page it
  was taken for; `updateDisplay()` applies only the parts it carries
  (`std::optional` memory part, optional CPU part). A CPU sample never
  touches Applications labels or rows, and the reverse.
- **Pausing (unchanged rules, both pages):** hidden, minimized or not
  exposed stops the timer as today. `resetPowerBaseline()` when sampling
  pauses and when leaving the CPU page. The usage gap after a pause
  re-baselines inside the collector (#70) and the next point carries the
  break.
- **First sample:** `MachineInfo` arrives with the first worker result;
  the CPU collector can only start after it. Say what the CPU page shows
  if opened before then ("Reading…" per 1.2).

### Graph history (3.3)

- Two ring buffers' worth of points (P and E, 60 each, with timestamps)
  allocated **at startup**, not with the page, filled on every regular
  tick on either page while the window samples. Nothing is added while
  paused; timestamps and the break flag make the gap visible.
- No per-tick allocation once full: the graph currently reads
  `CpuPageView::history` (`QList<CpuPoint>`); either keep a preallocated
  list and rotate it, or let `CpuGraph` read the ring directly (`ui`
  claim). Measure it.

### Adapter: `CpuSnapshot` + `MachineInfo` → `CpuPageView`

- Built on the GUI thread **only while the CPU page is visible** (the
  page already defers hidden updates). Usage shown at once from the last
  regular tick's point when the page opens (the graph already has
  history); Speed and Power show "—" until the next regular tick.
- Right column from `MachineInfo` (cores, threads, P + E, favored,
  offline CPUs, Max clock, load average from the snapshot).
- **#65:** Max clock row and tooltip from `MachineInfo`'s
  `plainClocks`, `favoredPClocks`, `otherPClocks`, `eClocks` per 1.3;
  change `CpuPageView` and `cpupage.cpp` as needed (`ui`).
- **#66:** busiest CPU without a clock, unknown topology or online state,
  and the temperature reason: extend `CpuPageView` so the data layer's
  optional values can be shown honestly. The per-core parts of #66 can
  wait for step 5; say which you left.
- `view.cpus` stays empty in step 4 (Per core shows "—"); step 5 fills
  it.
- Tooltip ownership: after a sample only the owner refreshes (already in
  `cpupage.cpp`).

## Traps

- **Applications must not get slower.** The only new work on that page
  is the per-CPU parse of the shared `/proc/stat` read and appending one
  point. Prove idle CPU and worker time per sample on Applications are
  unchanged within noise, single instance, against `794ff33`.
- **No filesystem on the GUI thread.** The adapter reads only the
  snapshot and `MachineInfo`.
- **`CpuSnapshot` lifetime.** `sample()` returns a pointer valid until
  the next sample; hand the GUI a copy or swap two preallocated
  snapshots. Don't let the GUI read the collector's storage while the
  worker writes it.
- **Cancellation.** A stopped worker task must leave both collectors'
  baselines consistent (step 3's collector checks `stop` before
  advancing; keep it that way when you call it from `MemoryCollector`).
- **Tests change on purpose, never loosened.** `tests/aboutwindow-test.cpp`
  has sampling, PSS and task-model tests; update them for the paused
  Applications rules.
- **The empty-page and mockup paths stay.** `ptm-cpu-mockup` and the
  `cpu-page` tests keep working.

## Tests

- Page-tagged results: a CPU-page result never changes Applications rows
  or labels; an Applications result never changes the CPU page.
- No `MemoryCollector::read()` while the CPU page is shown (a counter in
  `SteadyStateCounters` is fine); back on Applications, CPU column "—"
  until the next regular tick.
- One `/proc/stat` read per regular tick on each page (count reads on a
  fixture root).
- Page switch during an in-flight sample: cancelled, timer restarted,
  immediate sample for the new page, no usage or graph point from it.
- `m_tasks` released on the CPU page, actions disabled, selection kept,
  model back on return with a selected row.
- Graph history fills on Applications too; a pause or failed read gives
  a break; points older than 2 minutes drop off.
- Adapter: every `CpuPageView` field from fixture data, including #65
  (favored P max above, equal to and below another P-core's max; plain
  CPU with favored cores) and #66.
- Power baseline reset when leaving the CPU page and when hidden.

## Measure

Release, quiet machine, state noted, single instance, against `794ff33`.
Record before and after in `docs/PERFORMANCE.md`:

- Idle CPU (`tools/idle-cpu.sh`) and worker CPU per sample: Applications
  page (unchanged within noise), CPU page Total (should be well below
  Applications, since the process walk pauses).
- Sample to screen latency on both pages.
- RSS and PSS after a few minutes on each page.
- Page switch both ways, including the LibTaskManager reload with a row
  selected.
- Paint per tick on the CPU page (graph and labels); resize on the CPU
  page with live data, offscreen and nested KWin Wayland.

## Check

- Release `-Wall -Wextra` with no warnings; `ctest --test-dir
  build/release` passes; `ctest --test-dir build/asan` passes with leak
  checking on (never `detect_leaks=0`).
- Screenshots of the **real app** (not the mockup) on the CPU page after
  at least a minute, through `tools/preview-plasma-light.sh`,
  `tools/preview-plasma-dark.sh` and `tools/preview-plasma.sh --theme
  current`, at 100% and 150%: Total with history, tooltips of Speed,
  Temperature, Power, Max clock, and Applications after switching back.
- `desktop-file-validate` still passes.

## Claims

Take `ui` (`aboutwindow.*`, `cpupage.*`, tests), `data` (`systemdata.*`,
`cpudata.*`, tests) and `shared` (`CMakeLists.txt`, `tools/`) in
`PLAN.md`'s Claims table before you start; clear all three when you hand
back. If any is held by someone else, stop and ask the user.

## Your sandbox

From earlier sessions with this user:

- Open the Codex chat on the project folder, not on `~`.
- **Never enable network access in the sandbox** for this project: it
  would reach the user's live desktop session.
- Nested KWin (preview scripts, Wayland bench) needs commands the user
  approves.
- The sandbox may hide parts of `/proc` and `/sys`. If a measurement or
  screenshot can't run, write "not measured: sandbox" in `CHANGELOG.md`
  and `PLAN.md` with the exact commands for the user, and leave it as
  next work. Never present unmeasured work as done.
- Never signal or kill the user's real processes. Check
  `pgrep -af "platinum-task-manager|ptm-"` before you finish.

## Hand back

- `CHANGELOG.md` entry (files, numbers, what wasn't verified, any #66
  parts left for step 5), `PLAN.md` status, Claims cleared,
  `docs/PERFORMANCE.md` and `AUDIT.md` (#65, #66 status) updated.
- Any regression (Applications idle or worker time, startup, memory)
  stated with numbers and a reason; it needs the user's OK before commit.
- Don't commit, push or install over `~/.local` unless the user asks.
- Stop. Don't start step 5.
