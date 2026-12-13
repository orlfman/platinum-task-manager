# Hand-off: GPU page step 1, the AMD data layer

Written 2026-12-11 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request. Build **step 1 only** of `docs/PLAN-GPU-PAGE.md`, then
stop and hand back to the user. On 2026-12-12 the user authorized
fixing and documenting issues found during step 1, including #226.

**Implementation note, 2026-12-12.** Step 1 is in the working tree.
The instructions below record its scope. See the step 1 entry in
`AUDIT.md` and the end of `docs/PERFORMANCE.md` for the results and
limits. There is still no GPU page.

Step 1 reads AMD cards. It has **no UI changes** and nothing in the app
calls it yet. The page (step 2), its Update Interval (3), Intel (4) and
NVIDIA (5) come later. The app's code is unchanged since `59528d5`, so
that's the base for paired measurements. The plan and this file may still
be uncommitted in the working tree.

## Read first

1. `AGENTS.md`: Performance rules (above all "No surprises from
   hardware"), Accuracy rules, Reference projects, Checks, Legal.
2. `docs/PLAN-GPU-PAGE.md`. For this step: **4.1**, **4.3**, **5**, the
   temperature colours in **3**, the AMD, failure, identity and sleep
   lists in **7**, and **9**. Read 4.2 and 4.5 only to keep the API open
   for them.
3. `AUDIT.md` #198–#225. For this step: #199, #204, #205, #208–#211,
   #218 and #219–#225.
4. Code to copy from or reuse:
   - `systemdata.{h,cpp}`: `SystemPaths`, `GpuInfo`, `readGpus()`.
   - `samplefile_p.h`: `Fd`, `SampleFile`, `number()`.
   - `cpudata.{h,cpp}`: the injected clock, `sampleCrossedSuspend()`,
     `CpuTemperatureLimits`, `intelTemperatureLimits()`.
   - `netdata.h`: how an identity is kept across renames.
   - `tests/cpudata-test.cpp`, `tools/cpu-sample-bench.cpp`,
     `tools/sample-bench_p.h`.
   - htop-gpu `342dcaf9`, `linux/AMDGPU.c`, read-only: GC versions, the
     v1.3 decoder, absent against failed sensors. GPL-2.0-or-later, so it
     may be adapted with its notice.

## What to build

A new `gpudata.{h,cpp}` in the `about-system-data` library, plus small
private helpers. Design the API for the page in step 2. I'd expect
roughly:

**`GpuCollector`**, owned by the worker.
- Takes `SystemPaths`, the card list from `MachineInfo::gpus`, a clock,
  and **the file operations** (open, read, close), which default to the
  system calls. See Tests for why (#220).
- It never searches for cards itself. The files are under
  `sys/bus/pci/devices/<address>/`.
- **It lives as long as the window.** Quiet windows, the 2-minute clock
  and the power limit's due time must survive page visits. Don't follow
  `NetworkCollector`'s advice to recreate it.
- Opens nothing until the first read.

**A read** takes the card's index, the stop token, and whether this is a
page entry, resume or card change (which makes the power limit due).

**The result** is reusable storage with:
- the card's index and a generation number that goes up when the card is
  replaced;
- **the card's state:** active, asleep, quiet window, gone, unavailable
  (with a reason), or driver not supported;
- the sample time, monotonic and boottime, and whether the system was
  suspended since the last one;
- **one entry per value, each with its own state:**
  - fresh live reading or valid metadata (capacity and limit retain
    the original acquisition time between refreshes);
  - kept from an earlier read, with that read's time, only during a quiet
    window;
  - no reading, while the card is asleep, gone or unavailable;
  - not there;
  - failed, with a reason.

  Asleep is the exception for usage and video: those are a real 0%.

  The values are usage, video, dedicated memory used and total, shared
  memory, the three temperatures with limits and severity, power, the
  power limit and whether it's the default one, two clocks, and the fan;
- the driver's name.

The page needs to tell "kept" from "read now", so it never plots an old
value as a new point. Leave room for Intel values without designing them.

**Other drivers.** For a PCI card on `i915` or `xe`, read only
`power/runtime_status`, so step 2 can show "Asleep". For anything else,
return "driver not supported" and read nothing.

**Order of one AMD read:**
1. Check the stop token.
2. `power/runtime_status`.
3. The identity check, if it's the first read or a page entry, if a value
   that used to work failed last time, if the status differs from last
   time, if still asleep (a driver can unbind without a status change,
   #227), or if the card was gone. Gone ends here. A fan that always fails
   doesn't cause a check on every tick.
4. The status table in 4.3. Anything but active or can't-sleep ends here.
5. The quiet window. If one is open, end here.
6. If needed, look up the card's files and labels, once-only values and
   limits.
7. RDNA 2 only: `gpu_metrics`, first.
8. The remaining live files back to back, with nothing slow in between.
9. The power limit, if due.
10. If any sensor read said `EPERM` or `EBUSY`, read the status once more
    (#221, #226). Apply the status table, including Unavailable for an
    unreadable status. If awake, fail only the affected values.
11. Take the end time, also if reads failed, and decide whether a window
    starts: the low count or the 2 minutes first, then `power/control`,
    the connected displays, and the delay. Those three files never touch
    the card, so read them only when a window would otherwise start.

Check the stop token between steps, not inside 8. A cancelled read
publishes nothing and leaves the earlier published values as they were. A
power limit that was due stays due. It still counts for the quiet window
if it touched a sensor file.

**`ptm-gpu-sample-bench`** (`PTM_BENCHMARKS`), with `--root` like the CPU
one. Use `--raw 10 100` for a raw comparison and ten samples per
phase, 100 ms apart. By default the benchmark requires a single amdgpu
device. Use `--device DRIVER PCI` for a specific device or fixture.
Live AMD runs require active status and control already on, since the
benchmark recreates collectors and advances the clock for due samples.
Do not change power settings to run a measurement.

## Rules that are easy to get wrong

- **`SampleFile::readSensor()` blocks a file for good** after one failure.
  Here a failed file is tried again on a later tick, on its own, without a
  new lookup of everything else.
- **One bad file never touches another value,** and never causes a full
  lookup on every tick (#210).
- **Never open a power file on a card without a `gpu_metrics` file**
  (#209), not even to see whether it works. Test only that `gpu_metrics`
  exists, without reading it.
  `power1_average`, `power1_input`, `power1_cap` and `power1_cap_default`
  all count.
- **Absent, denied and failed are three different things.** Only a
  confirmed missing file on a card that's still there, or an `EOPNOTSUPP`
  answer, is "not there". `EBUSY` can mean either reset or sleep.
- **`EPERM` from a read isn't "denied".** Check for sleep as in step 10. Denied is `EACCES` when opening.
- **The card's identity** is its PCI folder itself, not just its address.
  A replacement can have the same address, driver, `cardN` and `hwmonN`.
  Compare the inode of the PCI folder and of its `drm/card<N>` folder, as
  `netdata.cpp` does for adapters, and the target of `driver`.
- **hwmon channels by label,** never by number, and only under this
  card's PCI folder, with the name `amdgpu`.
- **No unit guessing.** The video fallback needs every condition in 4.1.
  This RX 9070 XT also reports 120 bytes and version 1.3 but isn't on the
  list, so it's a good negative case. Read into a larger buffer so extra
  bytes are noticed.
- **Over 100% is a failed read** for usage and video.
- **Low means usage and video,** both freshly read, at 5% or less. Failed
  video isn't low. A card with no video source counts on usage alone.
- **The status check never extends a quiet window.** Use the monotonic
  clock and 64-bit milliseconds. The parsing of `autosuspend_delay_ms`
  must handle negative, empty, denied and huge values.
- **No windows at all** when a display is connected to the card (#219),
  when `power/control` is `on`, or when the status is `unsupported` or
  missing. `auto` or unreadable means windows. Getting the display rule
  wrong makes the page slow on ordinary desktops, so test it well.
  Connectors are `drm/card<N>/card<N>-*/status`. List them with the other
  files. If none is connected when a window would start, list them once
  more, since docks add connectors later.
- **Time without reads counts as a window** once it's as long as one. The
  low count and the 2 minutes start over, so coming back to the page never
  begins with a pause (#222).
- **After sleep or a system suspend,** the low count starts over and the
  power limit is due.
- **The 2-minute opportunity** is separate from the low count and survives
  failures and card changes. Keep it per card.
- **Temperature limits** per sensor: critical − 15 °C when critical is
  over 15 °C, else 80/95 °C marked as default. State from the rounded °C,
  as in decision 32. The existing limit type carries CPU in its name.
  Reuse or rename it, but don't change the CPU page's behavior.
- **Never open `/dev/dri`,** never write to sysfs, never change
  `power/control`.

## Traps

- No idle work, no timers, nothing at startup. Nothing calls this yet.
- No new dependencies.
- Zero allocations on steady ticks, including ticks inside a quiet window
  and with one value failing every time. Listing connectors may allocate.
- Every value names its file and unit in a comment.
- Tests change on purpose and are never loosened.

## Tests

`tests/gpudata-test.cpp`, with fixture trees, a fake clock and fake file
operations. No test may read this machine's real `/sys`.

**Why fake file operations** (#220). Ordinary files can't answer `EPERM`,
`EBUSY`, `EIO`, `ENODEV` or `EOPNOTSUPP`, which the driver does. They also
let the tests keep files open as the real app does, and count every open
and read. Don't copy the CPU collector's way of closing files whenever the
root isn't `/` (`keepOpen`), because stale handles are part of what's
tested here. Watching with inotify for `IN_OPEN` would miss reads of files
that are already open.

**Inode trap:** create a replacement folder before removing the old one.
Some filesystems hand the same inode number out again.
- **Cards:**
  - the RX 9070 XT, with every value;
  - RDNA 2 with the video fallback, raw values 0, 50, 100, 101, 10,000
    and `0xffff`, a short and a long table, and another version with the
    same size;
  - this card's GC version without `vcn_busy_percent`: no video;
  - denied `vcn_busy_percent`: failed, no fallback;
  - integrated graphics: no fan, hot spot, memory clock or critical limit;
  - `power1_input` only;
  - an old card without `gpu_metrics`.
- **Values:** garbage, empty, negative, oversized and denied files; 101%;
  each temperature limit on its own; state at the rounding edge.
- **Failures:** a fan that never reads, over many ticks, with the other
  values fresh and no repeated lookup; a failure that recovers.
- **Power limit:** just before and at 60 s, page entry, card change, an
  empty line, 0, the default, neither, and due inside a quiet window.
- **Identity:** renumbered `cardN` and `hwmonN`; removed; replaced at the
  same address with the same names; two cards without a PCI address; a
  card bound to another driver while selected; one that lost its driver
  and reports `suspended`.
- **Status:** every row of the 4.3 table, missing file, and an old handle
  that fails. Prove with the trace of opens and reads that nothing else is
  touched.
- **Asleep:** usage and video 0%, nothing else shown; `EPERM` or `EBUSY` halfway
  through the live files with the card asleep afterwards, and with the
  card still awake; waking again.
- **Quiet windows:**
  - the plan's example: low at 0, 2 and 4 s, next read at 12 s;
  - 5% and 6%; low usage with video at 100%; failed video; a broken count;
  - back-to-back windows while the card stays low;
  - the forced one at 2 minutes with a card stuck at 100%;
  - delays of 0, 250, 1,000, 5,000 and 10,000 ms, negative, missing,
    denied and oversized;
  - leaving and returning, a card change and a cancelled read inside one;
  - real sleep inside one;
  - `control` `on`, `auto` and unreadable; status `unsupported`;
  - a connected display with `control` `auto`, low usage for many ticks and
    past 2 minutes: every tick reads. Then unplugged: a window starts. Then
    plugged in again, also on a connector that's new;
  - away from the page for a minute after two low reads, and for 5 minutes:
    coming back reads at once, and no window starts on that read.
- **System suspend** between two reads: flagged, the low count starts over,
  the power limit is due.
- **Other drivers:** `i915` and `xe` open only `runtime_status`. `nvidia`,
  `nouveau` and non-PCI cards open nothing.
- **Cancellation** at each step.

**Mutations.** Show each failing its intended test, then restore and
byte-compare:
- skip the status check;
- count only usage as low;
- let a status check extend the window;
- take the window's start time from the start of the read;
- drop the `gpu_metrics` check before power;
- accept the fallback for any GC version;
- reset the whole card on one failed file;
- compare only the PCI address for identity;
- read the power limit on every tick;
- ignore connected displays;
- omit the `EPERM` or `EBUSY` recheck separately;
- skip identity verification when a card stays suspended;
- keep the old values while asleep.

## Measure

Release, recorded in `docs/PERFORMANCE.md`:
- **Live on the RX 9070 XT,** through the bench, 100 ms and 2 s apart:
  first read with lookup, steady read, and a read with the power limit
  due. This card never gets a quiet window, so measure a status-only read
  on the Intel card, where the collector reads nothing else. CPU and wall
  time, median and p95, allocations
  and open files. Expected: about 0.55–0.65 ms steady, 0.2–0.35 ms more
  with the limit, and about 10 µs for status only. Our own share, beyond
  the driver's, should be a few microseconds. Show it.
- **Fixture ticks** for an old card and for integrated graphics.
- **Startup and Applications idle against `59528d5`:** expected
  unchanged, since nothing calls this.

Compare the live values once with `amdgpu_top --json --no-pc -n 1` and the
raw files, and note the version. It opens `/dev/dri` for the AMD card only,
which is always awake here. **Don't use `nvtop`:** it opens the Intel card
too. MangoHud only works inside a game.

## Check

- Release with `-Wall -Wextra -DPTM_BENCHMARKS=ON`, no warnings, and
  `ctest --test-dir build/release`.
- `ctest --test-dir build/asan` with leak checking on.
- The no-libudev build and its tests.
- The existing suites pass unchanged, apart from any rename of the
  temperature limit type.

## Claims

Take `data` (`gpudata.*`), `tests`, and `shared` (`CMakeLists.txt`,
`tools/`, the Layout list in `AGENTS.md`). Take `cpudata.*` only if you
rename the limit type. Clear them when you hand back.

## Your sandbox

- Open the Codex chat on the project folder. The sources are already on disk, under
  `build/gpu-plan-audit/` (ignored by git, read-only for you):
  - `ref/`: Mission Center with its backend `magpie`, KDE's
    `ksystemstats`, nvtop, MangoHud, amdgpu_top, btop and Resources, at
    the versions in plan section 10. For this step, the useful ones are
    `ref/ksystemstats/plugins/gpu/LinuxAmdGpu.cpp`,
    `ref/mangohud/src/amdgpu.cpp`,
    `ref/nvtop/src/extract_gpuinfo_amdgpu.c`,
    `ref/amdgpu_top/crates/libamdgpu_top/` and
    `ref/resources/src/utils/gpu/amd.rs`.
  - `linux/`, `recheck/` and `ref/linux-v7.3/`: the v7.3 kernel files.
  - htop-gpu is at `~/Files/Archive/projects/htop-gpu/src/htop`.

  If something you need isn't there, fetch it.
- Read this machine's sysfs only through the bench. For the Intel card,
  that means `runtime_status` and nothing else, which can't wake it. Our
  code and tests never open `/dev/dri`.
- Don't print serials, `unique_id` or hardware addresses.
- Never signal the user's processes. If you use a GPU load to compare
  values, start and stop it yourself, and say so.
- If something can't run, write "not measured: sandbox" with the exact
  command for the user.

## Hand back

- Update `CHANGELOG.md`, `PLAN.md` status with Claims cleared,
  `docs/PERFORMANCE.md`, and `AUDIT.md`: which of #199, #204, #205,
  #208–#211 and #218–#225 are now built, and what waits for later steps.
- There's nothing for the user to see on screen yet. Say so, and give the
  bench command they can run.
- Don't commit, push or install unless the user asks.
