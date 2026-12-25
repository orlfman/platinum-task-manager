# Plan: Disk page

Started 2026-12-22 by Claude Code (Claude Opus 5.6) at the user's request:
the last major feature set before the feature freeze (decision 44).
Modeled on Windows 11's Performance > Disk page (look only, `AGENTS.md`
Legal). Research started by Claude Opus 5.5 in the same session. The user
answered the layout questions the same day and added five ideas from
drivehealth, the user's own tool (section 6, decision 45). Codex audited it
the same day (`AUDIT.md` #440 to #452) and this version has the answers.

## 1. What Windows 11 shows, and what we show

Windows gives each disk its own sidebar entry with an active time graph, a
transfer rate graph, and a details block: active time, average response
time, read and write speed, capacity, formatted size, system disk, page
file and type. Mission Center shows nearly the same.

We show the same on **one Disk page** with a disk switcher, like Network
and GPU, plus how full each filesystem on it is, totals since the disk was
attached, and temperature where it can be read cheaply. An **All disks** view
shows every disk at once.

We **don't** show:
- **Serial numbers, WWNs, or partition and filesystem UUIDs.** They
  identify the machine and would end up in screenshots. Never asked for,
  stored, logged or shown, and never in fixtures. One exception: Btrfs names
  its sysfs folders by UUID, so finding a filesystem's disks walks through
  them. The name is used to open the folder and dropped (4.5).
- **SMART health, wear and lifetime totals.** That needs root or udisks, and it's a different job from
  watching activity. drivehealth already does it.
- **Virtual devices:** loop, zram (it's on the Memory page), LVM and LUKS
  mappings, software RAID, ZFS volumes and RAM disks. Traffic that reaches a
  listed disk still shows there.
- **Network disks:** NBD, Ceph RBD, iSCSI, Fibre Channel and NVMe over a
  network (4.1). Their traffic is on the Network page.
- **Optical and floppy drives.**
- **Per-app disk use.** See section 10.

Nothing on this page changes a disk: no eject, unmount or SMART tests.

## 2. Layout

The user's choices (section 6). Exact sizes are settled on the mockup
(section 8, step 2):

```
[ Disk 2                                                         v ]
NVMe SSD                                        WD Black SN850X 4TB
Active time                                                   100%
+----------------------------------------------------------------+
|                                                                |
|                                                                |
+----------------------------------------------------------------+
Transfer rate                                             500 MB/s
+----------------------------------------------------------------+
|                                                                |
+----------------------------------------------------------------+
Over 2 minutes
Active time      Response time          Capacity      3.6 TB
12%              0.4 ms                 Temperature   39 °C
| Read speed     : Write speed          Data read     2.3 GB
| 212 MB/s       : 18 MB/s              Data written  3.1 GB
                                        System disk   No
/home            [####................]  615 GB of 3.6 TB (17%)
```

- **Sidebar:** a **Disk** row after Memory. Disk is `Ctrl+5`, Network moves
  to `Ctrl+6` and GPU to `Ctrl+7`. Change every place that names a shortcut
  or a row number, including tests, tools and older plans' current rules.
  Icon `drive-harddisk`, fallback `QStyle::SP_DriveHDIcon`, through
  `RailIconEngine`. Check it in Breeze, Breeze Dark and `--theme current`.
- **Switcher:** a `QComboBox` with "All disks" first, then "Disk 1", "Disk 2"
  and so on, like the GPU page. Hidden with one disk. Model and mount point are in each item's
  tooltip.
  - **Order and numbers:** system disks, other fixed disks, then removable
    ones. Fixed disks go by sysfs device path, which follows the physical
    slot. Removable ones go by `diskseq`, the order they were connected in, so
    a new USB stick always gets the last number. Before Linux 5.15 the inode
    number of 4.1 stands in, which also grows. The kernel's own names
    (`nvme2n1`) can change between boots. They only break ties, and appear
    only in the heading's tooltip.
  - Numbers are positions, never keys. Everything else uses the identity in
    4.1.
  - Rebuild only when disks or mounts change, never on a normal reading.
  - **Default selection:** the first system disk, else the first disk. The
    choice lasts for the window's life and follows the disk when the order
    changes. If the disk is removed, choose by the same rule.
    "All disks" is never chosen automatically.
  - **"All disks" with disks going away:** down to one disk, its page shows
    and the switcher hides. A second disk coming back brings the switcher
    back and keeps that page.
  - With no disks the page shows "No disks found" and nothing else. Before the
    first list arrives it's blank.
- **All disks:** replaces everything under the switcher with one row per disk.

  ```
  [ All disks                                                    v ]
  Disk                          Active      Read     Write  Fullest
  1  Samsung 990 PRO 4TB           2%    0 KB/s   16 KB/s  /      6%
  2  WD Black SN850X 4TB          12%  212 MB/s   18 MB/s  /home 17%
  ```

  - **Fullest** is the filesystem with the highest percentage on that disk,
    compared before rounding, with a small bar in the list's colours. Ties go
    by the list's order. Nothing mounted: empty. Mounted without a usable
    number: "—". Filesystems without a value don't take part, and the cell's
    tooltip then says "Some filesystems on this disk couldn't be checked."
    Boot partitions (`/boot`, `/boot/…`, `/efi`) only count when a disk has nothing
    else: they are small, so a kernel or two made the system disk show `/boot`
    instead of `/` (user, 2026-12-22). The disk's own page lists them as before.
    A tooltip on the column's header explains all this (user, 2026-12-22).
  - A disk without a reading shows "—" and keeps its row. Values never change
    the column widths.
  - **Everything is readable, and Fullest gets all the extra width** (user,
    2026-12-22, on the mockup). The other columns are as wide as their texts,
    Fullest at least as wide as its longest name, and a wider window makes the
    bars longer. Nothing is cut off down to the page's floor of 548 px. Only
    very long names can run out of room there. Then the longer one shortens,
    never a number, and the tooltip has it in full.
  - **The user can drag the columns** (user, same day). Only the column before
    the divider changes, and Fullest makes up for it, so the table always
    fills the window and never scrolls sideways. No column can disappear. A
    double click fits the contents. The widths last as long as the window, or
    until the font changes.
  - Clicking a row, or Enter on it, opens that disk. Up and Down move between
    rows. Rows stay in disk order and don't move with the values.
  - **The rates cost no extra reads.** They come from the readings that
    already run for every disk. Space does: every eligible filesystem once
    every 10 s while this view shows. Nothing is painted unless a shown value
    changed.
  - No temperatures. Reading all six here would take about 40 ms every 10 s.
  - Long names shorten as in the heading. Many disks scroll inside the table
    and never make the window taller. It fits `W_page` like the rest.
- **Heading above the graph,** like the CPU and GPU pages: the type on the
  left (4.4), the model on the right, "WD Black SN850X 4TB".
  - **No mount point after the model,** here or on All disks (user,
    2026-12-22, after seeing the sketches). The filesystem list and the
    Fullest column already show it. Two identical drives are told apart by
    their number and those mount points.
  - **Main mount point,** for the switcher's and the rows' tooltips
    (drivehealth's rule): `/` if the disk has it, else `/home`, else the mount
    of its biggest mounted partition, else none. The shortest path isn't used,
    because it can name a disk after a tiny partition.
  - **Short model names,** also from drivehealth: "Samsung SSD " becomes
    "Samsung ", "WD_BLACK " becomes "WD Black ", " with Heatsink" goes, and a
    whole number of thousands before "GB" becomes TB ("4000GB" is "4TB").
    Exactly these rules. Every other name stays as it is.
  - When it still doesn't fit, elide it. No model: the type stands in, "USB
    drive".
  - **Tooltips:** a disk in the switcher and its row on All disks have the
    full model and the main mount point. The heading adds the kernel name,
    also when the model fits. The Fullest cell describes its own filesystem,
    which needn't be the main one. "All disks" itself has none, except the
    note when more than 32 disks are attached.
  - Models and mount points are untrusted text: always shown as plain text,
    also in tooltips.
- **Mount points** under `/run/media/<user>/` and `/media/<user>/` show only
  the last part, so the user name isn't in screenshots. That part can itself
  be the filesystem's UUID. If it has the exact shape of one
  (#494, a label like `2026-12-22` hasn't), show "Removable volume" everywhere, tooltips and
  accessible names included. Otherwise only a filesystem row's own tooltip
  has the whole path.
- **Active time graph:** 0 to 100%, one filled line in the accent colour.
- **Transfer rate graph,** about half as tall: Read solid, Write dashed,
  with the Network page's colours, fills, legend marks and drawing order.
  Share that code instead of copying it (section 8, step 2).
  - **Scale:** the next value on a 1, 2, 5, 10, 20, 50, 100, 200, 500 ladder
    per binary unit, above the larger line's maximum in the visible 2
    minutes, never below 100 KB/s. Labelled at the top right.
- Both graphs share one time axis and one hover position. The tooltip shows
  the time, active time, read and write.
- **Units:** bytes, in the app's binary units with "KB", "MB", "GB", "TB"
  (decision 26). A 4 TB disk therefore reads "3.6 TB", as in Windows. Rates
  add "/s", and anything below 1 KB/s shows as "0 KB/s". Percentages have no
  decimals. Above 0 and below 1 shows as "< 1%".
- **Rows a disk can't have are hidden**, as on the other pages (no
  temperature sensor). A row whose value is missing right now shows "—".
- **Filesystem list,** full width under the readouts: one row per mounted
  filesystem with its mount point, a usage bar, and "615 GB of 3.6 TB (17%)".
  - `/` first, `/home` second, then by mount point. **Every filesystem gets
    its row and bar.** Three rows are visible and the list scrolls past that,
    by wheel and keyboard.
  - The page keeps room for the most rows any listed disk needs (up to
    three), so switching disks doesn't move the graphs.
  - Bar: drivehealth's steps in the colour scheme's own colours (decision 32).
    The accent below 70%, NeutralText from 70%, halfway to NegativeText from
    85%, and NegativeText from 95%. The whole bar has one colour, in both
    views (drivehealth colours it by segment). The user judges them on the mockup, also
    in the Breeze and Platinum themes. The percentage is always there as text, so colour is
    never the only sign.
  - The row's tooltip has the full mount point, filesystem type and free
    space.
  - Nothing mounted: "Not mounted" in place of the list. Not known yet, or
    `mountinfo` unreadable: nothing there, never "Not mounted".
    A disk without a row while a pool is mounted that can't be traced to all
    its disks says
    "Can't tell if it's mounted" (#493). Its boot partition isn't taken for
    the only one either.
- **Width and height:** fits `W_page` (584 px Platinum, 548 px floor) with
  long models, long mount points and translated strings. Two graphs and three
  rows must not raise the window's minimum height. If they do, show two rows
  of the scrolling list before shrinking the graphs. Check it on the small
  screen fixtures and at 150%.
- **Settings:** its own Update Interval override, like the other pages.

## 3. Data sources

Checked on the user's machine on 2026-12-22, kernel 7.3.9, read-only, as the
user, with no root.

- **Disks:** six NVMe drives and one SATA SSD, all ext4 apart from a vfat
  `/boot`, plus `zram0`. No LUKS, LVM, RAID, Btrfs, hard disks or USB disks.
- **Power:** every disk has `power/control` = `on`, so none runtime-suspends
  here. Other machines' disks do.
- **`drivetemp`** isn't loaded, so the SATA disk has no temperature.

**Measured cost.** One run each in a small C++ program, kept-open
descriptors, medians. Codex's repeat gave the same
picture (`docs/PERFORMANCE.md`, 2026-12-22).

| Read | CPU | Wall |
| --- | ---: | ---: |
| `/proc/diskstats`, back to back | 8 µs | 8 µs |
| `/proc/diskstats`, every 50 ms | 58 µs | 61 µs |
| all seven `/sys/block/*/stat`, back to back | 6 µs | 6 µs |
| all seven `/sys/block/*/stat`, every 50 ms | 37 µs | 39 µs |
| `statvfs()` of one mounted ext4, back to back | 0.7 µs | 0.8 µs |
| one NVMe temperature, every 3 s | 18 to 56 µs | **0.3 to 12 ms** |

**The temperature read is the slow one.** It takes 0.3 to 0.5 ms on the
SN850X, 4 ms on the SN770, 9 ms on the 980 PRO and 12 ms on the 990 PRO. A
second run with pauses from 20 ms to 5 s gave the same times for every pause.
Only reads straight after each other were faster (about 0.5 to 0.8 ms on the
Samsungs). Why isn't known, and nothing here shows whether the read takes the
drive out of a power saving state.

| Value | Source | Rules |
| --- | --- | --- |
| Disk list | `/sys/block/*` with `device`, `hidden`, `size` | Section 4.1. |
| Identity | the disk's sysfs node (its inode) and `diskseq` | Section 4.1. |
| Counters | `/sys/block/<disk>/stat`, one kept-open descriptor per disk | One `pread` per disk per reading. Cheaper than `/proc/diskstats` here, which also formats every partition. Take the time right after each read. |
| Counting on | `queue/iostats` | Anything but `1`: "This disk doesn't report activity", never 0%. **Slow thread only**, like everything in `queue/` (section 5). |
| Capacity | `size` × 512 | Always 512-byte sectors, whatever the disk uses. |
| Model | `device/model` | For SATA the sysfs value is cut to 16 characters ("Samsung SSD 860"), so prefer udev's `ID_MODEL_ENC`, decoded and trimmed. Optional `libudev`, as today. |
| Type | Section 4.4 | |
| Mounts | `/proc/self/mountinfo` | Device numbers and sources, mapped to disks as in 4.5. |
| Space | `statvfs()` | Section 4.5. Never on the sampling worker. |
| Temperature | the disk's own `hwmon*/temp1_input`, limits from `temp1_max` and `temp1_crit` | Section 4.6. Never on the sampling worker. |
| Changes | udev monitor for `block`, `poll()` on `mountinfo` | Section 5. |

**Reference projects** (`AGENTS.md`), read at these versions:
- **Kernel** v7.0: `Documentation/admin-guide/iostats.rst`,
  `Documentation/block/stat.rst`, `block/genhd.c`, `drivers/nvme/host/hwmon.c`,
  `drivers/nvme/host/multipath.c`, `fs/fat/inode.c`,
  `Documentation/hwmon/drivetemp.rst`. The machine runs 7.3.9. Codex
  compared `part_stat_show()` and `nvme_hwmon_read()` with v7.3: identical.
- **Mission Center** v1.2.0 with magpie `a5272b3c`,
  `platform-linux/src/disks/`: same `stat` file, and active time and response
  time computed as below except for the differences in 4.3. It skips devices
  by name prefix.
- **btop** v1.4.8, `src/linux/btop_collect.cpp`: `io_ticks` over elapsed time
  for activity, and `statvfs()` in a separate task per mount, because it can
  hang.
- **htop** 3.5.3, `linux/Platform.c`: `/proc/diskstats`, skipping `dm-`,
  `loop`, `md` and `zram`.
- **ksystemstats** v6.8.4, `plugins/disks/disks.cpp`: volumes through Solid,
  rates from `/proc/diskstats`, 512-byte sectors.
- **Resources** `45b4c12`, `src/utils/drive.rs`: types from the name,
  `queue/rotational` and `removable`.

All five use 512-byte sectors.

**drivehealth** `8858ebc` (the user's own, GPL-3.0,
`~/Files/Archive/projects/drivehealth`) is where the main mount point, short
model names, usage colours, temperature limits and the all-disks idea come
from: `find_drives()`, `short_model()`, `usage_paint()`, `temp_paint()`. Its
`local/docs/` has the audits of those rules.

## 4. Values

### 4.1 Which disks

List a `/sys/block` entry when **all** of these hold:
- it has a `device` link. This drops `loop`, `zram`, `dm-`, `md`, `zd`,
  `ram` and `nbd` without a list of names;
- `hidden` is 0 or missing. The separate paths of a multipath NVMe disk are
  hidden, and the combined disk is counted (`nvme_mpath_start_request()`);
- `size` is above 0, so an empty card reader isn't listed until a card is in;
- it isn't optical (`sr*`), floppy (`fd*`) or an eMMC boot area
  (`mmcblk*boot*`);
- **it's proven local** (#440). A `device` link isn't proof: Ceph RBD and
  NVMe over TCP have one too.
  - NVMe: the controller's `transport` is `pcie` (or `apple-nvme`). A
    multipath disk's parent is a subsystem. All controllers linked there must
    be local, and it's listed once.
  - Everything else: walk the real parents. A `session*` (iSCSI) or `rport-*`
    (Fibre Channel) folder on the way means network, and so does a SCSI host
    with an `srp_host` folder (InfiniBand SRP, #459). Then some parent
    has to be on a hardware or guest bus: `pci`, `usb`, `mmc`, `virtio`,
    `xen`, `vmbus` or `platform`.
  - Not proven means not listed, so nothing here ever sends it a command or
    asks its filesystems. That can hide an unusual local disk (section 10).

**Don't filter on `/sys/devices/virtual/`.** A multipath NVMe disk lives
there too.

**Identity** (#441) is the inode of the disk's sysfs folder plus `diskseq`.
- The kernel never reuses that inode number while it runs, so another disk
  with the same name, slot and device number still differs. Without
  `diskseq` (before Linux 5.15) the inode is enough, except for a card
  swapped in the same reader, which then can't be told apart.
- Read everything through one opened folder, and check `diskseq` before and
  after. If it changed, read that disk again.
- An open `stat` fails with `ENODEV` once its disk is gone, so it can never
  show another disk's numbers. Only readers with exchangeable media (`events`
  or `removable`) can change under an open file. For those, and when those two
  can't be read, read `diskseq` after every `stat` and drop the reading if it
  changed.
- Only a missing `diskseq` means an old kernel. One that can't be read proves
  nothing, and the disk counts as unreadable (#457).
- A new identity starts with an empty graph and no baseline.

### 4.2 Rates and totals

- Read and Write are the change in sectors × 512 ÷ elapsed seconds. Elapsed
  time comes from the same clock as the Network page, taken per disk.
- **Fields of `stat`,** counted from 1: reads 1, read sectors 3, read ms 4,
  writes 5, written sectors 7, write ms 8, busy ms 10. Field 9 is the number
  of requests under way right now and may fall. Fewer than 11 fields, more
  than one line, or any field that isn't a number or doesn't fit: no reading.
  More numbers at the end are fine.
- Totals are the raw counters × 512. The labels stay "Data read" and "Data
  written", and a tooltip on each explains the period (user, 2026-12-22):
  "How much has been read from this disk since boot, or since it was connected
  if that was later." and the same for written.
  - One wording for all disks, because nothing shows when counting began.
  - Readers with exchangeable media: "…from the cards in this reader…",
    since a new card doesn't reset them.
  - Seen with counting off (4.3): add "Some activity wasn't counted."
- Completed requests and sectors never wrap in practice. Any of them going
  backwards, a new identity, a failed read (`ENODEV` after unplugging),
  suspend, no time passed, or a gap over 2.25 times the longest interval
  since the last point breaks the line, and the next reading is a fresh
  baseline (same rules as Network section 4). A quick details-only reading
  keeps the baseline, unless it shows one of these, no time passed included.
- Discarded (trimmed) sectors are never counted as written.

### 4.3 Active time and response time

- **Active time** = change in `io_ticks` ÷ elapsed ms, as `iostat`'s `%util`.
  - The millisecond fields are printed as 32-bit values and wrap. Subtract
    each as `quint32` first, then widen and add.
  - Clamp small excess to 100%. A change larger than the elapsed time plus the
    greater of 10% and 100 ms is not a real value: active time shows "—" and
    only its own line has a gap. Read, write and response stay valid.
  - Since Linux 5.0 this is an estimate that can come out low, and an SSD
    works on many requests at once, so **100% doesn't mean it can't go
    faster**. The tooltip says: "How much of the time this disk had something
    to do. Fast disks can do many things at once, so 100% doesn't always
    mean it's at its limit."
- **Response time** = change in (read ms + write ms) ÷ change in (reads +
  writes finished).
  - **Discards and flushes are left out,** unlike Mission Center. They aren't
    the reads and writes the row is about, and a trim sends so many that they
    drown the rest: since startup this machine's SATA disk finished 28,522
    discards (27.6 s) against 1,754 reads and writes (0.7 s).
  - Active time does include them, because the disk really is busy. A trim
    can therefore show 100% active with nothing read or written.
  - No finished reads or writes: "—", since there's nothing to average.
  - The two ms fields are whole milliseconds, so cutting them off can move the
    average by up to 2 ms ÷ requests. From 20 requests up show one decimal, and
    "< 0.1 ms" below that. Under 20 requests show whole milliseconds, and
    "< 1 ms" below 1. So 8 ms over 20 requests is "0.4 ms", over 19 "< 1 ms".
- **Counting off** (#442). An administrator can write 0 to `queue/iostats` at
  any time, with no event. The counters then stand still and look idle.
  - Every scan checks it, and there's one when the page opens and every 10 s
    while it's shown. Not in the background, where it would cost a wakeup.
  - If it's off, the time since any counter last moved is unknown, so take
    those points off the end of the graph. Points that only look like zero
    after rounding stay (#460).
  - **Before the first check** (#456), a disk whose counters stand still shows
    "—", not 0%. Moving counters prove that they count. After that the last
    answer holds until the next check, also while another disk holds up the
    scan. Turning counting off takes an administrator. Show "This disk doesn't report
    activity" on its page and "—" on All disks. Turned on again: a fresh
    baseline.
  - Off and on again between two checks can't be noticed.

### 4.4 Type

First match wins:
1. `nvme*`: "NVMe SSD".
2. `mmcblk*`: `device/type` `SD` is "SD card", `MMC` is "eMMC".
3. `vd*` and `xvd*`: "Virtual disk". They can claim to rotate, so this comes
   before the next rules.
4. On a USB path: "USB drive".
5. `queue/rotational` 1: "Hard disk".
6. `queue/rotational` 0: "SSD".
7. Otherwise the row is hidden.

`queue/rotational` is read on the slow thread too, once.

**Removable** for sorting means on a USB path, an SD card, or `removable` = 1.

### 4.5 Space, mounts and the system disk

- **From mount to disk:**
  - Read `mountinfo`. A mount belongs to a block device by its device number,
    or, for Btrfs and other filesystems with an anonymous number (`0:x`), by
    its `/dev/…` source.
  - Go from a partition to its parent, and from `dm-` or `md` through
    `slaves/`, down to disks from 4.1. Bound the depth at 10 and keep a
    visited set.
  - **Btrfs** reports only one member as its source (#446). Find the folder
    under `/sys/fs/btrfs/` whose `devices/` has a link to that device number,
    and take every member there. If none or more than one matches, use the
    one known member, and say in the tooltip that other disks may be part of
    it.
  - A member that can't be resolved makes the system disk unknown, never
    "No". A filesystem that's partly on something unlisted is shown, and never
    asked for its space.

- **System disk:** every disk that `/` reaches. With RAID that's several.
- **One row per filesystem,** each once. Bind mounts and Btrfs subvolumes
  repeat the same filesystem. Its mount point is `/`, else `/home`, else the
  shortest, with alphabetical order for ties. The whole filesystem goes before a
  bind mount of one of its folders, however short its path. A place that's
  covered by another mount comes after every one that can be reached (#495).
  - Used is `f_blocks − f_bfree` and free is `f_bavail`, both × `f_frsize`, as
    `df` does. The size shown is `f_blocks`, and the percentage is `df`'s:
    used ÷ (used + free), rounded up, so anything above 0 is at least 1%.
    Check the multiplication for overflow. Nothing to divide by means no
    percentage. Used and free don't add up to the size,
    because some space is reserved for the system.
  - **A filesystem spread over several disks** appears on each of them with
    its full numbers, and the tooltip says "Shared with Disk 3".
  - **ZFS and bcachefs are filesystems like any other** (user, 2026-12-22): a
    row on every disk they're on, with space, and the system disk is known.
    That they were missing from the first version was a gap, not a feature
    left out, so the freeze doesn't apply (#498).
    - **bcachefs:** `/sys/fs/bcachefs/<name>/dev-*/block` lists the devices. The
      mount has the first device's number up to Linux 6.17 and one of its own
      in 1.40, then the source (`/dev/sda1:/dev/sdb1`) names them. A device
      without `block` is missing. `bch2_statfs()` answers from memory.
    - **ZFS:** nothing in `/sys` or `/proc` says which disks a pool is on.
      `zpool list -HvPLp` does, asked by the scan thread at most every 30 s.
      Spares don't count until used. All datasets of a pool are one row, and
      its devices are looked up once for all of them (#502).
    - An answer counts only while no mount and no disk has changed since before
      the question, because another pool can take over the name and another
      disk the path. After a change it's asked again before the row is shown.
      No answer, no row (#499).
    - **Space of a pool** comes from `zfs list` for its first dataset. `df`
      knows only one dataset: 1% where the pool was at 16%. `zpool`'s own
      numbers count RAID-Z parity. Available doesn't include what the first
      dataset has reserved for itself, which is used already. When its
      refquota cuts available off, a dataset below it without limits tells
      instead. Without one there are no numbers (#500). The two numbers
      count only if the pool has written nothing between them: ZFS changes
      its space only in `spa_sync()`, and `/proc/spl/kstat/zfs/<pool>/txgs`
      shows which transaction group was written last (C) and whether one is
      being written (S). Comparing the first dataset isn't enough, it can
      change and change back. Two tries, then the last value stays until it's
      too old (#503). The same without that file (`zfs_txg_history` 0). Before every further question and every look at `txgs`: does
      anybody still want it, are the mounts the same and the disks ready
      (#504, #506)? While it's being written nothing is asked, only looked
      at once more after 20 ms (#505), which end as soon as nobody wants it
      any more (#508): one sleep that a stop, a new look or a change of mounts
      wakes up, not a question every few ms (#509).
    - With `/` on ZFS the pool is asked before the first list of disks, for 3 s
      at most, because the system disk is selected first. If it's known only
      later, it's selected then, unless the user has chosen. Picking the disk
      that's already shown is a choice too (#501).
    - The tools come from system folders only, with an empty environment, for
      3 s at most. On a hard disk the first request waits until it's awake,
      as for vfat. Disks without a motor (cache, log) don't have to be busy.
    - Without the tools or without access to `/dev/zfs`: "Can't tell if it's
      mounted". The same for disks without a row while a device is missing
      from a ZFS, bcachefs or Btrfs filesystem, since it may be that disk.
    - Not traced: which pool a mounted ZFS volume (`/dev/zd0`) is in.
- **Only ask a filesystem that can answer from memory** (#444, #445).
  Network mounts can hang for minutes, FUSE asks another process, autofs
  mounts things, and some answers come from the disk itself.
  - By type: ext2, ext3, ext4, xfs, btrfs, f2fs and exfat, on listed disks
    only. Read a type's kernel code before adding it.
  - **vfat** counts its free clusters by reading the disk, once per mount
    (`fat_statfs()`). On a disk without a motor just ask (#523, user,
    2026-12-23): NVMe, SD cards, eMMC, disks whose `rotational` is 0, and USB
    disks whose medium is removable and that don't give a speed in
    `device/vpd_pgb1` (#524). `rotational` alone won't do for those: it's 1 for
    every stick that says nothing. Hard disks in cartridges give their speed. On any other disk, make the
    first request only when the disk finished a read or write in the last
    10 s, judged at the moment of asking. Being busy isn't enough: it could be
    spinning up (#471). Until then the row has no bar.
  - **NTFS** (#510, user, 2026-12-23): `ntfs3` answers from memory (v5.15 to
    v7.3), and so does `ntfs` since Linux 6.9, first as `ntfs3`'s other name,
    since 7.1 as a new driver. The old `ntfs` reads its bitmap, so it's
    treated like vfat. `fuseblk` is mostly ntfs-3g, which keeps the number,
    but another program answers and can hang. So `stat -f` asks, for 3 s at
    most, with the opened mount as its standard input instead of a path. On a
    disk with a motor or a removable one it's treated like vfat as well. All
    zero means this user may not ask (`fuse_statfs()`).
    - The tool ends with the app (`PR_SET_PDEATHSIG`), or it would keep the
      disk from being ejected (#511). One that can't be killed is waited for
      by a thread that sleeps until it has gone (#513), and nobody asks for
      the same mount again before that. Without a thread to be had the next
      question looks whether it has gone (#515).
  - **Order of a look** (#512, #516): what the kernel answers, then other
    programs, then mounts that took a second or more the last time. Programs
    and slow mounts each go by turns, the one asked longest ago first. Slow
    ones start only within the first 5 s, but one that has waited for 20 s
    goes before the other programs. That has to be one that can be asked: on a
    disk that's shown and awake (#519). They're tried oldest first.
  - **Whether a disk is there and awake is checked once** in a look, right before
    it's asked (#521, #522, #526). Opening the mount before that doesn't touch
    the disk. After it comes how long ago the disk did something, because the
    check can take its time (#528), and at the very end whether anybody still
    wants the answer. The files that say it are looked up when the disk is listed
    (`Disk::power`). If one of them is gone, all of the way up is looked at. A new look comes every 10 s, so everything
    gets its turn. After a ZFS pool that took that long the other pools wait
    for the next look.
  - Every other type shows its mount point
    without a bar or numbers, never "Not mounted". The same goes for a
    failed or late read.
  - Also not one that's covered by another mount, or whose path leads through
    a type that can hang. Follow the parents in the mount list up to `/`. A
    list that can't be read whole proves nothing (#472).
  - Nor when any disk under it is unknown, unavailable or not the same one any
    more. Btrfs counts as unknown unless `devices/` and `devinfo/` list the same
    number of devices and every `missing` is 0 (#470). A multipath disk needs
    all its controllers awake.
  - Skip it when any disk under it, or a parent of one, is
    runtime-suspended. That doesn't show whether a hard disk's motor is off,
    which is why the types above matter more.
- **Ask the mount we mean, not the path** (#444). Something else can be
  mounted over the path between the scan and the call.
  - Every mount above it must be a local type too, or walking the path can
    hang.
  - Go there one folder at a time with `O_PATH | O_NOFOLLOW`, which starts no
    automount and follows no link. After each step compare the mount ID in
    `/proc/self/fdinfo` with the scan. `fstatvfs()` the last handle and close
    it at once. If anything doesn't match, skip it and scan again.
  - The kernel reuses that ID soon after an unmount. So before every
    step into a folder, and after the last one, `poll()` the list's own file: if
    anything was mounted since it was read, start over. The open handle keeps
    the mount from then on (#472).
  - **Order of the last checks:** identity and power state, then the age of the
    last read or write, then whether anybody still wants the answer. The checks
    can take a while themselves, so the last question comes last, before the
    request and again before its answer is kept (#468 to #471).
  - A value outlives a change of mounts, or a time when the page was closed and
    nobody watched for one, only when `STATX_MNT_ID_UNIQUE` (Linux
    6.8) says it's the same mount. That also decides whether vfat has counted
    its clusters already. Older kernels ask again.
  - A source like `/dev/sda1` is looked up inside `/dev` only
    (`openat2()` with `RESOLVE_BENEATH` and `RESOLVE_NO_XDEV`).
- **Never keep a descriptor open inside a mounted filesystem.** It would stop
  the user from ejecting the disk.
- One request per filesystem, also when several disks share it.
- **How often:** when the page opens, the disk or mounts change, and then
  every 10 s for the selected disk, or for all of them on All disks, while the
  page is shown and not Paused.

### 4.6 Temperature

- **Only on the Disk page, only the selected disk, every 10 s,** the rule the
  user already chose for memory modules (decision 26). Never on All disks, in
  the background, while hidden or while Paused.
- **NVMe:** `temp1_input` ("Composite") from the `nvme` hwmon device whose
  parent is this controller. Every read sends a command to the drive
  (`nvme_hwmon_get_smart_log()`).
- **SATA SSD:** the same through `drivetemp`, if the user has loaded it. We
  never load it.
- **Hard disks: no temperature.** The kernel's own documentation says that
  reading it can keep some disks from ever spinning down.
- **USB drives:** none.
- **Multipath NVMe:** none. It has several controllers, and none of them is
  the right one.
- **Skip it, limits included,** when `power/runtime_status` of the disk or
  any parent up to the PCI device is anything but `active` or `unsupported`.
  Here the disk and its controller both say `unsupported`, and only the PCI
  device two levels up says `active`, so checking the first two isn't enough.
- Reject values outside −40 to 125 °C. Stop after three failures in a row
  until the page is opened again, like the memory module sensors.
- **Colours follow the drive's own limits,** as in drivehealth, through
  `temperaturecolors_p.h` (its colours only, not the CPU's limits):
  NeutralText from 15 °C below its warning limit (`temp1_max`), NegativeText
  from that limit or the critical one (`temp1_crit`), whichever is lower.
  - The limits differ a lot. Here the SN850X warns at 90 °C, the SN770 at 84 °C
    and the Samsungs at 82 °C.
  - A `temp1_max` above `temp1_crit` contradicts itself: ignore it in colour,
    tooltip and accessible text (#448, #479).
    Without a usable `temp1_max`, only NegativeText from `temp1_crit`. Without
    either, plain text. Never assume a limit. Ignore limits outside 40 to
    120 °C.
  - "From" includes the limit itself. Round value and limits to whole degrees
    first and compare those, so colour and text always agree. 89,850 m°C is
    90 °C.
  - Read both on the slow thread, once per visit to the disk's page. On NVMe
    `temp1_max` is a command to the drive too (`nvme_get_temp_thresh()`), and
    an administrator can change it.
  - The tooltip gives the limits it has: "This drive's warning limit is
    90 °C and its critical limit 94 °C." The accessible text also says when
    one is reached.

## 5. Sampling

**Graph readings.** The same rules as Network in
`docs/plans/PLAN-BACKGROUND-GRAPHS.md` §3.1, including when a reading is due, seeds,
gaps and hidden windows.
- **Every listed disk records from launch,** on every page, so switching
  disks shows a full graph. Reading `stat` doesn't touch the disk.
- **Runtime-suspended disks are read as well.** `part_stat_show()` only adds up
  numbers in memory. A disk that worked and then fell asleep shows that work.
- **One task for Disk and Network** when both are due, after the page's own
  result: `NetworkHistory` with `diskCadence` set. It reads the disks first, with
  a time of their own, so a slow network driver can't delay them, and
  stopping Network doesn't stop them. `SampleKind::DiskHistory` is for the
  disks alone. Measured: a second task wakes the app 2.3 times a second more
  (`docs/PERFORMANCE.md`).
- **Watching for disks needs no timer** (#484): `watchDisks()` says whether a disk
  would record if there was one. The monitor and the scans follow that, the
  timer only runs while there is one. The list starts and stops it.
- **Listen first, then scan** (#482), or a disk that arrives in between is missed.
- **Off or Paused ends everything** (#483): a reading that hasn't started
  (`diskStop`, apart from the other graphs', also in the page's own task, which
  goes on for them after hiding), a scan before its next disk or `queue/`
  read, and the retries. A stopped scan never reports again and never goes on,
  even when the next one is already waiting: that one lists the disks anew. A list that never reached the worker is handed over
  next time. Nothing waits for a disk.
- **In the background only the graphs.** No mounts, no space, no temperature,
  no scans by the clock. The udev monitor finds new disks, a failed reading asks
  for a scan, and each visit to the page scans anyway.
- **Coming back to the page** (#468): a second descriptor of the mount list,
  polled only then, tells whether anything was mounted meanwhile. If not, the
  sizes show at once. If so, only the names do until the next look has
  confirmed them. While the page is open, a mount event leaves the sizes
  as they are until that look reports, normally after 200 ms and never
  beyond their 30 s.
- **Preferences > General** gets a sixth switch, **Disk**, on by default,
  between Memory and Network: "How busy your disks are and how fast they read
  and write." Saved as `RecordDisk=true`, parsed like the others.
- Disk Paused stops its readings and the watchers, and leaves one gap.
- **This adds Disk to decisions 42 and 43** and to the hidden window exception
  in `AGENTS.md`, with the same rules. Nothing starts before the settings are
  loaded and the first page result is in.
- **Disk is due on its own** (#452). `startHistories()` returns early when
  Network isn't due, so a Disk task after it would starve. Each history gets
  its own check, cancellation and timestamps.

**Slow reads get their own thread,** from step 1 on. Three things can block:
- `statvfs()` and temperature: 12 ms normally, and up to the drive's command
  timeout when it's failing.
- **`queue/iostats` and `queue/rotational`** (found while checking #442).
  Reading them waits for the queue's `limits_lock` (`queue_attr_show()`), and
  `sd_revalidate_disk()` holds that while it sends commands to the disk. One
  USB disk that doesn't answer would freeze every page if the sampling worker
  read them. Not every file in `queue/` takes that lock, but we read them all
  here (#453). So does the whole disk scan, and the worker reads only `stat`
  and `diskseq`.
  - The scan lists the disks first, from files that never wait, and reads
    `queue/` after that. A disk that hangs is still listed, without "SSD" or
    "Hard disk". What's known is published after every single read.
    Until it answers, no new disk appears and nothing is refreshed, but graphs
    and other pages keep going.
  - `queue/rotational` is read once per disk, and only where the type depends
    on it (#465), or whether a USB disk with a fixed medium has a motor
    (#523). Not for NVMe, sticks, cards or virtual disks.
  - After closing, the thread asks no disk anything more (#455, #466).

Rules (#447):
- One thread for the window's life, started with the first scan, sleeping
  otherwise. At most one request under way, and only the newest need waits
  behind it. While a call is stuck, nothing piles up.
- **Requests carry what they were for:** the disk's identity, the visit
  number and the number of mount changes so far. Before every single call,
  again when it returns, and once more in the window, compare them with what's
  current. A late answer is dropped before it's stored, not only before it's
  shown (#468). A → All → A,
  Pause, or a remount make the old answer worthless.
- A change of mounts counts at once, the new look waits 200 ms for the end of
  a burst.
- **The temperature has its own 10 s,** from one request to the next, timed by
  the scan thread whatever else causes a look. It's shown before its limits are
  read (#469, #477). A limit counts as read only after the checks that follow
  it, otherwise it's read again next time. One that fails is tried again with
  the next two temperatures and doesn't hold back the other limit (#496). A change of mounts doesn't discard it: it belongs to the
  drive (user, 2026-12-22).
- Values are stamped before the request, so they're never younger than they
  look.
- **The page drops them after 30 s itself** (#486), with a timer set to the
  oldest one, and at once when it's opened, resumed or shows another disk. A
  reading that never comes can't keep them. Paused shows what it had.
- **Another disk that comes or goes isn't a new visit** (#485), as long as the
  one that's shown stays. A visit starts with the page, the end of a pause and
  another selection.
- **Findings carry the number of the disk list they're for** (#489), next to the
  visit and the mounts. A changed list makes older ones worthless on the scan
  thread and in the window. A size goes at once when a disk under it is gone or
  can't be confirmed.
- **A paused page doesn't change.** Lists that arrive meanwhile wait and are
  applied in order afterwards (#473).
- Each value is delivered as soon as it's ready and **expires 30 s after it
  was read**, also when no answer ever comes. An expired space value keeps
  its row and loses the bar. Paused keeps showing the last values, as on the
  other pages.
- **Closing the window never waits for it.** It isn't `m_watcher`, which the
  destructor waits for, and not in a pool that's joined at exit. It owns its
  data, never touches the window, and can't deliver anything once the window
  has started closing. A process whose thread hangs inside the kernel can't
  fully exit until the drive answers. Nothing can change that, but the
  window must be gone.

**Changes.**
- Disks: a `libudev` monitor filtered to `block`/`disk`, so other devices'
  events don't wake us. Overflow or an error on it means a new scan.
- **Also scan** when recording starts, when the page opens, after resume,
  and when a disk's `stat` fails. Without a working monitor, scan every 10 s
  while the page is shown, so a new disk or card still appears.
- A failed scan keeps the last good list. A successful empty one doesn't.
- **A disk that can't be read for a moment is neither gone nor new** (#458).
  It keeps its row and graph, marked as unavailable: "—" and a gap in the
  line, also when it's fine again before the next reading. So the window has
  to apply every published list, in order. If it wasn't listed before, it
  isn't now. Scan again after 1, 2, 4, 8 and 16 s.
- **A failed `stat` is opened again by the worker** (#454), because the scan
  finds an unchanged list and tells nobody. Right away, then after 1, 3, 7, 15
  and 31 readings. Each failed attempt also asks for a scan. News about other
  disks doesn't restart the waiting.
- **Readings carry their disk's identity** and are matched by it (#463). One
  taken for an older list never lands on another disk and doesn't interrupt a
  disk it doesn't mention.
- Mounts: `poll()` for `POLLPRI` on `/proc/self/mountinfo`, only while the
  page is shown. It's always readable, so a read notifier would spin. Use
  `QSocketNotifier::Exception`. Merge events that arrive together. Containers
  can cause hundreds.

**Memory:** a 241-point ring per disk with time, active time, read and
write, about 10 KB each and 70 KB for this machine. Allocate a ring when its
disk is found. Keep the first 32 disks in the switcher's order and say so in
its tooltip.

## 6. Choices

**The user's, 2026-12-22 (decision 45):**

1. **Place:** after Memory, as in Windows and Mission Center. Network and GPU
   shortcuts move by one.
2. **Graphs:** active time and transfer rate, both visible.
3. **Switcher:** "Disk 1", "Disk 2". The model goes above the graph, as on the
   CPU and GPU pages. The mount point was there too at first, and the user
   dropped it as redundant.
4. **Space:** every filesystem on the page with its own usage bar.
5. **From drivehealth, all five:** the All disks view, its rule for the main
   mount point, temperature colours from each drive's own limits, its usage
   colour steps, and short model names.

**Already settled by earlier decisions:** one page with a switcher (28), an
Update Interval of its own, recording in the background with a switch (42,
43), temperature every 10 s on its own page only (26), binary units (26), and
no per-process disk column (`docs/plans/PLAN-PROCESSES-PAGE.md` section 10).

## 7. Cost

Paired Release runs against the base commit, logged in
`docs/PERFORMANCE.md`:
- **Applications at 2 s and the minimized window,** with Disk on and off.
  Expected: about 76 µs of reads per 2 s for seven disks (step 1), plus at most one
  dispatch. This is what everyone pays all day, so it matters most.
- **Disk page idle** at 0.5, 1, 2 and 5 s, Paused and hidden: GUI, worker and
  slow thread CPU, and wakeups.
- **The page under load,** reading a file with `O_DIRECT` in a scratch folder.
  Reads only. No write benchmark on the user's disks without asking.
- **1, 7 and 32 disks** on fixtures. No allocations in steady state.
- **All disks** at 0.5 and 2 s with 1, 7 and 32 disks: update, paint and
  scroll, compared with a single disk's page.
- Both graphs: sync, paint, hover and resize, with a `ptm-resize-bench`
  preset.
- First open, disk and page switches, sample to screen, allocations, RSS and
  PSS after several minutes. Scans apart from steady readings.
- A mount storm: 200 bind mounts in a private mount namespace, not on the
  real system.

Regressions need the user's OK.

## 8. Steps

Codex audits this plan, then Claude Code builds it (user, 2026-12-22), one step
at a time. Another agent audits each step.

1. **Data layer** (`src/disk/diskdata.{h,cpp}`, `diskhistory.{h,cpp}`):
   sections 4.1 to 4.4, the scan and the slow thread that runs it, counters,
   identity and counting checks, the history store with its selection rules,
   and the udev monitor. Fixture trees through the existing root-directory
   seam, and a `ptm-disk-sample-bench`.
   **Step 1 is built** (2026-12-22, `src/disk/`). Not connected to the window.
   Seven or eight disks: 40 to 100 µs per reading at 2 s, about 350 µs per scan. Codex's audit
   and recheck (#453 to #467) are answered. A real USB stick was unplugged and replugged.
2. **The page** (`src/disk/diskpage.{h,cpp}`): sidebar row, switcher, All
   disks with activity and rates, both graphs, readouts and tooltips, accessible names, right-to-left, font,
   palette and language changes, the interval submenu, and
   `ptm-disk-mockup`. **The user sees the mockup before the page is wired
   up.** Move the Network page's two-line graph parts into `src/ui/` as a
   change of their own first, with before and after numbers for Network, and
   without Network's bits or its scale. The mockup includes the filesystem list
   (with four and a nearly full one) and the Fullest column, with made-up
   values.
   **Connected** (2026-12-22), after the user approved the mockup. `ptm-disk-mockup --live` shows this computer's disks.
3. **Background recording and the Preferences switch** (section 5). **Built
   2026-12-22.** Every
   place with five graphs becomes six: `Graphs`, `m_stoppedInTask`,
   `preferences.h`, `prefwidgets.h`, `clocksettings.cpp`, the interval hint
   and `NothingRecords` in the tests. Test old settings files, Disk as the only
   recorder, Disk off with the page open, off and on during a reading, no
   double read on hide, and a slow or switched off Network.
4. **Filesystem list, mount points, Fullest on All disks, system disk and
   temperature** with the slow thread (4.5, 4.6). **Built 2026-12-22, before step 3
   at the user's choice** (`diskmounts`, `diskscanner`). The system disk is found
   by the scan itself, so the first list is already in its final order.
5. **README and screenshots,** without serial numbers or private mount names. **Done
   2026-12-22,** with example contents.

## 9. Hardware beyond this machine

This machine has only NVMe and SATA SSDs with ext4. Everything else needs
fixtures, and rules must cite the kernel or a reference project:
- Hard disks, awake and runtime-suspended; USB sticks and USB hard disks;
  SD cards and eMMC with boot areas; an empty card reader.
- Virtual machine disks (`vda`, `xvda`), and multipath NVMe with hidden paths
  and a disk under `/sys/devices/virtual/`.
- Btrfs on one disk with subvolumes (the CachyOS default) and across two
  disks; LUKS; LVM across two disks; `md` RAID 1 as `/`; ZFS.
- Two identical models; models the short name rules don't know, and
  "1500GB", which stays; no model; a model with odd characters; no udev.
- Disks unplugged and replugged during a reading, a reused kernel name with
  higher counters, a card swapped in the same reader, a missed event.
- Ceph RBD, iSCSI, Fibre Channel and NVMe/TCP, which must not be listed.
- `stat` with 11, 15 and 17 fields (older kernels); 32-bit wrap; counters
  going backwards; `iostats` = 0; no `diskseq`; no `hidden`.
- A filesystem replaced at the same path between scan and request, and proof
  that forbidden types get no request at all.
- Mount points with escaped spaces, bind mounts, a mount hidden under another,
  autofs, NFS, `fuseblk`, four or more filesystems on one disk, a full
  filesystem, and a mount gone between reading and `statvfs()`.
- Drives without `temp1_max` or `temp1_crit`, and with absurd limits.
- A disk with a small partition at a short path and a big one at a longer path.
- A slow read that never returns: other pages keep updating and the window
  closes.

## 10. Known limits

- **No per-app or per-process disk use.** systemd doesn't turn on disk
  accounting for desktop apps (checked here: `app.slice` has no `io`
  controller), and `/proc/<pid>/io` works only for the user's own processes.
- **Active time is an estimate** and can come out low (4.3).
- **Disk traffic isn't file traffic.** Reads served from memory never reach
  the disk, and writes arrive later.
- **Encrypted and LVM disks** show the physical disk's numbers only.
- **A filesystem across several disks** shows its full size on each of them.
- **Unusual local disks** whose bus isn't in 4.1's list (IBM DASD, for
  example) aren't listed.
- **Counting turned off and on between two checks** leaves one low reading.
- **Swap and unmounted partitions** aren't in the filesystem list.
- **No temperature** for hard disks, USB drives, or SATA SSDs without
  `drivetemp`.
