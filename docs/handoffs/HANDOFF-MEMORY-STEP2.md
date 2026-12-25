# Hand-off: Memory page step 2, the page, rail row and graph

Written 2026-12-05 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request. Build **step 2 only** of `docs/PLAN-MEMORY-PAGE.md`, then
stop and hand back to the user. Step 3 (details and composition bar) and
step 4 (the update interval on Memory) come later.

Step 1 (`f9b2ba2`) built the data layer: `memdata.{h,cpp}`,
`MemoryPageCollector::sample()` returning a `MemoryPageSnapshot` with
every section 4 value, and the shared kept-open meminfo and swaps
readers. Step 2 puts the page on screen: the Memory rail row, the page
built on first show, the memory history filling on every page, and the
In use graph with hover. The user saw and approved a mockup of the
whole page on 2026-12-05. If something can't work as written, stop and
ask.

## Read first

1. `AGENTS.md`: **Performance rules**, **Checks**, **Legal** (SPDX lines).
2. `docs/PLAN-MEMORY-PAGE.md`: **2** (layout, items 1, 2, 6, 7), **3.1**,
   **5** (all of it), **7**, **8** step 2.
3. `docs/PLAN-CPU-TAB.md` **1.1–1.3, 1.3.1, 3** and
   `docs/PLAN-UPDATE-INTERVAL.md` **2–3** (pages, graph, history, hover,
   ticks, pausing): the Memory page follows the same rules.
4. `AUDIT.md` #107–#114 (step 2's parts are #113 and the #112 timing
   note), #44, #72–#74, #93–#99 (sampling and menu rules this builds on).
5. Code:
   - `memdata.h`: `MemoryPageSnapshot` (`:73`), `MemoryReaders`
     (`:101`), `MemoryPageCollector` (`:116`, `sample()` `:135`).
   - `aboutwindow.h`: `Page` (`:66`), `Refresh` (`:78`),
     `m_cpuCollector` (`:144`), `m_cpuResumeBreak` (`:158`),
     `m_cpuHistory` (`:174`).
   - `aboutwindow.cpp`: `SettingsMenu::popupAbove()` (`:812`) and
     `keyPressEvent()` (`:856`), `NavigationRail::updateWidths()`
     (`:1100`), `selectPage()` (`:1341`), `createWindowActions()`
     (`:1453`), `setCpuInterval()` (`:1896`), `updateSampling()`
     (`:1907`), `restartSampling()` (`:1955`), `refresh()` (`:2294`),
     `collect()` (`:2335`), `updateCpuPage()` (`:2425`),
     `updateDisplay()` (`:2456`).
   - `cpupage.{h,cpp}`: `CpuPoint` / `CpuHistory` (`cpupage.h:38–62`),
     `CpuGraph` (`cpupage.cpp:207`), `Hover` (`:73`),
     `CpuPage::showHistoryThrough()` (`:1391`).
   - `CMakeLists.txt`: step 1 kept the full collector out of the app
     executable; step 2 links it.

## What to build (plan section 8, step 2)

- **Rail row and shortcut (2.6):** a third row "Memory" between CPU and
  the Settings row, `Ctrl+3`, icon `dialog-memory` → `memory` → a
  generic hardware icon, sharp at 16 px in Breeze, Breeze Dark and the
  user's theme. `NavigationRail::updateWidths()` sums every row's height
  (#113), and the rail's folded and expanded widths, auto-fold and
  overlay rules from the CPU plan 1.1 still hold with three rows.
- **Page indexing (#113):** pages are built lazily in any order (Memory
  may open before CPU ever has), so `selectPage()` works from the `Page`
  enum and `QStackedWidget::setCurrentWidget()`, never "row equals stack
  index". The Applications pause, LibTaskManager release and the
  return-to-Applications seed (CPU plan 3.2) apply on Memory exactly as
  on CPU.
- **The page (2.1, 2.2):** new `mempage.{h,cpp}` (claim `ui`), built on
  first show: the heading ("Memory", and the installed size and type on
  the right under the 2.1 rules, else `MemTotal`), the In use graph over
  2 minutes scaled 0 to `MemTotal` with `MemTotal` as the top-right
  label, and the "In use over 2 minutes" caption. Leave room below the
  graph for step 3's composition bar and details, but build neither. A
  page opened before its first sample shows "Reading…" like the CPU page
  (#44).
- **Graph reuse:** the memory graph follows the CPU graph's history,
  paint, hover, snapping, break and resize rules
  (`docs/PLAN-UPDATE-INTERVAL.md` 3). Share the code where the two
  really are the same (ring, half-open window, hover, age formatting)
  rather than copying `CpuGraph`; if sharing would make the CPU graph
  slower or riskier, copy the smallest part and say why. The CPU graph's
  numbers must not change.
- **Sizes (2.7, #108):** one shared formatter, the Applications page's
  `readableSize()` rules ("GB"/"MB", one decimal), used by the heading,
  the graph's label and its hover. The Applications page keeps exactly
  its current text.
- **Memory history (5):** a second fixed 241-point ring allocated at
  startup, `CLOCK_BOOTTIME` ms timestamps, per-point cadence, the
  half-open 2-minute window, breaks on a gap above 1.5 × cadence, a
  suspend, or any stop in sampling. Fills on **every regular tick on
  every page** from the shared meminfo reader (Applications already
  reads it; the CPU page adds the short parse). Seeds fill the page's
  values but add no point.
- **Worker (5):** a `Page::Memory` task tag and a `Refresh` part for the
  `MemoryPageSnapshot`. On the Memory page `collect()` runs
  `MemoryPageCollector::sample()` and also samples `/proc/stat` usage at
  the task's cadence so the CPU history keeps filling; on Applications
  and CPU it reads only the short meminfo for the memory ring. The GUI
  never touches the collectors; the worker never reads GUI state
  (#93/#94 rules).
- **Stops and breaks (#113):** every transition from sampling to not
  sampling (hidden, minimized, not exposed, CPU Paused) arms the CPU
  usage and power resets and a break on the next point of **both**
  histories. Returning to a page whose history moved on elsewhere shows
  the graph as it now stands (`showHistoryThrough()`), on Memory as on
  CPU. Memory has no Paused of its own until step 4; until then the
  Memory page samples at 2 s.
- **Settings menu (#113, #99):** `SettingsMenu::keyPressEvent()`
  handles `Ctrl+3`; a page change to or from Memory closes the menu and
  ignores a late interval choice, as on CPU. The Update Interval submenu
  stays CPU-only in this step (step 4 adds Memory).
- **DIMM read timing (#112):** measure a page switch and a window close
  that land during a DIMM temperature read; neither may wait longer
  than the read itself.

## Traps

- **Don't break what works:** the Applications page (sampling, 2 s / 4 s
  PSS, End Task safety, the right-click menu), the CPU page (graph,
  Per core, interval 0.5 s to Paused, #72 seed, #70 gap, #99 menu
  rules) and the rail (auto-fold, overlay, focus, #54–#57) behave
  exactly as at `f9b2ba2`.
- **Minimum width:** the Memory page fits inside the CPU page's
  minimum; adding it must not widen the window (decision 22).
- **No new idle work on other pages** beyond the short meminfo parse and
  one ring append per tick, measured.
- **No widget for step 3's numbers yet**, and no Memory interval
  submenu.
- **Tests change on purpose, never loosened.**

## Tests

- Rail: three rows, `Ctrl+3`, folded / expanded / overlay heights and
  widths, the icon fallback.
- Memory opened before CPU, CPU before Memory, and every switch order;
  the Applications pause and seed on Memory.
- Memory history: fills on all three pages, cutoff and wrap at 241,
  per-point cadence (CPU at 0.5 s then Memory at 2 s), breaks after a
  hide, a minimize, a CPU pause and a suspend gap, seeds adding no
  point.
- Cross-page: CPU Paused, visit Memory, return to CPU; Memory shown
  while CPU is Paused keeps sampling at 2 s; the CPU graph still breaks
  correctly.
- Graph: hover snapping and age text on the memory graph, a full
  history, resize, theme and font changes, "Reading…" before the first
  sample.
- Settings menu: `Ctrl+3` while open, CPU ↔ Memory with the menu and the
  CPU submenu open, a late choice ignored.
- A fake-snapshot path for tests and screenshots, as `ptm-cpu-mockup`
  does for CPU (a Memory preset in the mockup or a separate tool).

## Measure (plan section 7)

Paired Release runs against `f9b2ba2`, host load, affinity, theme and
scale matched, commands logged in `docs/PERFORMANCE.md`:
Applications and CPU idle (process, GUI, worker; expected flat apart
from the short meminfo parse and the ring append); Memory page idle at
2 s (target: no higher than the CPU page's), hidden and minimized;
worker CPU and wall per tick on each page, tick spacing, late or
skipped deadlines (also on ticks with a DIMM read); sample-to-paint
latency; memory graph sync, paint, hover and resize with a full and a
dense (0.5 s) history; first Memory open, cold and warm switches
Applications ↔ Memory ↔ CPU; startup; RSS and PSS after several
minutes, including the larger executable; the DIMM read during a page
switch and window close.

## Check

- Release `-Wall -Wextra`, no warnings, `ctest --test-dir build/release`
  passes; `ctest --test-dir build/asan` with leak checking on.
- Screenshots of the Memory page with a full history, and of the rail
  with three rows folded and expanded: light, dark and `--theme current`,
  at 100% and 150%.

## Claims

Take `ui` (`aboutwindow.*`, `cpupage.*`, `mempage.*`, tests), `data`
only if `memdata.*` or `systemdata.*` needs a change for the short
parse, and `shared` (`CMakeLists.txt`, `tools/`). Clear them when you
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
  `docs/PERFORMANCE.md` and `AUDIT.md` (#112 and #113 status for the
  parts step 2 covers) updated, screenshot paths listed.
- Any regression with numbers and a reason; it needs the user's OK.
- Don't commit, push or install unless the user asks. Stop after step 2;
  don't build the details, the composition bar or the Memory interval.
