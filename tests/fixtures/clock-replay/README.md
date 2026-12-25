# CPU Speed replay

Codex recorded these 26 two-second trials on the user's Intel Core Ultra 7
270K Plus on 2026-12-14. See the whole-machine APERF/MPERF probe in
[the performance log](../../../docs/performance/2026/12/14.md#2026-12-14-codex-gpt-6--whole-machine-aperfmperf-follow-up-to-278) and the original
`build/clock-review-278/pmu/{cpus,results}.csv` files.

For each trial, the test replays the 24 CPUs' busy and total ticks and
`khz` from `cpus.csv` and checks Speed against `sys` (MHz) in `results.csv`.
The probe reconstructed kHz from whole MHz, so raw rounding boundaries
need separate tests. The replay uses no hardware counters or permissions.
The hardware estimates in the CSVs predate the 3700 MHz calibration.
