# Hand-off: CPU page step 5, the Per core view

Written 2026-12-03 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request. Build **step 5** of `docs/PLAN-CPU-TAB.md`, the last
step of the CPU page, then stop and hand back to the user.

Steps 1–4 are committed (`a2bef04`) and installed: the rail, the CPU
page with the live Total graph and details, Applications paused on the
CPU page, and the data layer (`cpudata.*`). The Per core view
(`CpuCoresView` in `cpupage.cpp`, design C1) was built in step 2 and
works with fake data in `ptm-cpu-mockup`; in the app it still shows "—"
because the adapter leaves `CpuPageView::cpus` empty. This step fills
it. The design is decided (PLAN decisions 12–22); if something can't
work as written, stop and ask.

## Read first

1. `AGENTS.md`: **Performance rules** ("Do no work nobody sees",
   "No surprises from hardware", no filesystem on the GUI thread),
   **Accuracy rules**, **Checks**.
2. `docs/PLAN-CPU-TAB.md` **1.4** (C1: columns, number rows, order by
   core then thread, temperature on the first online sibling, narrow and
   many-CPU rules, **"First view"**: the sensor-only read), its
   **Tooltips** subsection, **1.5** (tooltip ownership), **3.1** and
   **3.4**.
3. `AUDIT.md` #66 (the Per core part is open: optional package, core,
   sibling and online state in `CpuColumn`, per-core temperature
   reasons, the shared SMT temperature tooltip), #48 (fit and wrapping),
   #72–#74 (how immediate samples seed the usage baseline now).
4. `cpupage.h` (`CpuColumn`, `CpuPageView`, `cpuPageView()`),
   `cpupage.cpp` (`CpuCoresView`, the Total/Per core `QButtonGroup` at
   `:800`), `cpudata.h` (`CpuReading`, `CpuSamplePart::CoreTemperatures`),
   `systemdata.h` (`CpuTopology`), and in `aboutwindow.cpp`
   `refresh()`, `updateDisplay()`, `updateCpuPage()` (`:1978`, which calls
   the adapter).
5. `docs/PERFORMANCE.md`: current numbers, including step 2's per-core
   paint costs with the mockup (24 / 128 / 256 CPUs).

## What to build

### Per-core data in the view

- The adapter fills `CpuPageView::cpus` from the regular tick's
  `CpuSnapshot::cpus` and `MachineInfo::cpuTopology`: CPU number, type
  (P / E / plain, never guessed for CPUs the topology doesn't know),
  favored, package, core, sibling order, online, usage, clock, max clock
  (`CpuTopology::maxKHz`), core temperature.
- **#66, Per core part:** make `CpuColumn`'s package, core, sibling and
  online optional so unknown topology isn't shown as package 0 / core 0;
  per-column temperature reasons ("no coretemp sensor", "no sensor for
  this core", "read failed", sibling of an online CPU); SMT siblings both
  show the shared temperature in their tooltip, the number stays on the
  first online sibling and the other shows "–" (1.4). Unknown-topology
  CPUs sort after known ones, by CPU number.
- Per-CPU usage and clocks come from regular ticks only. After a page
  switch (immediate sample seeds the baseline, no values) the usage row
  shows "—" until the next regular tick, like Speed.

### When core temperatures are read (1.4 "First view")

- `CpuSamplePart::CoreTemperatures` is added to regular CPU-page ticks
  **only while Per core is shown**. Total, the Applications page, hidden
  and minimized never read them.
- `CpuPage` tells the window which view is shown (a signal, or a getter
  the window reads on switch); Total on every new window, not
  remembered, as today.
- **Switching Total → Per core starts a sensor-only read at once:**
  core temperatures only. It doesn't touch usage (no seed, no delta),
  RAPL, clocks or the graph, doesn't restart the 2 s timer and doesn't
  cancel an in-flight regular sample. If a sample is in flight, run the
  sensor read right after it (or include core temperatures in it if it
  hasn't read sensors yet); never drop it. The °C row shows "—" until it
  lands (a few milliseconds).
- Switching Per core → Total stops core temperature reads from the next
  tick. Leaving the CPU page and pausing stop them too.

### View

- No new widgets: `CpuCoresView` already paints one widget for all
  columns, wraps past the 32-column cap, scrolls, hides the number rows
  together as a fallback, and builds tooltips on `QEvent::ToolTip`.
  Adapt it to the optional fields and the reasons; keep its per-paint
  rules (cached strings, no allocation in `paintEvent`).
- While Total is shown, the per-core view isn't updated (step 2 already
  defers hidden updates); switching to Per core shows the latest values
  at once.

## Traps

- **Nothing new on Total or Applications.** Their sampling and idle cost
  stay as committed in `a2bef04`; prove it.
- **Sensor-only means sensor-only.** A test must show that the
  Total → Per core read leaves the usage baseline, power baseline, graph
  history and timer phase unchanged.
- **Ordering by core then thread** uses `siblingLeader` /
  `siblingIndex` from `CpuTopology`, not CPU numbers: on many AMD and
  Xeon parts siblings are N and N+16 (#48).
- **Hotplug.** A CPU going offline mid-view shows offline, its
  temperature fd is closed by the collector; a returning CPU shows usage
  again only after two ticks (step 3 rule).
- **Tooltip ownership** (1.5, #49): after a tick, only the widget owning
  the open tooltip refreshes it.
- **Tests change on purpose, never loosened.** The `cpu-page` tests and
  mockup presets keep working; update them for the optional fields.

## Tests

- Adapter: per-CPU fields from fixture topology and snapshots, including
  non-adjacent SMT siblings, SMT hybrid, unknown topology, offline and
  returning CPUs, missing coretemp, a core without a sensor, read
  failure, two packages.
- Core temperatures are read only while Per core is shown on a visible
  CPU page (count reads on a fixture root), never on Total, Applications
  or while hidden.
- The sensor-only read on Total → Per core: lands without waiting for a
  tick, with a sample in flight too; usage and power baselines, history
  and timer unchanged.
- °C "—" until the sensor read lands; usage "—" after a page switch until
  the next tick.
- SMT siblings: number on the first online sibling, "–" on the other,
  shared temperature in both tooltips.

## Measure

Release, quiet machine, single instance, against `a2bef04`. Record before
and after in `docs/PERFORMANCE.md`:

- Idle CPU and worker CPU per tick: Applications and CPU Total
  (unchanged within noise), CPU Per core (the core temperature reads,
  about 35 µs per tick on the step 3 bench, plus the per-core paint).
- Latency from clicking Per core to the °C row filled.
- Paint per tick of the Per core view with live data; resize on the Per
  core view, offscreen and nested KWin Wayland.
- RSS and PSS after a few minutes on Per core.

## Check

- Release `-Wall -Wextra` with no warnings; `ctest --test-dir
  build/release` passes; `ctest --test-dir build/asan` passes with leak
  checking on (never `detect_leaks=0`).
- Screenshots of the **real app** on Per core after a minute, through
  `tools/preview-plasma-light.sh`, `tools/preview-plasma-dark.sh` and
  `tools/preview-plasma.sh --theme current`, at 100% and 150%: the view,
  a column tooltip (a favored P-core and an E-core), and the narrow
  window (rail folded, minimum width). Plus the mockup presets
  `smt-hybrid`, `amd-32` and `many-256` per core, to check ordering and
  wrapping with the new optional fields.
- `desktop-file-validate` still passes.

## Claims

Take `ui` (`aboutwindow.*`, `cpupage.*`, tests), `data` (`cpudata.*`,
`systemdata.*`, if you touch them) and `shared` (`tools/`, if you touch
it) in `PLAN.md`'s Claims table before you start; clear them when you
hand back. If any is held by someone else, stop and ask the user.

## Your sandbox

From earlier sessions with this user:

- Open the Codex chat on the project folder, not on `~`.
- **Never enable network access in the sandbox** for this project: it
  would reach the user's live desktop session.
- Nested KWin (preview scripts, Wayland bench) needs commands the user
  approves.
- If a measurement or screenshot can't run, write "not measured: sandbox"
  in `CHANGELOG.md` and `PLAN.md` with the exact commands for the user,
  and leave it as next work. Never present unmeasured work as done.
- Never signal or kill the user's real processes. Check
  `pgrep -af "platinum-task-manager|ptm-"` before you finish.

## Hand back

- `CHANGELOG.md` entry (files, numbers, what wasn't verified),
  `PLAN.md` status, Claims cleared, `docs/PERFORMANCE.md` and `AUDIT.md`
  (#66 status) updated.
- Any regression stated with numbers and a reason; it needs the user's
  OK before commit.
- Don't commit, push or install over `~/.local` unless the user asks.
- Stop. The CPU page is done after this step; what comes next is the
  user's call.
