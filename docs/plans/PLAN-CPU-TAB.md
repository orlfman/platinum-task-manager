# Plan: the CPU page

Written 2026-12-02 by Claude Code (Claude Opus 5.5) at the user's request:
add a page for CPU metrics. Step 2 of `PLAN.md`'s order of work (CPU:
topology, total and per-core usage, frequency, temperature, package
power) and the first piece of step 4 (history graphs). PLAN decision 10
already moved the core, thread and favored-core lines here.

**Status:** layout and behavior decided by the user from mockups on
2026-12-02 (PLAN decisions 12–17). Audited by Gemini on 2026-12-03
(`AUDIT.md` #44–#49); revised the same day by Claude Code for all six
findings. The two revisions that change what the user sees were decided
by the user the same day: manual unfold on a narrow window opens the rail
as an overlay (#45, 1.1), and C1's number rows use the desktop's small
font (#48, 1.4). All decisions are made.

Read `AGENTS.md` first. Performance is the primary goal: a hidden page
costs nothing, and the CPU page must not cost more than it shows.

## 1. Layout

### 1.1 Navigation: collapsible icon rail on the left (decided)

**User's decision, 2026-12-02: a collapsible icon rail** (like Windows 11
Task Manager), picked from four left-side designs (1 icon and label
sidebar, **2 collapsible icon rail**, 3 sidebar with live mini graphs,
4 `QTabWidget::West`) after first seeing top-tab designs.

```
 expanded                               folded
┌───────────────┬────────────────────┐ ┌────┬─────────────────────────┐
│ ≡             │ [Tux] CachyOS · …  │ │ ≡  │ [Tux] CachyOS · …       │
│ ▦ Applications│                    │ │ ▦  │                         │
│ ▣ CPU   ◀sel  │  CPU page          │ │ ▣◀ │  CPU page               │
│               │                    │ │    │                         │
└───────────────┴────────────────────┘ └────┴─────────────────────────┘
```

- **Structure:** window body = `QHBoxLayout`: rail on the left, a
  `QStackedWidget` of pages on the right. The banner stays at the top of
  the page area on every page. The Applications page holds today's System
  Information box and table, unchanged. The size grip stays outside the
  stack, at the window's bottom right, so both pages have it (#45).
- **Rail:** a `QListView` (or `QListWidget`) with one row per page: theme
  icon plus name. A toggle button at the top (`application-menu`, falling
  back to `sidebar-collapse`) hides the names. Folded rows show the name
  as a tooltip and keep it as the accessible name.
- **Pages:** Applications (`view-list-details`), CPU (`cpu`, falling back
  to `computer`). Later GPU, Memory. All four names exist in Breeze,
  Breeze Dark and `KDE-Modern-Classic` (checked by Gemini, #49); check the
  Platinum icon theme in step 1. Icons are reloaded on `ThemeChange`,
  `StyleChange` and `KIconLoader::iconChanged` (#49).
- **No new dependency:** plain Qt Widgets. `KPageWidget` (KF6
  WidgetsAddons) has no folded mode and would be a new direct dependency.
- **Cost:** the rail repaints only on hover, click and fold. It shows no
  live values. A hidden page gets no paint or layout events.
- **Keyboard:** Ctrl+1 / Ctrl+2 switch pages. The actions are in the View
  menu **and** added to the window with `addAction()`, so they keep
  working while Ctrl+M hides the menu bar (#49). Up/Down move in the rail
  when it has focus.
- **Nothing is remembered** (user, 5.1a): every launch opens on
  Applications with the rail **collapsed** (user, 2026-12-03, decision 21;
  it opened expanded before). No state file.

#### Auto-fold (user, 5.1b; revised for #45)

The rail folds on its own when the window gets narrow and unfolds when it
gets wide again.

- **Widths.** `W_page` = the widest page's minimum width; `W_folded` and
  `W_expanded` = the rail's two widths, all from size hints in the
  metrics pass. The window's minimum width is `W_page + W_folded`, never
  more (#45). The threshold is `T = W_page + W_expanded`: fold below `T`,
  unfold above `T + 16` px (hysteresis), using the **window** width so
  folding can't feed back into the test.
- **Qt's layout minimum must not override this (#45).** Today
  `updateLayout()` re-runs `updateMetrics()` whenever
  `layout()->minimumSize().width()` exceeds `minimumWidth()`
  (`aboutwindow.cpp:1278`), and `updateMetrics()` floors the window's
  minimum at `layout()->minimumSize().width()` (`:1370`). With the
  expanded rail in an `QHBoxLayout` that sum includes `W_expanded`, which
  would raise the compositor's minimum width and block every drag across
  `T`. So: the rail reports `W_folded` as its minimum width in all states,
  the window minimum is computed from `W_page + W_folded` explicitly, and
  the expanded width is only a size hint. `targetHeightForFourRows()`
  (`:1307`, casts `layout()` to `QVBoxLayout`) is updated for the new body
  layout.
- **Manual choice wins:** folding by hand stays folded when the window
  widens. Unfolding by hand above `T` stays unfolded until the window
  crosses `T` going down.
- **Unfolding by hand below `T` opens an overlay (user, 2026-12-03,
  #45).** The earlier text ("the page gets narrower") couldn't work: the
  page can't go below `W_page`. Below `T`, the toggle opens the expanded
  rail as a panel over the left edge of the page, like Windows 11.
  Choosing a page, clicking outside, or Esc closes it. The window doesn't
  resize and nothing else moves; the docked rail stays folded. The panel
  is a child widget raised over the stack (no separate window, no
  animation), drawn with the rail's own background so it reads as the
  rail; focus moves into it and returns to the toggle when it closes.
  (Not chosen: widening the window by about 76 px.)
- **Opening (user, 2026-12-03, decision 21):** the rail starts collapsed,
  counted as folded by hand, so widening the window doesn't open it; ≡
  does, docked above `T` and as the overlay below it. The window opens at
  its minimum width `W_page + W_folded` (1.6), below `T`, so ≡ right after
  launch opens the overlay.
- **Cost:** one integer compare per resize event; a relayout only when
  the fold state changes. Step 1 measures expanded, folded and
  threshold-crossing drags separately: `ptm-resize-bench` today starts at
  `minimumWidth()` and sweeps +200 px, which would cross `T` twice per
  cycle (#45).

### 1.2 Pages

- **Applications** and **CPU** now; later **GPU**, **Memory**.
- The CPU page's widgets are **built on first show**, not at startup
  (Startup rule). The graph's history buffers are not part of the page:
  they exist from startup (3.3), so the graph already has history the
  first time the page opens.
- If the CPU page is opened before the first sample has landed, its
  values show "Reading…" like the rest of the window (#44).

### 1.3 CPU page layout: graph first (decided)

**User's decision, 2026-12-02: "graph first"** (like Windows 11), picked
from four mockups (1 stacked, 2 side by side, 3 graph first, 4 dense
grid).

```
┌────┬───────────────────────────────────────────────────────────┐
│ ≡  │ [Tux] CachyOS · kernel 7.3.6 · Plasma 6.8.3               │
│ ▦  │ CPU                         Intel Core Ultra 7 270K Plus  │
│ ▣◀ │ ┌──────────────────────────────────────────────────────┐  │
│    │ │- - - - - - - - - - - - - - - - - - - - - - - - - - - │  │
│    │ │     ▁▂▁        ▃▅▃▁             ▁▂                   │  │
│    │ │▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁│  │
│    │ └──────────────────────────────────────────────────────┘  │
│    │ % usage over 2 minutes    ■ P-cores ■ E-cores      100%  │
│    │ [ Total ] [ Per core ]                                    │
│    │ Usage      Speed        │ Cores         24 (8 P + 16 E)   │
│    │ 12.4%      4.12 GHz     │ Threads       24                │
│    │ P speed    E speed      │ Favored       CPUs 1 and 4      │
│    │ 4.33 GHz   3.72 GHz     │ Max clock     5.5 GHz P · 4.7 E │
│    │ Temperature Power       │ Load average  1.21 · 0.98 · 0.87│
│    │ 41 °C      18.3 W       │                                 │
└────┴───────────────────────────────────────────────────────────┘
```

1. **Heading row:** "CPU" on the left, the processor name on the right
   (elided, full name in the tooltip).
2. **Graph area** (takes the page's spare height): the Total graph
   (1.3.1) or the Per core view (1.4).
3. **Total / Per core switch** under the graph: two checkable buttons in a
   `QButtonGroup`. Total at every launch, not remembered.
4. **Details, left column.** Usage and Speed come first. The P speed
   and E speed row appears only when usage can split by core type.
   The latest accepted sample decides this, including a seed that
   adds no graph point. Page returns and resumes keep that split (#318).
   Temperature and Power share the last row. Either can fill it alone.
   The row disappears when both are hidden.
   - **Usage:** P + E share of all online logical CPUs, one decimal; the
     same number as the graph's top edge.
   - **Speed = usage-weighted average clock (user, 2026-12-02):**
     `Σ(busy_i × clock_i) / Σ busy_i`, `busy_i` = CPU i's busy ticks over
     the last regular interval, `clock_i` = its latest clock reading.
     CPUs without a clock reading are left out of both sums. Each group
     uses the same rules independently (see `PLAN-CPU-CLOCKS.md` §2).
     A measured idle group with a measured clock shows its plain mean.
     Missing deltas show a dash. A busy group with no clock on any busy
     CPU shows “Unavailable”. The tooltip reports partial coverage,
     the busiest CPU, the highest reported clock and the plain mean.
     The combined tooltip also names the winning CPUs’ core types on
     hybrid machines. Latest sysfs clocks can miss short bursts.
   - **Temperature:** the package temperature; with several packages, the
     hottest, each package in the tooltip (#47). No `Package id` sensor:
     the hottest core, and the tooltip says so.
   - **Power:** package power, 1.3.2.
5. **Details, right column:** Cores (with the P + E split), Threads,
   Favored, Max clock, Load average.
   - **Favored** is hidden when there are none, as in System Information
     (#14), not shown as "None" (#49).
   - **Max clock** (#47) = the highest `cpuinfo_max_freq` in each group:
     "5.5 GHz P · 4.7 GHz E" here (favored P-cores 5.5, other P-cores 5.4,
     E-cores 4.7). Tooltip: favored and other P-core maximums, E-core
     maximum, base clocks (`base_frequency`, here 3.7 / 3.2 GHz).
     Not hybrid: one value. No cpufreq: the row is hidden.
   - **Load average** separated by " · " so comma-decimal locales stay
     readable (#49). Offline CPUs go in the Threads tooltip.
   - **Load average tooltip (user, 2026-12-17):** hovering the caption or
     the three numbers explains them in plain words for people who have
     never met the term: about how many tasks were running or waiting for
     their turn on average; the current three values over 1, 5 and 15
     minutes; "1.00 means one task's worth of work, 0.50 half of that";
     the trend (first number biggest: busier recently; smallest: calming
     down); this machine's thread count as checkout tills (below, at,
     above); and that tasks waiting on the disk count too (Linux counts
     uninterruptible waits). Wording approved by the user. Built only on
     hover, rich text so it wraps; refreshed while open.

#### 1.3.1 Total graph: split by P-cores and E-cores, "G3" (decided)

**User's decision, 2026-12-02: G3, 2-minute span**, picked from G1 plain
total, G2 stacked user / system / I/O wait, G3 split P / E, G4 usage plus
clock line, and 1 / 2 / 5 minute spans.

- **What it shows:** usage stacked by which cores did the work: P-cores at
  the bottom, E-cores on top, a thin outline along the total. Each layer
  is that group's busy ticks divided by **all online logical CPUs'**
  ticks, computed from the same set of valid per-CPU deltas, so
  `P + E == Total` exactly, even when a CPU goes offline or a counter
  rolls back (#47).
- **"P-cores full" line:** dashed, at `online P-core logical CPUs ÷ online
  logical CPUs`. Here 8 ÷ 24 = 33%; on an SMT hybrid such as Raptor Lake
  (8 P-cores with 2 threads, 16 E-cores) 16 ÷ 32 = 50% (#47).
- **Not hybrid** (no verified P/E masks): one layer, no legend, no line.
- **Time axis:** each point keeps its timestamp; the x position comes
  from the timestamp, not the slot number. Gaps (window hidden,
  minimized, suspended) are drawn as breaks in the line, never closed up
  (#44). The hover tooltip's "34 s ago" comes from the timestamp. Points
  exactly 2 minutes old or older drop off the left edge.
- **Colors:** P = `QPalette::Highlight`. E = Highlight with the hue
  turned, worked out on `QEvent::PaletteChange`. When Highlight is grey
  or nearly grey (low saturation), turning the hue does nothing, so E
  uses a lightness shift instead (#49). Outline = `Text` at low opacity
  (1.5 now says the same, #49). Fills semi-transparent over the grid
  lines. Checked in Breeze light, dark and Platinum before it ships.
- **Legend:** "■ P-cores ■ E-cores" under the graph.
- **Hover tooltip:** built only on hover: "34 s ago: 21.6% (P-cores
  14.2%, E-cores 7.4%)". When a new point shifts the graph under a still
  cursor, the open tooltip is updated or closed (1.5, #49). Each point
  snaps within 60% of its own cadence without crossing a missing point
  or break. The 500 ms points show tenths of a second.
- **Accessible description:** current total and its split, minimum and
  maximum over the span.

#### 1.3.2 Package power (revised for #46)

- **Discovery (#307, #313, #316, #317)** uses top-level `intel-rapl:<N>` zones with
  lowercase hexadecimal IDs and decimal `package-N` or `package-N-die-M`
  names. Subzones (`intel-rapl:N:M`, here `core` and
  `uncore`) are skipped. `intel-rapl-mmio:*` zones report the same
  package (here `intel-rapl-mmio:0` is also `package-0`) and are used
  only when every top-level `intel-rapl` zone has a readable non-package
  name or none exist, never added to it.
  Missing names in the selected set, malformed or duplicate package
  identities and missing known packages give "incomplete RAPL zones" and
  never fall through to `intel-rapl-mmio:*`.
  A package needs a zone while any CPU with its ID is online or has
  unknown online status. Skip confirmed offline CPUs, including those
  with cached startup IDs. Look up `topology/physical_package_id` for
  online CPUs without an ID at discovery. With no IDs, coverage is
  unverified. The CPU list cannot establish the expected die count.
- **Rediscovery** follows an observed change in the online CPU set or
  an explicit power baseline reset, including CPU page re-entry. Discard
  every held energy file and baseline together. Scan only on a Power
  request. If no complete set was found, retry after one minute of
  boot time, or sooner on those same events. A working set stays cached.
- **Several packages.** Only show the sum when every package was read.
- **Rate:** energy delta ÷ the measured elapsed time (steady clock), not
  the selected nominal cadence.
- **Wrap:** when the counter goes down, add `max_energy_range_uj` only if
  that range is valid and larger than the previous reading; otherwise
  drop the sample and start a new baseline.
- **Baselines:** the first CPU-page sample only sets a baseline: "—"
  (distinct from "Unavailable"). The baseline is cleared when leaving the
  CPU page and whenever sampling pauses (hidden, minimized). **Suspend:**
  RAPL counters may restart across suspend while the monotonic clock
  stops; when `CLOCK_BOOTTIME − CLOCK_MONOTONIC` grew since the last
  sample, or the gap is more than 3 intervals, drop the sample and start
  a new baseline.
- **Visibility** follows `PLAN-PREFERENCES.md` §4.5. Defer the bottom
  row until the first Power result. Hide Power for `Access` and
  `NoInterface`. A failed read or incomplete zone set stays visible
  with its reason. A seed can establish presence before watts exist.
  Refreshes without a Power result keep the previous visibility.
  Wrapped read errors reserve enough height for the current width.
  On a small hybrid this can raise the minimum window height until
  the message fits on one line or the source recovers (#319).
  Reading RAPL requires no helper or system change by the app.

### 1.4 Per core view: columns with number rows, "C1" (decided)

**User's decision, 2026-12-02: C1**, picked from A rows with bars, B graph
grid, C bar columns, D rows with sparklines, E heat map, then C1–C4.

```
       P-cores                          │ E-cores
  %    8  41   6   3  22   2   5   4    │  1   0   2 …
       ▁   ▆   ▁   ▁   ▃   ▁   ▁   ▁    │  ▁   ▁   ▁ …
       0   1•  2   3   4•  5   6   7    │  8   9  10 …
GHz  3.9 5.5 2.1 1.4 5.4 1.2 3.0 1.6    │1.0 0.8 1.2 …
 °C   40  52  38  37  48  36  39  37    │ 35  34  36 …
```

- One vertical column per logical CPU, filled from the bottom with usage,
  CPU number under it with the favored dot.
- **Three number rows, units as row labels** on the left: usage ("%"),
  clock ("GHz", one decimal), core temperature ("°C", whole degrees).
  Moving "%" into a row label (#48) means a cell needs at most three
  characters ("100", "5.5", "52").
- **Usage inside the bars (user, 2026-12-03, decision 23; replaces the
  "%" row).** Picked from mockups A (inside the fill) and B (top of the
  track). Each CPU's usage number, in the small font, sits inside its
  fill at the fill's top edge. On palette changes, each group picks the
  Active palette color with the highest linear-sRGB contrast against its
  fill from `HighlightedText`, `Text` and `Base`.
  When the fill is shorter than the number's height plus a little
  padding, the number sits just above the fill in normal text color.
  Offline or not measured: "—" just above the empty fill. The "%" row
  and its label go away and the bars take that height; the GHz and °C
  rows stay, so the minimum width doesn't change. The narrow-window
  fallback hides the in-bar numbers together with the rows. Inside-or-
  above is decided per paint from the cached fill height and font
  metrics, no extra strings.
- Groups **P-cores** and **E-cores** side by side with a thin divider on
  hybrid CPUs, one group otherwise.
- **Order (#48):** by core, then thread: SMT siblings sit next to each
  other even when their CPU numbers aren't adjacent (CPUs 0 and 16 on
  many AMD and Xeon parts). Temperature is per core: it shows on the
  first **online** sibling; the other shows "–".
- **Fit (#48).** Gemini measured the glyphs: the numbers don't fit at
  today's opening width. At 9 pt a three-character cell needs about
  17–24 px; at the opening width the 24 columns get about 18 px each
  (expanded rail) or 21 px (folded), and the user's desktop font is
  SF Pro Text 10 pt, wider still.
  **User's decision, 2026-12-03: the number rows and their unit labels
  use the desktop's small font** (`QFontDatabase::SmallestReadableFont`,
  which follows KDE's "Small" font setting: SF Pro Text 8 pt here; it
  updates on font changes like the other fonts). The opening width grows
  by what that needs, derived from its metrics in the metrics pass
  (estimate about 50 px here; measured in step 2). All three rows stay.
  CPU numbers under the columns stay in the normal font. (Not chosen:
  normal-font rows with a window about 150–200 px wider; dropping the
  "%" row.)
- **Narrow windows:** whatever is chosen, when columns get too narrow for
  three characters (cached metrics, at resize time only), **all** number
  rows hide together, in both groups, so the row labels stay aligned
  (#48); the values stay in the tooltips. Nothing is clipped mid-number.
- **Many CPUs (#48):** a column never gets narrower than the bar's
  minimum (about 6 px). Past that (32–128+ threads), the columns wrap
  into more rows of columns inside the graph area, and the area scrolls
  vertically if they still don't fit.
- One custom `QWidget` paints every column. No per-core history.
- **First view:** per-core temperatures are read only while Per core is
  shown. Switching Total → Per core starts a sensor-only read at once
  (temperatures only; it doesn't touch usage, RAPL or the graph), and
  the °C row shows "—" until it lands, a few milliseconds (#44).

#### Tooltips: full precision (user's question, 2026-12-02)

```
CPU 1 · P-core · favored
Usage: 41.3%
Clock: 4,327 MHz (max 5,500 MHz)
Temperature: 52 °C (package 0, core 1)
```

- **Clock in whole MHz** from `scaling_cur_freq` (kHz); the kHz digits
  are noise on `intel_pstate`. Max from `cpuinfo_max_freq`.
- **Temperature in whole °C** (coretemp changes in 1 °C steps), with the
  sensor's package and core ID so it can be checked against `sensors`.
- **Usage with one decimal.** Numbers follow the locale.
- **Missing values** say why ("unavailable (no coretemp sensor)").
- The Speed value follows the same rule: "4.12 GHz" on the page, MHz in
  its tooltip.

### 1.5 Look, theming, tooltips

- Colors from the palette only: `Highlight` for bars and the P layer,
  the derived E color (1.3.1), `Mid` for grid lines, `Text` at low
  opacity for the graph outline, `Text`/`PlaceholderText` for labels.
- Graph: no axis numbers inside the plot; the caption gives the span;
  25/50/75% grid lines; straight segments, no anti-aliasing.
- Units: usage `12.4%`, clock `4.12 GHz`, temperature `41 °C`, power
  `18.3 W`. Locale-aware numbers.
- Favored marker: a small filled dot, tooltip "favored core: the
  scheduler prefers it for the busiest threads".
- **Tooltips (#49):** text is built on `QEvent::ToolTip` from the last
  snapshot only (never a file read on the GUI thread). Each widget
  tracks whether **it** owns the open tooltip (set when it shows one,
  cleared on `Leave`, `Hide`, `MouseButtonPress`), because
  `QToolTip::isVisible()` is process-wide. After a sample, only the
  owner refreshes its tooltip with `QToolTip::showText()`.
- Every value has an accessible name.
- Screenshots at 100% and **150% scale** in steps 2, 4 and 5 (#49).

### 1.6 Window size

- **Height:** as today (Applications page sized for at least four table
  rows). On the CPU page the graph area takes what's left after the
  heading, switch and details; minimum about 6 text lines; the details
  never scroll.
- **Width:** the window opens at its minimum, `W_page + W_folded` (user,
  2026-12-03, decision 21), so the Applications table has the width it had
  before the rail, plus what the small-font C1 rows need (#48, 1.4).
- **The C1 number rows are part of the minimum (user, 2026-12-03,
  decision 22).** `W_page` is the larger of the Applications page's need
  and the CPU page's, and the CPU page's need includes the C1 columns with
  their small-font number rows (up to a per-row column cap, above which
  they wrap, 1.4). So the minimum grows by `W_folded` and by whatever C1
  needs beyond today's `W_page` (about 50 px here), the window still opens
  at that minimum, and the numbers fit there. Number-row hiding (1.4)
  stays as a fallback that shouldn't trigger at or above the minimum.
  The need is computed in the metrics pass from cached font metrics,
  without building the CPU page. (Not chosen: opening width only, with
  the minimum unchanged; or neither, numbers hidden until widened.)

## 2. Data sources (checked on the user's machine)

All reads on the worker thread. Files read every sample are kept open
and `pread` from 0 on the real root; fixture roots (`SystemPaths::root`
not `/`) open per read so tests can replace files atomically (#47).
Gemini's cost probes (2026-12-03, `docs/PERFORMANCE.md`): everything the
CPU page reads, including 24 core temperatures, is about 185 µs of CPU
per sample.

| Value | Source | Notes |
| --- | --- | --- |
| Total and per-CPU usage | `/proc/stat` `cpu` and `cpuN` lines | One read per sample for both pages (3.3). |
| P / E split | same lines, summed with the P/E masks | From the same valid deltas as the total (#47). |
| Topology | `topology/core_id`, `physical_package_id`, `core_cpus_list`, the Intel P/E masks | Read once into `MachineInfo`, which today keeps only counts (#47): add per-CPU type, package ID, core ID and sibling group. |
| Per-CPU clock | `cpufreq/scaling_cur_freq` (kHz) | One fd per CPU. Gemini measured it against `cpuinfo_avg_freq`: same values on 24/24 CPUs, similar cost; keep `scaling_cur_freq` (older kernels have it). |
| Max and base clock | `cpuinfo_max_freq`, `base_frequency` | Once. Here 5.5 GHz favored P, 5.4 GHz other P, 4.7 GHz E; base 3.7 / 3.2 GHz. |
| Core temperature | `coretemp` hwmon `tempN_input` where `tempN_label` = `Core <core_id>` | Find hwmons by `name`, never by index. One `coretemp` per package, labelled `Package id <p>`; key cores by `(package_id, core_id)` (#47). Here CPU 23 = `Core 39`. |
| Package temperature | `coretemp` `Package id <p>` | Hottest package on the page, all in the tooltip. AMD (`k10temp`) later, per Target. |
| Package power | `intel-rapl:<N>/energy_uj` | 1.3.2. |
| Load average | `/proc/loadavg` | One small read while the CPU page is shown. |

**`/proc/stat` size (#47):** `readSystemCpu()` reads only a 512-byte
prefix today, enough for the aggregate line. The file is 5.7 KB here
(`cpu` lines about 1.1 KB) and 20–30+ KB on 128–256-CPU machines. Read
into the reusable `m_readBuffer`, grow it when the last `cpu` line isn't
complete, stop parsing at the first line that isn't `cpu…`. One 16 KB
`pread` costs about the same as the 512-byte one here (Gemini: 10.7 vs
11.1 µs warm).

**Hotplug (#47):** a CPU missing from `/proc/stat` is offline. Its clock
and temperature fds are closed on failure and reopened only when the CPU
reappears in `/proc/stat`; missing drivers are not re-probed every
sample.

Not planned: per-core power, C-state residency, cache sizes.

## 3. Sampling (revised for #44)

### 3.1 Ticks and immediate samples

- One sampling timer for the window. Applications uses 2 s with PSS at
  4 s. CPU uses 0.5, 1, 2 or 5 s, or Paused, with a per-window 2 s
  default. See `docs/plans/PLAN-UPDATE-INTERVAL.md` for the rate and pause
  transitions.
- **Only regular ticks produce usage numbers and graph points.** An
  immediate sample after a page switch would be 50–200 ms after the last
  tick; at `USER_HZ = 100` its deltas are 5–20 ticks per CPU, too coarse
  (#44). Immediate samples fill values that need no delta (clocks,
  temperatures, load average, PSS, meminfo) and set baselines.
- **Page or rate switch during a sample (#44):** cancel the in-flight
  task and discard its result, restart the timer if the new selection
  samples, and seed the final selection as soon as the worker is free.
  The regular timer resumes at that cadence. Per core sensor-only reads
  keep the regular deadline when the selection is steady. A pause or
  switch discards old sensor work and deferred ticks.
- **Results are page-tagged:** a snapshot says which page it was taken
  for. `updateDisplay()` applies only the parts it carries:
  `std::optional<MemorySnapshot>` for Applications, an optional CPU part
  for the CPU page. A CPU-page sample never touches Applications labels
  or rows (#44).

### 3.2 Applications pauses on the CPU page (user, 2026-12-02)

- While the CPU page is shown, nothing only Applications needs is read:
  no process or cgroup walk, no per-process `stat`, no `smaps_rollup`,
  no `meminfo` or swaps.
- **Switching back:** an immediate sample refreshes the app list, memory
  and System Information. The CPU column and Share of CPU show "—" (tooltip
  "measuring") until the next regular tick. The per-process and
  per-cgroup CPU baselines (`m_previousCpu`, `m_previousScopeCpu`) are
  dropped when the walk pauses; the existing `PssMode::Refresh` path
  (`resetCpuBaseline`) does this today, so switching back reuses
  `m_refreshPssOnNextSample` rather than a new path. Dropping those
  baselines must not touch the graph's `/proc/stat` baseline (#44).
- **LibTaskManager (#44):** leaving Applications releases the task model
  (`m_tasks`), the same teardown `updateApplicationActions()` does when no
  app is selected, so window events aren't processed for a hidden page.
  Close Selected Application and End Task are disabled on the CPU page;
  the selection is kept, and the model is loaded again on return if a row
  is selected. Step 4 measures the reload.
- Visibility, exposure and minimize pause both pages. The CPU preference
  also allows Paused, which freezes the last published CPU details.

### 3.3 Graph history (#44)

- One fixed ring holds up to 241 P/E points with timestamps and cadences.
  It is allocated **at startup**. The half-open window `(end − 120 s, end]`
  retains 60 points at an exact 2 s cadence or 240 at an exact 0.5 s cadence.
- They fill on **every regular tick on either page** while the window is
  visible, from the per-CPU lines of the one `/proc/stat` read. That
  costs parsing about 1.1 KB more per sample on the Applications page
  (measured in step 3; Gemini's probe shows the read itself costs the
  same). In return the graph has history the first time it opens and
  after every switch.
- While sampling is paused (hidden, minimized, suspended), nothing is
  added; the timestamps and a break on the first new point show the
  gap (1.3.1). Paused retains hover on the frozen graph. A visit to
  Applications while CPU is Paused continues filling the shared ring;
  returning to CPU shows the updated ring with its cached details.
- The graph keeps its own `/proc/stat` baseline, separate from the
  Applications baselines.

### 3.4 Cost rules

- Repaint only what changed: detail labels only when their text changes,
  the graph and the per-core widget once per regular tick.
- Targets (`docs/PERFORMANCE.md`): Applications idle unchanged within
  noise (the extra per-CPU parse is the only new work); CPU page idle
  below the Applications page; worker and paint time per sample; RSS/PSS
  after a few minutes; resize on both pages, expanded, folded and across
  `T`; the cost of a page switch.

## 4. Steps

Each step ends with tests, numbers, screenshots (light, dark, Platinum;
150% scale from step 2) and a look by the user before the next starts.

1. **Rail skeleton:** rail, page stack, fold button, auto-fold with the
   #45 width rules, the overlay for manual unfold below `T`, today's content on Applications, empty CPU page built
   on first show, size grip outside the stack, shortcuts. Update
   `tests/aboutwindow-test.cpp` where it assumes the old body layout,
   `window.width() == window.minimumWidth()` or fixed View menu indices
   (#49), to the new rules without loosening them. Split the resize bench
   into expanded, folded and threshold-crossing cases.
2. **Layout mockup:** CPU page with static fake values available only to
   tests; check spacing, the #48 fit, number-row hiding, wrapping for
   many CPUs, and scrolling.
3. **Data layer:** topology in `MachineInfo`, a CPU snapshot, `/proc/stat`
   sizing, hotplug, RAPL discovery and baselines, multi-package
   coretemp. Fixtures: missing files, offline and returning CPUs,
   counter rollback, RAPL wrap, invalid range, suspend gap, unreadable
   `energy_uj`, MMIO-only RAPL, no coretemp, coretemp without
   `Package id`, two packages, non-hybrid, SMT hybrid, non-adjacent SMT
   siblings, 128+ CPUs, no cpufreq.
4. **Total graph, details, pausing:** wire 1.3, 1.3.1, 1.3.2 and 3.
5. **Per core view** (1.4) behind the switch.

## 5. Decisions

1. Navigation: **collapsible icon rail** (2026-12-02). Nothing
   remembered (a); auto-fold when narrow (b); manual unfold below `T`
   opens an **overlay** (2026-12-03, #45; 1.1).
2. Per core: **C1** (2026-12-02), number rows in the **desktop's small
   font** (2026-12-03, #48; 1.4).
3. Graph: **G3** (2026-12-02).
4. Graph span: **2 minutes** (2026-12-02).
5. Applications sampling on the CPU page: **paused** (2026-12-02).
6. Speed: **usage-weighted average clock** (2026-12-02).
7. Minimum width: **includes the C1 number rows** (2026-12-03,
   decision 22; 1.6).
8. Per core usage: **inside the bars** (2026-12-03, decision 23; 1.4).

## 6. Known limits

- Hybrid split only from Intel's PMU masks; other CPUs show one group.
- Intel package and core readings come from `coretemp`. AMD node
  readings come from `k10temp` or `zenpower` and follow decision 31
  in [the AMD temperature plan](PLAN-AMD-CPU-TEMPERATURE.md). AMD
  node temperatures are verified with fixtures. AMD, and any other CPU
  without per-core sensors, shows usage and clock in Per core view.
  On systems where discovery finds no supported sensor, Details omits
  Temperature. Arm thermal zones, K8 and VM-specific sources are outside
  the current target.
- Package power is unavailable on stock systems without a rule granting
  read access to `energy_uj`.
- Multi-socket, AMD, SMT hybrid and fractional-scale behavior can only be
  checked with fixtures and screenshots here, not on real hardware.
