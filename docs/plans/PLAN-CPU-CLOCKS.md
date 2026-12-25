# Plan: CPU clocks (precise mode, P and E speeds, #278–#281)

Written 2026-12-14 by Claude Code (Claude Opus 5.5) at the user's request.
Audited by Codex twice on 2026-12-15 (`AUDIT.md` #282–#286, #304, #310).
**Second revision 2026-12-15 by Claude Code for the re-audit (verified).
Step 1 landed in `d654b21`, step 2 in `bc51ff3`.** **Third revision
2026-12-17 by Claude Code:** step 3 (precise mode) starts now (user);
§3.3 adds the per-CPU restart rule (#283), §3.6 is conditional, §3.7
detects a lost group member by its read (#285), §6 and §7 updated.
Audited by Gemini and Codex (#283, #285, #306, #352, #353, #356).
**Fourth revision 2026-12-17 by Claude Code:** one summary rule (any busy
CPU without an interval clock means sysfs), separate summary and cell
inputs, seed retention of source and coverage, three kinds of bad
endpoint with one strike counter, per-CPU `ENODEV` retry, a minute access
recheck both ways (#306), the stop request on the existing task gate,
CPUID checked on every online CPU from a probe thread, transient sysfs
errors not latched (#356), and agent vs user measurements. Re-audited by
Codex (#352, #356 fixed in plan; #357 new). **Fifth revision 2026-12-17
by Claude Code:** a failed reference check is global (#357), a precise
summary needs positive busy ticks, idle-group texts by cause, strike
accounting, the denied-branch recheck kept eligible on resource errors,
and stop-request serving points (#283, #285, #306, #352).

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

`src/cpu/cpudata.cpp` `calculateSpeed()` / `readClocks()`, `src/cpu/cpupage.cpp` Speed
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
type entirely offline (`src/cpu/cpudata.cpp` `readUsage()` and `calculateSpeed()`, `src/cpu/cpupage.cpp` `applyReadings()`).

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
  (`src/cpu/cpudata.cpp` `readClocks()`, the rounding cases in `tests/cpudata-test.cpp`). Precise interval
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
  `/proc/stat`, where `readClocks()` runs now (`CpuCollector::Data::sample()`), and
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
   nonzero, the same on **every online CPU the sampler uses** (checked on
   each, #352). The check runs once per visit on a short-lived probe
   thread that pins itself to each CPU in turn, so the worker pool's own
   affinity is never changed. A CPU the probe can't run on (a cgroup
   `cpuset` or affinity restriction gives `EINVAL`) means the reference
   can't be verified: precise mode is unavailable ("reference clock
   unknown"), not checked on a subset. A CPU that comes online later is
   checked before its interval clocks are used; until then it counts as
   restarting (3.3). turbostat v7.3's first
   choice ([CPUID](https://github.com/torvalds/linux/blob/v7.3/tools/power/x86/turbostat/turbostat.c#L9283-L9300),
   [formulas](https://github.com/torvalds/linux/blob/v7.3/tools/power/x86/turbostat/turbostat.c#L3465-L3469)).
   Verified here: max leaf 0x23, EAX 0xe74 = 3700 MHz on all 24 CPUs.
2. **No TSC path for now.** Without CPUID 0x16 (all AMD CPUs), precise mode
   is unavailable with "reference clock unknown". A TSC-based reference
   would need evidence that the TSC is constant and runs at MPERF's rate on
   every package, which can't be shown without AMD hardware; it comes back
   only with an AMD owner's validation (`docs/plans/PLAN-AMD-CPU-POWER.md` 12).
3. No privileged MSR fallback; where turbostat would suppress Bzy_MHz
   ([L10534](https://github.com/torvalds/linux/blob/v7.3/tools/power/x86/turbostat/turbostat.c#L10534-L10541)),
   precise mode is unavailable.

**Sanity check, a rejection test only:** a CPU whose ΔMPERF rate exceeds
1.01 × reference while running marks the reference inconsistent and turns
precise mode off. **This is always global (fifth revision, #357):** every
interval reading of that sample is discarded, the whole sample uses
sysfs, the groups are closed, and the reason is "reference clock
unknown" (row 2) until the set of online CPUs changes or the app
restarts (since Preferences §3b, 2026-12-19, #371: a page visit no longer
clears it, because Precise clocks is greyed meanwhile). It is never treated
as one CPU's bad ratio. At exactly 1.01 × reference the check passes;
just above, it fails. It catches a reference that is too low, not one that is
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

**Restarting CPUs (#283).** A CPU whose endpoint this sample is a seed
(right after a bad endpoint, a reopen, coming online or a retired group)
has no interval clock this sample: it is **restarting**. That is
different from the whole-sample seed of §2 row 1 (entry, cadence change,
resume, gap), which keeps the whole previous speed snapshot. A
restarting CPU never makes the sample a seed for the others.

### 3.4 Fallback, all or nothing per sample (#283, #285)

- **Summary fields** (Speed, P/E speeds, Busiest's clock, Highest, mean)
  use **one source per sample** (fourth revision, #283; decision 37's
  weights). The sample's summary is precise only when the combined busy
  ticks are **positive** and **every busy measured CPU**, in every group,
  has an interval clock (fifth revision: with no busy ticks at all the
  sample is sysfs, reason 11, and §2's idle rows apply as today; §2 row 1
  still covers unmeasured groups). Otherwise all
  summaries of that sample use sysfs: a busy CPU that is failed,
  restarting, idle or too idle (busy ticks but ΔMPERF below the floor)
  never just drops out of a precise summary. CPUs with no busy ticks
  never force a fallback, so an idle core type that is restarting
  doesn't change the others.
- **Groups in a precise sample** (fifth revision, #283): a group with
  busy CPUs shows the busy-weighted interval clock. A group with no busy
  CPU shows:
  - the **plain mean** (not weighted) of its CPUs' interval clocks where
    any exist, as §2 row 5 ("mean of reported clocks");
  - otherwise "—", and the group tooltip names the cause: "too little
    activity for precise clocks" when its CPUs were idle or too idle,
    "precise clocks restarting on these cores" or "counter read failed
    on these cores" when they restarted or failed. Never §2 row 6's
    "Unavailable (no clock readings)" for these.
  Every group tooltip keeps its own state explanation and appends its
  coverage (3.6).
- **Separate inputs (Codex, #283).** The summary is computed from its
  sample source only: in a precise sample from interval clocks (sysfs
  readings never enter its means, Busiest or Highest); in a sysfs sample
  from the latest sysfs readings of all CPUs (interval clocks never
  enter). The cells are computed separately (below). Example, equal busy
  ticks: A precise 5000 / sysfs 1000, B failed / sysfs 2000 → sysfs
  summary, Speed 1500, Highest 2000; cells A 5000, B 2000.
- **Per-core cells** (user, 2026-12-15): an interval clock where valid;
  otherwise the latest sysfs reading in the normal style, with a cell
  tooltip naming why: "too idle for an interval clock" (too idle or idle),
  "precise clock unavailable this interval" (failed or restarting); "—"
  when sysfs has no reading either. These substitutions never feed the
  summary. Cell notes about precise clocks appear only while counters are
  open; when the open failed (denied, unsupported) the cells are plain
  sysfs and only the summary tooltip gives the reason. The cell values
  for Per core are computed in **every** sample, also while Total is
  shown, so a switch to Per core while paused shows the frozen sample
  consistently (Codex: `changeCpuView()` uses cached readings at once).
  No sysfs clock reads are skipped in precise mode for now; skipping them
  is a later optimization, measured separately.
- The tooltip reports coverage ("precise for 22 of 24 CPUs") and refreshes
  when the source, reason or coverage changes, even at identical MHz
  (`src/cpu/cpupage.cpp` `speedTipChanged()`, `applyReadings()`).
- **Seeds and retention (Codex, #283):** the speed snapshot carries its
  values **with** its source, reason and coverage, and a seed keeps or
  clears all of them together, never part. A retained precise reading is
  never relabelled as fresh sysfs (for example after Turn Off). The
  existing rule decides retention: kept only for an immediate refresh
  when the last usable history point had speed (`src/app/aboutwindow.cpp`
  `updateCpuPage()`, `src/cpu/cpupage.cpp` `setSampleView()`); a regular tick
  with invalid usage (gap, failed stat) clears it. The current access
  state (Preferences, 3.8) is published separately from a retained
  tooltip.
- **Reasons**, in priority order (the first that applies is shown):

| # | Cause | Detected by | Reason |
| --- | --- | --- | --- |
| 1 | No `msr` PMU, or no `aperf`/`mperf` file | sysfs | "not supported on this CPU" |
| 2 | Reference unknown or inconsistent | 3.2 | "reference clock unknown" |
| 3 | Permission | `EACCES` / `EPERM` | "needs hardware counter access" (Preferences) |
| 3a | Live `perf_event_paranoid` unreadable and no capability, nothing opened (Preferences §3b) | failed read | "can't check hardware counter access" |
| 3b | Refused twice although the live value allows it (Preferences §3b) | `EACCES` / `EPERM` with a fresh live read | "this system refused hardware counters" |
| 4 | Malformed event or rejected event open (#374, see §3.7) | `ENOENT` / `EINVAL` / `EOPNOTSUPP` | "not supported on this CPU" |
| 5 | Too many open files | `EMFILE` / `ENFILE` | "too many open files" |
| 6 | CPU went away during open | `ENODEV` | this is the visit's one retry (3.7); a second `ENODEV` shows "a CPU went offline" until the next topology change or visit |
| 7 | Other open errors | errno | "could not open counters (errno text)" |
| 8 | No baseline yet | entry, cadence change, resume, gap, suspend, stat failure; or busy measured CPUs restarting (3.3) | "starting" (one interval); with restarting CPUs, "restarting counters on 1 CPU" / "on n CPUs", n counting busy restarting CPUs only |
| 9 | Failed interval on a busy CPU | 3.3 | "counter read failed" |
| 10 | Some busy CPUs too idle or idle, others precise | 3.3 | "too little activity on 1 busy CPU" / "on n busy CPUs" |
| 11 | No busy CPU with an interval clock | 3.3 | "too little activity for precise clocks" |

The **collector** never asks for privileges (#304): no `setcap`, no
helper, no sysctl change. The only way the app changes access is the
user's click in Preferences (decision 38), which itself waits for this
step.

### 3.5 What uses the interval clocks

- The summary fields in 3.4, and per-core cells as in 3.4.
- The CPU history graph doesn't plot clocks, so background recording on
  other pages never needs counters.

### 3.6 Tooltip text in precise mode (#283)

Exactly one of two texts, chosen by the summary's source for that sample:

- **Precise summary:** "Average clock of each CPU while it was busy over
  the last interval (APERF/MPERF), weighted by its busy time." Then
  "Precise clocks for n of m CPUs" (idle and too-idle CPUs count in m,
  not in n).
- **sysfs summary with Precise clocks on:** the §2 sysfs text, then
  "Precise clocks unavailable: <reason>; showing the latest clock
  readings."

P speed and E speed tooltips use the same two texts with their own
coverage ("Precise clocks for n of m P-cores"); the source is the
sample's, the same for all three. The fallback line is added whenever
Precise clocks is on and the sample's summary is sysfs, whatever the
group's state (busy, idle, "—" or "Unavailable"). The tooltip refreshes
when the source, the reason or the coverage changes, even at identical
MHz.

### 3.7 Lifetime (#285)

- **Wanted** = setting on, CPU page shown, sampling, and the CPU page not
  Paused. The GUI computes it; whenever it becomes false (leaving the
  page, Paused, hide, minimize, not exposed, setting off, Preferences
  change) it sets a **stop-counters** request.
- **How the stop runs (fourth revision, #352):** there is no separate
  worker queue today; `AboutWindow` runs one `QtConcurrent` task at a time
  behind `m_refreshActive`. The stop is a pending flag served through that
  same gate as its own task kind: it runs **before** any other pending
  task, is dispatched even when not recording, hidden or paused (ahead of
  the `!recording()` and stop-token early returns in `updateSampling()`
  and `collect()`), is never cancelled, does nothing when there is no
  collector, and touches no graph or history. A quick restart therefore
  always follows the stop, and no second task ever runs alongside it.
  It is served immediately when no task is running, and first in
  `drainSamples()` after a running task completes; the paths that start
  tasks without going through the timer (`restartSampling()`'s direct
  `refresh()`, the hidden return in `updateSampling()`, the stop-token
  check in `collect()`) check the pending stop first. Its completion is a
  no-op before ordinary `applyResult()` handling. A privilege reset sends
  stop then seed, even when wanted stays true.
- The worker closes groups only after any read in flight, closes partly
  opened sets on failure, and tags every result with a generation number;
  results from an older generation are dropped.
- Background CPU history behind a paused page (decision 36) keeps running
  without counters.
- **Seeds:** all groups are re-baselined together on entry, cadence change,
  resume, stat failure, gap and suspend (same `gap` test as `readUsage()`).
- **Three kinds of bad endpoint (fourth revision, #285):**
  1. **Broken group:** a read error, a size other than 40 bytes or `nr`
     other than 2 (after CPU teardown detached the member: Codex saw 32
     bytes, count one). The group is closed and reopened at the next
     sample; that read seeds it (restarting).
  2. **Broken time:** Δtime_enabled ≠ Δtime_running, Δtime_enabled ≤ 0,
     or a counter going backwards. This needs a pair, so it shows on the
     interval; the group is closed and reopened like (1).
  3. **Bad ratio with good time:** exactly one of ΔAPERF/ΔMPERF zero
     (with a trusted reference). The interval is failed, the group stays
     open, and this end is the next interval's baseline. A rate above
     1.01 × reference is not this case: it is the global rejection of 3.2
     (#357).
  `POLLHUP` is never used (a healthy unmapped group always reports it).
  Two identical online sets in `/proc/stat` can't hide an offline/online
  cycle, because a detached group shows up as (1) or (2). A changed online
  set closes and reopens the groups of CPUs that changed.
- **Per-CPU strikes (fifth revision, #285):** one strike per **failed
  recovery**, charged once: a bad endpoint of kind (1) or (2), or a
  reopen that fails (including a leader that opened without its member,
  which is closed at once). A reopen that succeeds and seeds adds
  nothing. The count resets only on a **non-failed interval** (valid,
  idle or too idle), never on a seed and never on a skipped sample. At
  most one reopen attempt per CPU per sample. At three strikes no further
  reopen is attempted until the next visit, topology change or
  Preferences change; an already open group stays open and its next
  interval can still clear the count. The CPU stays sysfs-only meanwhile
  with "counter read failed" (and if busy, the summary falls back).
  Tests: fail → seed → stall repeated, two failed opens then a successful
  seed and a valid interval (count cleared), a member failing to open.
- **`ENODEV` on a per-CPU reopen:** the CPU was offline at that moment,
  even if both `/proc/stat` masks around it show it online. One retry on
  a later sample where it's online and usage is valid; a second `ENODEV`
  latches it until the next visit, topology change or Preferences change.
- **`EACCES` / `EPERM` on any reopen:** access was withdrawn: close the
  whole set, reason 3, and leave it to the minute recheck below.
- **Partial pairs:** a leader that opened without its member is closed at
  once; no half group is ever kept.
- **Paired baselines (Codex):** a sample's usage baseline and its perf
  endpoints are committed together; a sample cancelled after either was
  read commits neither. `readUsage()` doesn't move ahead of cancellable
  work if that would consume a baseline for a discarded sample.
- **Minute access recheck, both ways (#306 for perf):** while wanted,
  once per minute of boot time (not per tick, never while not wanted):
  - groups held: open and close one `aperf` event on one online CPU. Denied
    → retire the whole set, reason 3. Resource errors (`EMFILE`,
    `ENFILE`, `ENOMEM`) are inconclusive: nothing changes.
  - groups not held because the last open was denied **or** hit a
    resource error (even after the whole-open retry ran out): try the
    complete set once and seed it on success. Eligibility for this is a
    flag of its own, kept independent of the reason shown, so a resource
    error (`EMFILE`, `ENFILE`, `ENOMEM`) in the minute open is
    inconclusive and the next minute tries again; any partial set is
    closed. `ENODEV` on the probe CPU without a mask change is
    inconclusive too; the next minute probes another online CPU.
  **Since Preferences §3b (user, 2026-12-18; fifteenth revision):** a
  session reads the live value before its first open, and opens only
  while counters are *available* (§3b there). While not available, the
  minute check only reads the live value and opens nothing; reason 3 is
  then shown for policy denial without an open attempt. Other causes keep
  their own §3.4 reasons. An inconclusive reference check retries at
  the minute boundary before any event is opened. Every `EACCES` or `EPERM` is
  followed by a fresh live read before it counts as a refusal. What was
  refused or rejected outlives the session and belongs to `AboutWindow`.
  The kernel checks `perf_event_paranoid` at open, and reads have their
  own security hook, so a probe can't prove every member would still
  open; the next broken group is handled by the rules above. Details in
  Preferences says that Turn Off restores the policy for new opens, and
  other programs' existing handles may keep working.
- **Descriptor pressure (#356):** perf groups are optional, sysfs clocks
  are the fallback. A sysfs clock read failing with `EMFILE`, `ENFILE` or
  `ENOMEM` is **not** latched as blocked (today `SampleFile` latches any
  failure, cleared only on offline → online): it stays a transient error,
  retried once on the next sample. If a fallback sysfs open fails with
  `EMFILE`/`ENFILE` while perf groups are held, the groups are released
  first (reason 5, "too many open files") and the sysfs read is retried in
  the same sample. Real absences (`ENOENT`) still latch, so nothing spins
  on missing sensors. A detected hidden hotplug also refreshes that CPU's
  sysfs clock handle.
- **Rejected event after discovery (#374):** on a row 4 failure opening
  a leader or member, even on a per-CPU reopen, retire the set. Use the
  one whole-set retry below if still available. While pending show row 4.
  If exhausted, report event rejection to AboutWindow (Preferences §3b).
  No minute opens, including after a policy change or page visit. A
  changed online CPU set or app restart clears this rejection and permits
  discovery and seeding again. A successful retry needs no further action.
  A metadata parse error is a discovery result, not an event rejection.
- **Retries of the whole open:** at most one reopen of the whole set per
  page visit, Preferences change or topology change after an open failure
  (an `ENODEV` during the first open uses that one retry, 3.4 row 6), so a
  denied open doesn't repeat every interval. Separate from the per-CPU
  strikes and from the minute recheck above.
- After a Preferences change, the request in `docs/plans/PLAN-PREFERENCES.md` 4.4
  closes everything first and rechecks access with fresh descriptors.
- Tests: rapid leave and return, Pause on and off, hide with no next task,
  a stale completion after hide, permission granted and withdrawn while
  open, hotplug cycles with unchanged online masks (a 32-byte read with
  count one, non-advancing time), repeated `ENODEV`, the three-strike
  budget, generations, decision 36 history kept; and #283's sequence: CPU
  A fails while idle, then is busy on its restart seed while busy B has a
  good ratio (summary sysfs, reason "restarting counters on 1 CPU"), a
  whole core type restarting, EOF, a bad count, cancellation, and an
  unchanged MHz on a source change refreshing the tooltip. Fourth
  revision additions: Codex's mixed case (A busy with ΔMPERF 3,699,999,
  B busy and valid: sysfs, reason 10), Codex's separate-inputs example
  (Speed 1500, Highest 2000, cells 5000 and 2000), an idle restarting
  type with the other type precise, an all-too-idle E group in a precise
  sample ("—", not "Unavailable"), each kind of bad endpoint and the
  strike reset, `ENODEV` while both masks say online, `EACCES` on a reopen,
  the minute recheck both ways, the stop running hidden and paused ahead
  of other tasks, EMFILE on the fallback with groups held, a quick return
  with and without a background point, a failed stat then a baseline.

### 3.8 Turning it on

The remembered Precise clocks checkbox in Preferences
(`docs/plans/PLAN-PREFERENCES.md` section 5), added together with this step. Its
note carries the cost ("Uses a bit more CPU") and the current reason from
3.4.

### 3.9 Measurements (#286)

Release builds only, each step measured on its own before and after.
**Who measures what (fourth revision, #352):** agents never change
`perf_event_paranoid`, so the **agent** measures everything that needs
no counter access: setting off, access denied, and working or failing
reads through a fake `ClockCounters` and the existing offline replay
(`tests/fixtures/clock-replay/`, extended with calibrated deltas,
synthetic broken endpoints and 0.5 s cases), plus descriptor counts with
both sources open (real fd counts), stop latency and contention. The
**user** runs the
live parts with a benchmark command the build adds (`tools/`): real
24-CPU working mode, `CAL` deltas, idle residency, package energy and
aligned per-CPU turbostat checks, with counters turned on in Preferences
for that run.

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
  (now in `tests/fixtures/clock-replay/`), so step 1 is checked against it
  without counter access. A fresh live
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
  `docs/plans/PLAN-PREFERENCES.md` §4.5 plans: if only one of them is shown it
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
Pinned 2026-12-17 (Gemini, verified by Codex): **Mission Center**
[`d209a06f`](https://gitlab.com/mission-center-devs/mission-center/-/blob/d209a06f9fde115a471b25c1bd726a99b42ad875/src/performance_page/cpu.rs#L676-L691)
with Magpie
[`a79a49ea`](https://gitlab.com/mission-center-devs/gng/-/blob/a79a49eaf88ad6faebdc381b56c584bcb97c1d63/platform-linux/src/cpu/cpufreq.rs#L55-L167)
shows the maximum `scaling_cur_freq` over policies (then `/proc/cpuinfo`,
then BogoMIPS); **KDE ksystemstats**
[`020fec1e`](https://invent.kde.org/plasma/ksystemstats/-/blob/020fec1e339636c58c677187ccf03f87977b3a8e/plugins/cpu/linuxcpu.cpp#L75-L86)
reads `cpuinfo_cur_freq` or `scaling_cur_freq` per CPU in whole MHz and
aggregates min, max and an unweighted mean. Neither weights by busy time
or uses APERF/MPERF; turbostat stays the only reference for that.

## 6. Order of work

1. **Offline replay harness** (3.9 Accuracy) from the saved probe data, so
   step 1 is checked against it.
2. **Step 1, fixes (#278–#281)**, data + ui. Small, no new reads.
3. **Step 2, P and E speeds:** mockups done, layout chosen (§4.2). Built
   together with the Power row hiding (Preferences §4.5), so the Details
   grid changes once (user, 2026-12-15;
   `docs/handoffs/HANDOFF-PE-ROW-AND-POWER-HIDING.md`).
4. **Step 3, precise mode: now (user, 2026-12-17).** Together with the
   Preferences config file (§5), the Precise clocks checkbox and the
   hardware-counters switch (`docs/plans/PLAN-PREFERENCES.md` §4.1, tenth
   revision: until restart; now the twelfth). Order after the final check:
   the data layer behind
   `ClockCounters` with fixtures and the offline replay, the lifetime and
   reopen rules, the helper's two counter actions, then the window side
   (checkbox, counters row, tooltips, per-core cells), the 3.9
   measurements, and the user's real try and cost review.

Flow: Codex audited this plan twice; the second revision answers the
re-audit; then Codex builds each step and another agent audits it.

## 7. Open questions for the user

1. ~~Build precise mode now?~~ **Answered 2026-12-15: wait; 2026-12-17:
   now, with the counters switch lasting until restart.** Steps 1 and 2
   are built. (Counter access, kept apart per #304:
   *temporary* `sysctl` by hand, gone at restart; the Preferences switch,
   also until restart (2026-12-17); *capabilities* (`CAP_PERFMON`), never
   offered.)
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
