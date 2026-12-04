# Hand-off: Per core usage inside the bars (decision 23)

Written 2026-12-03 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request. A small change to the finished CPU page: build **decision
23** only, then stop and hand back to the user.

The CPU page (steps 1–5) is committed (`abfcb9c`) and installed. The user
looked at two mockups for moving the Per core "%" row into the bars and
picked **A**. Don't change anything else about how the page looks or
behaves; if something can't work as written, stop and ask.

## Read first

1. `AGENTS.md`: **Performance rules** ("Cheap per-event work": no
   allocation or string building in paint), **Checks**.
2. `docs/PLAN-CPU-TAB.md` **1.4**, the new bullet **"Usage inside the
   bars"** (the rules below come from it), the fit and narrow-window
   bullets (#48), and **1.5** (palette colors only).
3. `PLAN.md` decision 23.
4. `cpupage.cpp`: `CpuCoresView` (`:350`), its `units` list (`:357`),
   `sync()` (`:450`, where the cell strings are cached), `geometry()`
   (`:513`, `labelHeight()` counts the three number rows), `paintEvent()`
   (`:595`), and `CpuPage::requiredWidth()` (`:995`).

## What to build

All in `CpuCoresView` (plus tests and the mockup presets if they need
it):

- **Remove the "%" row** and its "%" unit label. The GHz and °C rows and
  their labels stay; the bars take the freed small-font row of height.
- **Usage number in the bar**, small font, centered in the column, using
  the cached usage string:
  - **Inside the fill at its top edge** when the fill is at least the
    small font's height plus about 2 px of padding. Text color contrasts
    with the fill: P-cores `QPalette::Active` `HighlightedText`; E-cores
    light or dark chosen once from the derived E color's lightness (when
    the color is computed, on palette change), never per paint.
  - **Just above the fill** in normal text color when the fill is too
    short (most cores on an idle desktop), never below the bar's top:
    at 95–100% a too-short case can't happen, and inside always fits.
  - **Offline or not measured:** "—" just above the empty fill, muted like
    today's offline text.
- **Narrow-window fallback** (#48): when the number rows hide, the in-bar
  numbers hide with them.
- **Width unchanged:** the cell width already covers three small-font
  characters; `requiredWidth()` and the window minimum stay as they are.
  Check that the units column still sizes from "GHz".
- **Height:** `labelHeight()` loses one small row; keep the per-row
  minimums sensible (wrapped rows still get their two-line minimum bar,
  #64) and say what the one-row minimum height became.
- **Tooltips and accessibility** unchanged (usage stays in the column
  tooltip and the accessible description).

## Traps

- **Paint stays cheap:** inside-or-above is one compare per column from
  the fill height and cached font metrics; no `QString` built, no
  `QFontMetrics` constructed, no allocation in `paintEvent`.
- **Contrast in every theme:** check Breeze light, Breeze dark and the
  user's Platinum; Highlight can be pale or grey (the #49 E-color
  fallback), so verify the E-core text color choice on each.
- **Tests change on purpose, never loosened:** `cpu-page` tests that
  look for the "%" row or its label get updated to the new rule.

## Tests

- Number inside the fill for a tall bar (e.g. 64%), above it for a short
  one (e.g. 2%), "—" for offline; check positions with a pixel probe or a
  geometry hook, at 24 columns and at the narrow fallback (hidden).
- E-core text color follows the derived color's lightness (one light,
  one dark Highlight).
- No "%" row: the units column lists GHz and °C only.

## Measure

Release, against `abfcb9c`: Per core paint per tick at 24 / 128 / 256
CPUs (`ptm-resize-bench` and the mockup paths from step 2/5), and a Per
core resize drag offscreen and on nested KWin Wayland. Record in
`docs/PERFORMANCE.md`. Expect no change within noise; a regression needs
the user's OK.

## Check

- Release `-Wall -Wextra`, no warnings, `ctest --test-dir build/release`
  passes; `ctest --test-dir build/asan` with leak checking on.
- Screenshots at 100% and 150%, light, dark and `--theme current`: the
  real app on Per core, and the mockup presets `this`, `missing` and
  `many-256` per core.

## Claims

Take `ui` (`cpupage.*`, tests) and, if you touch `tools/cpu-presets.h`,
`shared` in `PLAN.md`'s Claims table; clear them when you hand back.

## Your sandbox

- Open the Codex chat on the project folder. **Never enable network
  access in the sandbox.** Nested KWin needs commands the user approves.
- If a measurement or screenshot can't run, write "not measured:
  sandbox" with the exact commands for the user. Never present
  unmeasured work as done.
- Never signal or kill the user's real processes; check
  `pgrep -af "platinum-task-manager|ptm-"` before you finish.

## Hand back

- `CHANGELOG.md` entry, `PLAN.md` status (decision 23 built), Claims
  cleared, `docs/PERFORMANCE.md` updated, screenshot paths listed.
- Don't commit, push or install unless the user asks. Stop when done.
