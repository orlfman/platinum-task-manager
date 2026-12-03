# Hand-off: CPU page step 3, the data layer

Written 2026-12-03 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request. Build **step 3 only** of `docs/PLAN-CPU-TAB.md`, then
stop and hand back to the user. Steps 4–5 come later.

Steps 1 and 2 are committed (`81180ae`) and installed: the rail, and the
CPU page's layout fed by `CpuPageView` (empty in the app, fake values in
`ptm-cpu-mockup`). The design is decided (PLAN decisions 12–22, `AUDIT.md`
#44–#64 closed). Don't change what the user sees or how the app behaves;
if something can't work as written, stop and ask.

## Read first

1. `AGENTS.md`, all of it, especially **Performance rules** ("Cheap
   reads", "No surprises from hardware", "Nothing on the GUI thread that
   touches the filesystem") and **Accuracy rules** (counter rollback, CPUs
   going offline, sources and units named).
2. `docs/PLAN-CPU-TAB.md` sections **2** (data sources), **3** (sampling),
   **1.3** (what Usage, Speed, Temperature, Power mean), **1.3.1** (P/E
   split), **1.3.2** (package power), **1.4** (per-core values, sibling
   order), and **4** (step 3 and its fixture list).
3. `AUDIT.md` #44, #46, #47: most traps below come from there.
4. `cpupage.h`: `CpuPageView`, what step 4 will fill from your snapshot.
5. `systemdata.{h,cpp}`: `SystemPaths`, `readCpu()` (`:324`, the topology
   part of `readMachineInfo()`), `parseCpuList` (`:190`), `readFileInto`
   (`:46`), `readFileCapped` (`:84`),
   `MemoryCollector::readSystemCpu()` (`:1832`) and `parseSystemCpu()`
   (`:1069`), and how fixture roots work in `tests/systemdata-test.cpp`.

## What step 3 is

The plan's words: "topology in `MachineInfo`, a CPU snapshot, `/proc/stat`
sizing, hotplug, RAPL discovery and baselines, multi-package coretemp",
tested against fixtures.

**Data layer only.** Nothing in `aboutwindow.*` or `cpupage.*` changes,
the sampler doesn't call the new collector yet, and the Applications page
samples exactly as today. Step 4 wires it in (page-tagged samples, one
`/proc/stat` read shared with Applications, ring buffers, pausing). Build
the pieces so step 4 only has to call them.

## What to build

### Topology in `MachineInfo` (read once, on the worker)

Extend `readCpu()` in `readMachineInfo()` (it already validates siblings and the Intel
P/E masks for the counts) to keep **per-CPU** entries for every present
CPU: CPU number, online, package ID (`topology/physical_package_id`),
core ID (`topology/core_id`), type P / E / plain (only from the verified
Intel masks, as today), sibling index within its core
(`core_cpus_list` order), favored (from the existing `FavoredCpuInfo`),
`cpuinfo_max_freq` and `base_frequency` (kHz, absent when missing). Plus
the group summaries the page shows: max clock per group (favored P,
other P, E), base clocks. Keep the existing fields and their behavior;
`tests/systemdata-test.cpp` must still pass unchanged.

### `cpudata.{h,cpp}`: snapshot and collector

New files in the `data` area (add to every target that links
`about-system-data`, and to `AGENTS.md` → Layout):

- **`parseProcStat()`**: a pure function over the bytes of `/proc/stat`:
  the aggregate `cpu` line (same 8 fields and busy definition as
  `parseSystemCpu()`: busy excludes idle and iowait) and every `cpuN`
  line, by CPU number. Stops at the first line that isn't `cpu…`. No
  per-line allocation; output into a reusable structure.
- **`/proc/stat` sizing (#47):** read into a reusable buffer, grow it when
  the last `cpu` line isn't complete, pread from 0 on the kept-open fd on
  the real root; on fixture roots open per read (tests replace files
  atomically). One 16 KB pread costs about what the 512-byte one does
  (Gemini, `AUDIT.md` #47); 128–256-CPU machines have 20–30+ KB files.
- **`CpuCollector`**: used only on the worker thread, like
  `MemoryCollector`; honors `std::stop_token`. Owns its fds and baselines.
  One call per sample with flags for what this sample needs:
  - **Usage** (regular ticks only, plan 3.1): per-CPU deltas against the
    collector's **own** `/proc/stat` baseline, separate from
    `MemoryCollector`'s (#44). A CPU whose counters went backwards, that
    is missing from either sample, or whose delta is zero total, is
    **invalid for this interval** and left out of every sum. Total, P and
    E come from the **same set of valid deltas**, each group's busy ticks
    divided by all valid CPUs' total ticks, so `P + E == Total` exactly
    (1.3.1). Also `pCapacity` = online P threads ÷ online threads, and a
    `breakBefore` flag when the interval is longer than about 1.5 × the
    nominal 2 s (pause, suspend), so the graph can break (1.3.1).
  - **Clocks:** `cpufreq/scaling_cur_freq` per online CPU (kHz → MHz), one
    kept-open fd each. **Speed** per 1.3: `Σ(busy_i × clock_i) / Σ busy_i`
    over CPUs that have both a valid delta and a clock; no busy CPU → the
    plain mean, flagged; no clock at all → "no clocks" (never divide by
    zero); no delta yet → no value. Also busiest CPU (ties → lower
    number), fastest CPU, plain mean. A Clocks-only sample (immediate
    sample, no delta) gives clocks without Speed.
  - **Core temperatures:** `coretemp` hwmons found by `name`, never by
    index; `Core <core_id>` labels keyed by `(package_id, core_id)`, with
    the package from that hwmon's `Package id <p>` label (#47). Only
    requested while Per core is shown (1.4). Whole °C from
    millidegrees.
  - **Package temperatures:** every `Package id <p>`; hottest for the
    page, all for the tooltip. No `Package id` sensor: hottest core,
    flagged.
  - **Power** per 1.3.2, exactly: discovery once (top-level
    `intel-rapl:<N>` zones named `package-*`, subzones skipped,
    `intel-rapl-mmio:*` only when no `intel-rapl` package zone exists);
    the sum over packages, or unavailable if any package fails that
    sample; rate = energy delta ÷ measured elapsed (steady clock); wrap
    via `max_energy_range_uj` only when that range is valid and larger
    than the previous reading, otherwise drop the sample and re-baseline;
    the first sample only sets a baseline ("—", distinct from
    unavailable); `resetPowerBaseline()` for leaving the page and
    pauses; **suspend:** when `CLOCK_BOOTTIME − CLOCK_MONOTONIC` grew
    since the last sample, or the gap is more than 3 intervals, drop and
    re-baseline; `EACCES`/`EPERM` → reason "needs read access to RAPL
    energy counters", `ENOENT` / no zone → "no RAPL power interface".
    Make the clocks injectable so tests can fake time and suspend.
  - **Load average:** `/proc/loadavg`, three values.
- **`CpuSnapshot`**: what one sample produced, everything optional: per
  CPU (online, usage %, clock MHz, core °C), total / P / E shares,
  `pCapacity`, `breakBefore`, Speed and its tooltip values, package
  temperatures, hottest core, watts / baseline / unavailable with
  reason, load average, timestamp (steady ms). Go through `CpuPageView`
  field by field and make sure each one has a source in `CpuSnapshot` +
  `MachineInfo`. **Don't change `cpupage.*`**; list any gap in the
  CHANGELOG for step 4.

### Hotplug (#47)

A CPU missing from `/proc/stat` is offline: close its clock and
temperature fds on failure, reopen only when it reappears in
`/proc/stat`. Missing drivers (no cpufreq, no coretemp, no RAPL) are not
re-probed every sample. A CPU that comes back is valid again only after
it has two samples of its own.

## Traps

- **Never wake hardware.** Nothing here should touch a device that can
  runtime-suspend; if you add any read beyond the plan's table, check
  that rule first.
- **Steady-state samples allocate nothing.** Discovery may allocate;
  after it, a sample reuses buffers, fds and snapshot storage. Verify it
  (a counting allocator in the bench, heaptrack, or similar) and record
  the result.
- **Fixture roots behave like the real root** except that they open per
  read. Don't hard-code `/`, `/proc` or `/sys` anywhere; go through
  `SystemPaths`.
- **Don't widen privileges.** RAPL is readable here only because of the
  user's `/etc/udev/rules.d/99-rapl-read.rules`. No helper, no polkit,
  no MSR; unreadable means "Unavailable" with the reason.
- **`/proc/stat` busy definition** must match `parseSystemCpu()` so the
  graph and the Applications CPU column agree when step 4 shares the
  read.
- **Machine facts here** (checked 2026-12-03): 24 CPUs, no SMT, P = 0–7
  (favored 1 and 4), E = 8–23, CPU 23 = core 39; one `coretemp` with
  `Package id 0` and 24 core labels; `intel-rapl:0` = `package-0` with
  subzones `:0:0` and `:0:1`, plus `intel-rapl-mmio:0` = the same
  package (must not be added); `/proc/stat` 6.3 KB; base clocks
  3.7 GHz P, 3.2 GHz E.

## Tests

New `tests/cpudata-test.cpp` (registered with ctest, sanitizer
environment like the others), plus additions to
`tests/systemdata-test.cpp` for the topology. Fixtures for the plan's
whole list: missing files, offline and returning CPUs, counter rollback,
RAPL wrap, invalid `max_energy_range_uj`, suspend gap (faked clocks),
unreadable `energy_uj` (mode 000), MMIO-only RAPL, MMIO duplicate next to
`intel-rapl`, no coretemp, coretemp without `Package id`, two packages
(sum, hottest, core keys per package), non-hybrid, SMT hybrid (8 P × 2 +
16 E), non-adjacent SMT siblings (N and N+16), 128 and 256 CPUs
(`/proc/stat` over 16 KB), no cpufreq. Also: `P + E == Total` with an
invalid CPU in the interval; Speed cases (weighted, idle mean, no clocks,
ties); power first sample "—" vs unavailable; `resetPowerBaseline()`.

## Measure

Data layer only, so the app's numbers can't change; prove it and
measure the new code:

- A bench `tools/cpu-sample-bench.cpp` (`ptm-cpu-sample-bench`, under
  `PTM_BENCHMARKS`) on the real machine, pinned (`taskset -c 2`),
  Release: discovery cost; steady per-sample CPU time for each flag set
  (Usage; Usage + Clocks; + core temps; + power + load; everything);
  fd count; heap allocations per steady sample (target 0). Gemini's
  probe put everything at about 185 µs per sample (`AUDIT.md` #47).
- `parseProcStat()` cost on the 24-, 128- and 256-CPU fixtures.
- `readMachineInfo()` before and after the topology additions (it runs
  in the first worker sample, so it delays the first paint of data):
  median over repeated runs, against `81180ae`.
- Confirm the app is unchanged: one idle CPU and RSS/PSS run of the app
  before and after (single instance), or say plainly that you couldn't.

## Check

- Release `-Wall -Wextra` with no warnings; `ctest --test-dir
  build/release` passes; `ctest --test-dir build/asan` passes with leak
  checking on (never `detect_leaks=0`).
- No screenshots needed (nothing visible changes); say so.

## Claims

Take `data` (`systemdata.*`, `cpudata.*`, their tests) and `shared`
(`CMakeLists.txt`, `tools/`, `AGENTS.md` Layout) in `PLAN.md`'s Claims
table before you start; clear both when you hand back. If either is held
by someone else, stop and ask the user. Don't edit `aboutwindow.*` or
`cpupage.*` (`ui`); a problem there becomes an `AUDIT.md` finding.

## Your sandbox

From earlier sessions with this user:

- Open the Codex chat on the project folder, not on `~`.
- **Never enable network access in the sandbox** for this project: it
  would reach the user's live desktop session.
- The sandbox may hide parts of `/proc` and `/sys` (earlier sessions saw
  few processes). If the real-machine bench can't see `coretemp`, RAPL or
  cpufreq, write "not measured: sandbox" in `CHANGELOG.md` and `PLAN.md`
  with the exact commands for the user to run, and leave it as next work.
  Never present unmeasured work as done.
- Check `pgrep -af "platinum-task-manager|ptm-"` before you finish.

## Hand back

- `CHANGELOG.md` entry (files, numbers, `CpuPageView` gaps for step 4,
  what wasn't verified), `PLAN.md` status, Claims cleared,
  `docs/PERFORMANCE.md` updated.
- Any regression (first sample, idle, memory) stated with numbers and a
  reason; it needs the user's OK before commit.
- Don't commit, push or install over `~/.local` unless the user asks.
- Stop. Don't start step 4.
