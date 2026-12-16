# Hand-off: P and E speed row, and Power hidden when unreadable

Written 2026-12-15 by Claude Code (Claude Opus 5.5) for Codex, at the user's
request. Build this, then stop and hand back. If something can't work as
written, stop and ask. **Don't commit**; the user decides after seeing it.

Two parts, one change to the Details grid (user, 2026-12-15: "both
together"): CPU clocks step 2 (P and E speeds) and Preferences §4.5 (Power
hidden when it can't be read).

Not in scope: the Preferences window, its switches and the "privileges
changed" request, the fresh-open recheck for other sessions, AMD sources,
precise clocks.

## Read first

1. `AGENTS.md`: Performance rules, Accuracy rules, Checks.
2. `PLAN.md` status and decision 37.
3. `docs/PLAN-CPU-CLOCKS.md` §2 (the seven Speed states), §4.1 (per-group
   data) and **§4.2 (the chosen layout)**, §3.9 "Steps 1 and 2"
   (measurements).
4. `AUDIT.md` #282 and #286 (the per-group and measurement parts still
   apply to this step).
5. `docs/PLAN-PREFERENCES.md` §4.5 (Power hiding) and `AUDIT.md` #293
   (verified fixed in plan).
6. Code from `d654b21`: `cpudata.{h,cpp}` `calculateSpeed()`, `readUsage()`
   (the P/E split rule), `CpuSpeed`; `cpupage.cpp` Details grid (captions
   and values, the Temperature reflow around 1550–1580, `apply()`,
   `applyReadings()`, `speedTipChanged()`); `tests/cpudata-test.cpp`,
   `tests/cpupage-test.cpp`, `tools/cpu-presets.h`.
7. The user's pick among Codex's mockups: `build/pe-mockups/B-*.png` show
   the B style, but the grid below replaces B's stacking.

Claim `data` and `ui` before starting; clear them when you hand back.

## Data

- `CpuSnapshot` gains `pSpeed` and `eSpeed` (`std::optional<CpuSpeed>`),
  set only when the P/E split applies, using **exactly** the rule
  `readUsage()` uses for P/E usage (`hybrid && online > 0 &&
  plainOnline == 0`). Otherwise both are empty and nothing new shows.
- Each group runs the same seven states as the combined Speed (§2): same
  measured / busy / clocked rules, positive denominators, ties to the lower
  CPU, rounding unchanged, `highest` and `plainMeanMHz` over that group's
  CPUs. Factor the existing calculation so all three groups share one code
  path; the combined result must stay bit-for-bit what it is today.
- The combined Speed's Busiest and Highest carry the core type of their
  CPU for the tooltip.
- A seed keeps all three speeds together, as the combined one is kept now.

## Page: the chosen grid (§4.2)

```
Usage          Speed
29.0%          4.82 GHz
P speed        E speed
5.21 GHz       4.60 GHz
Temperature    Power
41 °C          18.3 W
```

- Captions "P speed" and "E speed", the same caption and value style as
  the other Details cells; the right column unchanged.
- Values follow the states like Speed: GHz with two decimals, "Unavailable"
  for busy-without-clocks or no clocks, "—" otherwise without a value; the
  idle state shows its mean like Speed does.
- No split: the row is not in the grid at all; Temperature/Power sit
  directly under Usage/Speed exactly as today, and the existing
  Temperature-hidden reflow keeps working (Power then takes the left
  cell).
- One type unavailable: both cells stay, that one shows its state.
- Tooltips: each P/E value has its own, built like Speed's (state line,
  "n of m busy CPUs had no clock" for Partial, Busiest, Highest, Mean,
  limited to that group). The Speed tooltip's Busiest and Highest say
  "CPU 4, P-core" / "E-core" on hybrid systems.
- Tooltip and repaint only when the shown value or tooltip content changes
  (the #315 rule applies per group).
- The row appearing or disappearing (split changes after hotplug) reflows
  once, without flicker.

## Power hidden when it can't be read (Preferences §4.5)

Today Power shows "Unavailable (needs read access to RAPL energy
counters)" or "Unavailable (no RAPL power interface)" (`cpupage.cpp`
1325–1328, 1589, 1638–1640). From now on:

- **Presence, separate from watts (#293).** The snapshot carries the power
  presence: *unknown* (not sampled yet), *present* (a source was found and
  is allowed), or *absent*. With RAPL as the only source today, absent
  means `CpuPowerReason::Access` or `NoInterface`.
- **Hidden when absent:** no Power caption and no value. `ReadFailed` and
  `IncompleteZones` stay visible as "Unavailable (…)", since those are
  real problems worth seeing.
- **Carried through seeds and null refreshes:** today `cpuReadings()`
  copies power only on regular samples (`cpupage.cpp` 1033–1067), which
  would flip a hidden row back. Keep the last known presence until a
  sample that actually read power says otherwise.
- **No flicker:** on the first visit the bottom row waits until presence is
  known; a present source still baselining shows "—", never "Reading…".
  Visibility changes only when presence changes.
- **Reflow, bottom row:** Temperature and Power independently: both
  shown as today; only one shown, it takes the left cell; neither, the
  bottom row is gone. The existing Temperature-hidden logic
  (`cpupage.cpp` 1556–1580) becomes this general rule. With no P/E row,
  the bottom row sits directly under Usage/Speed as today.
- Access granted while running (for example the user's udev rule applied
  by hand): Power appears on its own at the next sample that reads it,
  as the collector already retries; nothing else is needed for this step.

## Tests

- Data: the 36-case two-CPU table per group (one P and one E CPU, plus a
  second CPU of each type where needed); one type entirely offline
  (that group "—", the other normal); a Plain CPU appearing (no P/E);
  rollback in one type with the other valid; ties; combined result
  unchanged against every existing speed test and the 26-trial replay;
  per-group values for the replay trials checked against an independent
  recomputation from `tests/fixtures/clock-replay/cpus.csv` (CPUs 0–7 P,
  8–23 E).
- Power: presence unknown → present → absent → present, with the Power
  tooltip hovered; Access and NoInterface hidden, ReadFailed and
  IncompleteZones shown; seeds, page return, pause/resume and null
  refreshes keep the known presence; the first visit doesn't flash the
  row.
- Page: hybrid and non-hybrid grids; all four Temperature/Power
  combinations, with and without the P/E row; one type unavailable; the row appearing and
  disappearing; tooltip text and refresh per group; Per core view
  unaffected; 100% and 150%.
- `tools/cpu-presets.h`: hybrid presets get P/E values so the mockup and
  previews show the row; `plain-8` shows none.

## Performance and checks

- Before/after in `docs/PERFORMANCE.md`, Release (§3.9 steps 1 and 2):
  worker CPU and wall per Usage + Clocks sample and allocations
  (`tools/cpu-sample-bench.cpp`), sample-to-screen latency, Details
  update and tooltip hover cost, resize, page switch, app CPU at 2 s and
  0.5 s idle and under load (`tools/idle-cpu.sh`), settled RSS/PSS.
- AGENTS.md Checks: Release and leak-checked ASan/UBSan, all suites, no
  warnings with `-Wall -Wextra`, desktop file validation.
- Screenshots in stock Plasma light and dark (`tools/preview-plasma-*.sh
  --screenshot`): hybrid busy, one type idle, one type unavailable, Power
  hidden, Temperature hidden, both hidden, non-hybrid with Power hidden,
  Per core; default and narrowest width; scale 1 and 1.5. Put them in
  `build/pe-row/` with an `index.html` like the mockups.
- `tools/cpu-presets.h`: a preset with Power absent (the `missing` preset
  sets `CpuPowerReason::Access` today, so it will now hide Power).

## Deliver

`CHANGELOG.md` entry, `PLAN.md` status, Claims cleared, `AUDIT.md` note
that #282's per-group part, #286's step-2 part and #293 are addressed in
the working tree (pending audit). Say which files belong to the P/E part
and which to Power hiding, in case the user wants two commits. Leave
everything uncommitted.
