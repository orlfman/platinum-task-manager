# Plan: the Memory page

Written 2026-12-05 by Claude Code (Claude Opus 5.5) at the user's request:
a Memory page modeled on Windows 11 Task Manager's Performance > Memory
page. Part of `PLAN.md`'s order of work step 4 (history graphs for CPU,
GPU and memory); the GPU page waits (user, 2026-12-05: GPU metrics vary
too much across vendors and generations to go first).

**Status:** feature set and the choices in section 6 decided by the user
on 2026-12-05 (PLAN decision 26). Audited by Gemini the same day against
the kernel, `free`, htop, KDE System Monitor, Mission Center and systemd
sources (`AUDIT.md` #107–#114); revised the same day by Claude Code for
all eight findings, with the user's calls on units (#108) and the DIMM
temperature rate (#112). Step 1 landed in `f9b2ba2`. The live
comparison confirmed 2 of 4 slots after the user clarified how to treat
firmware placeholders. Step 2 is in the working tree with the page,
rail and graph. Steps 3–4 remain pending.

Read `AGENTS.md` first, including **Reference projects**. Performance is
the primary goal: a hidden page costs nothing, and the Memory page must
not cost more than it shows.

## 1. What Windows 11 shows, and what we show

Windows 11's Memory page (look only; no Microsoft code, icons or names):
the total in the heading, a 60 s "Memory usage" graph, a "Memory
composition" bar (In use, Modified, Standby, Free), then In use
(Compressed), Available, Committed, Cached, Paged pool and Non-paged pool
on the left, and Speed, Slots used, Form factor and Hardware reserved on
the right.

Ours keeps that layout, uses Linux names where Windows' names mean
nothing here (6.1), and adds swap, memory pressure, module type and DIMM
temperatures (6.2).

## 2. Layout

Same structure as the CPU page (`docs/plans/PLAN-CPU-TAB.md` 1.3): heading,
graph taking the spare height, then the details in two columns, caption
over a larger number on the left, label and value rows on the right.

```
┌────┬───────────────────────────────────────────────────────────┐
│ ≡  │ [Tux] CachyOS · kernel 7.3.7 · Plasma 6.8.3               │
│ ▦  │ Memory                                     64 GB DDR5     │
│ ▣  │ ┌──────────────────────────────────────────────────────┐  │
│ ▤◀ │ │▁▁▁▁▁▁▁▁▁▁▁▁▁▁▁▂▂▂▂▂▂▂▂▂▂▂▂▂▂▂▂▂▂▂▂▂▂▂▂▂▂▂▂▂▂▂▂▂▂▂▂▂▂▂│  │
│    │ │██████████████████████████████████████████████████████│  │
│    │ └──────────────────────────────────────────────────────┘  │
│    │ In use over 2 minutes                          62.1 GB    │
│    │ Composition [███ In use │▏Modified│▒▒▒▒ Standby │ Free ] │
│    │ In use (Compressed)  Available │ Speed        6000 MT/s   │
│    │ 7.3 GB (1.7 MB)      54.7 GB   │ Slots used   2 of 4      │
│    │ Committed            Cached    │ Form factor  DIMM        │
│    │ 24.3 GB              45.5 GB   │ Reserved     1.9 GB      │
│    │ Kernel, reclaimable  Kernel,   │ DIMM temp    36 °C       │
│    │ 1.4 GB          unreclaimable  │                          │
│    │                      0.5 GB    │                          │
│    │ Swap                 Pressure  │                          │
│    │ 3.8 MB of 78.1 GB    0.0%      │                          │
└────┴───────────────────────────────────────────────────────────┘
```

1. **Heading:** "Memory" on the left; installed size and type on the
   right ("64 GB DDR5"), from the module data (3.3), only when every
   present module reports its size and the total isn't below `MemTotal`
   (#111). Mixed or missing type: size only. No usable module data:
   `MemTotal`, with the tooltip saying it's the usable amount.
2. **Graph:** In use (4.1) as one filled series, 0 to `MemTotal` (the
   usable amount, as Windows scales to what the OS can use), over the
   same 2-minute span as the CPU graph. The top-right label is
   `MemTotal`. Hover shows the point's time and value, same rules as the
   CPU graph (per-point cadence, snapping, breaks;
   `docs/plans/PLAN-UPDATE-INTERVAL.md` 3).
3. **Composition bar** (4.2): one row, four segments summing exactly to
   `MemTotal`, each with its own tooltip (amount, and one line on what it
   means on Linux). Segments too narrow to see keep their tooltip area at
   a minimum hover width.
4. **Left column** (caption over number, two per row): In use
   (Compressed), Available; Committed, Cached; Kernel reclaimable, Kernel
   unreclaimable; Swap, Pressure. Captions must fit the CPU page's width
   (`W_page`, 584 px Platinum / 548 px floor) at 100% and 150%; the
   two kernel captions may wrap onto two lines, as in the sketch, but
   never widen the window or overlap (#114). Step 3 checks this with a
   long translated caption too.
5. **Right column** (label, value): Speed, Slots used, Form factor,
   Reserved, DIMM temperature. A row whose source is missing is hidden,
   like Favored on the CPU page (#49), never shown as "Unknown".
6. **Rail:** a third row "Memory" (`Ctrl+3`), between CPU and the
   Settings row. Icon: `dialog-memory` (16 px in Breeze and Breeze Dark),
   then `memory` (Breeze has it only at 64 px; KDE-Modern-Classic has it
   scalable), then a generic hardware icon. Step 2 checks it is sharp at
   16 px in Breeze, Breeze Dark and the user's theme (#114).
7. **Sizes (user, 2026-12-05, #108):** the whole app keeps binary sizes
   labelled **"GB" and "MB"**, as Windows and the Applications page do
   (`free`, KDE and Mission Center write "GiB"/"MiB" for the same
   numbers; the tooltips say the units are 1024-based). The Memory page
   uses the Applications page's `readableSize()` rules: **one decimal
   everywhere**, MB below the point where one decimal would round to
   1024.0 MB, GB from there. Exact values:
   - zero: "0 MB"; nonzero below 0.05 MB: "< 0.1 MB";
   - the heading's installed size: whole GB when exact ("64 GB"), else
     one decimal;
   - every tooltip gives the exact KiB (or bytes for zram), locale
     formatted.
   Share one formatter between pages so they can't drift.

The page is built on first show (Startup rule). The window's minimum
width must still fit the CPU page; the Memory page fits inside it.

## 3. Data sources (checked on the user's machine, 2026-12-05)

All readable without root. Units are KiB unless stated.

### 3.1 `/proc/meminfo` (every tick, every page)

- **One worker-owned reader** keeps `/proc/meminfo` open and `pread`s
  from 0 (2.74 µs measured, against 4.00 µs for today's reopen at
  `systemdata.cpp:2007`; #113). The Applications path uses the same
  reader, so no page reads it twice.
- On Applications and CPU only `MemTotal`, `MemFree` and `MemAvailable`
  are parsed (the first lines); on Memory the full set: `Buffers`,
  `Cached`, `Dirty`, `Writeback`, `Shmem`, `KReclaimable`,
  `SReclaimable`, `SUnreclaim`, `KernelStack`, `PageTables`,
  `SecPageTables`, `Percpu`, `VmallocUsed`, `Committed_AS`,
  `CommitLimit`, `SwapTotal`, `SwapFree`, `Zswap`, `Zswapped`,
  `HugePages_Total`, `Hugepagesize`, `Hugetlb`, `GPUActive`,
  `GPUReclaim`. Extend the existing zero-allocation parser; a missing
  field stays `std::nullopt` (older kernels lack `MemAvailable` before
  3.14, `KReclaimable`, `SecPageTables`, `Zswap`, `GPU*`).

### 3.2 Compressed memory and swap (every tick on the Memory page)

- **`/proc/swaps`** (0.96 µs kept open): extend `SwapDevice` with the
  `Used` column and parse in place with a reusable buffer, no
  `readFile()` + `split()` per tick (#109). A change in table validity, device
  count, paths or types rebuilds the zram list. Usage and priority updates
  keep the zram descriptors open.
- **zram:** `/sys/block/zram*/mm_stat` (0.75 µs each, kept open), field
  1 `orig_data_size` (bytes stored), 2 `compr_data_size` (compressed
  bytes), 3 `mem_used_total` (RAM it takes, with allocator overhead).
  The device list is found by scanning `/sys/block/zram*` at page open
  and when the swap device list changes. Devices in `/proc/swaps` count as
  swap; others (a zram `/tmp`) are listed in the Compressed tooltip as
  "not swap" and left out of the figure (#109).
- **zswap:** `Zswap` (compressed size) and `Zswapped` (original) from
  meminfo.

### 3.3 Memory modules (once, at first page open)

systemd's udev decodes the SMBIOS type 17 tables at boot into the `dmi`
device's properties, world-readable, while the raw tables
(`/sys/firmware/dmi/entries/17-*/raw`) are root-only. Mission Center
reads the same properties (magpie `platform-linux/src/memory.rs`). The
emitter is systemd's `src/udev/dmi_memory_id/dmi_memory_id.c` (v262.2).

- **Split reader and parser (#111):** a pure parser takes a property
  map (key → value) and returns the module list; a reader fills the map.
  The real reader uses **libudev** (`udev_device_new_from_syspath` on
  `/sys/devices/virtual/dmi/id`, iterate its properties; 352 µs cold,
  97 µs warm measured) only when `SystemPaths` is the real root; fixture
  tests hand the parser their own maps, so step 1 never reads this
  machine's modules in a test.
- **Dependency (#111):** libudev is already loaded at run time here
  through `libKF6CoreAddons`, but linking it is a new **build-time**
  dependency (headers, pkg-config). Make it optional in CMake
  (`pkg_check_modules(... IMPORTED_TARGET libudev)`): without it the
  reader returns an empty map and the module rows are hidden. Record the
  justification in `PLAN.md` (Dependencies rule).
- **Parsing rules (#111, from `dmi_memory_id.c`):**
  - Slot indices come from the property names, not a counter.
  - **Present** = `PRESENT` is not "0" and `SIZE` parses above 0.
    systemd writes `PRESENT=0` only for empty slots and never `PRESENT=1`;
    an unknown size (`0xFFFF`) writes neither.
  - **RAM only:** exclude devices with `TYPE` Flash, ROM, EEPROM,
    FEPROM, EPROM or SRAM, or with a real `MEMORY_TECHNOLOGY` other than
    DRAM (for example NVDIMM-N or Intel Optane). Placeholders are
    missing metadata in both fields and never exclude a slot.
  - **Speeds:** `0` and `65535` (SMBIOS "unknown") count as missing.
  - **Voltage:** only `CONFIGURED_VOLTAGE` above 0, parsed with the C
    locale (systemd writes `%.1g` for whole tenths, e.g. "1" for 1.0 V
    and "1.35" otherwise), shown locale-formatted with two decimals.
  - **Placeholders count as missing:** trimmed and case-insensitive,
    "Not Specified", "Unknown", "None", "Other", `<OUT OF SPEC>`,
    `<BAD INDEX>`, "To Be Filled By O.E.M.", "Default string",
    "NO DIMM", "N/A", "0000", empty.
  - **Slots used** = present RAM devices out of the explicitly empty
    (`PRESENT=0`) and present RAM slots. A slot with indeterminate
    presence is left out of both counts. `MEMORY_ARRAY_NUM_DEVICES`
    includes non-RAM entries, so count the slots from the parsed
    entries. The two empty slots on this machine have placeholder
    type and technology fields, and the count is 2 of 4.
  - **Installed and Reserved** only when every present slot has a valid
    `SIZE` and the sum is at least `MemTotal` (no unsigned underflow);
    otherwise both fall back (2.1, 4.3).
- **Never shown:** `SERIAL_NUMBER`, `ASSET_TAG`.

### 3.4 Memory pressure (every tick on the Memory page)

`/proc/pressure/memory` (1.77 µs kept open): `some` and `full`, `avg10`,
`avg60`, `avg300`. Missing file (kernel without PSI, or `psi=0`): row
hidden.

### 3.5 DIMM temperatures (Memory page only, every 10 s; user, #112)

hwmon devices named `spd5118` (DDR5) or `jc42` (DDR4), `temp1_input` in
m°C. Here two `spd5118` on `i2c-24` (SMBus I801): 36.0 and 34.25 °C.

- **Cost (Gemini, #112):** each read is an uncached SMBus transfer
  through the driver (the register is volatile): about 2.1 ms wall and
  165 µs CPU for both DIMMs after 2 s idle, more than every other Memory
  read together (6.2 µs). Read **at most every 10 s** of `CLOCK_BOOTTIME`
  (so a resume or a return from Paused reads promptly), on the worker
  only, and never on other pages.
- Skip sensors with `temp1_enable` = 0. After three failed reads in a
  row (`EIO`, `ENXIO`, `ETIMEDOUT`), stop reading that sensor until the
  page is opened again, and say why in the tooltip.
- The row shows the hottest, whole °C; the tooltip lists each sensor by
  its hwmon device and bus address, to 0.25 °C (the sensor's step).
  Which sensor belongs to which slot isn't reliable from sysfs.
- A bus timeout can block the read for up to about 200 ms per transfer
  inside `pread()`; the worker's stop token can't interrupt it. Page
  switches and window close must not wait on it longer than that
  (measure; 9).
- No such sensor: row hidden.

### 3.6 `/proc/sys/vm/overcommit_memory` (every tick on the Memory page)

Kept open (#110). This controls how Committed is shown (4.3). PSI and
overcommit reset their descriptors on a read failure and reopen on the
next tick. ENOENT marks either source unavailable for the collector's
lifetime (#116).

### 3.7 Read-once data

Module data (3.3) and the hwmon sensor list (3.5) are read on the worker
at the first Memory page open and kept for the life of the window. The
zram device list (3.2) is rebuilt only when the swap device list changes.
Memory hotplug is out of scope (9).

## 4. Values

The definitions below were checked against `free` (procps-ng 4.0.7), htop
3.5.3, KDE System Monitor 6.8.3 and Mission Center 1.2.0, in source and
live, by Gemini (#107–#110, table in `AUDIT.md`). Step 1 repeats the
side-by-side with the built code and records it in `docs/PERFORMANCE.md`.

### 4.1 In use and Available

- **avail** = `MemAvailable`, clamped to `MemTotal`; when `MemAvailable`
  is missing (before 3.14) or above `MemTotal` (some containers):
  `MemFree` (procps-ng and Mission Center use the same fallback; #107).
- **In use = `MemTotal − avail`**, the same in the graph, the left column
  and the composition bar. `free`, KDE and Mission Center agree exactly.
  htop's used (`total − free − buffers − cache − SReclaimable`, plus
  `Shmem` in its bar) is lower because `MemAvailable` also deducts the
  kernel's watermark reserve; that difference is expected.
- **Available = avail.**
- **(Compressed) = zram `mem_used_total` of swap devices + `Zswap`**: the
  RAM the compressed pages really take, allocator overhead included, part
  of In use as Windows' compressed store is. htop and Mission Center show
  `compr_data_size` instead (805 KiB against 1.72 MiB here); that leaves
  out the allocator's overhead, so we don't follow them, and the tooltip
  gives both (#109).
  - Tooltip: RAM used, compressed data, data stored (`orig_data_size` +
    `Zswapped`), and the **effective ratio** stored ÷ RAM used ("2.2 : 1"),
    shown only when at least 1 MB is stored. Non-swap zram devices listed
    as "not swap". Nothing compressed: "(0 MB)", as Windows shows.
- **GPU memory:** `GPUActive` and `GPUReclaim` (Linux 7.x) are counted in
  In use by the kernel; the In use tooltip lists them when present.

### 4.2 Composition bar (#107)

Four segments, computed so they always sum to exactly `MemTotal`:

| Segment | Value | Tooltip says |
| --- | --- | --- |
| In use | `MemTotal − avail` | used by programs and the kernel |
| Free | `freeBar = min(MemFree, avail)` | not used at all |
| Modified | `min(Dirty + Writeback, avail − freeBar)` | changed file data not yet written to disk |
| Standby | `avail − freeBar − Modified` | cache the kernel can give back |

Drawn in Windows' order (In use, Modified, Standby, Free).

- `MemFree` can exceed `MemAvailable` (just after boot, after dropping
  caches, under anonymous-heavy load), because `MemAvailable` subtracts
  the kernel's reserve (`totalreserve_pages`, about 462 MB here) and part
  of the low watermarks (about 728 MB together here). The clamp keeps the
  bar honest then; the Free tooltip gives the real `MemFree` when it
  differs.
- Standby tooltip: it's what the kernel expects to reclaim from the page
  cache and kernel caches, after keeping its reserve; Linux's Available
  covers Modified too (dirty pages count toward `MemAvailable`), unlike
  Windows.
- Don't copy Mission Center's bar: it leaves out `Writeback` and doesn't
  subtract dirty pages from Standby.

### 4.3 The other numbers

- **Committed = `Committed_AS`.** Linux enforces `CommitLimit` only when
  `overcommit_memory` = 2 (3.6). In that mode, with a nonzero
  `CommitLimit`, show "used / limit" like Windows; otherwise only the
  committed amount, with the tooltip giving `CommitLimit` and saying it
  isn't enforced in this mode (0 here). Mission Center shows no limit
  either.
- **Cached = `Buffers + Cached + SReclaimable`**, `free`'s buff/cache
  (matches it exactly). Tooltip: page cache, buffers and reclaimable
  slab; it **includes** Kernel reclaimable and shared memory (`Shmem`:
  tmpfs, GPU buffers), which can't simply be dropped, so In use + Cached
  + Kernel reclaimable doesn't add up to anything (#110). KDE adds all
  slab and Mission Center shows `Cached:` only; both differ on purpose.
- **Kernel reclaimable = `KReclaimable`** (falls back to `SReclaimable`).
  Replaces Windows' Paged pool.
- **Kernel unreclaimable = `SUnreclaim + KernelStack + PageTables +
  SecPageTables + Percpu`** (#110). A missing sub-field counts as 0 as
  long as `SUnreclaim` exists; without `SUnreclaim` the row is hidden.
  `Percpu` doesn't overlap the others (its pages bypass slab and vmalloc
  accounting). `VmallocUsed` stays **tooltip only**: with
  `CONFIG_VMAP_STACK` it already contains the kernel stacks. The tooltip
  says the sum covers the kernel's reported unreclaimable counters only,
  not memory drivers allocate directly or GPU memory. Replaces Non-paged
  pool.
- **Swap = `SwapTotal − min(SwapFree, SwapTotal)` of `SwapTotal`**;
  devices with used and size in the tooltip (here zram0 62 GB and
  `/dev/nvme2n1p2` 16 GB), zram's effective ratio if zram. No swap:
  "None".
- **Pressure = `some avg10`**, one decimal %; `full` and the 60 s and
  300 s averages in the tooltip, with one line on what "some" and "full"
  mean.
- **Speed = `CONFIGURED_SPEED_MTS`**, falling back to `SPEED_MTS`; mixed
  speeds show the lowest with every module in the tooltip, which also
  gives the rated speed when it differs (memory running below its
  rating is worth knowing).
- **Slots used** = present of all RAM slots (3.3). Tooltip, one line per
  filled slot: locator, size, type, speed, maker, part number, rank,
  voltage (each left out when missing).
- **Form factor:** the modules' form factor; mixed: listed.
- **Reserved = installed − `MemTotal`**, only under 3.3's conditions:
  firmware, the integrated GPU's stolen memory and memory the kernel
  keeps for itself at boot (Windows calls this Hardware reserved).
  Tooltip says what it covers.
- **Huge pages (#110):** if `Hugetlb` > 0 (present since 4.4; it covers
  every huge page size), or on older kernels `HugePages_Total ×
  Hugepagesize` (overflow-checked) > 0, the In use tooltip shows the
  reserved pool (it counts as used whether or not anything uses it).

## 5. Sampling (#113)

Builds on the CPU page's sampling (`docs/plans/PLAN-CPU-TAB.md` 3,
`docs/plans/PLAN-UPDATE-INTERVAL.md`).

- **Results are page-tagged** as today; a Memory page sample carries a
  Memory part only, and never touches Applications or CPU labels.
- **Applications pauses on the Memory page** exactly as on the CPU page
  (3.2 there): no process walk, no PSS, LibTaskManager released.
- **Both histories fill on every regular tick on every page.** On the
  Memory page `collect()` also samples `/proc/stat` usage (with its
  baseline) at the task's cadence so the CPU history keeps filling, and
  every page reads meminfo (3.1) for the memory history. The memory ring
  is like the CPU ring: 241 points allocated at startup, `CLOCK_BOOTTIME`
  ms timestamps, per-point cadence, the half-open 2-minute window.
- **Memory history breaks:** a point carries a break when the gap since
  the previous one exceeds 1.5 × its cadence, after a suspend
  (`CLOCK_BOOTTIME − CLOCK_MONOTONIC` grew), or after any stop in
  sampling (below). Seeds (immediate samples) fill the Memory details and
  the bar but add **no** graph point; only regular ticks do, as on CPU.
- **Any stop resets both histories' state** (since decision 36, 2026-12-14, only
  a window that's hidden, minimized or not exposed is such a stop. Paused isn't,
  so the mentions of it below describe the state before that). Today `updateSampling()`
  arms the CPU usage and power resets only when sampling stops because
  the window is hidden, and the resume break only through
  `m_cpuResumeBreak`. With two pausable pages, every transition from
  sampling to not sampling (hidden, minimized, CPU Paused or Memory
  Paused) arms the CPU usage and power resets and a break on the next
  point of **both** histories. Returning to a Paused page shows its
  frozen details with the graph as it now stands
  (`showHistoryThrough()`), on Memory as on CPU.
- **Page indexing:** pages are built lazily in any order (Memory may open
  before CPU), so `selectPage()` uses the `Page` enum and
  `QStackedWidget::setCurrentWidget()`, never "row equals stack index".
  `NavigationRail::updateWidths()` sums every row's height, not rows 0
  and 1.
- **Settings menu:** `SettingsMenu::keyPressEvent()` also handles
  `Ctrl+3`; `popupAbove()` and the selection guard work for CPU and
  Memory, showing the shown page's preference; the #99 rules (close on a
  page change, ignore a late choice) hold for CPU ↔ Memory switches too.
- **On the Memory page only:** zram `mm_stat`, `/proc/swaps`, PSI,
  `overcommit_memory`, and DIMM temperatures every 10 s (3.5).
- Visibility, exposure, minimize and Paused behave as on the CPU page.

## 6. Choices (the user's, 2026-12-05, decision 26)

1. **Labels:** Linux names in Windows' layout. "Kernel reclaimable" and
   "Kernel unreclaimable" replace Paged and Non-paged pool; In use,
   Modified, Standby and Free stay, with tooltips saying what they mean
   on Linux.
2. **Linux extras:** Swap (with the zram ratio), memory Pressure, DIMM
   temperature, and the per-slot tooltip on Slots used. Module type in
   the heading.
3. **Update interval:** the Settings menu's Update Interval submenu also
   shows on the Memory page, with the Memory page's **own** preference
   (Default, 0.5, 1, 2, 5 s or Paused). Each launch inherits the saved
   General default (initially 2 s). CPU and Memory overrides are
   independent and temporary. Applications stays at
   2 s. The sampling code from interval step 1 generalizes from "the CPU
   page's interval" to "the shown page's interval".
4. **Graph:** In use only, 2-minute span like the CPU graph (Windows uses
   60 s). Swap is shown as numbers, not on the graph.
5. **Units (#108):** the whole app keeps "GB"/"MB" for binary sizes, one
   decimal, as today (2.7).
6. **DIMM temperature (#112):** read every 10 s, only on the Memory page
   (3.5).

## 7. Cost (#114)

Paired Release runs against the commit before each step, with host load,
affinity, theme and scale matched and commands logged in
`docs/PERFORMANCE.md`:

- Applications and CPU idle unchanged within noise apart from the shared
  meminfo reader (expected a little cheaper on Applications: kept open).
- Memory page at 0.5, 1, 2 and 5 s, Paused and hidden: idle process,
  GUI and worker CPU, wakeups, worker CPU and wall per tick, actual tick
  spacing and late or skipped deadlines (also on ticks with a DIMM read
  at 0.5 s), zero steady-state worker allocations. Target: Memory idle
  at 2 s no higher than the CPU page's; measured with and without the
  DIMM sensors.
- A dense 241-point memory graph (0.5 s): sync, paint, hover and resize;
  the composition bar's paint.
- First Memory page open (libudev read, sensor list, zram scan), cold
  and warm page switches Applications ↔ Memory and CPU ↔ Memory.
- RSS and PSS after several minutes.
- DIMM temperature reads cold and warm, and a forced read error.
- Native Wayland for the generalized Settings submenu (#99, #106).
- Tools: a memory preset for `ptm-resize-bench`; the sample bench gains
  a Memory mode.

## 8. Steps

Each step ends with tests and numbers, and from step 2 screenshots
(light, dark, the user's theme, 100% and 150%) and a look by the user
before the next.

1. **Data layer (no UI):** the shared meminfo reader and full parse,
   `/proc/swaps` with Used, zram and zswap, PSI, `overcommit_memory`, the
   module parser and libudev reader (optional in CMake), DIMM sensors with
   the 10 s limit and error back-off, read-once caching, a page-tagged
   Memory snapshot, and the side-by-side check against the four tools.
   Fixtures:
   - meminfo: missing optional fields (old kernels), no `MemAvailable`,
     `MemAvailable > MemTotal`, `MemFree > MemAvailable`, `SwapFree >
     SwapTotal`, partial kernel-unreclaimable fields, 1 GB huge pages
     (`Hugetlb` > 0 with `HugePages_Total` = 0), `GPU*` fields;
   - swap: none, disk only, zram swap plus a non-swap zram, zswap, idle
     zram with metadata only, ratio below 1;
   - overcommit 0, 1 and 2 (with and without `CommitLimit`);
   - no PSI;
   - modules: no udev data, `PRESENT` absent vs "0", empty and mixed
     slots, `SPEED_MTS` = 65535, missing `SIZE`, installed below
     `MemTotal`, a non-RAM type 17 entry, every placeholder string with
     odd case and whitespace, mixed speeds, types and form factors,
     voltage "1";
   - DIMM sensors: none, `jc42`, `temp1_enable` = 0, read errors three
     times in a row;
   - ZFS `arcstats` present (only the tooltip note, 9).
2. **Page, rail row and graph:** the Memory row and `Ctrl+3`, the page
   built on first show (also before CPU has ever opened), both histories
   filling on every page, the In use graph with hover, page switching,
   the cross-page stop and break rules (5). Tests drive the page with
   fake snapshots, as `ptm-cpu-mockup` does for CPU.
3. **Details and composition bar:** both columns, the bar and its
   tooltips, row hiding, caption fit, language and locale handling from
   cached readings (the #100/#105 rules apply from the start).
4. **Update interval on the Memory page:** the per-page preference and
   the submenu on Memory (6.3), with the #99 menu rules on CPU ↔ Memory
   switches.

## 9. Known limits

- No udev database (non-systemd systems, most containers) or a build
  without libudev: the heading falls back to `MemTotal`; Speed, Slots
  used, Form factor and Reserved are hidden.
- Reserved and the installed size depend on complete SMBIOS type 17
  sizes; NVDIMM and persistent memory aren't handled.
- Virtual machines report made-up SMBIOS data; not a goal (AGENTS.md
  Target), shown as reported.
- DIMM temperatures need the `spd5118` or `jc42` driver bound; many
  boards don't expose the SPD bus to Linux. The bus is shared with
  firmware and with userspace tools that use `/dev/i2c-*` (RGB
  controllers such as OpenRGB): kernel drivers are serialized, but such
  tools can still change the SPD hub's page register behind the driver,
  and firmware can block the bus after resume. We back off after errors
  (3.5); a bus timeout can hold the worker up to about 200 ms per read.
- Kernel unreclaimable covers the kernel's reported counters only; memory
  drivers allocate directly and non-stack vmalloc aren't in it.
- GPU memory (`GPUActive`, `GPUReclaim`) is part of In use and only named
  in its tooltip.
- ZFS ARC is counted by the kernel as in use, not cache; htop and
  Mission Center read `/proc/spl/kstat/zfs/arcstats`. Not handled in the
  first version; noted in the In use tooltip when that file exists.
- Memory hotplug isn't watched; module data is read once.
- Committed has no Windows-style limit outside strict overcommit (4.3).
