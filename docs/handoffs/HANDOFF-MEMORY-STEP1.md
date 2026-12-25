# Hand-off: Memory page step 1, the data layer

Written 2026-12-05 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request. Build **step 1 only** of `docs/PLAN-MEMORY-PAGE.md`, then
stop and hand back to the user. Steps 2–4 (page, details, interval) come
later.

The plan is decided (PLAN decision 26) and audited (`AUDIT.md` #107–#114,
written into the plan at `5535e9c`). Step 1 is **data only**: no page, no
rail row, no widgets, no screenshots. The one user-visible-adjacent change
is that the Applications page's meminfo and swaps reads move to the new
kept-open readers, which must cost no more than today. If something
can't work as written, stop and ask.

## Read first

1. `AGENTS.md`: **Reference projects**, **Performance rules**, **Accuracy
   rules**, **Checks**, **Legal** (SPDX lines on new files).
2. `docs/PLAN-MEMORY-PAGE.md`, all of it; sections **3**, **4** and **8**
   step 1 are the work, **5** and **7** say what the data must support.
3. `AUDIT.md` #107–#114 (Gemini's audit with the side-by-side table and
   source references) and my review below it.
4. Code:
   - `systemdata.h`: `SystemPaths` (`:20`), `SwapDevice` (`:89`),
     `MemorySnapshot` (`:109`), `MemoryCollector` (`:122`).
   - `systemdata.cpp`: `readFileInto()` (`:50`), `parseKibLine()`
     (`:1073`), `MeminfoSummary` / `parseMeminfo()` (`:1110–1130`),
     `readSwaps()` (`:1291`), `MemoryCollector::read()` (`:1992`, the
     meminfo and swaps reads at `:2007–2010`).
   - `cpudata.cpp`: `Fd` (`:65`) and `SampleFile` (`:84`, kept-open
     `pread` from 0), the model for every kept-open file here.
   - `aboutwindow.h` `SampleTask` / `Refresh` (`:66–82`) and
     `aboutwindow.cpp` `collect()` (`:2335`), only to see how a
     page-tagged part will be carried in step 2.
   - `CMakeLists.txt` (`about-system-data` library, tests, benches).

## What to build (plan section 8, step 1)

- **New data files** `memdata.{h,cpp}` (claim `data`) in the
  `about-system-data` library, like `cpudata.*`. Move `Fd` / `SampleFile`
  into a small shared internal header if both files need them; don't
  copy them.
- **Shared meminfo reader (3.1):** one kept-open `/proc/meminfo` reader,
  owned by whatever owns it on the worker, with a **short parse**
  (`MemTotal`, `MemFree`, `MemAvailable`) and a **full parse** (every
  field listed in 3.1, missing ones `std::nullopt`), zero allocations per
  tick. `MemoryCollector::read()` switches to it for the Applications page
  (short parse). Same values as today, measured no slower.
- **`/proc/swaps` (3.2, #109):** `SwapDevice` gains `usedKib`; parse in
  place from a kept-open file into a reusable list, no
  `readFile()` + `split()` per tick. Applications' System Information
  keeps showing exactly what it shows now.
- **Compressed memory (3.2, 4.1):** zram device discovery
  (`/sys/block/zram*`), rebuilt only when `/proc/swaps` changes; kept-open
  `mm_stat`; swap vs non-swap zram; zswap from meminfo.
- **PSI (3.4)** and **`overcommit_memory` (3.6):** kept open; missing
  files give `std::nullopt`.
- **Memory modules (3.3, #111):** a pure parser from a property map to a
  module list with every rule in 3.3 (presence, RAM-only, speeds 0 and
  65535, voltage, placeholders, slot count, installed and reserved
  conditions, serials and asset tags never kept). A reader interface; the
  real one uses libudev only when `SystemPaths::root` is `/`, and fixtures
  inject maps. libudev **optional in CMake** (`pkg_check_modules(...
  IMPORTED_TARGET libudev)`); without it the reader returns nothing.
  Record the dependency's justification in `PLAN.md` (Dependencies rule;
  you'll need `shared` for that line).
- **DIMM sensors (3.5, #112):** discovery of `spd5118` / `jc42` hwmon
  devices, skip `temp1_enable` = 0, read at most every 10 s of
  `CLOCK_BOOTTIME` (injectable clock for tests), three-failure back-off
  with the reason kept for the tooltip, readings kept to 0.25 °C.
- **Values (4):** compute every number in section 4 in the data layer,
  not in widgets: avail with its fallbacks, In use, the four composition
  segments with the #107 clamp (always summing to `MemTotal`), Compressed
  with both zram figures and the effective ratio, Committed and whether a
  limit applies, Cached, Kernel reclaimable and unreclaimable (missing
  sub-fields as 0, `VmallocUsed` kept separately), Swap, Pressure,
  huge pages, `GPUActive` / `GPUReclaim`, and the module-derived Speed,
  Slots used, Form factor, installed size and Reserved.
- **Snapshot:** a `MemoryPageSnapshot` (or similar) the worker can carry
  in `Refresh` in step 2. **Don't wire it into `collect()` or
  `AboutWindow` yet**, apart from `MemoryCollector` using the shared
  readers.
- **Side-by-side check (plan 4, AGENTS.md):** with the built collector,
  record our values next to `free`, htop, KDE System Monitor
  (`kstatsviewer`) and Mission Center on this machine, as in Gemini's
  table, with tool versions, in `docs/PERFORMANCE.md` or the plan. Any
  definition that loses the comparison comes back to the user, not
  changed quietly.
- **Tools:** `ptm-cpu-sample-bench` or a new `ptm-memory-sample-bench`
  (`PTM_BENCHMARKS`): per-tick CPU and wall, allocations and open
  descriptors for the Applications short path and the Memory full path,
  with and without a DIMM read.

## Fixtures (plan 8, step 1)

All of them, as listed in the plan: meminfo edge cases (no
`MemAvailable`, `MemAvailable > MemTotal`, `MemFree > MemAvailable`,
`SwapFree > SwapTotal`, partial kernel fields, 1 GB huge pages, `GPU*`),
swap cases (none, disk only, zram swap plus non-swap zram, zswap, idle
zram, ratio below 1), overcommit 0/1/2 with and without `CommitLimit`, no
PSI, every module case (no udev data, `PRESENT` absent vs "0", empty and
mixed slots, 65535 speed, missing `SIZE`, installed below `MemTotal`,
non-RAM entry, each placeholder with odd case and whitespace, mixed
speeds, types and form factors, voltage "1"), DIMM sensors (none,
`jc42`, disabled, three errors, the 10 s limit with the injected clock),
and ZFS `arcstats` present. The composition fixtures assert the exact
`MemTotal` sum. Put them in `tests/` with a new `memory-data` CTest suite
or in `systemdata-test`.

## Traps

- **Applications must not change:** same memory and swap values, same
  System Information text, same 2 s / 4 s PSS schedule. Measure its
  sample before and after.
- **No GUI work and no page:** step 1 adds nothing the user sees.
- **No test reads this machine's real modules, sensors or zram.**
  Everything goes through `SystemPaths` or injected readers.
- **No SMBus reads outside the 10 s rule,** and none in tests except
  through fixtures.
- **Never wake a device:** the hwmon reads go to SPD hubs only; don't
  touch other hwmon devices.
- **Tests change on purpose, never loosened.**

## Measure (plan 7, the parts that exist in step 1)

Paired Release runs against `5535e9c`, matched host load and affinity,
commands logged in `docs/PERFORMANCE.md`: Applications sample CPU and
wall (short meminfo + swaps), Applications idle CPU and RSS/PSS after a
few minutes; Memory full-path collector CPU and wall per call with and
without a DIMM read; cold first call (libudev, sensor and zram
discovery); zero steady-state allocations; descriptors held.

## Check

- Release `-Wall -Wextra`, no warnings, `ctest --test-dir build/release`
  passes; `ctest --test-dir build/asan` with leak checking on.
- Build once with libudev hidden from pkg-config (e.g. a scratch
  `PKG_CONFIG_LIBDIR`) to prove the optional path builds and hides module
  data.
- New files carry the SPDX lines (AGENTS.md Legal).

## Claims

Take `data` (`memdata.*`, `systemdata.*`, `cpudata.*` only for moving
the shared file helper), `ui` only for tests under `tests/` if you add
to window tests (you shouldn't need to), and `shared` for `CMakeLists.txt`,
`tools/` and the `PLAN.md` dependency line. Clear them when you hand
back.

## Your sandbox

- Open the Codex chat on the project folder. **Never enable network
  access in the sandbox.** Reading reference source that isn't on disk:
  say so and give the user exact commands.
- **Never signal or kill the user's real processes.** Running `free`,
  htop (`--readonly`), `kstatsviewer` and Mission Center for the
  side-by-side is fine; GUI tools go in a nested KWin with a private
  D-Bus and throwaway config, as Gemini did.
- If a measurement can't run, write "not measured: sandbox" with the
  exact commands for the user. Never present unmeasured work as done.
- Check `pgrep -af "platinum-task-manager|ptm-"` before you finish.

## Hand back

- `CHANGELOG.md` entry, `PLAN.md` status, Claims cleared,
  `docs/PERFORMANCE.md` and `AUDIT.md` (#107–#114 status for the parts
  step 1 covers) updated, the side-by-side table.
- Any regression with numbers and a reason; it needs the user's OK.
- Don't commit, push or install unless the user asks. Stop after step 1.
