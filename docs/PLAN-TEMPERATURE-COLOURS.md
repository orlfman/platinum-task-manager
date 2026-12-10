# Plan: temperature colours

Started 2026-12-09 by Claude Code (Claude Opus 5.5) at the user's
request. Decision 32. Revised 2026-12-10 after Gemini's audit
(`AUDIT.md` #190–#194). Gemini's re-audit the same day found no new
problems, and its four notes are applied. Not built yet.

The user's request: colour CPU temperatures by how close they are to
the processor's limits, as btop does. It covers every CPU (Intel, AMD
and anything else with sensors), the per-core temperatures, and light
and dark themes.

## 1. Today

CPU temperatures are plain text in the normal text colour:
- the Details Temperature value (`cpupage.cpp`, `values[2]`, on the
  window background) and its tooltip (`:1208–1218`);
- the per-core °C numbers in Per core view (`CpuCoresView`, painted on
  `QPalette::Base` with `QPalette::Text`), and the per-CPU tooltips
  (`:760–786`).

Discovery (`cpudata.cpp`) reads only `tempN_input`, rounded to whole °C
(`:670`). It ignores the limits the kernel reports.

## 2. What the references do

Pinned by Gemini's audit, 2026-12-10, with line numbers (`AUDIT.md`
#193).

| Project | Colours? | How |
| --- | --- | --- |
| **btop** v1.4.8 (Apache-2.0) | yes | A continuous 101-step gradient (`temp_start`, `temp_mid`, `temp_end`), indexed by `T * 100 / temp_max`, clamped 0–100. `temp_max` is the CPU sensor's `tempN_crit` (95 °C if missing in the collector, 90 °C at draw time). Per-core values are judged against the **package's** maximum. There's no light/dark logic: each theme carries its colours. |
| **htop** (htop-gpu `342dcaf9`, `CPUMeter.c:230–231`) | no | The plain meter value colour. |
| **KDE ksystemstats / plasma-systemmonitor** 6.8.4, **Mission Center**, **Resources** | no CPU temperature colours | See #193 for the pinned reads. |

**Kernel limits** (Linux v7.3 `drivers/hwmon/coretemp.c`; GPL-2.0, read
but not copied):
- `tempN_crit` is TjMax (`get_tjmax`, from `MSR_IA32_TEMPERATURE_TARGET`
  bits 23:16, or the driver's model tables).
- `tempN_max` is TjMax minus an often-zero target offset
  (`get_ttarget`, bits 15:8). On many Intel CPUs `max == crit`. On older
  parts, Atoms, or with `force_tjmax`, `max` is missing.
- This machine reports 85 °C and 105 °C on every package and core.

**AMD:**
- `k10temp` on Zen reports no `max` or `crit`.
- Pre-Zen `k10temp` has a fixed `temp1_max` of 70 °C, plus a hardware
  `temp1_crit` only when HTC is enabled.
- zenpower hard-codes `temp1_max` at 95 °C.

AMD's published limits are 89 °C (Zen 4 X3D), 90–95 °C (most desktop
parts), and 95–105 °C (mobile). Zen 4 and 5 desktop X parts run at 95 °C
by design under heavy all-core load.

## 3. Decision 32 (the user's choices, 2026-12-09, as revised; accepted 2026-12-10)

1. **Steps, not a gradient (user).** Three states, decided by the
   **displayed, rounded °C** (the same rounding as the value), so the
   number and its colour never disagree:
   - **normal**, below the high limit: today's text colour;
   - **high**, at or above the high limit: orange;
   - **critical**, at or above the critical limit: red.
2. **Limits, per sensor.** Read once at discovery, as signed
   millidegrees rounded to whole °C (#190).
   - **Intel `coretemp`:**
     - **both reported:** `crit > 0`, `max > 0` and `max < crit` →
       `(max, crit)`, marked **chip-reported**;
     - **critical only:** `crit > 15` but `max` is missing, `≤ 0` or
       `≥ crit` → keep the chip's `crit`, and set high to `crit − 15`,
       marked **derived high**. The 15 °C margin matches the user's
       80/95 fallback;
     - **neither:** `crit` is missing or `≤ 15` → the fallback.
   - **AMD (`k10temp`, zenpower), and anything else: the fixed fallback
     (user)**, high 80 °C and critical 95 °C, marked **default**. The
     pre-Zen 70 °C and zenpower's 95 °C are driver constants, so they're
     ignored. A pre-Zen hardware `temp1_crit` is rare and old, so it's
     ignored too, to keep one AMD rule.
   - **No sensors, no limits.** The rows are already hidden (decision
     31).
3. **What's coloured (user).**
   - **The Details Temperature value** takes the **most severe** state
     among the shown entries (packages, nodes, or the hottest-core
     fallback), each against its own limits.
     - The hottest-core fallback tracks the most severe core state as
       well as the hottest °C, since they can differ when cores have
       different limits (#192).
     - Its tooltip shows `Hottest core: X °C`, with that core's own
       state.
     - When another core is more severe, a second line names it with
       its limits inline, for example
       `Core 5: 86 °C (critical; high 70 °C, critical 85 °C)`.
     - The Details colour follows the most severe of the two, so no
       line contradicts the colour.
   - **Each per-core °C number** in Per core view takes its core's state.
     - Only numbers on online leaders are coloured.
     - The SMT sibling's "–", an unavailable "—" and offline cells keep
       their normal or muted colours.
     - The leader's state is copied to the sibling's tooltip and
       accessible text.
   - **Not the bars:** they keep the P-core and E-core colours.
   - **Resets.** Details returns to the inherited colour on normal,
     "Unavailable", "Reading…", "—" or hidden. `applyReadings` compares
     states and limits, not only °C, so hotplug changes repaint.
     `AboutWindow::updateCoreTemperatureSensors()`
     (`aboutwindow.cpp:3021–3024`) clears core states with the readings.
   - **Text as well as colour (#192):**
     - **Details tooltip:**
       - each affected line gains " (high)" or " (critical)", for
         example `Package 0: 88 °C (high)` or `Node 1: 96 °C (critical)`;
       - when every shown entry has the same limits and source, one
         final line gives them: `High 85 °C · critical 105 °C`, or
         `High 90 °C (derived) · critical 105 °C`, or
         `Limits not reported by this processor; using 80 °C and 95 °C`;
       - when entries differ, each line carries its limits instead;
       - the limits line comes after #188's node note, when that's
         built;
       - "Unavailable (…)" has no limits line.
     - **Per-core tooltip:** one parenthetical, as in
       `Temperature: 88 °C (high; package 0, core 1)`. Normal values keep
       today's text exactly.
     - **Accessibility:**
       - Details sets `accessibleDescription` to "High" or "Critical",
         empty otherwise, refreshed on value, state and language changes;
       - `CpuCoresView::accessibleValues()` adds ", high" or ", critical"
         after the temperature.
4. **Colours: the KDE colour scheme (user), done properly (#191).**
   - **Sets:**
     - Details sits on the window background, so it uses
       `KColorScheme(group, KColorScheme::Window)`;
     - `CpuCoresView` paints on `Base`, so it uses
       `KColorScheme(group, KColorScheme::View)`;
     - each uses `foreground(NeutralText)` for high and
       `foreground(NegativeText)` for critical.
   - **All three groups** (Active, Inactive, Disabled) are computed on
     construction and on `PaletteChange`.
     - Focus changes send `ActivationChange`, not `PaletteChange`, so:
       - Details sets all three groups of `WindowText` on its label for
         high and critical, re-applied in `appearanceDirty`, and resets
         with `setPalette(QPalette())` for normal;
       - `CpuCoresView` picks the cached pen by
         `palette().currentColorGroup()` in paint.
     - Focus changes do no new work.
   - **Contrast guard,** against the widget's **actual** background:
     `palette().color(group, Window)` for Details, `Base` for the view.
     `KColorScheme` reads `kdeglobals`, not the widget palette.
     - The luminance and contrast helpers are shared with
       `contrastingUsageText()` (`cpupage.cpp:514–526`), not duplicated.
     - The guard mixes toward the widget's normal text colour in at most
       100 steps of 1%, until the ratio reaches 4.5:1.
     - If the normal text itself is below 4.5:1 (a low-contrast custom
       scheme), it mixes toward black or white instead, whichever
       contrasts more.
     - For Disabled, it stops at min(4.5, the normal text's own ratio),
       so a disabled warning never gets more contrast than either. The
       loop always ends.
   - **Breeze numbers** (Gemini re-measured them):

     | Background | Orange (246,116,0) | Red (218,68,83) |
     | --- | --- | --- |
     | Light Window (239,240,241) | 2.48:1, adjusted | 3.73:1, adjusted |
     | Light View (255,255,255) | 2.83:1, adjusted | 4.26:1, adjusted |
     | Dark Window (32,35,38) | 5.58:1, kept | 3.71:1, adjusted |
     | Dark View (20,22,24) | 6.41:1, kept | 4.26:1, adjusted |

   - **High-contrast and non-KDE desktops.** `KColorScheme` falls back
     to Breeze Light without `kdeglobals`. With HighContrast and no
     scheme, it returns normal text, so there's no colour. The text
     words still show the state.
   - **Dependency (#193):** `KF6::ColorScheme` (Arch `kcolorscheme`). It
     **already loads at runtime** through `KF6::IconThemes`, so linking
     it adds no new library to the process.
     - It's justified in `PLAN.md` `## Dependencies` (not `AGENTS.md`).
     - It's added to the README install line.
     - It's linked into all **8** targets that compile `cpupage.cpp`:
       `platinum-task-manager`, `about-window-test`, `cpu-page-test`,
       `ptm-resize-bench`, `ptm-processes-mockup`, `ptm-network-mockup`,
       `ptm-memory-mockup` and `ptm-cpu-mockup`.
     - `KConfig` parsing by hand was considered and rejected: it would
       reimplement the scheme rules (#191).
5. **Cost.**
   - **At discovery:** two small reads per `coretemp` sensor (50 here),
     none on AMD. Gemini measured the 50 reads at about 2.4 ms wall and
     0.26 ms thread CPU, once.
   - **Per tick:** integer comparisons against cached limits.
   - **Paint:** one cached pen per state and group.
   - **Focus changes:** a cached-pen lookup.
   - **Nothing off the CPU page,** and no timers.

## 4. Code layout

- **`cpudata.{h,cpp}`:**
  - sensors carry `highCelsius`, `criticalCelsius` and a source (chip,
    derived high, default);
  - readings carry a state per package, node and core;
  - the hottest-core fallback carries the most severe state;
  - the Details summary carries the limits, or a "mixed" flag.
- **`cpupage.{h,cpp}`:**
  - the shared contrast helpers;
  - cached pens per state, group and set;
  - the Details colour and resets;
  - per-core paint, tooltips and accessibility;
  - the limits line.
- **`aboutwindow.cpp`:** clear core states in
  `updateCoreTemperatureSensors()`.
- **`CMakeLists.txt`:** `find_package(KF6ColorScheme)`, linked into the 8
  targets.
- **`PLAN.md`** `## Dependencies`, and the **`README.md`** install line.
- **`tools/cpu-presets.h`:** limits on every preset, plus high, critical,
  derived-high and default examples.
- **`tools/cpu-sample-bench.cpp`:** count discovery allocations.

## 5. Tests

Tests change on purpose and are never loosened.

**Existing assertions that change on purpose:**
- `tests/cpupage-test.cpp:1021` and `:1027`: the node tooltips gain the
  limits line ("Limits not reported…").

**Stay exactly as they are:**
- `:773`, the normal per-core tooltip;
- `:1035`, "Unavailable".

**Data** (`tests/cpudata-test.cpp`):
- **Thresholds,** with `max` 85 and `crit` 105: 84 is normal, 85 high,
  105 critical.
- **Rounding:** 84.5 rounds to 85, which is high, matching the shown
  value; negative values stay normal.
- **Intel limit cases:**
  - `max == crit` (100/100) → high 85 (derived), critical 100;
  - `max` missing → derived;
  - `crit` missing or ≤ 15 → default.
- **AMD** `k10temp`, zenpower and pre-Zen (with `temp1_max` 70 and
  `temp1_crit`) → default, with the driver values ignored.
- **The hottest-core fallback,** with cores on different limits →
  the most severe state is kept.
- **Read counts:** zero `IN_OPEN` events on `max` and `crit` files during
  steady ticks, and zero on AMD.
- **Hotplug re-discovery** refreshes the limits.

**Page** (`tests/cpupage-test.cpp`), with temporary `.colors` files set
through `qApp->setProperty("KDE_COLOR_SCHEME_PATH", …)` and restored by
a scope guard. They use distinct neutral and negative hues for Window
and View, and `[ColorEffects:Inactive] Enable=true`:
- **Details:**
  - the colour for each state;
  - the most severe state where it isn't the hottest;
  - resets on normal, "Unavailable", "Reading…" and hidden.
- **Per core:**
  - colours use the View set, not Window;
  - the "–", "—" and offline cells aren't coloured;
  - the sibling's tooltip and accessible text carry the state.
- **Tooltips:**
  - the "(high)" and "(critical)" words;
  - the combined parenthetical;
  - the shared limits line, and inline limits when they're mixed.
- **Accessibility:** the description and the view values.
- **Palette and focus:**
  - a real deactivation switches to the Inactive colours, with no
    recompute;
  - a palette change rebuilds them.
- **Contrast guard:**
  - each Breeze row in the table ends at 4.5:1 or more, and the dark
    orange is kept;
  - a low-contrast scheme still ends, through black or white;
  - Disabled stops at the normal text's ratio.
- **Other checks:**
  - the narrow-window rule still hides the rows together;
  - locale and language changes refresh the words.

**Mutations.** Show each failing, then restore and byte-compare:
- compare with `>` instead of `>=`, and the boundary row fails;
- compare raw millidegrees instead of rounded °C, and the rounding row
  fails;
- send `max == crit` to the fallback, and the derived row fails;
- use a driver `max` on AMD, and the AMD row fails;
- use Window for `CpuCoresView`, and the View row fails;
- colour Details by the hottest entry, and the most-severe row fails;
- drop the reset on "Unavailable", and the reset row fails;
- drop the Inactive pens, and the deactivation row fails;
- drop the contrast guard, and the Breeze rows fail;
- remove the black/white step, and the low-contrast row fails its
  4.5:1 assertion. Don't mutate the loop bound: that would hang CTest,
  and the bounded loop is checked by reading the code;
- drop the tooltip words, and the text rows fail.

## 6. Measure

Paired Release runs against the base commit, pinned to one P-core,
alternating:
- **Discovery:** wall, CPU and allocations, on this machine and the AMD
  fixtures.
- **The CPU-page tick:** unchanged within noise.
- **Per core paint and `ptm-resize-bench`.**
- **Focus switching** on the CPU page.
- **Applications idle and startup:** unchanged.

Checks:
- Release with `-Wall -Wextra -DPTM_BENCHMARKS=ON`, with no warnings;
- leak-checked ASan/UBSan, with `UBSAN_OPTIONS=halt_on_error=1`;
- the no-libudev build;
- `desktop-file-validate`.

Screenshots from mockup presets (made-up data), on stock Plasma light
and dark at 100% and 150%:
- normal, high, critical, derived and default;
- Total and Per core;
- AMD fallback, and no sensors.

## 7. Known limits

- **AMD's limits are a fixed default,** not the chip's own:
  - a Zen 4 X3D (89 °C limit) never turns red;
  - Zen 4 and 5 desktop parts sitting at 95 °C under full load by design
    show red. That's their limit, just as Intel's red is TjMax.
- **Intel's red means TjMax,** where the chip throttles, so it's rare.
  The derived high on `max == crit` parts is our 15 °C margin, not
  Intel's.
- **No colour without a colour scheme** (HighContrast with no scheme).
  The words remain.
- **The graph shows usage,** so it isn't coloured.

## 8. Steps

One step, with a handoff once the user accepts the revised plan.
