# Plan: a CPU tab

Draft written 2026-12-02 by Claude Code (Claude Opus 5.5) at the user's
request: add a tab for CPU metrics, starting with the layout design
choices. Step 2 of `PLAN.md`'s order of work (CPU: topology, total and
per-core usage, frequency, temperature, package power) and the first piece
of step 4 (history graphs). PLAN decision 10 already moved the core,
thread and favored-core lines here.

**Status: all decisions made (2026-12-02); not audited yet.** Section 1 lists the layout choices
with a recommendation for each; the user picks. Sections 2 onward follow
from the recommendations and change with the answers. Not audited yet.

Read `AGENTS.md` first. Performance is the primary goal: a hidden tab costs
nothing, and the CPU tab must not cost more than it shows.

## 1. Layout design choices

### 1.1 Navigation: collapsible icon rail on the left (decided)

**User's decision, 2026-12-02: option 2 of the left-side designs, a
collapsible icon rail** (like Windows 11 Task Manager), instead of tabs
across the top. The top-tab options A–C below are kept for the record
only.

```
 expanded                              folded
┌──────────────┬─────────────────────┐ ┌────┬──────────────────────────┐
│ ≡            │ [Tux] CachyOS · …   │ │ ≡  │ [Tux] CachyOS · …        │
│ ▦ Applications│                     │ │ ▦  │                          │
│ ▣ CPU    ◀sel│  CPU page           │ │ ▣◀ │  CPU page                │
│              │                     │ │    │  (50–70 px wider)        │
│              │                     │ │    │                          │
└──────────────┴─────────────────────┘ └────┴──────────────────────────┘
```

- **Structure:** window body = `QHBoxLayout`: rail on the left, a
  `QStackedWidget` of pages on the right. The banner stays at the top of
  the page area on every page. The Applications page holds today's
  System Information box and table, unchanged.
- **Rail:** a `QListView` (or `QListWidget`) with one row per page: theme
  icon plus name. A toggle button (`≡`, the theme's
  `application-menu`/`sidebar-collapse` icon) at the top hides the names
  and leaves icons only. Folded rows show the name as a tooltip and keep
  it as the accessible name.
- **Pages now:** Applications (`view-list-details` or similar), CPU
  (`cpu`, falling back to `computer`). Later GPU, Memory. Icons from the
  icon theme only, so Breeze and Platinum both work; exact names are
  checked against Breeze and the Platinum theme in step 1.
- **No new dependency:** plain Qt Widgets. `KPageWidget` (KF6
  WidgetsAddons) does a similar list-and-pages view but has no folded
  mode and would be a new direct dependency (Dependencies rule).
- **Cost model:** the rail repaints only on hover, click and fold. It
  shows no live values (that was option 3, rejected for its per-sample
  redraw on every page). A hidden page gets no paint or layout events.
- **Keyboard:** Ctrl+1 / Ctrl+2 switch pages, also in the View menu;
  Up/Down in the rail when it has focus. Check the shortcuts don't clash.
- **Fold state:** not remembered; every launch opens expanded on
  Applications (user, 5.1a).
- **Auto-fold** (user, 5.1b): the rail folds on its own when the window
  gets narrow and unfolds when it gets wide again.
  - **Threshold, derived, not a magic number:** fold when the window is
    narrower than the widest page's minimum width plus the expanded
    rail's width, i.e. when the expanded rail would squeeze a page below
    its minimum. Recomputed only in the metrics pass (font, style, DPR
    changes), never per resize event.
  - **Window width, not page width,** decides, so folding (which widens
    the page) can't feed back into the test. Plus about 16 px of
    hysteresis (fold below T, unfold above T + 16) so a drag that hovers
    at the threshold doesn't flicker.
  - **Manual choice wins:** if the user folds the rail by hand, widening
    the window doesn't unfold it. If the user unfolds it by hand while
    the window is narrow, it stays unfolded (the page gets narrower, down
    to the window's minimum width) until the window crosses the threshold
    again. Neither is remembered across launches (5.1a).
  - **Opening:** the opening width fits the expanded rail (1.6), so a
    fresh launch never starts folded unless the screen is too narrow.
  - **Cost:** one integer compare per resize event; a relayout only when
    the fold state actually changes. Resize drags across the threshold
    are measured in step 1.

#### Earlier top-tab options (not chosen)

Today the window is one column: banner (Tux, distro, kernel, Plasma),
System Information box, Running Applications table, size grip. The table
is the only part that stretches.

**A. Tabs under the System Information box.** Banner and System
Information stay on screen; only the table area becomes a tab widget
(`Applications | CPU`).

```
┌───────────────────────────────────────────┐
│ [Tux] CachyOS · kernel · Plasma           │
│ ┌ System Information ───────────────────┐ │
│ │ Processor      GPU 1        GPU 2     │ │
│ │ Total RAM  Available RAM  Virtual Mem │ │
│ └───────────────────────────────────────┘ │
│ ┌Applications┐┌ CPU ┐                     │
│ │ … about 6 table rows of room …        │ │
│ └───────────────────────────────────────┘ │
└───────────────────────────────────────────┘
```

- For: smallest change; the hardware summary stays visible everywhere.
- Against: the CPU tab gets the leftover height (about 6 table rows at the
  opening size). 24 cores plus a graph don't fit without scrolling or a
  bigger window. The System Information box repeats the processor name
  the CPU tab also shows.

**B. Tabs under the banner (was the recommendation).** The System Information box
moves into the first tab with the table, unchanged. The CPU tab gets the
whole body.

```
┌───────────────────────────────────────────┐
│ [Tux] CachyOS · kernel · Plasma           │
│ ┌Applications┐┌ CPU ┐                     │
│ │ ┌ System Information ───────────────┐ │ │
│ │ └───────────────────────────────────┘ │ │
│ │ Application │ CPU │ Memory │ Share    │ │
│ │ …                                     │ │
│ └───────────────────────────────────────┘ │
└───────────────────────────────────────────┘
```

- For: the CPU tab has room for a graph and every core at the opening
  size. The Applications tab looks as it does today, one tab frame
  inward. Later GPU and Memory tabs fit the same pattern.
- Against: RAM and swap totals are only on the first tab (the CPU tab has
  its own summary, 1.3). One more frame inside the window costs a few
  pixels and some resize work (to measure).

**C. Tabs above everything, banner on the first tab only.** Most room for
the CPU tab, but the banner is the app's identity and the cheapest part to
keep; hiding it gains about 60 px. Not recommended.

### 1.2 Pages

- Page names: **Applications** and **CPU**. Later **GPU**, **Memory**.
- The CPU page is **built on first show**, not at startup (Startup rule:
  window on screen fast; most launches never open it).
- The app always opens on Applications; the last page isn't remembered
  (user, 5.1a).
- Left-side designs considered on 2026-12-02 (mockups shown to the
  user): 1 icon and label sidebar, **2 collapsible icon rail (chosen)**,
  3 sidebar with live mini graphs (redraws every sample on every page),
  4 `QTabWidget::West` (sideways text).

### 1.3 CPU page layout: graph first (decided)

**User's decision, 2026-12-02: design 3, "graph first"** (like Windows 11),
picked from four mockups (1 stacked, 2 side by side, 3 graph first,
4 dense grid). A big graph on top, a Total / Per core switch under it,
then two columns of details.

```
┌────┬───────────────────────────────────────────────────────────┐
│ ≡  │ [Tux] CachyOS · kernel 7.3.6 · Plasma 6.8.3               │
│ ▦  │ CPU                         Intel Core Ultra 7 270K Plus  │
│ ▣◀ │ ┌──────────────────────────────────────────────────────┐  │
│    │ │                ▃▅▃▁                                  │  │
│    │ │     ▁▂▁                         ▁▂                   │  │
│    │ │▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁│  │
│    │ └──────────────────────────────────────────────────────┘  │
│    │ % usage over 2 minutes                              100%  │
│    │ [ Total ] [ Per core ]                                    │
│    │ Usage      Speed        │ Cores         24 (8 P + 16 E)   │
│    │ 12.4%      4.12 GHz     │ Threads       24                │
│    │ Temperature Power       │ Favored       CPUs 1 and 4      │
│    │ 41 °C      18.3 W       │ Max clock     5.4 GHz P · 4.7 E │
│    │                         │ Load average  1.21 0.98 0.87    │
└────┴───────────────────────────────────────────────────────────┘
```

1. **Heading row**: "CPU" on the left, the processor name on the right
   (elided, full name in the tooltip, as in System Information today).
2. **Graph area** (stretches; takes the page's spare height): total usage,
   0–100%, **last 2 minutes**, **split by core type ("G3")**, captions
   under it ("% usage over 2 minutes", legend, "100%"). See 1.3.1.
3. **Total / Per core switch** right under the graph: two checkable
   buttons in a `QButtonGroup` (or a style-drawn segmented pair). **Total**
   is selected at every launch; the choice isn't remembered (same rule as
   the rail, 5.1a). **Per core** shows the C1 columns in the graph area
   (1.4).
4. **Details, left column**: four live values: Usage, Speed,
   Temperature, Power. Caption over a larger number. Missing sources show
   "Unavailable" with the reason in the tooltip (for example power without
   RAPL read access).
   - **Speed = usage-weighted average clock (user, 2026-12-02).** Each
     CPU's current clock counts in proportion to how busy it was over the
     last sample interval:
     `Speed = Σ(busy_i × clock_i) / Σ busy_i`, where `busy_i` is CPU i's
     busy ticks from the `/proc/stat` delta and `clock_i` its
     `scaling_cur_freq`. In effect, the clock the actual work ran at.
     Single-thread load: close to the busy core's clock. All-core load: a
     realistic P/E blend. Quiet desktop: calm, no jumping between cores.
     Caption is plain "Speed"; no CPU number.
   - CPUs with no clock reading are left out of both sums. If no CPU was
     busy at all, Speed shows the plain mean of all CPUs' clocks and the
     tooltip says so. First sample after the page opens (no delta yet):
     "—".
   - Tooltip: "Average clock weighted by each CPU's load over the last
     2 s: 4,327 MHz", then "Busiest: CPU 1 (41.3%), 5,412 MHz", "Fastest
     now: CPU 4, 5,498 MHz" and "Average of all CPUs: 1,840 MHz" for
     context (all from values already read). Ties for busiest go to the
     lower CPU number.
   - Limit, said in the tooltip's source note: usage is a 2 s average, the
     clock is a recent reading (see 2), so on bursty load a core's clock
     may come from a quieter moment. Exact per-interval clocks need
     APERF/MPERF MSRs, which need root; not planned.
   - Earlier the same day the user chose the busiest CPU's clock; switched
     after weighing its flicker on an idle desktop and its random pick
     under all-core load.
5. **Details, right column**: label/value pairs, mostly static: Cores
   (with the P + E split), Threads, Favored, Max clock per core type, and
   Load average (live, `/proc/loadavg`). This is where PLAN decision 10's
   count lines land. Offline CPUs and base clock go in tooltips.

**Cost advantage of this layout:** the per-core view is drawn only while
Per core is selected. Per-CPU usage comes free with the `/proc/stat`
read, but per-core temperatures are read only while Per core is shown
(3). The summary needs only the package temperature.

#### 1.3.1 Total graph: split by P-cores and E-cores, "G3" (decided)

**User's decision, 2026-12-02: G3, 2-minute span.** Picked from four
mockups (G1 plain total, G2 stacked user / system / I/O wait, G3 split
P / E, G4 usage plus clock line) and three spans (1, 2, 5 minutes).

- **What it shows:** total usage as a share of all online CPUs, stacked by
  which cores did the work: P-cores at the bottom, E-cores on top, a thin
  outline along the total. Each layer is that group's busy time divided by
  the whole machine's capacity, so the layers add up to the total and to
  the Usage value. On this machine the P layer can reach at most 33%
  (8 of 24 CPUs); a faint dashed line at that height marks "P-cores
  full", which makes it easy to see when work spills onto the E-cores.
- **Source:** the per-CPU `/proc/stat` lines from the read the app already
  does, summed per group with the verified P/E masks. No new reads.
- **Not hybrid** (no verified P/E masks): one layer, the plain total
  ("G1"), no legend, no dashed line.
- **Span:** 2 minutes = 60 samples at 2 s. Two ring buffers (P, E) of 60
  values each, allocated when the CPU page is first built; the total is
  their sum. History keeps filling while the page is hidden only because
  the per-CPU lines are read anyway (3); nothing is read for it alone.
- **Colors:** P = `QPalette::Highlight`; E = a second color derived from
  Highlight once per palette change (hue turned so the two are clearly
  apart, same lightness), checked in Breeze light, dark and Platinum
  before it ships; outline = `Text` at low opacity. No fixed color table,
  no new dependency (`KColorScheme` would add a framework). Fills are
  drawn semi-transparent over the grid lines.
- **Legend:** "■ P-cores ■ E-cores" in the caption row under the graph.
- **Hover tooltip** (built only on hover, like 1.4): time ago, total,
  P-cores, E-cores, e.g. "34 s ago: 21.6% (P-cores 14.2%, E-cores 7.4%)".
- **Accessible description:** current total and its P/E split, plus the
  minimum and maximum over the span.

### 1.4 Per core view: columns with number rows, "C1" (decided)

**User's decision, 2026-12-02: C1.** Picked from five per-core mockups
(A rows with bars, B graph grid, C bar columns, D rows with sparklines,
E heat map), then four variants of C that add clock and temperature
(C1 number rows, C2 mirrored clock, C3 clock marker, C4 three thin bars).

```
 P-cores                      │ E-cores
 8% 41%  6%  3% 22%  2%  5%  4%│ 1%  0%  2% …
 ▁  ▆   ▁   ▁   ▃   ▁   ▁   ▁  │ ▁   ▁   ▁  …
 0  1•  2   3   4•  5   6   7  │ 8   9   10 …
GHz 3.9 5.5 2.1 1.4 5.4 1.2 3.0 1.6│1.0 0.8 1.2 …
 °C 40  52  38  37  48  36  39  37 │35  34  36  …
```

- One vertical column per logical CPU, filled from the bottom with usage
  (0–100%), usage % above, CPU number under it with the favored dot.
- Two number rows under the columns: clock in GHz with one decimal, and
  core temperature in whole °C. The units are written once, as row
  labels on the left ("GHz", "°C"), so each cell needs three characters.
- Groups **P-cores** and **E-cores** side by side with a thin divider on
  hybrid CPUs; each group's columns share its width, so the P group is
  narrower in total but has wider columns. One group otherwise. SMT
  siblings sit next to each other; temperature is per core, so it shows
  on the first sibling and the second shows "–".
- **Narrow windows:** when a column is too narrow for three characters
  (measured with cached font metrics, at resize time only), the number
  rows are hidden and the values stay in the tooltips; the usage %
  above follows the same rule. Nothing is ever clipped or elided
  mid-number. Here, at the opening width with the rail folded, the
  E-core columns are about 20 px, just enough.
- One custom `QWidget` paints every column, no child widget per core.
  No per-core history is kept.

#### Tooltips: full precision (user's question, 2026-12-02)

The cells round; the tooltip shows the value as precisely as the source
honestly gives it. One tooltip per column, for example:

```
CPU 1 · P-core · favored
Usage: 41.3%
Clock: 4,327 MHz (max 5,500 MHz)
Temperature: 52 °C (core 1)
```

- **Clock in whole MHz.** `scaling_cur_freq` is in kHz, so MHz is real
  precision, not padding. kHz digits aren't shown: on `intel_pstate` the
  value is an APERF/MPERF average over the last scheduler tick, and the
  last three digits are noise. The max is `cpuinfo_max_freq`, also in
  MHz.
- **Temperature in whole °C.** `coretemp` reports millidegrees but
  changes in steps of 1 °C, so no decimals. The sensor label (core ID,
  not CPU number, see 2) is shown so it can be checked against
  `sensors`.
- **Usage with one decimal**, the same precision as the Applications
  table.
- **Numbers follow the locale:** `4,327 MHz` in English, `4.327 MHz` in
  German (`QLocale`, as everywhere else in the app).
- **Missing values** say why: "Clock: unavailable (no cpufreq driver)",
  "Temperature: unavailable (no coretemp sensor)".
- **Cost:** the text is built only when Qt asks for a tooltip
  (`QEvent::ToolTip` on the hovered column), never per sample. While a
  tooltip is open it is refreshed with the next sample's values
  (`QToolTip::showText` on the same spot), so it never shows stale
  numbers. Nothing runs when no tooltip is open.
- The same precision rule applies to the details' Speed value (1.3):
  "4.12 GHz" on the page, the MHz figure in its tooltip.

### 1.5 Look and theming

- Colors from the palette only (`QPalette::Highlight` for bars and the
  graph line, `Mid` for grid lines, `Text`/`PlaceholderText` for labels),
  so stock Breeze light, dark and Platinum all work without a color table.
- Graph: no axis numbers inside the plot; a caption gives the span
  ("% usage over 2 minutes") and 25/50/75% light grid lines. No anti-aliased curves
  (straight segments, cheap at 4K and fractional scale).
- Units: usage `12.4%` (one decimal like the table), clock `4.12 GHz`,
  temperature `41 °C`, power `18.3 W`. Locale-aware numbers.
- Favored marker: a small filled dot after the CPU number with a tooltip
  ("favored core: the scheduler prefers it for the busiest threads"). No
  emoji, no star glyph that depends on the font.
- Every value has an accessible name; the graph's accessible description
  gives the current, minimum and maximum over its span.

### 1.6 Window size

The opening height stays as today (Applications page sized for at least
four table rows). The rail takes width: the expanded rail (about 110 px)
is added to today's opening width so the Applications table doesn't
shrink; folded it is about 34 px. The minimum width grows by the folded
rail's width only. On the CPU page the graph area takes whatever height
is left after the heading, switch and details; it has a minimum height
(about 6 text lines) and the details never scroll. Whether Per core's
24 rows fit that area at the opening size is checked with a mockup
screenshot before any data code; if not, the per-core view scrolls inside
the graph area. No minimum-size increase for the CPU page itself.

## 2. Data sources (checked on the user's machine, 2026-12-02)

All reads on the worker thread, files kept open and `pread` from offset 0
(Cheap reads rule), paths through `SystemPaths::path()` for fixtures.

| Value | Source | Notes |
| --- | --- | --- |
| Total and per-CPU usage | `/proc/stat` `cpu` and `cpuN` lines | Already read for the table's aggregate; the per-CPU lines are in the same read, so no new syscall. Deltas; handle offline CPUs (line missing) and counter rollback as the aggregate does. |
| P / E split for the graph | same per-CPU lines, summed per group with the P/E masks | No extra reads. |
| Per-CPU clock | `cpufreq/scaling_cur_freq` (kHz), one fd per CPU | `intel_pstate` here (`powersave`, EPP). Also exists: `cpuinfo_avg_freq` (APERF/MPERF average since the last tick, kernel 6.14+). Measure both: cost per read, and whether idle CPUs report a stale or real value. The Speed value is the usage-weighted average of these (1.3). |
| Max clock per core type | `cpuinfo_max_freq` | Once. Here 5.4 GHz (P), 4.7 GHz (E); favored cores from the existing CPPC logic. |
| Core temperature | `coretemp` hwmon, `tempN_input` (m°C) where `tempN_label` = `Core <core_id>` | Find the hwmon by `name`, never by index. Labels use `topology/core_id`, not the CPU number (here CPU 8 = `Core 8`, CPU 23 = `Core 39`). Map once, from topology. |
| Package temperature | `coretemp` `Package id <n>` | One per package. AMD (`k10temp` `Tctl`/`Tccd`) later, per Target. |
| Package power | `/sys/class/powercap/intel-rapl:0/energy_uj` delta ÷ time | Readable here only because of the user's `99-rapl-read.rules`; stock kernels make it root-only since CVE-2020-8694. Without read access: "Unavailable", no helper, no polkit (No surprises rule). Wraps at `max_energy_range_uj`. htop-gpu's notes cover the MSR and MMIO paths; those need root and stay out. |
| Load average, tasks | `/proc/loadavg` | Optional extra for the summary; one small read. |

Not planned: per-core power (no kernel interface without MSRs), C-state
residency (`cpuidle` per CPU and state: many files per sample, little use
in a summary), cache sizes (static; could go in the identity tooltip).

## 3. Sampling and cost rules

- **Nothing CPU-page-only is read while the page is hidden.** The
  collector gets the visible page and the Total / Per core state with
  each request. Per-core temperatures are read only while Per core is
  shown; per-CPU clocks are needed for the Speed value whenever the CPU
  page is open.
- Interval stays 2 s, the same timer as the table (one wakeup, not two).
  A faster CPU-tab interval (1 s) is a user decision with a measured cost.
- **Applications work pauses on the CPU page (user, 2026-12-02).** While
  the CPU page is shown, nothing the Applications page alone needs is
  read: no process or cgroup walk, no per-process `stat`, no
  `smaps_rollup` (PSS), no `meminfo` or swaps for the System Information
  box. Only `/proc/stat` (which the CPU page needs) and the CPU page's own
  sources run. The CPU page should then cost less than the Applications
  page; measured in step 4.
  - **Switching back:** an immediate sample runs at once (not at the next
    2 s tick), so the app list, memory and System Information are fresh
    within one sample's time. Rows keep their last values until it
    lands. The CPU column and Share of CPU show "—" until the second
    sample, 2 s later, because CPU usage needs two samples; the column's
    tooltip says "measuring". PSS is refreshed on that first sample, not
    on the 4 s schedule.
  - **Correctness:** when the walk pauses, the per-process and per-cgroup
    CPU baselines (`m_previousCpu`, `m_previousScopeCpu`) are dropped,
    because the aggregate `/proc/stat` baseline keeps moving on the CPU
    page and the two intervals would no longer match. The first sample
    after switching back only sets new baselines. `(pid, starttime)` keys
    already cover PIDs reused during the pause.
  - **Edit menu:** Close Selected Application and End Task are disabled
    while the CPU page is shown, since the selection isn't visible; the
    selection is kept for when the user returns.
  - The other pause rules (pause while hidden or minimized) is
    unchanged and applies to both pages.
- History lives in fixed-size ring buffers allocated once when the tab is
  first built (Graphs rule). Total usage history keeps filling while the
  tab is hidden only if that costs nothing new (the aggregate is read
  anyway); per-core history isn't kept.
- Repaint only what changed: summary labels only when the shown text
  changes (same diffing as the table), the graph and the per-core widget
  once per sample, nothing between samples.

Targets to measure against (`docs/PERFORMANCE.md`): app idle with the
Applications tab open unchanged from today; CPU tab open, worker time per
sample and paint time per sample, idle CPU %, RSS/PSS after a few minutes,
resize drag on both tabs. Every number recorded before and after each
step.

## 4. Steps

Each step ends with tests, numbers, light/dark/Platinum screenshots and a
user look before the next starts.

1. **Rail skeleton**: icon rail and page stack (1.1), fold button,
   today's content on the Applications page, an empty CPU page built on
   first show. Measure idle, startup, resize (expanded and folded) and
   the cost of folding itself against `9eda6c9`.
2. **Layout mockup**: CPU page (heading, graph area, Total / Per core
   switch, details) with static fake values in tests only, to check
   spacing, columns and scrolling in the previews. No data code yet.
3. **Data layer**: `CpuSnapshot` from the collector (per-CPU usage, clocks,
   temperatures, power), fixtures for missing files, offline CPUs, wrapped
   RAPL counters, unreadable `energy_uj`, non-hybrid and SMT topologies.
4. **Total graph and details** wired to real data, with the graph's ring
   buffer.
5. **Per core view** (5.2) behind the switch.
6. Extras only on request (none planned).

## 5. Decisions needed from the user

1. Navigation: **decided 2026-12-02, collapsible icon rail on the left**
   (1.1). Still open:
   a. **Decided 2026-12-02 (user): nothing is remembered.** Every launch
      opens with the rail expanded on Applications. No state file.
   b. **Decided 2026-12-02 (user): auto-fold when narrow.** Rules in
      1.1, "Auto-fold".
2. What Per core shows: **decided 2026-12-02, C1** (bar columns with GHz
   and °C number rows, full-precision tooltips; 1.4). Page layout: graph
   first (1.3).
3. Graph: **decided 2026-12-02, G3**, split by P-cores and E-cores
   (1.3.1).
4. Graph span: **decided 2026-12-02, 2 minutes**.
5. Per-process walk on the CPU page: **decided 2026-12-02, paused**; "—"
   in the CPU column for one interval after switching back (3).
6. Speed value: **decided 2026-12-02, usage-weighted average clock** (1.3).

All layout and behavior decisions in this plan are made. Next: a plan
audit, then step 1.

## 6. Known limits

- Hybrid split only from Intel's PMU masks (System Information plan);
  other CPUs show one group.
- Temperatures need `coretemp` (Intel); AMD `k10temp` has no per-core
  values and is not mapped yet. Arm and VMs: values that don't exist show
  "Unavailable", per `AGENTS.md` Target.
- Package power is unavailable on stock systems without a udev rule
  granting read access to `energy_uj`.
