# Hand-off: build the CPU page

Written 2026-12-02 by Claude Code (Claude Opus 5.5) for Codex (GPT-6.2
Astra, medium), at the user's request. The plan is complete: every
layout and behavior choice was made by the user from mockups (PLAN
decisions 12–17). It has **not been audited yet**; step 0 below does
that. This note says how to build it and where the traps are.

## Read first

1. `AGENTS.md`, all of it, especially **Goals → Primary goal**,
   **Claims**, **Performance rules**, **Accuracy rules**, **Checks**.
   Performance is the primary goal; unmeasured work is not done.
2. `docs/PLAN-CPU-TAB.md`: the spec. Every decision in it is the user's;
   don't change what the user sees or how the app behaves without asking
   them. If something in the plan can't work, stop and say so.
3. `PLAN.md` decisions 12–17 (the same decisions in one line each) and
   the status block.
4. `docs/PERFORMANCE.md`: how to measure (idle, resize bench, profiles,
   test-instance cleanup) and the current numbers.

## How to work

- **One step at a time, then stop.** The plan says every step ends with
  tests, numbers, screenshots and a look by the user before the next one
  starts. After each step: update `CHANGELOG.md`, the `PLAN.md` status,
  `docs/PERFORMANCE.md`, clear your claims, and **hand back to the user**.
  Don't start the next step until the user says so.
- **Claims:** you'll need `ui` (steps 1, 2, 4, 5), `data` (steps 3–5) and
  `shared` (if you touch `tools/resize-bench.cpp` or `CMakeLists.txt`).
  Check the Claims table first; if someone else holds one, stop and ask
  the user.
- **Don't commit, push, or install over `~/.local`** unless the user asks.
- If a rule in the plan and a rule in `AGENTS.md` seem to conflict,
  `AGENTS.md` wins; write it down as an `AUDIT.md` finding and ask.

## Steps

### Step 0: audit the plan (no code)

Read `docs/PLAN-CPU-TAB.md` against the code (`systemdata.{h,cpp}`,
`aboutwindow.{h,cpp}`, the tests) and record an audit in `AUDIT.md` per
`AGENTS.md` → Audits: findings with numbers from #44 on, or "none". Look
especially for things the plan assumes that the code doesn't allow
(see Traps). **If you find a P1 or P2 in the plan, stop and hand back.**
Otherwise continue to step 1 in the same session only if the user said
so when starting you; else hand back.

### Step 1: rail skeleton (`ui`)

Plan 1.1, 1.2, 1.6. Icon rail (`QListView`/`QListWidget`) + fold button on
the left, `QStackedWidget` of pages on the right, banner on top of the
page area. Applications page = today's System Information box + table,
unchanged. CPU page = empty placeholder, **built on first show**.
Auto-fold with the derived threshold, 16 px hysteresis, manual choice
wins, nothing remembered. Ctrl+1 / Ctrl+2 and View menu items.

Measure against `d6fee4c` (Release, quiet machine, state noted): idle CPU
on the Applications page (must be unchanged), launch to first paint,
RSS/PSS after a few minutes, resize drags expanded and folded, a drag
across the fold threshold, and the cost of one fold/unfold.
Screenshots: light, dark, Platinum, expanded and folded.

### Step 2: layout mockup (`ui`)

Plan 1.3, 1.3.1, 1.4, 1.5. CPU page with heading, graph area, Total /
Per core switch, both detail columns, and the C1 columns, filled with
**static fake values available only to tests** (no fake data path in the
shipped app). Goal: check spacing, the number rows' hide rule, column
widths at the opening size with the rail folded and expanded, and
scrolling. Screenshots of Total and Per core in light, dark, Platinum.
Measure paint time of the graph and columns widgets and resize cost on
the CPU page.

### Step 3: data layer (`data`)

Plan 2 and 3. A `CpuSnapshot` (per-CPU busy/total deltas, P and E group
sums, per-CPU clocks, per-core temperatures, package temperature,
package power, load average), filled only for what the visible page and
switch need. Fixture tests under `tests/` for: missing files, offline
CPUs, CPUs appearing/disappearing between samples, counter rollback,
RAPL wrap and unreadable `energy_uj`, no coretemp, non-hybrid and SMT
topologies, `scaling_cur_freq` missing. Measure worker time per sample
on each page.

### Step 4: Total graph and details (`ui` + `data`)

Wire 1.3 and 1.3.1 to real data: G3 graph with its two ring buffers,
the four live values (Speed = usage-weighted average clock), the right
column, tooltips. Then the **pause rule** (plan 3): Applications
sampling stops on the CPU page and restarts with an immediate sample.
Measure idle CPU on the CPU page and on the Applications page, sample to
screen latency, RSS/PSS.

### Step 5: Per core (`ui` + `data`)

C1 columns behind the switch, per-core temperatures read only while Per
core is shown, tooltips with full precision. Measure the switch's cost
and idle on Per core.

## Traps

**Data**

- **`/proc/stat` is read in a 512-byte prefix today**
  (`MemoryCollector::readSystemCpu()`, on purpose: only the aggregate
  line was needed). Per-CPU lines need more: here the `cpu` lines are
  about 1.1 KB of a 6 KB file whose `intr` line is huge. Size the
  buffer once from the possible CPU count, stop parsing at the first
  line that isn't `cpu…`, and keep the zero-allocation parser style.
  Measure before and after: this is the hottest read in the app. The
  fixture path (`m_paths.root != "/"`) reads the whole file; keep that
  working.
- **One sample, one `/proc/stat` read.** The aggregate for the table and
  the per-CPU lines for the CPU page come from the same read. Don't add
  a second read.
- **CPU hotplug:** a CPU missing from `/proc/stat` is offline; drop its
  delta and its clock fd. Detect changes from the `cpu` lines you
  already read, not from a new per-sample read of `online`.
- **coretemp labels are core IDs, not CPU numbers** (`Core 39` is CPU 23
  here). Map once from `topology/core_id` + `physical_package_id`. Find
  the hwmon by `name`, never by `hwmonN`.
- **RAPL:** `energy_uj` is readable here only because of the user's
  `/etc/udev/rules.d/99-rapl-read.rules`. Stock: `EACCES` → "Unavailable"
  with the reason. No helper, no polkit, no MSR. Wraps at
  `max_energy_range_uj`. Divide by the **measured** elapsed time
  (steady clock), not the nominal 2 s.
- **Clocks:** keep one fd per CPU for `scaling_cur_freq`, `pread` at 0.
  The plan asks you to measure it against `cpuinfo_avg_freq` (cost per
  read, and what an idle CPU reports) before choosing; write the result
  in `docs/PERFORMANCE.md`.
- **Speed formula:** `Σ(busy_i × clock_i) / Σ busy_i`; CPUs without a
  clock are left out of both sums; no busy CPU → plain mean of clocks
  (tooltip says so); first sample → "—". Busiest-CPU ties → lower CPU
  number.
- **G3 layers** are each group's busy time ÷ the whole machine's
  capacity, so P + E = the total = the Usage value. The dashed "P-cores
  full" line sits at P CPUs ÷ online CPUs. No verified P/E masks → one
  layer, no legend, no line. Reuse the existing P/E mask logic from
  `readMachineInfo()`; don't derive core types from `cpu_capacity`.

**Pausing and baselines**

- The pause on the CPU page must **drop the per-process and per-cgroup
  CPU baselines** (`m_previousCpu`, `m_previousScopeCpu`), because the
  aggregate baseline keeps moving. `PssMode::Refresh` already resets the
  CPU baseline (`resetCpuBaseline` in `MemoryCollector::read()`); check
  whether switching back can reuse `m_refreshPssOnNextSample` instead of
  adding a new path.
- `AboutWindow::refresh()` returns early while a sample is in flight
  (`m_refreshActive`). A page switch during a sample must not be lost:
  cancel through `m_stop` (as `updateDisplay()` already handles) or queue
  one more sample.
- Close Selected Application and End Task are disabled on the CPU page
  (`updateApplicationActions()`); the selection is kept.
- The existing pause while hidden, minimized or not exposed
  (`updateSampling()`) must keep working on both pages. Test it.

**UI**

- Nothing on the GUI thread touches the filesystem, including tooltips:
  they format the last snapshot only, built on `QEvent::ToolTip`, and
  an open tooltip is refreshed after each sample.
- Graph and columns are **one plain `QWidget` each**, painted with
  `QPainter`, history in ring buffers allocated once. No QtCharts, QML,
  `KPageWidget`, `KColorScheme` or other new dependency.
- Colors from `QPalette` only. The E-core color is derived from
  `Highlight` on `QEvent::PaletteChange`, not per paint.
- Column reflow and the number-row hide rule run on resize and in the
  metrics pass, with cached font metrics; never per sample.
- The auto-fold threshold uses the **window** width (so folding can't feed
  back into the test) and is recomputed in the metrics pass only.
- `tests/aboutwindow-test.cpp` has many width and opening-size checks
  (`minimumWidth()`, `targetHeightForFourRows()`, opening size). The rail
  changes those numbers on purpose (plan 1.6); update the tests to the
  new rules, don't loosen them.
- Icon names: check they exist in Breeze and in the Platinum icon theme
  the user runs; fall back to a generic name, never to no icon.

## Your sandbox

From earlier sessions with this user:

- Open the Codex chat on the project folder, not on `~` (a symlink in
  the home folder broke an earlier session).
- **Never enable network access in the sandbox** for this project: it
  would reach the user's live desktop session.
- Nested KWin (`tools/preview-plasma*.sh`) and the Wayland resize bench
  need commands the user approves.
- Earlier sandboxes showed only a few processes in `/proc`, and
  `QT_QPA_PLATFORM=offscreen` hung on `plasmashell --version`. Fixture
  tests work anywhere. Real `/sys` readings, idle CPU, the resize bench
  and screenshots may not: if they don't, write "not measured: sandbox"
  in `CHANGELOG.md` and `PLAN.md`, list the exact commands, and leave
  them as next work. Never present unmeasured work as done.
- Every test instance gets its own `WAYLAND_DISPLAY` and is cleaned up
  (`docs/PERFORMANCE.md`). Never leave one running; check with
  `pgrep -af platinum-task-manager`.

## Done means (each step)

- Release with `-Wall -Wextra` builds with no warnings; `ctest
  --test-dir build/release` and `ctest --test-dir build/asan` (leak
  checking on, never `detect_leaks=0`) pass.
- Before and after numbers in `docs/PERFORMANCE.md` for everything the
  step touched, or the reason they're missing.
- Screenshots in stock light, stock dark and Platinum, or the reason.
- `CHANGELOG.md` entry, `PLAN.md` status, Claims cleared, `AUDIT.md` if
  you audited or re-tested.
- Handed back to the user. Not committed, not installed, unless asked.

