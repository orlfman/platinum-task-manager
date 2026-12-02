# Plan: CPU and GPUs in "System Information"

Written 2026-12-02 by Claude Code (Claude Opus 5.5) at the user's request:
show the host's CPU model and its GPUs (dedicated and integrated) in the
box now titled "System Memory", and rename that box to "System
Information". This is the first step of `PLAN.md` goals 2 and 3 (CPU and
GPU). Live usage, clocks, temperatures and graphs come later and are not
part of this plan.

Read `AGENTS.md` first: performance is the primary goal, and nothing here
may cost anything per sample.

## What changes

- The group box title becomes **System Information**.
- It gains a **Processor** line (CPU model) and one line per GPU, labeled
  **GPU** when the system has one, or **GPU 1**, **GPU 2**, … when it has
  several. No integrated/dedicated labels (user's decision, 2026-12-02:
  simpler).
- RAM, available RAM and swap stay as they are.
- Everything new is read **once**, on the worker thread, as part of
  `readMachineInfo()` (which already runs once per launch). No reads per
  sample, no new timers, no new threads.

## Data sources (verified on the user's machine, 2026-12-02)

All paths go through `SystemPaths::path()`, so tests can use fixture trees.

### CPU model

- `/proc/cpuinfo`, first `model name` line. Here:
  `Intel(R) Core(TM) Ultra 7 270K Plus`.
- Read only until the first match. The kernel builds the file per CPU, and
  on x86 each CPU's block includes a frequency query; stopping after the
  first block avoids generating all 24. Measure both (whole file against
  first block).
- No `model name` (many ARM systems): fall back to `Processor`/`Hardware`
  lines or `/sys/firmware/devicetree/base/model`, else "Unknown processor".
  Never fail the window over it.
- Core and thread counts (user's decision, below), all cheap sysfs reads
  done once:
  - **Threads** = CPUs in `/sys/devices/system/cpu/online` (here `0-23`, 24).
  - **Cores** = distinct `topology/core_cpus_list` sets among online CPUs
    (SMT siblings share one; here every CPU is its own core, so 24: Arrow
    Lake has no Hyper-Threading).
  - **Hybrid (P- and E-cores)**: Intel lists them as `/sys/devices/cpu_core/cpus`
    (P) and `/sys/devices/cpu_atom/cpus` (E), here `0-7` and `8-23`; count
    distinct cores in each, since P-cores can have two threads (Alder and
    Raptor Lake). Elsewhere, `cpuN/cpu_capacity` groups (here 1012–1024 on
    P, 768 on E; Arm big.LITTLE uses the same file): two capacity tiers mean
    performance and efficiency cores. More than two tiers, or none, means no
    P/E split is shown. AMD "c" cores (Zen 4c/5c) report the same capacity
    as full cores in many kernels; they then show as regular cores, which is
    accurate enough.
  - Offline CPUs are left out of every count; the tooltip says if any are
    offline.

### GPUs: which devices

- Walk `/sys/class/drm/card<N>` (digits only: skip connector entries such as
  `card1-DP-1`, and `renderD*`). Here: `card1` = `0000:00:02.0` (i915) and
  `card2` = `0000:04:00.0` (amdgpu).
- Use only attributes the PCI core caches: `device/vendor`, `device`,
  `revision`, `subsystem_vendor`, `subsystem_device`, `class`, the `driver`
  symlink, and the PCI address from the `device` symlink.
- **Never wake a sleeping GPU.** Verified: reading those attributes left the
  runtime-suspended iGPU `suspended`. Anything driver-specific (for example
  amdgpu's `mem_info_vram_total`) is read only if `power/runtime_status` is
  `active` or missing, and is optional. Platform devices without PCI (some
  ARM SoCs, `simpledrm`) get the driver name and no vendor lookup.

### GPU names, in order of preference

1. **AMD:** libdrm's `/usr/share/libdrm/amdgpu.ids` (`device, revision,
   name`; 25 KB). Here `7550, C0` gives **AMD Radeon RX 9070 XT**, which
   the generic databases can't tell apart from the 9070 and 9070 GRE.
2. **NVIDIA proprietary driver:** `/proc/driver/nvidia/gpus/<bdf>/information`,
   `Model:` line (not present here; fixture-test it).
3. **Everything else:** udev's database, `/run/udev/data/+pci:<bdf>`,
   lines `E:ID_VENDOR_FROM_DATABASE=` and `E:ID_MODEL_FROM_DATABASE=`. udev
   already resolved `pci.ids` at boot, so this is a tiny read. Here: `Intel
   Corporation` / `Arrow Lake-S [Intel Graphics]` and `Advanced Micro
   Devices, Inc. [AMD/ATI]` / `Navi 48 [Radeon RX 9070/9070 XT/9070 GRE]`.
4. **No udev database** (non-systemd without eudev, containers):
   `pci.ids` from `/usr/share/hwdata`, `/usr/share/misc` or `/usr/share/pci.ids`,
   streamed line by line, stopping at the match, never loaded whole (1.6 MB
   here). Measure its cost; it's the slow path.
5. Last resort: `Graphics device 1002:7550 (amdgpu)`.

### Cleaned names (user's decision, 2026-12-02)

Shown names are cleaned; the tooltip keeps the raw strings plus PCI
address, driver, IDs and, if readable without waking, VRAM. Rules, each
covered by a fixture test:

- CPU: drop `(R)`, `(TM)`, `(tm)`; drop a trailing ` CPU @ 3.60GHz` or
  ` @ 3.60GHz`; drop AMD's ` N-Core Processor` and a trailing ` Processor`;
  drop ` w/ Radeon … Graphics` and ` with Radeon Graphics` (the GPU has its
  own line); collapse repeated spaces. `Intel(R) Core(TM) Ultra 7 270K Plus`
  → `Intel Core Ultra 7 270K Plus`; `AMD Ryzen 9 5950X 16-Core Processor`
  → `AMD Ryzen 9 5950X`; `Intel(R) Core(TM) i7-8700 CPU @ 3.20GHz` →
  `Intel Core i7-8700`.
- GPU from `amdgpu.ids` or the NVIDIA proc file: used as is (`AMD Radeon RX
  9070 XT`), with `NVIDIA` prefixed if missing.
- GPU from udev or `pci.ids`, which look like `Codename [Marketing name]`:
  show `Marketing name (Codename)`, with a short vendor prefixed if the
  marketing name doesn't start with it. Short vendors by PCI ID: `1002` AMD,
  `10de` NVIDIA, `8086` Intel; others use the database vendor without
  `Corporation`, `Inc.`, `Ltd.` and `[…]`. `Arrow Lake-S [Intel Graphics]` →
  `Intel Graphics (Arrow Lake-S)`; `GA102 [GeForce RTX 3090]` → `NVIDIA
  GeForce RTX 3090 (GA102)`. A name with several models in brackets (`Navi 48
  [Radeon RX 9070/9070 XT/9070 GRE]`) only reaches this rule when
  `amdgpu.ids` has no entry; it is shown as is, with `AMD` prefixed.
- No brackets: vendor prefix if missing, otherwise unchanged.

### Labels: GPU, GPU 1, GPU 2

User's decision (2026-12-02): no integrated or dedicated labels. One GPU is
labeled **GPU**; with several, **GPU 1**, **GPU 2** and so on. That also
removes the need to tell AMD APU graphics from Radeon cards, which has no
reliable sysfs signal.

**Order (user's decision):** the GPU the system booted on first
(`device/boot_vga` = 1, the one driving the displays; here the Radeon, so
GPU 1 = AMD Radeon RX 9070 XT, GPU 2 = Intel Graphics), then the rest in PCI
address order. No `boot_vga` anywhere (some ARM and virtual machines): PCI
order.

## Layout: B, caption rows (user's decision, 2026-12-02)

Option B was chosen after mockups of both were shown to the user. The new
row uses the same caption-over-bold-value style and the same three grid
columns as the memory row, above it:

- Columns: **Processor**, then the GPUs (GPU 1, GPU 2). One GPU: Processor,
  GPU, and an empty third column. More than two GPUs: they continue in a
  second caption row of the same three columns (GPU 3, GPU 4, …), so the
  box never gets wider.
- Under the processor name, a smaller secondary line with the core counts
  ("8 P-cores, 16 E-cores, 24 threads", or "8 cores, 16 threads").
- Each value gets a third of the box width, so long names shorten with "…"
  and the tooltip has the full name and details (as below).

Both options, as shown to the user, for the record:

Today the box is one row of three captions over three bold values. Two ways
to add the new lines, with the same box width:

A. Label-value lines above the memory row:

```
┌ System Information ─────────────────────────────────────────┐
│ Processor   Intel Core Ultra 7 270K Plus                    │
│ GPU 1       AMD Radeon RX 9070 XT                           │
│ GPU 2       Intel Graphics (Arrow Lake-S)                   │
│                                                             │
│ Total RAM            Available RAM        Virtual Memory    │
│ 62.1 GB              50.1 GB              78.1 GB on 2 dev… │
└─────────────────────────────────────────────────────────────┘
```

B. A second caption-over-value row in the existing grid:

```
┌ System Information ─────────────────────────────────────────┐
│ Processor            GPU 1                GPU 2             │
│ Intel Core Ultra 7…  AMD Radeon RX 9070…  Intel Graphics (… │
│ Total RAM            Available RAM        Virtual Memory    │
│ 62.1 GB              50.1 GB              78.1 GB on 2 dev… │
└─────────────────────────────────────────────────────────────┘
```

A reads like a spec sheet and handles long names better; B is more compact
and matches the current caption style, but names get short columns and a
third GPU would need a wider row. Either way, long values shorten with
"…" and the tooltip shows them in full, like the swap line does today. New
labels use the existing `Ignored` horizontal size policy, so long names
never raise the window's minimum width. Both get checked in stock light,
stock dark and the user's Platinum theme (`tools/preview-plasma*.sh
--screenshot`) before the user picks.

## Code

- `systemdata.h`: `MachineInfo` gains `QString cpuModel`, `int cpuCores`,
  `int cpuThreads`, `int performanceCores`, `int efficiencyCores` (0 when
  not hybrid) and `QList<GpuInfo> gpus` (`name`, `vendor`,
  `rawName`, `pciAddress`, `driver`, `vendorId`, `deviceId`, `revision`,
  `bootVga`, optional VRAM). No integrated/dedicated field.
- `systemdata.cpp`: `readCpuModel(paths)`, `readGpus(paths)`, both called
  from `readMachineInfo()`; small parsers for `amdgpu.ids`, the udev
  database lines and streamed `pci.ids`, each with a cap on bytes read.
- `aboutwindow.cpp`: rename the box; add the new labels in `updateDisplay()`
  when `m_machine` is first set (it already fills the banner there); add
  them to `fitText()` elision; accessible names for screen readers.
- No new libraries or KDE Frameworks (no libpci, libdrm, Solid or OpenGL:
  an OpenGL context alone would cost more memory than the whole app).

## Tests

`tests/systemdata-test.cpp` fixtures, each a fake root:

- cpuinfo: Intel hybrid, AMD Ryzen, ARM without `model name`, a
  `model name` with odd spacing and `(R)`/`(TM)`, missing file.
- Topology: this machine (8 P + 16 E, 24 threads); Alder Lake style (8 P
  with two threads each + 8 E = 16 cores, 24 threads); plain SMT (8 cores,
  16 threads); no SMT (8 cores, 8 threads); Arm big.LITTLE by
  `cpu_capacity`; three capacity tiers (no split shown); offline CPUs.
- DRM: this machine's two cards (i915 at `00:02.0` and amdgpu at
  `04:00.0`) with connector and render entries to skip; amdgpu with and
  without a matching `amdgpu.ids` line; NVIDIA with `/proc/driver/nvidia`;
  unknown vendor; a platform device without PCI; no GPUs at all.
- Names: udev database present, absent with `pci.ids` fallback, both
  absent; malformed lines and long files capped.
- Order: the GPU list comes back in the decision-4 order.
- Power: a fixture card with `runtime_status=suspended` must have no
  driver-specific file read (make that file unreadable in the fixture, so
  a read would show up as a failure).
- `tests/aboutwindow-test.cpp`: the box title, the new labels and their
  accessible names, "GPU" with one GPU and "GPU 1"/"GPU 2" with two, elision and tooltips, no change to minimum width with
  a 200-character GPU name.

## Performance

Before and after, in one session, per `AGENTS.md`:

- Cost of the new `readMachineInfo()` work (worker thread time, a few runs)
  and time from launch to first painted data.
- Idle CPU with `tools/idle-cpu.sh`: must be unchanged, since nothing runs
  per sample.
- RSS and PSS after a minute.
- Resize drag (`tools/resize-bench.cpp`): unchanged, or explained if the
  taller box changes it.
- The `pci.ids` slow path timed separately on a fixture without udev data.

## Order of work

1. Decisions: all made (see Decisions).
2. Data layer and fixture tests (CPU, GPUs, names, order), measured.
3. Window: rename, new lines, elision, tooltips; screenshots in stock
   light, stock dark and Platinum.
4. Performance before and after; audit; user's look on screen.

Claims: `data` for step 2, `ui` for step 3.

## Decisions

Made by the user, 2026-12-02:

- GPU labels: "GPU" for one, "GPU 1", "GPU 2", … for several; no
  integrated/dedicated labels.
- GPU order: the boot GPU (driving the displays) first.
- The CPU line keeps the caption **Processor**.
- Core and thread counts are shown. Regular CPUs: "8 cores, 16 threads".
  Hybrid CPUs: P- and E-cores plus threads, here "8 P-cores, 16 E-cores,
  24 threads" (a 12700K: "8 P-cores, 4 E-cores, 20 threads").
- Layout: B, caption rows (see Layout).

- Names are cleaned (rules under "Cleaned names").

Nothing is open. The plan is ready to build.

## Not in this plan

Live CPU/GPU usage, clocks, temperatures, power, VRAM in use, graphs,
hotplugged eGPUs (the list is read at launch; a re-read on demand can come
with the live GPU work).
