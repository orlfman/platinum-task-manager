# Hand-off: temperature colours

Written 2026-12-10 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request. Build `docs/PLAN-TEMPERATURE-COLOURS.md` (decision 32,
#190–#194) in one step, on `1084c1d`, then stop and hand back to the
user. If something can't work as written, stop and ask.

## Read first

1. `AGENTS.md`:
   - **Performance rules**;
   - **Dependencies** (the KF6 ColorScheme entry is already in
     `PLAN.md` `## Dependencies`);
   - **Reference projects** and Licensing (the kernel is study only);
   - **Checks**, **Legal**, **README**.
2. `docs/PLAN-TEMPERATURE-COLOURS.md`, all of it. §3 is the spec, §5 the
   tests and mutations, §6 the measurements.
3. `AUDIT.md`:
   - Gemini's 2026-12-10 audit (#190–#194);
   - my review;
   - Gemini's re-audit;
   - the "re-audit notes applied" entry.
4. `PLAN.md` decisions 23, 31 and 32.
5. The code at `1084c1d`:
   - `cpudata.{h,cpp}`: discovery, `readTemperatures`, the hottest-core
     fallback;
   - `cpupage.{h,cpp}`:
     - `contrastingUsageText` (`:510–546`) and its luminance code;
     - `CpuCoresView` paint, tooltips and `accessibleValues`;
     - the Details grid and tips (`:1208–1218`);
     - `apply()` and `appearanceDirty`;
     - the `changeEvent` handling;
   - `aboutwindow.cpp`: `updateCoreTemperatureSensors()`
     (`:3021–3024`);
   - `tools/cpu-presets.h` and `tools/cpu-sample-bench.cpp`;
   - `CMakeLists.txt` and `README.md`;
   - `tests/cpudata-test.cpp` and `tests/cpupage-test.cpp`.

## What to build

Plan §3 and §4, in short:
- **Limits at discovery.** Read `tempN_max` and `tempN_crit` as signed
  millidegrees, rounded to whole °C.
  - **Chip-reported** when `crit > 0`, `max > 0` and `max < crit`.
  - **Derived high** (`crit − 15`) when `crit > 15` but `max` is
    missing, `≤ 0` or `≥ crit`.
  - Otherwise the **default**, 80/95 °C.
  - AMD always uses the default. Driver constants are ignored.
- **States** (normal, high, critical) come from the **rounded displayed
  °C**:
  - per core;
  - per package and node;
  - the most severe state for the Details value, including in the
    hottest-core fallback.
- **Colours** from `KColorScheme`:
  - Window for Details, View for `CpuCoresView`; NeutralText for high,
    NegativeText for critical;
  - Active, Inactive and Disabled all cached on construction and on
    `PaletteChange`;
  - Details sets `WindowText` in all three groups (re-applied in
    `appearanceDirty`) and resets with `setPalette(QPalette())`;
  - `CpuCoresView` picks cached pens by `currentColorGroup()` in paint.
- **The contrast guard,** against each widget's own background
  (`Window` and `Base`):
  - shared luminance and contrast helpers with `contrastingUsageText`,
    which must behave exactly as before;
  - at most 100 steps toward normal text;
  - black or white when the normal text itself is below 4.5:1;
  - Disabled stops at min(4.5, the normal text's ratio).
- **Coloured:** only numeric per-core values on online leaders. "–",
  "—" and offline cells aren't coloured. Siblings carry the state in
  their tooltip and accessible text.
- **Words:**
  - tooltip states, and the per-core combined parenthetical;
  - the shared limits line, or limits inline when they're mixed;
  - the hottest-core second line;
  - "Unavailable" with no limits line;
  - the Details `accessibleDescription`;
  - the view's accessible values;
  - all of them refreshed on language changes.
- **Resets** on normal, "Unavailable", "Reading…", "—" and hidden.
  `applyReadings` compares states and limits, and
  `updateCoreTemperatureSensors()` clears core states.
- **Build:**
  - `find_package(KF6ColorScheme)`, linked into all 8 targets that
    compile `cpupage.cpp`;
  - `kcolorscheme` on the README install line;
  - presets with limits and examples;
  - discovery allocation counts in `cpu-sample-bench`.

## Traps

- **Classify on the rounded value,** never raw millidegrees.
- **Don't discard an Intel `crit`** just because `max` is unusable.
- **Don't use the Window set for the per-core view.**
- **Don't recompute colours on focus changes.** `ActivationChange` must
  do no new work.
- **Don't change decision 23's in-bar usage colours** when sharing the
  helpers.
- **Existing assertions:** only `tests/cpupage-test.cpp:1021` and
  `:1027` change, gaining the limits line. `:773` and `:1035` stay
  exactly as they are. Tests change on purpose and are never loosened.
- **Don't mutate the guard's loop bound.** It would hang CTest.

## Tests, mutations, measurements

Everything in plan §5 and §6:
- the data rows, including the `IN_OPEN` counts for `max` and `crit`
  files on steady ticks and on AMD;
- the page rows, driven by temporary `.colors` files through
  `KDE_COLOR_SCHEME_PATH`, with distinct Window and View hues and
  Inactive effects on, restored by a scope guard;
- the Breeze contrast table rows;
- the low-contrast and Disabled rows;
- real deactivation;
- all eleven mutations, each shown failing, then restored and
  byte-compared;
- paired, alternating, P-core-pinned Release measurements against
  `1084c1d`:
  - discovery wall, CPU and allocations;
  - the CPU-page tick;
  - Per core paint and `ptm-resize-bench`;
  - focus switching;
  - Applications idle and startup;
- screenshots from mockup presets (made-up data), on stock Plasma light
  and dark at 100% and 150%:
  - normal, high, critical, derived and default;
  - Total and Per core;
  - AMD default, and no sensors.

## Check

- Release with `-Wall -Wextra -DPTM_BENCHMARKS=ON`, with no warnings,
  and `ctest --test-dir build/release`.
- `ctest --test-dir build/asan` with leak checking, and
  `UBSAN_OPTIONS=halt_on_error=1`.
- The no-libudev build and its tests.
- `desktop-file-validate`.
- **For the user to try after install,** on this machine (85/105 °C
  limits):
  - an idle CPU looks exactly as before;
  - under a heavy load, any core reaching 85 °C turns orange in Per
    core view;
  - switching the colour scheme between light and dark changes the
    orange and red with it.

## Claims

Take `data` (`cpudata.*`), `ui` (`cpupage.*`, `aboutwindow.*`), `tests`,
`tools` and `shared` (`CMakeLists.txt`, `README.md`). Clear them when you
hand back.

## Your sandbox

- Open the Codex chat on the project folder. **Never enable network
  access in the sandbox.** If you need upstream source text, ask the
  user.
- Never signal or kill the user's real processes.
- **Never change the user's colour scheme** or `kdeglobals`. Tests use
  temporary scheme files only.
- Read-only hwmon checks report counts and limit values only.
- GUI test instances run with a private D-Bus session and throwaway
  config.
- Screenshots come from mockups with made-up data only.
- If something can't run, write "not measured: sandbox" with the exact
  commands for the user.
- Check `pgrep -af "platinum-task-manager|ptm-"` before you finish.

## Hand back

- Update:
  - `CHANGELOG.md`, with an entry;
  - `PLAN.md` status, with the Claims cleared;
  - `docs/PERFORMANCE.md`;
  - `AUDIT.md`, with #190–#194 marked built in the working tree.
- Give the user's try-it steps.
- Don't commit, push or install unless the user asks.
