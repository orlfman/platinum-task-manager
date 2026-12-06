# Plan: the Memory page

Written 2026-12-05 by Claude Code (Claude Opus 5.5) at the user's request:
a Memory page modeled on Windows 11 Task Manager's Performance > Memory
page. Part of `PLAN.md`'s order of work step 4 (history graphs for CPU,
GPU and memory); the GPU page waits (user, 2026-12-05: GPU metrics vary
too much across vendors and generations to go first).

**Status:** feature set and the four choices in section 6 decided by the
user on 2026-12-05 (PLAN decision 26). Not audited, not built.

Read `AGENTS.md` first, including **Reference projects**: every value
below is checked against at least two other monitors before it ships.
Performance is the primary goal: a hidden page costs nothing, and the
Memory page must not cost more than it shows.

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

Same structure as the CPU page (`docs/PLAN-CPU-TAB.md` 1.3): heading,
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
│    │ In use over 2 minutes                            62 GB    │
│    │ Composition [███ In use │▏Modified│▒▒▒▒ Standby │ Free ] │
│    │ In use (Compressed)  Available │ Speed        6000 MT/s   │
│    │ 5.9 GB (0.8 MB)      56.0 GB   │ Slots used   2 of 4      │
│    │ Committed            Cached    │ Form factor  DIMM        │
│    │ 17.3 GB              45.1 GB   │ Reserved     1.9 GB      │
│    │ Kernel reclaimable   Kernel    │ DIMM temp    37 °C       │
│    │ 1.4 GB   unreclaimable 0.4 GB  │                          │
│    │ Swap                 Pressure  │                          │
│    │ 4 MB of 78 GB        0.0%      │                          │
└────┴───────────────────────────────────────────────────────────┘
```

1. **Heading:** "Memory" on the left; installed size and type on the
   right ("64 GB DDR5"), from the module sizes (3.3). No module data:
   `MemTotal` with the tooltip saying it's the usable amount.
2. **Graph:** In use (4.1) as one filled series, 0 to `MemTotal` (the
   usable amount, as Windows scales to what the OS can use), over the
   same 2-minute span as the CPU graph. The top-right label is
   `MemTotal`. Hover shows the point's time and value, same rules as the
   CPU graph (per-point cadence, snapping, breaks;
   `docs/PLAN-UPDATE-INTERVAL.md` 3).
3. **Composition bar** (4.2): one row, four segments summing to
   `MemTotal`, each with its own tooltip (amount, and one line on what it
   means on Linux). Segments too narrow to see keep their tooltip area at
   a minimum hover width.
4. **Left column** (caption over number, two per row): In use
   (Compressed), Available; Committed, Cached; Kernel reclaimable, Kernel
   unreclaimable; Swap, Pressure.
5. **Right column** (label, value): Speed, Slots used, Form factor,
   Reserved, DIMM temperature. A row whose source is missing is hidden,
   like Favored on the CPU page (#49), never shown as "Unknown".
6. **Rail:** a third row "Memory" (`Ctrl+3`), between CPU and the
   Settings row, with an icon from the desktop's icon theme (a memory
   icon if the theme has one, else a generic hardware icon; checked in
   Breeze, Breeze Dark and the user's theme).
7. **Sizes:** in GB with one decimal from 10 GB, two below; MB below
   1 GB; binary units (GiB shown as "GB", as Windows, KDE and free do)
   with the exact KiB value in each tooltip. Decided in the audit if the
   reference tools disagree.

The page is built on first show (Startup rule). The window's minimum
width must still fit the CPU page; the Memory page fits inside it.

## 3. Data sources (checked on the user's machine, 2026-12-05)

All readable without root. Units are KiB unless stated.

### 3.1 `/proc/meminfo` (every tick)

`MemTotal`, `MemFree`, `MemAvailable`, `Buffers`, `Cached`, `Dirty`,
`Writeback`, `Shmem`, `KReclaimable`, `SReclaimable`, `SUnreclaim`,
`KernelStack`, `PageTables`, `SecPageTables`, `Percpu`, `VmallocUsed`,
`Committed_AS`, `CommitLimit`, `SwapTotal`, `SwapFree`, `Zswap`,
`Zswapped`, `HugePages_Total`, `Hugepagesize`, `Hugetlb`. Extend the
existing zero-allocation parser (`systemdata.cpp` `readMemory` path);
missing fields stay `std::nullopt` (older kernels lack `KReclaimable`,
`SecPageTables`, `Zswap`).

### 3.2 Compressed memory and swap (every tick on the Memory page)

- **zram:** `/sys/block/zram*/mm_stat`, fields 1 `orig_data_size`
  (bytes stored), 3 `mem_used_total` (RAM it takes, bytes). Only zram
  devices listed in `/proc/swaps` count as swap; others (a zram `/tmp`)
  are named in the Compressed tooltip but not in Swap. Device list
  refreshed when `/proc/swaps` changes (the existing `readSwaps`), the
  `mm_stat` files kept open and `pread` from 0.
- **zswap:** `Zswap` (compressed size) and `Zswapped` (original) from
  meminfo.
- **Swap devices:** the existing `/proc/swaps` reader, per-device used and
  size in the Swap tooltip.

### 3.3 Memory modules (once per page open, 3.6)

systemd's udev decodes the SMBIOS type 17 tables at boot into the `dmi`
device's properties, world-readable, while the raw tables
(`/sys/firmware/dmi/entries/17-*/raw`) are root-only. Mission Center
reads the same properties (`udevadm info` on `/sys/devices/virtual/dmi/id`,
`MEMORY_DEVICE_` prefix; its `missioncenter-magpie`, 1.2.0).

- Read through **libudev** (`udev_device_new_from_syspath` on
  `/sys/devices/virtual/dmi/id`, then `udev_device_get_property_value`),
  the public API, rather than parsing udev's private database file. The
  app already loads `libudev.so.1` through KDE Frameworks; linking it
  directly adds no new library (justify in `PLAN.md` per the Dependencies
  rule).
- `MEMORY_ARRAY_NUM_DEVICES` = slots. Per slot `n`: `MEMORY_DEVICE_n_`
  `PRESENT` (0 = empty), `SIZE` (bytes), `FORM_FACTOR`, `TYPE`,
  `SPEED_MTS` (rated), `CONFIGURED_SPEED_MTS` (running), `MANUFACTURER`,
  `PART_NUMBER`, `RANK`, `CONFIGURED_VOLTAGE`, `LOCATOR`.
  Here: 4 slots, 2 present, DDR5, DIMM, 6000 / 6000 MT/s, G Skill
  `F5-6000J3636F32G`, 32 GiB, rank 2, 1.35 V, `Controller0-ChannelA-DIMM1`
  and `ChannelB-DIMM1`.
- **Never shown:** `SERIAL_NUMBER` and `ASSET_TAG` (they end up in
  screenshots and bug reports and help nobody here).
- Firmware strings like "Not Specified", "Unknown", `<OUT OF SPEC>` count
  as missing.

### 3.4 Memory pressure (every tick on the Memory page)

`/proc/pressure/memory`: `some avg10` (share of the last 10 s in which at
least one task waited on memory) and `full avg10` (all non-idle tasks
waited). Missing file (kernel without PSI or `psi=0`): row hidden. Kept
open, `pread` from 0.

### 3.5 DIMM temperatures (Memory page only, rate-limited)

hwmon devices named `spd5118` (DDR5) or `jc42` (DDR4 thermal sensors),
`temp1_input` in m°C. Here two `spd5118` (hwmon9, hwmon10: 36.5 and
34.8 °C).

- These are SMBus reads through the kernel driver, far slower than a
  sysfs counter. Measure one read cold and warm in step 1; read them at
  most every 2 s whatever the interval (the value changes slowly), on
  the worker only.
- Which sensor belongs to which slot isn't reliable from sysfs (SMBus
  address vs. SMBIOS locator), so the row shows the hottest and the
  tooltip lists each sensor by its hwmon device, not by slot.
- No such sensor: row hidden.

### 3.6 Read-once data

Module data (3.3), the hwmon sensor list (3.5) and the zram device list
(3.2) are read on the worker when the Memory page first opens and kept.
Refreshed on a cheap signal only: `/proc/swaps` changing (zram), never on
a timer. Module data doesn't change while the machine runs (memory
hotplug is out of scope; Known limits).

## 4. Values

Every definition here is a proposal until it has been compared with
`free` (procps-ng 4.0.7), htop 3.5.3, KDE System Monitor 6.8.3 and
Mission Center 1.2.0 on this machine (AGENTS.md, Reference projects). The
step 1 data work records each tool's number next to ours in
`docs/PERFORMANCE.md` or the plan, and explains any difference.

### 4.1 In use and Available

- **In use = `MemTotal − MemAvailable`**, the same in the graph, the
  heading of the left column and the composition bar. This is what
  procps-ng's `free` reports as "used" since 4.0, and what the
  Applications page's memory bar already implies.
- **Available = `MemAvailable`**, the kernel's own estimate of memory
  that can be handed out without swapping.
- **(Compressed)** = zram `mem_used_total` of swap devices + `Zswap`: the
  RAM holding compressed pages. It is part of In use, as Windows'
  compressed store is. Tooltip: how much it holds (`orig_data_size` +
  `Zswapped`) and the ratio.
- htop counts used differently (`total − free − buffers − cache −
  SReclaimable + shmem`, roughly). The difference is shared memory and
  the part of the cache the kernel doesn't expect to reclaim; record it,
  don't copy it.

### 4.2 Composition bar

Four segments summing to `MemTotal`, matching Windows' order:

| Segment | Value | Tooltip says |
| --- | --- | --- |
| In use | `MemTotal − MemAvailable` | used by programs and the kernel |
| Modified | `Dirty + Writeback`, capped to the room left | changed file data not yet written to disk |
| Standby | `MemAvailable − MemFree − Modified`, ≥ 0 | cache the kernel can give back |
| Free | `MemFree` | not used at all |

Differences from Windows, said in the tooltips: Available on Linux also
covers Modified (dirty pages count toward `MemAvailable`), and Standby
includes reclaimable kernel caches. If `MemAvailable − MemFree` is
smaller than Modified, Modified is capped and Standby is 0; the sums
always equal `MemTotal`.

### 4.3 The other numbers

- **Committed = `Committed_AS`.** Linux enforces `CommitLimit` only in
  strict overcommit mode (`/proc/sys/vm/overcommit_memory` = 2). In that
  mode show "used / limit" like Windows; otherwise only the committed
  amount, with the tooltip giving `CommitLimit` and saying it isn't
  enforced (mode 0 here).
- **Cached = `Buffers + Cached + SReclaimable`**, `free`'s buff/cache.
  Tooltip: page cache, buffers, reclaimable slab, and that shared memory
  (`Shmem`, tmpfs, GPU buffers) sits in it but can't be dropped.
- **Kernel reclaimable = `KReclaimable`** (falls back to `SReclaimable`).
  Replaces Windows' Paged pool.
- **Kernel unreclaimable = `SUnreclaim + KernelStack + PageTables +
  SecPageTables + Percpu`**, with `VmallocUsed` in the tooltip only until
  the reference check shows whether it overlaps. Replaces Non-paged pool.
- **Swap = `SwapTotal − SwapFree` of `SwapTotal`**, devices in the
  tooltip, zram compression ratio if zram. No swap: "None".
- **Pressure = `some avg10`**, one decimal %, `full avg10` and the 60 s
  and 300 s averages in the tooltip.
- **Speed = `CONFIGURED_SPEED_MTS`**, falling back to `SPEED_MTS`; mixed
  speeds show the lowest with every module in the tooltip. Tooltip also
  gives the rated speed when it differs (memory running below its
  rating is worth knowing).
- **Slots used = present of `MEMORY_ARRAY_NUM_DEVICES`**. Tooltip, one
  line per filled slot: locator, size, type, speed, maker, part number,
  rank, voltage.
- **Form factor:** the modules' form factor (all the same in practice;
  mixed: listed).
- **Reserved = installed − `MemTotal`**: firmware, the integrated GPU's
  stolen memory and memory the kernel keeps for itself at boot. Windows
  calls this Hardware reserved. Tooltip says what it covers. Hidden
  without module data.
- **Huge pages:** if `HugePages_Total` > 0, the reserved pool shows in
  the In use tooltip (it counts as used whether or not anything uses it).

## 5. Sampling

Builds on the CPU page's sampling (`docs/PLAN-CPU-TAB.md` 3,
`docs/PLAN-UPDATE-INTERVAL.md`).

- **Results are page-tagged** as today; a Memory page sample carries a
  Memory part only, and never touches Applications or CPU labels.
- **Applications pauses on the Memory page** exactly as on the CPU page
  (3.2 there): no process walk, no PSS, LibTaskManager released.
- **Memory history fills on every regular tick on every page**, like the
  CPU history: one `meminfo` read (the Applications page already does it;
  the CPU page adds it, a few µs to measure), so the graph has history
  the first time it opens. One fixed 241-point ring with timestamps,
  cadences and breaks, allocated at startup, same half-open 2-minute
  window. The CPU history keeps filling on the Memory page.
- **On the Memory page only:** zram `mm_stat`, PSI, and DIMM
  temperatures (rate-limited, 3.5).
- **Update interval:** see 6.3.
- Visibility, exposure, minimize and Paused behave as on the CPU page.

## 6. Choices (the user's, decided 2026-12-05, decision 26)

1. **Labels:** Linux names in Windows' layout. "Kernel reclaimable" and
   "Kernel unreclaimable" replace Paged and Non-paged pool; In use,
   Modified, Standby and Free stay, with tooltips saying what they mean
   on Linux.
2. **Linux extras:** Swap (with zram ratio), memory Pressure, DIMM
   temperature, and the per-slot tooltip on Slots used. Module type in
   the heading.
3. **Update interval:** the Settings menu's Update Interval submenu also
   shows on the Memory page, with the Memory page's **own** preference
   (0.5, 1, 2, 5 s or Paused), 2 s at every launch, not saved. The CPU
   and Memory preferences don't affect each other; Applications stays at
   2 s. The sampling code from interval step 1 generalizes from "the CPU
   page's interval" to "the shown page's interval".
4. **Graph:** In use only, 2-minute span like the CPU graph (Windows uses
   60 s). Swap is shown as numbers, not on the graph.

## 7. Cost

- Targets (`docs/PERFORMANCE.md`): Applications and CPU idle unchanged
  within noise apart from the measured `meminfo` read on the CPU page;
  Memory page idle at 2 s below the CPU page's; worker time per tick;
  graph sync, paint, hover and resize with a full history; composition
  bar paint; first page open (including the libudev read); RSS/PSS after
  several minutes; DIMM temperature reads cold and warm.
- Paired Release runs against the commit before each step, host load,
  affinity, theme and scale matched; the six theme/scale combinations
  for screenshots.

## 8. Steps

Each step ends with tests, numbers, screenshots (light, dark, the user's
theme, 100% and 150%) and a look by the user before the next.

1. **Data layer and reference check:** the extended meminfo parse,
   zram/zswap, PSI, libudev module read, DIMM sensors, read-once caching,
   page-tagged Memory snapshot. Fixtures: missing fields (old kernels), no
   swap, disk swap only, zram swap plus a non-swap zram, zswap, no PSI,
   no udev data (non-systemd), "Not Specified" firmware strings, empty
   and mixed slots, mixed speeds, no DIMM sensors, huge pages, strict
   overcommit. The side-by-side numbers from `free`, htop, KDE System
   Monitor and Mission Center are recorded and any definition in 4 that
   loses the comparison is brought back to the user.
2. **Page, rail row and graph:** the Memory row and `Ctrl+3`, the page
   built on first show, the memory history ring filling on every page,
   the In use graph with hover, page switching and pausing. Tests drive
   the page with fake snapshots, as `ptm-cpu-mockup` does for CPU.
3. **Details and composition bar:** both columns, the bar and its
   tooltips, row hiding, language and locale handling from cached
   readings (the #100/#105 rules apply from the start).
4. **Update interval on the Memory page:** the per-page preference and
   the submenu shown on Memory (6.3), with the #99 menu rules.

## 9. Known limits

- No udev database (non-systemd systems, most containers): heading falls
  back to `MemTotal`; Speed, Slots used, Form factor and Reserved are
  hidden.
- Virtual machines report made-up SMBIOS data; not a goal (AGENTS.md
  Target), shown as reported.
- DIMM temperatures need the `spd5118` or `jc42` driver bound; many
  boards don't expose the SPD bus to Linux.
- ZFS ARC is counted by the kernel as in use, not cache; htop and
  Mission Center read `/proc/spl/kstat/zfs/arcstats`. Not handled in the
  first version; noted in the In use tooltip when that file exists.
- Memory hotplug isn't watched; module data is read once.
- Committed has no Windows-style limit outside strict overcommit (4.3).
