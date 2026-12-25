# Hand-off: P and E speed mockups (CPU clocks step 2, layout only)

Written 2026-12-15 by Claude Code (Claude Opus 5.5) for Codex, at the user's
request. **Mockups only:** pictures for the user to choose a layout from.
No change to the app, nothing committed. When done, hand back and stop.

## Background

`docs/PLAN-CPU-CLOCKS.md` §4: on hybrid CPUs the CPU page shows a P-core
speed and an E-core speed next to the combined Speed (decision 37). The
user picks one of three layouts from mockups. Draw them together with the
Power row hiding (`docs/PLAN-PREFERENCES.md` §4.5: no Power caption or value
when no power source can be read), so the Details grid only has to change
once.

Current state: `ff29502` and `d654b21` on `main` (Speed states and
tooltip). Read `docs/PLAN-CPU-CLOCKS.md` §2 and §4, `docs/PLAN-PREFERENCES.md`
§4.5, and `cpupage.cpp` (Details grid around 1230–1350 and 1550–1640, how
Temperature already hides and reflows).

## The three layouts (§4.2)

- **A, second line under Speed:** "4.82 GHz" large as today, then a small
  line "P 5.21 · E 4.60 GHz" in the small font the per-core rows use.
- **B, two more Details rows:** "P speed" and "E speed" under Speed in the
  left column, same style as the other Details values.
- **C, tooltip only:** the page looks as today; P and E speeds are new lines
  in the Speed tooltip, plus "CPU n, P-core" on Busiest and Highest.

Use the plan's state rules for what each P/E value shows: a number, "idle"
mean, "—", or "Unavailable".

## What to render

Use `tools/cpu-mockup.cpp` and `tools/cpu-presets.h` with the real
`CpuPage`. The layout variants need temporary code in `cpupage.cpp`: keep it
in a **scratch worktree** under ignored `build/` (for example `git worktree
add build/pe-mockups-tree main`), never in the main checkout, and remove
the worktree at the end. Nothing here ships; the chosen layout gets built
properly in a later step.

For each of A, B and C:

1. **This machine's shape** (8 P + 16 E), Total view, busy: Speed 4.82 GHz,
   P 5.21, E 4.60.
2. Same, **P busy, E idle** (E shows its idle mean), and **E busy, P idle**.
3. Same, **one type without a clock reading** ("Unavailable" for that type).
4. **Power hidden** (no power source), with Temperature shown; and **both
   Power and Temperature hidden**.
5. **Per core** view, busy.
6. **A non-hybrid CPU** (`plain-8`): must look exactly like today, no P/E.

For C, also capture the Speed tooltip open (busy and P-busy/E-idle).

Each picture in **stock Plasma light and dark**
(`tools/preview-plasma-light.sh`, `tools/preview-plasma-dark.sh`,
`--screenshot FILE`), at the **default window size** and at the **narrowest
width** the window allows. Scale 1, and scale 1.5 for row 1 of each layout.

## Deliver

- PNGs in `build/pe-mockups/`, named `<layout>-<case>-<light|dark>[-narrow|-150].png`.
- `build/pe-mockups/index.html`: one page showing them side by side,
  grouped by layout, with a one-line caption each (so the user can open it
  in a browser).
- A short note at the top of `build/pe-mockups/index.html` with anything a
  layout can't do well (crowding at narrow width, a tooltip that gets too
  long, alignment with the right column).
- A `CHANGELOG.md` entry and a `PLAN.md` status paragraph saying the
  mockups are ready and where. No `AUDIT.md` entry is needed unless you find
  a problem in the shipped code. Claims cleared when done.
- **Performance:** not needed for mockups (no shipped code). Say so.
