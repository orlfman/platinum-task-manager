# Hand-off: CPU page step 2, the layout mockup

Written 2026-12-03 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request. Build **step 2 only** of `docs/PLAN-CPU-TAB.md`, then
stop and hand back to the user. Steps 3–5 come later.

Step 1 is done and installed (`e9be321`, fixes through `d837aa8`,
`AUDIT.md` #50–#57 closed). The CPU page design is decided (PLAN
decisions 12–22). Don't change what the user sees or how the app behaves
beyond what the plan says; if something can't work as written, stop and
ask.

## Read first

1. `AGENTS.md`, all of it: **Primary goal**, **Claims**, **Performance
   rules**, **Checks**. Unmeasured work is not done.
2. `docs/PLAN-CPU-TAB.md` sections **1.2–1.6** (pages, layout, G3 graph,
   C1 per core view, look and tooltips, window size) and **4** (step 2).
   Read **2** and **3** only to know what data step 3/4 will hand you;
   don't build any of it.
3. `AUDIT.md` #44, #47, #48, #49: the traps below come from there.
4. `docs/PERFORMANCE.md`: how to measure and the current numbers
   (`ptm-resize-bench`, Wayland in nested KWin).
5. `docs/HANDOFF-CPU-STEP1.md` and the step 1 code: the rail, the page
   stack, `selectPage()`, the metrics pass.

## What step 2 is

The CPU page's **layout, painting and text, fed fake values**. No new
data reads, no new timers, no change to sampling (the plan's 3.2 pausing
is step 4). The plan's words: "CPU page with static fake values available
only to tests; check spacing, the #48 fit, number-row hiding, wrapping
for many CPUs, and scrolling."

- **The shipped app** shows the real layout with every value empty
  ("—"), both views, the switch working. No fake numbers ever reach the
  installed binary's screen.
- **Fake values** go in through the same entry point step 4 will use for
  real ones, from tests and from a mockup tool (below).

## What to build

### Files and types

New `cpupage.{h,cpp}` (add to the app, test and bench targets in
`CMakeLists.txt`, and to `AGENTS.md` → Layout):

- **`CpuPageView`**: a plain GUI-side struct holding everything the page
  shows, all optional (empty = "—"): processor name; usage; speed MHz
  plus the tooltip's busiest/fastest/plain-mean values; package
  temperature(s); power, or the reason it's unavailable; cores, threads,
  P/E counts, favored CPUs, max and base clocks, load average, offline
  CPUs; graph points (timestamp + P share + E share); per-CPU entries
  (CPU number, P/E/plain type, favored, package and core ID, sibling
  order, usage, clock MHz, max MHz, core °C, online). Numbers stay
  numbers: **the page formats them** (locale, units, 1.5 and the 1.4
  tooltip rules). It doesn't compute Speed or the P/E split; step 4 does.
  Step 3/4 may reshape it; keep painting code independent of where the
  values came from.
- **`CpuPage`**: heading row, graph area (a `QStackedWidget` or similar
  with the Total graph and the Per core view), the Total / Per core
  switch (two checkable buttons in a `QButtonGroup`, Total on every new
  window), the details grid (left: Usage, Speed, Temperature, Power,
  caption over a larger number; right: Cores, Threads, Favored, Max
  clock, Load average). `setView(const CpuPageView &)` updates labels
  only when their text changes and repaints the graph widgets once.
- **`CpuGraph`** (1.3.1, 1.5): one plain `QWidget`, `QPainter`. 25/50/75%
  grid in `Mid`, P layer at the bottom in `Highlight`, E layer on top in
  the derived color, total outline in `Text` at low opacity, dashed
  "P-cores full" line, x from timestamps over 2 minutes, **gaps drawn as
  breaks**, no anti-aliasing, no axis numbers. Legend "■ P-cores
  ■ E-cores" and the "% usage over 2 minutes" caption under it. Not
  hybrid: one layer, no legend, no line. Hover tooltip built only on
  `QEvent::ToolTip` ("34 s ago: 21.6% (P-cores 14.2%, E-cores 7.4%)").
- **`CpuCoresView`** (1.4, C1): one plain `QWidget` painting every column:
  bar filled from the bottom, CPU number under it in the normal font with
  the favored dot, then the three number rows (%, GHz, °C) with unit
  labels on the left in the **small font**
  (`QFontDatabase::systemFont(QFontDatabase::SmallestReadableFont)`,
  updated on font changes). P-cores and E-cores groups with a thin
  divider; order by core, then thread (SMT siblings adjacent even when
  their numbers aren't); °C on the first online sibling, "–" on the other.
  Per-column tooltip exactly as 1.4 shows ("Clock: 4,327 MHz (max
  5,500 MHz)").
- **E color** worked out on `QEvent::PaletteChange`, with the
  lightness-shift fallback when `Highlight` is (nearly) grey (#49).
- **Tooltip ownership** (1.5, #49): each widget tracks whether it owns the
  open tooltip (set on show, cleared on `Leave`, `Hide`,
  `MouseButtonPress`); after `setView()` only the owner refreshes it.
- **Accessible names** for every value; the graph's accessible
  description (current total and split, minimum and maximum).

### Width: decision 22 (new, read this)

The user decided today that **the window's minimum width includes the
C1 number rows** (PLAN decision 22, plan 1.6). So:

- `W_page` in `updateMetrics()` (`aboutwindow.cpp:1655`) becomes the
  larger of today's Applications need and the CPU page's need. The
  window still opens at its minimum (decision 21). Expect about +50 px
  here; measure and report the real number.
- **Compute the CPU page's need without building the page**: a static
  function from cached font metrics (normal and small font) and a column
  count, called in the metrics pass. The page itself is still built on
  first show (`selectPage()`, `:1039`), and `QStackedLayout` caches
  minima (see the invalidation in `updateMetrics()`).
- **Column count before the first sample.** `MachineInfo::cpuThreads`
  (online CPUs) arrives with the first sample, after the window is on
  screen; using only that would widen the window on every launch. Start
  from a no-file estimate in the constructor (`sched_getaffinity` +
  `CPU_COUNT`, or `QThread::idealThreadCount()`; never a `/sys` read on
  the GUI thread) and correct it when `MachineInfo` lands (same pattern
  as the four-row height growth: only while at the opening size). Note
  that the resize bench runs under `taskset -c 2`, so its estimate is 1
  until the first sample; the bench settles 3 s first, check it measures
  the real width.
- **Per-row column cap.** The minimum covers at most one row of
  `min(CPUs, cap)` columns; more CPUs wrap into more rows inside the
  graph area, which scrolls vertically when they don't fit (1.4). Pick
  the cap (32 is a reasonable start: Raptor Lake's 32 threads stay on
  one row), say why in `PLAN.md`, and show 128 and 256 CPUs in
  screenshots.
- **Number-row hiding** (1.4, #48) stays as the fallback: when columns
  are too narrow for three characters (cached metrics, checked at resize
  time only), all three rows hide together in both groups. With decision
  22 it should never trigger at or above the minimum width with the
  default fonts; test both that it doesn't there and that it does when
  the widget is forced narrower.

### Height

The CPU page needs heading + graph (minimum about 6 text lines) +
switch + details (details never scroll). If that is taller than today's
opening height (four Applications rows), **stop and report the numbers**
before changing the opening height rules; the user decides.

### Mockup tool

`tools/cpu-mockup.cpp` → `ptm-cpu-mockup`, built only with
`-DPTM_BENCHMARKS=ON` (or a new `PTM_DEV_TOOLS` option, your choice,
documented). It shows the real `AboutWindow`, switches to the CPU page
and calls `setView()` with a preset, like `ptm-resize-bench` does without
`main.cpp`. Presets, chosen by argument or environment variable:

- `this`: this machine, 8 P (favored 1 and 4) + 16 E, values like the
  plan's sketches, CPU 23 = core 39.
- `plain-8`: not hybrid, no favored cores.
- `smt-hybrid`: Raptor Lake style, 8 P × 2 threads + 16 E = 32.
- `amd-32`: 16 cores × 2, siblings N and N+16 (non-adjacent).
- `many-128`, `many-256`: wrapping and scrolling.
- `missing`: no clocks, no temperatures, power unavailable with a
  reason, one CPU offline.
- `long-name`: a very long processor name (elide + tooltip).

`tools/preview-plasma.sh --binary` already runs any executable; add a
way to pass the preset through it (argument pass-through or environment,
documented in its help). This file is in the `shared` claim.

### Not in step 2

No `/proc/stat` changes, no topology in `MachineInfo`, no RAPL, no
coretemp, no ring buffers, no sampling changes, no LibTaskManager
release, no immediate samples. Those are steps 3 and 4.

## Traps

- **Fake values must not ship.** No environment variable or hidden
  option in the app binary that turns on fake data. The mockup tool and
  tests link the page; the app doesn't call `setView()` with anything
  but empty views in step 2.
- **Nothing per event that doesn't need to run.** Cache fonts, metrics,
  colors, column geometry, the E color and the strings that don't change
  in the metrics pass or on `setView()`; paint only draws. No
  allocations in `paintEvent`/`resizeEvent` (reuse a `QPolygonF`
  buffer for the graph), no tooltip text built outside `QEvent::ToolTip`.
- **Fold test unchanged.** The CPU page's width need feeds `W_page`, so
  `T` and the floor move with it; the per-resize work stays one compare.
  Re-run the step 1 rail tests; don't loosen them.
- **Fonts.** The user's desktop is SF Pro Text 10 pt, small font 8 pt;
  stock Plasma is Noto Sans 10 / 8. Font changes (application and
  widget) must update the page, the minimum width and the small font
  (see #56 for what went wrong last time with widget-only fonts).
- **Many CPUs cost.** 256 columns must still paint fast: one pass,
  no per-column widgets, no per-column `QString` built in paint (cache
  the cell strings when the view changes).
- **Hidden page.** While the CPU page isn't shown its widgets do nothing:
  no repaint on `setView()` when hidden (keep the view, paint on show).

## Tests

In `tests/aboutwindow-test.cpp` (or a new `tests/cpupage-test.cpp`
registered with ctest, running offscreen). Add at least:

- CPU page still not built before first show; the window's minimum
  already includes its width (decision 22) before it is built.
- Opening width == minimum width, numbers fit at it for 24 CPUs with
  default fonts (no number-row hiding), and the minimum follows a bigger
  application font and a bigger widget font.
- Number rows hide together when the per-core widget is forced too
  narrow, and come back when it widens.
- Wrapping and scrolling at 128 and 256 CPUs; the per-row cap.
- Total is selected on every new window; the switch changes the view and
  Ctrl+1/Ctrl+2 still work.
- Text formats: locale-aware numbers, "—" for empty, "Unavailable (…)"
  with reasons, MHz tooltip "4,327 MHz", favored dot tooltip, Favored row
  hidden with no favored cores, load average with " · ".
- Graph: gaps break the line (check the painted polygon count or a
  pixel probe), non-hybrid has no legend or dashed line.
- Tooltip ownership: after `setView()`, only the owning widget's tooltip
  changes.
- Empty view in the app: no fake values reach the screen.

## Measure

Release, quiet machine, state noted, against `d837aa8`. Record before
and after in `docs/PERFORMANCE.md`:

- Idle CPU with Applications shown (unchanged within noise) and with the
  CPU page shown (empty view, both Total and Per core).
- Launch to first paint (the metrics pass now computes the CPU need).
- RSS and PSS after a few minutes, with and without the CPU page opened.
- First show of the CPU page (build time) and one Total ↔ Per core switch.
- Paint time per `setView()` for the graph and the per-core view at 24,
  128 and 256 CPUs (µs), offscreen and Wayland.
- Resize drags (`ptm-resize-bench`): the existing cases, plus new cases
  on the CPU page with the `this` preset, Total and Per core, expanded
  and folded, offscreen and nested KWin Wayland.

## Check

- Release `-Wall -Wextra` with no warnings; `ctest --test-dir
  build/release` passes; `ctest --test-dir build/asan` passes with leak
  checking on (never `detect_leaks=0`).
- Screenshots with the mockup tool through `tools/preview-plasma-light.sh`,
  `tools/preview-plasma-dark.sh` and `tools/preview-plasma.sh --theme
  current` (the user's fonts and Platinum), each `--screenshot FILE`, at
  100% and **150% scale**: presets `this` (Total and Per core, rail
  folded and expanded), `plain-8`, `smt-hybrid`, `amd-32`, `many-256`,
  `missing`, `long-name`. Plus the installed-style empty page.
- `desktop-file-validate` still passes on the generated launcher.

## Claims

Take `ui` (`aboutwindow.*`, `cpupage.*`, tests) and `shared`
(`CMakeLists.txt`, `tools/`, `AGENTS.md` Layout) in `PLAN.md`'s Claims
table before you start; clear both when you hand back. If either is held
by someone else, stop and ask the user.

## Your sandbox

From earlier sessions with this user:

- Open the Codex chat on the project folder, not on `~`.
- **Never enable network access in the sandbox** for this project: it
  would reach the user's live desktop session.
- Nested KWin (preview scripts, Wayland resize bench) needs commands the
  user approves.
- If a measurement or screenshot can't run, write "not measured:
  sandbox" in `CHANGELOG.md` and `PLAN.md` with the exact commands, and
  leave it as next work. Never present unmeasured work as done.
- Every test instance gets its own `WAYLAND_DISPLAY` and is cleaned up;
  check `pgrep -af "platinum-task-manager|ptm-"` before you finish.

## Hand back

- `CHANGELOG.md` entry (files, numbers, what wasn't verified), `PLAN.md`
  status (including the measured C1 width and the per-row cap), Claims
  cleared, `docs/PERFORMANCE.md` updated, screenshot paths listed.
- Any regression (resize, idle, startup) stated with numbers and a
  reason; it needs the user's OK before commit.
- Don't commit, push or install over `~/.local` unless the user asks.
- Stop. Don't start step 3.
