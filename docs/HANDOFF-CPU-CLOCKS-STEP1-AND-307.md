# Hand-off: RAPL zone fix (#307), then CPU clock fixes (#278–#281)

Written 2026-12-15 by Claude Code (Claude Opus 5.5) for Codex, at the user's
request: after three plan audits the user chose to **build the steps that
don't need the root switch**. Build exactly the two parts below, in order,
then stop and hand back. If something can't work as written, stop and ask.
**Don't commit**; the user decides.

Not in scope: P/E speeds (need the user's layout choice from mockups),
precise clocks (waits), anything in Preferences, AMD sources, the root
switch.

## Read first

1. `AGENTS.md`: Performance rules, Accuracy rules, Checks.
2. `PLAN.md` status block and decisions 37 and 39.
3. `docs/PLAN-CPU-CLOCKS.md` §2 (the fixes, state table, rounding, tests)
   and §3.9 "Steps 1 and 2" (measurements).
4. `docs/PLAN-AMD-CPU-POWER.md` §3 first paragraph ("Fix first, in today's
   code (#307)").
5. `AUDIT.md`: #278–#282, #307 in all three audit rounds, and my reviews.
6. Code: `cpudata.cpp` `discoverRapl()`, `readPower()`, `readClocks()`,
   `calculateSpeed()`, `readUsage()`; `cpupage.cpp` Speed tooltip
   (1250–1330) and the display snapshot (1033–1067, 1397–1481);
   `tests/cpudata-test.cpp` power and speed tests; `tests/cpupage-test.cpp`.

Claim `data` and `ui` in the Claims table before starting; clear them when
you hand back.

## Part A: RAPL zone IDs and coverage (#307), its own change

Today `discoverRapl()` parses the number after `intel-rapl:` as decimal,
but the kernel names zones with a **hex** ID (`"%s:%x"`, powercap_sys.c
v7.3), so `intel-rapl:a` is silently skipped; a zone whose `name` can't be
read also just drops out.

1. Parse the top-level ID as hex (`[0-9a-f]+`, nothing after it); anything
   with a second `:` is a subzone and skipped, as today.
2. **Coverage of the selected prefix** (the prefix rule itself is
   unchanged: `intel-rapl` if it has any package zone, else MMIO):
   - a top-level zone of that prefix whose `name` can't be read makes the
     set incomplete;
   - a `package-N` (or `package-N-die-M`) name that appears twice makes it
     incomplete;
   - when the CPU topology gives package IDs, every package must have at
     least one zone; a missing one makes it incomplete;
   - when topology has no package IDs, the discovered set is used as today
     (coverage unverified, no new failure).
   An incomplete set gives `CpuPowerReason::ReadFailed` with the text
   "incomplete RAPL zones" (new `CpuPowerReason` value is fine if cleaner);
   it is never filled from the other prefix.
3. **Fixture fix:** `tests/cpudata-test.cpp` 25–43 gives every CPU
   `packageId = 0`, while `power()` (940–955) expects `package-0` and
   `package-1` to sum to 3 W. Give the fixture topology two packages so the
   existing assertions keep passing.
4. **Tests:** zone IDs 9, a and 10 together (all three summed); a top-level
   zone with no `name` file; a duplicated `package-0`; a topology package
   with no zone; `package-0-die-0` + `package-0-die-1` summed; topology
   without package IDs (as today); every existing power test unchanged
   (`powerUnavailable()` still `Access`, `mmioOnly()`, the missing-file
   case at 975–982).

## Part B: offline replay, then the Speed fixes (#278–#281)

1. **Offline replay first.** Copy the saved probe data
   (`build/clock-review-278/pmu/cpus.csv`, 624 rows, and `results.csv`, 26
   trials) into `tests/fixtures/clock-replay/`, with a short `README.md`
   saying where it came from (Codex's 2026-12-14 APERF/MPERF probe on the
   user's 270K Plus, `docs/PERFORMANCE.md`) and a `.license` sidecar per
   data file with the two SPDX lines. Add a test that feeds each trial's
   busy ticks and kHz readings through the Speed calculation and matches
   the recorded sysfs Speed (`results.csv` `sys`) within 0.001 MHz, both
   **before and after** the changes below (the quiet/early/late/steady
   trials all have busy CPUs, so the result must not move). Note from the
   re-audit: the saved kHz values come from rounded readings, so add
   separate small fixtures for the half-MHz rounding cases.
2. **The state table** in `docs/PLAN-CPU-CLOCKS.md` §2, for the combined
   group only (P/E groups come with step 2): seven rows, first match wins,
   positive denominators, the snapshot carries the state rather than
   `noClocks` alone. On a seed (row 1) the previous speed snapshot is kept
   whole, as today.
3. **#281:** Busiest only when its busy ticks are > 0; equal ticks keep the
   lower CPU number.
4. **#279:** tooltip lines "Highest reported clock: CPU n, x MHz" (equal
   MHz: lower CPU number) and "Mean of all reported clocks (includes idle
   CPUs)". Same values as today, new labels.
5. **#278:** the Speed tooltip line becomes "Latest clock reading of each
   CPU, weighted by its busy time over the last interval. Can be far off
   when the load came in short bursts."; row 2 adds "busy CPUs have no
   clock reading", row 3 "n of m busy CPUs had no clock", row 5 keeps the
   idle wording.
6. **Rounding unchanged:** each kHz reading rounded half up to whole MHz
   before ranking and weighting; means keep their fractions.
7. **Tests:** all 36 two-CPU cases (each CPU unmeasured, measured idle or
   measured busy, × clock absent or present) must land **4/9/2/9/7/3/2** in
   rows 1–7; seed keeps the snapshot; ties for Busiest and Highest; the
   tooltip strings and their refresh in `tests/cpupage-test.cpp` (including
   a state change at equal MHz).

## Performance and checks

- Before/after numbers in `docs/PERFORMANCE.md` for both parts, Release:
  `tools/cpu-sample-bench.cpp` (Usage + Clocks and Power cases) worker CPU
  and wall per sample and allocations; RAPL discovery cost; app idle CPU on
  the CPU page at 2 s and 0.5 s (`tools/idle-cpu.sh`); settled RSS/PSS;
  tooltip hover cost. Part A must not change per-sample cost; Part B's
  extra state work must be measured, however small.
- AGENTS.md Checks: Release and ASan/UBSan with leak checking, all suites,
  no warnings with `-Wall -Wextra`.
- The CPU page with the new tooltip in stock Plasma light and dark
  (`tools/preview-plasma-light.sh`, `-dark.sh`, `--screenshot`); the user
  still has to see it on their own desktop.

## Deliver

`CHANGELOG.md` entry, `PLAN.md` status, Claims cleared, `AUDIT.md` updated
for #278–#281 and #307 (fixed in the working tree, pending audit). Leave
everything uncommitted and say which files belong to Part A and which to
Part B, so they can be committed separately.
