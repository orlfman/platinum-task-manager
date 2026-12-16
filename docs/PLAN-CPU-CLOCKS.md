# Plan: CPU clocks (precise mode, P and E speeds, #278–#281)

Written 2026-12-14 by Claude Code (Claude Opus 5.5) at the user's request.
Audited by Codex twice on 2026-12-15 (`AUDIT.md` #282–#286, #304, #310).
**Second revision 2026-12-15 by Claude Code for the re-audit (verified).
Step 1 landed in `d654b21`.** Step 2 is in the working tree with
Power hiding, pending audit and user review (2026-12-15). Step 3
(precise mode) waits by the user's choice. See section 6.

Read `AGENTS.md` first. Performance is the primary goal: precise mode costs
measurable CPU and wakes idle cores, which is why it is opt-in.

## 0. User decisions (2026-12-14, PLAN decision 37)

1. **Precise mode, optional:** interval clocks from APERF/MPERF through the
   kernel's `msr` perf PMU. Off unless the user turns it on (the remembered
   Precise clocks checkbox in Preferences, decision 38). When access is
   refused or anything else fails, the page falls back to the sysfs clocks
   on its own and says why.
2. **Keep the existing weighting formula** in both modes:
   `Speed = Σ(busy_i × clock_i) / Σ busy_i`, `busy_i` from `/proc/stat`
   ticks over the interval. Precise mode changes only where `clock_i` comes
   from. Not the hardware-active-time ratio (`ΣΔAPERF / ΣΔMPERF`), which
   Codex showed is a different definition.
3. **P and E speeds on hybrid systems**, shown alongside the single combined
   Speed. Non-hybrid systems keep only the combined Speed.
4. **Fix #278–#281** (open in `AUDIT.md`).

## 1. Evidence this plan rests on

`AUDIT.md` and `docs/PERFORMANCE.md`, 2026-12-14 and 2026-12-15 entries:

- Codex's APERF/MPERF reference (`build/clock-review-278/pmu/`): with the
  collector's own busy ticks, sysfs Speed was within 1–2% under steady load,
  58–68% low after an early burst, 0–6% high after a late burst, and a
  median 24% off (both ways) on a quiet desktop. The error comes from
  sampling the clock only at the end of the interval.
- MPERF reference clock here is **3700 MHz on P- and E-cores**, equal to
  CPUID 0x16 base. Not the TSC rate (3686.37 MHz) and not per-CPU
  `cpufreq/base_frequency` (3200000 kHz on E-cores). Corrected readings
  matched `turbostat` Bzy_MHz to the nearest MHz.
- Probe cost: opening 24 groups 1.63 ms once; one end-of-window sweep of 24
  group reads 1333 µs median CPU (885–1991), about 80× today's 16.9 µs
  Usage+Clocks sample. Remote group reads can issue cross-CPU calls
  ([core.c](https://github.com/torvalds/linux/blob/v7.3/kernel/events/core.c#L4970-L5016)).
- Access: `perf_event_paranoid` ≤ 0 or `CAP_PERFMON`. Refused at the
  default 2 (EACCES; EINVAL with `exclude_kernel`). The user's machine is
  at 2. Codex re-checked the proposed `perf_event_open` arguments against
  the [MSR PMU](https://github.com/torvalds/linux/blob/v7.3/arch/x86/events/msr.c#L130-L165)
  and the man page: they agree.
- Codex's replay of the saved probe: a 1 ms ΔMPERF floor (< 3,700,000)
  excluded 10 CPU intervals in five trials, none with busy ticks; 2 ms
  excluded 29, two of them busy.

## 2. Fixes that apply in both modes (step 1)

`cpudata.cpp` `calculateSpeed()` / `readClocks()`, `cpupage.cpp` Speed
tooltip. No mode switch needed; ship first.

**States, per group (#282).** A group is all CPUs (combined Speed) or one
core type (section 4). For each sample, a CPU is *measured* when it has a
valid usage delta this sample. `busy` = Σ busy ticks of measured CPUs,
`clockedBusy` = Σ busy ticks of measured CPUs that have a clock. Checked in
this order, first match wins:

| # | State | Condition | Speed shows |
| --- | --- | --- | --- |
| 1 | No delta | no CPU in the group is measured (seed, gap, rollback, type offline) | on a seed: the previous speed snapshot kept whole (3.4); otherwise "—" |
| 2 | Busy without clocks (#280) | `busy` > 0 and `clockedBusy` = 0 | "Unavailable", tooltip "busy CPUs have no clock reading" (also when no CPU has a clock at all) |
| 3 | Partial | `clockedBusy` > 0 and `clockedBusy` < `busy` | weighted over CPUs with clocks; tooltip "n of m busy CPUs had no clock" |
| 4 | Busy | `clockedBusy` = `busy` > 0 | weighted, as today |
| 5 | Measured idle | `busy` = 0 and at least one measured CPU has a clock | mean of the group's reported clocks, labeled idle, as today |
| 6 | No clocks | `busy` = 0 and no CPU in the group has a clock | "Unavailable" |
| 7 | Idle without measured clocks | `busy` = 0, clocks only on unmeasured CPUs | "—" |

Rows 3 and 4 always have a positive denominator. The snapshot carries the
state, not just `noClocks`. Tests: all 36 combinations of two CPUs (each
unmeasured, measured idle or measured busy, × clock absent or present),
which must land **4/9/2/9/7/3/2** in rows 1–7 (Codex's second re-audit,
#282; enumerated again by Claude Code the same day), plus one core
type entirely offline (`cpudata.cpp` 392–508, `cpupage.cpp` 1397–1405).

- **#281 (P3):** Busiest only when its busy ticks are > 0. Equal ticks:
  lower CPU number.
- **#279 (P3):** relabel, don't silently change the set: "Highest reported
  clock: CPU n, x MHz" (equal MHz: lower CPU number) and "Mean of all
  reported clocks (includes idle CPUs)". In precise mode these use interval
  clocks (3.5).
- **#278 (P3):** the sysfs tooltip stops saying "averaged over the measured
  interval": "Latest clock reading of each CPU, weighted by its busy time
  over the last interval. Can be far off when the load came in short
  bursts." Precise text in 3.6.
- **Rounding stays where it is:** each kHz reading is rounded half up to
  whole MHz before ranking and weighting; means keep their fractions
  (`cpudata.cpp` `readClocks()`, `tests/cpudata-test.cpp` 477–537). Precise interval
  clocks are rounded to whole MHz at the same point (moves the steady-P
  median by 0.39 MHz in Codex's replay).
- Tests: every state above, per group; one core type entirely offline; a
  Plain CPU appearing on a hybrid system; rollback in one type with the
  other valid; ties for Busiest and Highest; the tooltip strings in
  `tests/cpupage-test.cpp`. Codex's scratch cases in
  `build/clock-review-278/ui.log` are the starting point.

## 3. Precise mode (step 3)

### 3.1 Source and reads

- `perf_event_open(2)`, one group per online CPU: leader `aperf`, member
  `mperf`, `pid = -1`, `cpu = n`,
  `read_format = PERF_FORMAT_GROUP | PERF_FORMAT_TOTAL_TIME_ENABLED |
  PERF_FORMAT_TOTAL_TIME_RUNNING`, no exclude bits, `PERF_FLAG_FD_CLOEXEC`.
- PMU type from `/sys/bus/event_source/devices/msr/type`, event codes parsed
  from `events/aperf` and `events/mperf`. Any event code is valid,
  including 0; a missing file is what means unsupported.
- **Staged reads (#283):** each group is read once right after
  `/proc/stat`, where `readClocks()` runs now (`cpudata.cpp` 886–921), and
  stored as that sample's endpoint. Validity is decided only after usage
  is known. A read is a complete endpoint only if `read()` returned exactly
  40 bytes, `nr` is 2, and values come in group order (APERF, MPERF).
- A small `ClockCounters` interface in `cpudata` so tests can feed endpoints
  without perf.

### 3.2 Reference clock (MHz per MPERF tick) (#284)

All rates are computed as MHz = 1000 × ticks / ns of the group's own
elapsed time.

1. **CPUID leaf 0x16 only**, when the max leaf is ≥ 0x16: base MHz = EAX
   bits 15–0 ([Intel SDM](https://cdrdv2-public.intel.com/874240/325462-090-sdm-vol-1-2abcd-3abcd-4.pdf#page=498)),
   nonzero, the same on every CPU (checked on each). turbostat v7.3's first
   choice ([CPUID](https://github.com/torvalds/linux/blob/v7.3/tools/power/x86/turbostat/turbostat.c#L9283-L9300),
   [formulas](https://github.com/torvalds/linux/blob/v7.3/tools/power/x86/turbostat/turbostat.c#L3465-L3469)).
   Verified here: max leaf 0x23, EAX 0xe74 = 3700 MHz on all 24 CPUs.
2. **No TSC path for now.** Without CPUID 0x16 (all AMD CPUs), precise mode
   is unavailable with "reference clock unknown". A TSC-based reference
   would need evidence that the TSC is constant and runs at MPERF's rate on
   every package, which can't be shown without AMD hardware; it comes back
   only with an AMD owner's validation (`docs/PLAN-AMD-CPU-POWER.md` 12).
3. No privileged MSR fallback; where turbostat would suppress Bzy_MHz
   ([L10534](https://github.com/torvalds/linux/blob/v7.3/tools/power/x86/turbostat/turbostat.c#L10534-L10541)),
   precise mode is unavailable.

**Sanity check, a rejection test only:** a CPU whose ΔMPERF rate exceeds
1.01 × reference while running marks the reference inconsistent and turns
precise mode off. It catches a reference that is too low, not one that is
too high (a true 3700 MHz rate passes a wrong 4000 MHz reference), which is
why only the CPUID source is accepted. Tests: leaf missing or zero, upper
EAX bits set, different values on different CPUs, non-positive time, a too
low reference.

### 3.3 Per-CPU interval clock (#283)

**Endpoints.** An endpoint is good when it is complete (3.1) and was read
in the current generation; otherwise it is bad and is never paired. An
interval pairs two good endpoints of the same CPU from adjacent samples
whose usage endpoints also match. A good endpoint right after a bad one is
a seed and pairs with the next good endpoint.

**Checks, in this order:**

1. Δtime_enabled = Δtime_running > 0 (no multiplexing, stalled or reset
   time), and no counter went backwards. Otherwise **failed**.
2. ΔAPERF = ΔMPERF = 0: **idle** (no C0 time), a real result. Only one of
   them zero: **failed** (inconsistent).
3. ΔMPERF < reference × 1000 ticks (1 ms of C0 time; at 3700 MHz,
   3,699,999 is below and 3,700,000 qualifies): **too idle**. The floor
   comes from Codex's replay (section 1).
4. Otherwise `clock_i = reference × ΔAPERF_i / ΔMPERF_i`, rounded as in
   section 2.

### 3.4 Fallback, all or nothing per sample (#283, #285)

- **Summary fields** (Speed, P/E speeds, Busiest's clock, Highest, mean)
  use one source per sample. They use sysfs for the whole sample when any
  busy measured CPU's interval is *failed*, or when no busy measured CPU
  has an interval clock (all too idle or idle: "too little activity for
  precise clocks"). Then the tooltip uses the sysfs text and drops the
  APERF/MPERF sentence.
- **Per-core cells** (user, 2026-12-15): an interval clock where valid;
  otherwise the latest sysfs reading in the normal style, with a cell
  tooltip naming why: "too idle for an interval clock" (too idle or idle),
  "precise clock unavailable this interval" (failed or reseeding); "—"
  when sysfs has no reading either. These substitutions never feed the
  summary.
- The tooltip reports coverage ("precise for 22 of 24 CPUs") and refreshes
  when the source or reason changes, even at identical MHz
  (`cpupage.cpp` 1397–1404, 1463–1481). A seed keeps or clears the whole
  speed snapshot together, never part of it.
- **Reasons**, in priority order (the first that applies is shown):

| # | Cause | Detected by | Reason |
| --- | --- | --- | --- |
| 1 | No `msr` PMU, or no `aperf`/`mperf` file | sysfs | "not supported on this CPU" |
| 2 | Reference unknown or inconsistent | 3.2 | "reference clock unknown" |
| 3 | Permission | `EACCES` / `EPERM` | "needs hardware counter access" (Preferences) |
| 4 | Malformed or rejected event | `ENOENT` / `EINVAL` / `EOPNOTSUPP` | "not supported on this CPU" |
| 5 | Too many open files | `EMFILE` / `ENFILE` | "too many open files" |
| 6 | CPU went away during open | `ENODEV` | this is the visit's one retry (3.7); a second `ENODEV` shows "a CPU went offline" until the next topology change or visit |
| 7 | Other open errors | errno | "could not open counters (errno text)" |
| 8 | No baseline yet | entry, cadence change, resume, gap, suspend, stat failure, CPU online, retired descriptor | "starting" (one interval) |
| 9 | Failed interval on a busy CPU | 3.3 | "counter read failed" |
| 10 | No busy CPU with an interval clock | 3.3 | "too little activity for precise clocks" |

The **collector** never asks for privileges (#304): no `setcap`, no
helper, no sysctl change. The only way the app changes access is the
user's click in Preferences (decision 38), which itself waits for this
step.

### 3.5 What uses the interval clocks

- The summary fields in 3.4, and per-core cells as in 3.4.
- The CPU history graph doesn't plot clocks, so background recording on
  other pages never needs counters.

### 3.6 Tooltip text in precise mode

"Average clock of each CPU while it was busy over the last interval
(APERF/MPERF), weighted by its busy time." Plus "Precise clocks for n of m
CPUs" or "Precise clocks unavailable: <reason>; showing the latest clock
readings."

### 3.7 Lifetime (#285)

- **Wanted** = setting on, CPU page shown, sampling, and the CPU page not
  Paused. The GUI computes it and sends an explicit **stop-counters**
  request to the worker whenever it becomes false: leaving the page,
  Paused, hide, minimize, not exposed, setting off, Preferences change.
  That request is queued **outside** the hidden early return and is not
  tied to the cancelable sample token (`aboutwindow.cpp` 2425–2444,
  2948–2958), and the worker handles requests in order, so a stop always
  runs before a quick restart. Today hiding stops dispatch and GPU-only or
  temperature-only tasks bypass the CPU path (`aboutwindow.cpp`
  2392–2468, 2948–3068); without this request groups would stay open
  behind a hidden window.
- The worker closes groups only after any read in flight, closes partly
  opened sets on failure, and tags every result with a generation number;
  results from an older generation are dropped.
- Background CPU history behind a paused page (decision 36) keeps running
  without counters.
- **Seeds:** all groups are re-baselined together on entry, cadence change,
  resume, stat failure, gap and suspend (same `gap` test as `readUsage()`).
- **Hotplug:** the kernel tears down a CPU's events when it goes offline
  ([teardown](https://github.com/torvalds/linux/blob/v7.3/kernel/events/core.c#L15217-L15237)),
  and the descriptor then reports hang-up instead of counting
  ([HUP and read](https://github.com/torvalds/linux/blob/v7.3/kernel/events/core.c#L6234-L6313)).
  Two identical online sets in `/proc/stat` can hide an offline/online
  cycle, so each sweep also checks every descriptor (a zero-timeout `poll`
  for `POLLHUP`, or the read result); a retired descriptor makes that
  interval failed, and the group is reopened with a fresh seed. A changed
  online set does the same.
- **Retries:** at most one reopen per page visit, Preferences change or
  topology change after a failure (an `ENODEV` during open uses that one
  retry, 3.4 row 6), so a denied open doesn't repeat every interval.
- After a Preferences change, the request in `docs/PLAN-PREFERENCES.md` 4.4
  closes everything first and rechecks access with fresh descriptors.
- Tests: rapid leave and return, Pause on and off, hide with no next task,
  a stale completion after hide, permission granted and withdrawn while
  open, hotplug cycles with unchanged online masks, repeated `ENODEV`,
  generations, decision 36 history kept.

### 3.8 Turning it on

The remembered Precise clocks checkbox in Preferences
(`docs/PLAN-PREFERENCES.md` section 5), added together with this step. Its
note carries the cost ("Uses a bit more CPU") and the current reason from
3.4.

### 3.9 Measurements (#286)

Release builds only, each step measured on its own before and after:

- **Steps 1 and 2:** worker CPU and wall per sample and allocations (the
  extra per-group pass), sample-to-screen latency, Total and Per core
  formatting, tooltip hover, resize, page switches, process and thread
  CPU and settled RSS/PSS; at 2 s and 0.5 s, idle and under load.
- **Step 3**, in four modes (setting off, access denied, working, failing
  reads), at 2 s and 0.5 s, idle and under load: worker CPU and wall,
  open/seed/close time and repeated visits, leftover descriptors after
  leave/hide (must be zero), no counter work while hidden or on other
  pages, process and thread CPU, settled RSS/PSS, allocations,
  sample-to-screen latency, formatting, hover and resize in each mode,
  including the extra sysfs reads for per-core substitutions.
- **Cross-CPU calls and power:** per-CPU `CAL` deltas from
  `/proc/interrupts`, with repeated, interleaved, equal-length control
  windows (CAL counts unrelated calls too; Codex's background control:
  +278 to +594 per 2 s summed); idle residency where readable; package
  energy deltas timed independently, with the same observer cost in both
  arms. Report spread and what can't be attributed.
- **Accuracy:** compare per-CPU interval clocks with aligned per-CPU
  turbostat Bzy_MHz, and reconstruct Speed with the app's own ticks; never
  use turbostat's machine-wide figure as Speed. Before the first
  calculation change, build an **offline replay** of the saved probe data
  (`build/clock-review-278/pmu/`, Codex reproduced every Speed from it), so
  step 1 is checked against it without counter access. A fresh live
  reference needs hardware-counter access (the user's machine is at 2) and
  is part of step 3's validation, not a prerequisite for steps 1–2.

The user accepts the measured cost before commit (AGENTS.md, Regressions).

## 4. P and E speeds (step 2)

### 4.1 Data

On a hybrid system, using the exact split rule `readUsage()` uses
(`hybrid && online > 0 && plainOnline == 0`, also visible as `pCapacity`),
run the section 2 states and formula per core type: `pSpeed` over P-CPUs,
`eSpeed` over E-CPUs, plus the combined Speed over all. Works with sysfs
and precise clocks alike. When the split doesn't apply (non-hybrid, a
Plain CPU present, nothing online), no P/E values are shown.

`CpuSnapshot` gains per-group speed and state; the display snapshot copies
them. The collector accumulates all three in one pass after reading clocks.
See `PERFORMANCE.md` for the step 2 comparison (§3.9).

### 4.2 Layout (decided by the user, 2026-12-15)

Codex drew A, B and C in `build/pe-mockups/` (stock light and dark, default
and narrow width). The user chose **B with full-size values**, but not B as
drawn: there the P and E rows stacked under Speed in the right column and
left an empty gap under Usage. **The chosen grid puts P and E side by side
on their own row:**

```
Usage          Speed
29.0%          4.82 GHz
P speed        E speed
5.21 GHz       4.60 GHz
Temperature    Power
41 °C          18.3 W
```

- Same caption and value style as the other Details cells; the right
  column (Cores, Threads, …) unchanged.
- **Non-hybrid CPUs** (or whenever the P/E split doesn't apply, §4.1): the
  P/E row is not there at all, and Temperature/Power move up directly under
  Usage/Speed, exactly as today.
- **One core type without a reading:** both cells stay, that one shows
  "Unavailable" (or "—" per the §2 states), so the row never shifts.
- **Temperature and Power hiding** works on the bottom row as today and as
  `docs/PLAN-PREFERENCES.md` §4.5 plans: if only one of them is shown it
  takes the left cell; if neither, the bottom row is gone.
- Each P/E value has its own tooltip with the same §2 wording for that
  group. Busiest and Highest in the Speed tooltip get the core type
  ("CPU 4, P-core").
- Checks when built: hybrid and non-hybrid, each Temperature/Power
  combination, one type unavailable, Per core view, default and narrowest
  width, scale 1 and 1.5, stock light and dark; the user sees it on their
  desktop before commit.

## 5. Reference projects

Checked by Codex (2026-12-15): htop 3.5.3
([LinuxMachine.c](https://github.com/htop-dev/htop/blob/3.5.3/linux/LinuxMachine.c#L606-L630))
and btop ([56c14a4](https://github.com/aristocratos/btop/blob/56c14a4f9c39a667cdfaaa76707a098e3569f885/src/linux/btop_collect.cpp#L372))
read `scaling_cur_freq`. turbostat v7.3 is the APERF/MPERF reference (3.2).
Before step 3, also pin Mission Center and KDE System Monitor.

## 6. Order of work

1. **Offline replay harness** (3.9 Accuracy) from the saved probe data, so
   step 1 is checked against it.
2. **Step 1, fixes (#278–#281)**, data + ui. Small, no new reads.
3. **Step 2, P and E speeds:** mockups done, layout chosen (§4.2). Built
   together with the Power row hiding (Preferences §4.5), so the Details
   grid changes once (user, 2026-12-15;
   `docs/HANDOFF-PE-ROW-AND-POWER-HIDING.md`).
4. **Step 3, precise mode: waits (user, 2026-12-15).** The design stays
   here; when the user picks it up: after the Preferences "privileges
   changed" request (`docs/PLAN-PREFERENCES.md` 9, step 1) and together
   with the config file and hardware-counters row that wait for it
   (`docs/PLAN-PREFERENCES.md` 9, "Later"): the
   data layer behind `ClockCounters` with fixtures, the lifetime messages,
   the checkbox and tooltips, then the 3.9 measurements and the user's cost
   review.

Flow: Codex audited this plan twice; the second revision answers the
re-audit; then Codex builds each step and another agent audits it.

## 7. Open questions for the user

1. ~~Build precise mode now?~~ **Answered 2026-12-15: wait.** Steps 1 and
   2 go ahead; step 3 stays planned. (Counter access, kept apart per #304:
   *temporary* `sysctl` by hand, gone at restart; *persistent* through the
   Preferences switch; *capabilities* (`CAP_PERFMON`), never offered.)
2. ~~Remember Precise Clocks across launches~~ **Answered 2026-12-14: yes,
   as a checkbox in Preferences.**
3. ~~P/E layout~~ **Answered 2026-12-15: B, with P and E side by side on
   their own row (§4.2).**
4. ~~Idle per-core cells~~ **Answered 2026-12-15: latest sysfs reading
   (3.4).**

## 8. Known limits

- CPUs without CPUID 0x16 base (all AMD): precise mode unavailable until an
  AMD owner can validate a TSC-based reference.
- Arm and VMs: no `msr` PMU; sysfs as today (AGENTS.md Target).
- Precise clocks need more permission than the default kernel gives; most
  users will see the fallback.
