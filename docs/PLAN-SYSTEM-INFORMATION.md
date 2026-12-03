# Plan: CPU and GPUs in "System Information"

Written 2026-12-02 by Claude Code (Claude Opus 5.5) at the user's request:
show the host's CPU model and its GPUs in the box now titled "System
Memory", and rename that box to "System Information". First step of
`PLAN.md` goals 2 and 3 (CPU and GPU). Live usage, clocks, temperatures and
graphs come later and are not part of this plan.

Revised the same day after plan audits by Gemini and Codex (`AUDIT.md`
#7–#13); each change below names its finding.

Read `AGENTS.md` first: performance is the primary goal, and nothing here
may cost anything per sample.

## What changes

- The group box title becomes **System Information**.
- A new caption row above the memory row: **Processor** (CPU model, with
  core and thread counts under it) and one column per GPU, **GPU** when
  there is one, **GPU 1**, **GPU 2**, … when there are several.
- RAM, available RAM and swap stay as they are.
- Hardware facts are read **once**, on the worker thread, as part of
  `readMachineInfo()`, and handed to the window once (#12). Nothing new
  runs per sample: no reads, no copies, no text refits.

## Data sources (checked on the user's machine, 2026-12-02)

All paths go through `SystemPaths::path()`, so tests can use fixture trees.
Every reader checks `stop.stop_requested()` between files and returns what
it has (#9).

### CPU model

- `/proc/cpuinfo`, first `model name` line, reading only until that line
  (the kernel builds the file per CPU, with a frequency query per CPU on
  x86). Here: `Intel(R) Core(TM) Ultra 7 270K Plus`.
- No `model name`: **Unknown processor** (#11). Not the devicetree `model`
  (that names the board, not the CPU), and not generic `Processor` or
  `Hardware` lines such as `AArch64 Processor rev 4`, which carry no CPU
  identity. Naming Arm cores from their MIDR part numbers can come later
  with a verified table.
- `MachineInfo` keeps the raw string for the tooltip (#9).

### Core and thread counts

All from sysfs, once, intersected with `/sys/devices/system/cpu/online`:

- **Threads** = online CPUs (here `0-23`, 24).
- **Cores** = distinct `topology/core_cpus_list` sets among online CPUs
  (older kernels: `thread_siblings_list`, the same mask under its previous
  name) (#7). Here every CPU is its own core: 24.
- **P- and E-cores** only from Intel's per-type PMU masks,
  `/sys/devices/cpu_core/cpus` (P) and `/sys/devices/cpu_atom/cpus` (E),
  here `0-7` and `8-23` (#7). The split is used only when, after
  intersecting each mask with `online`: the two are disjoint, together they
  cover every online CPU, and every core's SMT siblings fall in the same
  mask. P- and E-core counts are distinct cores within each mask (P-cores
  can have two threads, as on Alder and Raptor Lake).
- **Not `cpu_capacity`** (#7). Here it has three values: 1024 on the two
  favored P-cores (CPUs 1 and 4), 1012 on the other six, 768 on E-cores.
  Capacity follows maximum frequency, so favored cores on a regular CPU
  would look hybrid, and no threshold can tell core types apart. Anything
  that isn't the verified Intel masks shows plain cores and threads.
- **Offline CPUs** = `present` minus `online` (not `possible`, which
  includes empty hotplug slots) (#9). Shown in the tooltip when non-zero.
- Missing or malformed topology files: the counts are unknown and the line
  under the processor is left out, rather than showing a wrong number.

### Favored cores (user's request, 2026-12-02; revised for #14)

The cores the scheduler prefers for its busiest threads (Intel Turbo Boost
Max 3.0 / ITMT). The user knows of no other tool that reports them
(fastfetch and other task managers don't), so it's a distinguishing
feature. Shown only when the evidence is complete; otherwise the line is
left out (#14).

- **Comparable core group first.** Favored cores only make sense among
  cores of the same kind, so the count needs a verified group:
  - Intel hybrid: the P-core mask from `/sys/devices/cpu_core/cpus`, valid
    under the #7 checks (here CPUs 0–7).
  - Intel, not hybrid: all online CPUs, but only when the kernel's perf PMU
    is the single `/sys/devices/cpu` (non-hybrid naming) and there is no
    `cpu_core`/`cpu_atom` pair. (`/proc/cpuinfo` has no `hybrid_cpu` flag
    on this kernel, checked, so the PMU naming is the signal.) Needs fixture
    data from a real non-hybrid Intel system before it ships.
  - Anything else (AMD, Intel with the masks missing or failing the #7
    checks, unknown vendors): **no favored count**. Comparing across unlike
    cores counts a whole tier as favored: all Zen 5 cores on a Ryzen AI 9 HX
    370 (Zen 5 + Zen 5c), the frequency CCD on a dual-CCD X3D, all eight
    P-cores on an Intel hybrid without its masks (#14).
- **Source: ACPI CPPC `cpuN/acpi_cppc/highest_perf`**, the value
  `intel_pstate` uses for ITMT priority (Codex, from the driver source).
  Here 88 on CPUs 1 and 4, 87 on the other P-cores, 66 on E-cores. It
  doesn't change with turbo settings. Read once at launch: Codex measured a
  median 100.51 µs for all 24 files (45.79 µs for `cpuinfo_max_freq`). The
  kernel may read it through an MSR on each CPU; once per launch that's
  negligible.
- **Fallback:** only under `intel_pstate` with HWP, `cpufreq/
  cpuinfo_max_freq` (the driver derives it from each core's HWP highest
  performance, the same value ITMT falls back to). Here 5.5 GHz on CPUs 1
  and 4, 5.4 on the other P-cores. Not with `acpi-cpufreq` (its limit is
  per policy, not per core). It can flatten if turbo is off; then no count.
- **Complete evidence:** every core in the group has a readable, parseable
  value, and SMT siblings agree. Anything missing: no count.
- **Rule:** favored = distinct cores (not threads) in the group at the
  group's highest value, shown only when some cores in the group are below
  it. Here: 2 of the 8 P-cores, **2 favored cores**. A hybrid whose P-cores
  are all equal, or a CPU whose cores all match, shows none.
- **Tooltip:** which CPUs and why, for example "Favored: CPUs 1 and 4
  (CPPC highest performance 88, other P-cores 87)".
- **AMD later:** preferred cores need `amd-pstate` with prefcore support
  and enabled (`amd_pstate_prefcore`), plus `amd_pstate_prefcore_ranking`,
  which AMD documents can change with conditions. Verify on a real Ryzen,
  including what a "favored" count should mean for a ranking, before
  enabling. Until then AMD shows no favored count.
- Not on Arm for now (see Known limits).

### GPUs: which devices (#13)

- **DRM cards:** `/sys/class/drm/card<N>` (digits only; skip connector
  entries such as `card1-DP-1`, and `renderD*`), i.e. GPUs with a loaded
  display driver. Here: `card1` = `0000:00:02.0` (i915), `card2` =
  `0000:04:00.0` (amdgpu). For PCI devices the cached `class` must be a
  display controller (`(class >> 16) == 0x03`). Non-PCI cards (Arm SoC GPUs)
  are listed by driver name, without a vendor lookup.
- **Scope:** the local machine's GPUs as the desktop uses them. A GPU with
  no driver, or handed to a virtual machine (`vfio-pci`), has no DRM card
  and isn't listed. See "Known limits" (user's decision: local host use is
  the goal; not acted on).
- **Excluded:** virtual DRM drivers (`vgem`, `vkms`) always: they are never
  GPUs, even when they're the only cards. Firmware framebuffers
  (`simpledrm`, `efidrm`, `ofdrm`) whenever any real GPU is present. Guest GPUs such as `virtio-gpu` are real GPUs in a VM and stay
  (#9).
- **Read only cached identifiers** (#10): `vendor`, `device`, `revision`,
  `class`, the `driver` symlink and the device path. The PCI core keeps
  these in memory, and reading them left the runtime-suspended iGPU
  `suspended` (verified). No `subsystem_*` reads: nothing uses them (#9).
- **No driver-specific files in this step** (#10): no VRAM size, no
  `/proc/driver/nvidia`, and `power/runtime_status` is not consulted. A
  missing or `unsupported` status doesn't prove a device is awake, and
  NVIDIA's information file runs a PCI capability query in its kernel
  handler. VRAM and other driver data come with the live GPU work, per
  driver, with evidence that each read is safe.

### GPU names

1. **AMD** (vendor `0x1002`, compared case-insensitively): libdrm's
   `/usr/share/libdrm/amdgpu.ids` (`device, revision, name`; 25 KB). Here
   `7550, C0` gives **AMD Radeon RX 9070 XT**, which the generic databases
   can't tell from the 9070 and 9070 GRE.
2. **Everyone else, and AMD without an entry:** udev's database,
   `/run/udev/data/+pci:<bdf>`, lines `E:ID_VENDOR_FROM_DATABASE=` and
   `E:ID_MODEL_FROM_DATABASE=`. udev resolved `pci.ids` at boot, so this is a
   tiny read. Here: `Intel Corporation` / `Arrow Lake-S [Intel Graphics]`.
3. **No udev entry** (no udev, containers): one streamed pass over
   `pci.ids` (`/usr/share/hwdata`, `/usr/share/misc`, `/usr/share/pci.ids`)
   for all outstanding IDs at once, stopping when all are found, never
   loading the 1.6 MB file whole (#9). Codex measured a warm two-hit,
   one-miss lookup at 4.36 ms in one pass against 8.44 ms in separate scans.
4. Last resort: `Graphics device 1002:7550 (amdgpu)`.

### Cleaned names (user's decision)

Shown names are cleaned; the tooltip keeps the raw strings plus PCI address,
driver and IDs. Each rule has a fixture test:

- CPU: drop `(R)`, `(TM)`, `(tm)`; drop a trailing ` CPU @ 3.60GHz` or
  ` @ 3.60GHz`; drop AMD's ` N-Core Processor` and a trailing ` Processor`;
  drop ` w/ Radeon … Graphics` and ` with Radeon Graphics` (the GPU has its
  own column); collapse repeated spaces. `Intel(R) Core(TM) Ultra 7 270K
  Plus` → `Intel Core Ultra 7 270K Plus`; `AMD Ryzen 9 5950X 16-Core
  Processor` → `AMD Ryzen 9 5950X`; `Intel(R) Core(TM) i7-8700 CPU @
  3.20GHz` → `Intel Core i7-8700`.
- GPU from `amdgpu.ids`: used as is (`AMD Radeon RX 9070 XT`).
- GPU from udev or `pci.ids` (`Codename [Marketing name]`): `Marketing name
  (Codename)`, with a short vendor prefixed if the name doesn't start with
  it. Short vendors by PCI ID: `1002` AMD, `10de` NVIDIA, `8086` Intel;
  others use the database vendor without `Corporation`, `Inc.`, `Ltd.` and
  `[…]`. `Arrow Lake-S [Intel Graphics]` → `Intel Graphics (Arrow Lake-S)`;
  `GA102 [GeForce RTX 3090]` → `NVIDIA GeForce RTX 3090 (GA102)`. A bracket
  with several models (`Navi 48 [Radeon RX 9070/9070 XT/9070 GRE]`, only
  when `amdgpu.ids` has no entry) is shown as is, with `AMD` prefixed.
- No brackets: vendor prefix if missing, otherwise unchanged.

### Labels and order (user's decisions)

- One GPU: **GPU**. Several: **GPU 1**, **GPU 2**, …. No integrated or
  dedicated labels.
- **Order:** the boot GPU first, then the rest. The boot GPU is the PCI
  device with `boot_vga` = 1: the GPU the firmware used at boot, which
  normally drives the displays, as here (the Radeon). It is a boot hint,
  not proof of which GPU drives the desktop now (#13); the user chose this
  ordering knowing that. Ties and the rest: PCI address order. Non-PCI
  cards: after PCI devices, in DRM path order. So here GPU 1 = AMD Radeon
  RX 9070 XT, GPU 2 = Intel Graphics (Arrow Lake-S).

## Layout: B, caption rows (user's decision)

Chosen after mockups of a spec-sheet layout (A) and this one (B) were shown
to the user.

- The hardware row uses the memory row's style (caption over bold value)
  and its three columns: **Processor**, then GPU columns. One GPU:
  Processor, GPU, empty third column. More than two GPUs: further rows of
  three (GPU 3, GPU 4, …), so the box never widens.
- Under the processor name, smaller secondary lines with the counts
  ("Count wording" in Decisions): here "24 cores (8 P + 16 E), 24 threads"
  and "2 favored cores".
- Each value gets a third of the box width; long names shorten with "…",
  and the tooltip has the full name and details.
- The window does not open wider to fit names (user's decision, after
  seeing them cut on this machine): model names have no knowable maximum
  length; widening the window shows more, and tooltips and accessible names
  always have the full text.

### No jumps, no lost table rows (#8)

Codex's offscreen mockup: adding the row to today's 330 px window cut the
table from four visible rows (88 px) to two (47 px), and the window grew to
348 px with two GPUs and 390 px with five once data arrived.

- **Scaffold before the first paint.** The constructor creates the
  hardware row (captions, "Reading…" values, both count lines: counts and
  favored cores) with one GPU column, so the first frame already has its final shape for one- and
  two-GPU systems. The memory row moves down; it keeps its widgets.
- **Opening height from size hints**, not the fixed 330: the group box's
  size hint plus room for at least four table rows. Measure what that is in
  stock light, stock dark and Platinum.
- **When data arrives,** add GPU columns and rows as needed. With no
  favored count, the second count line is hidden and the table takes its
  space; the window size doesn't change. If the window
  is still at its opening size, grow it to keep four table rows; if the
  user has resized it, keep their size.
- `updateMetrics()` applies the bold value font to the new value labels
  too; the event filter covers the new labels for elision; the core-count
  line is part of width fitting; full text stays in accessible names and
  tooltips.

## Code

- `systemdata.h`: `MachineInfo` gains `cpuModel`, `cpuRawModel`, optional
  counts (`cpuCores`, `cpuThreads`, `performanceCores`, `efficiencyCores`,
  `offlineCpus`; empty when unknown, P/E empty when not hybrid) and
  `favoredCores` and the favored CPU list with its values for the tooltip
  (empty when there's no verified count) and
  `QList<GpuInfo> gpus` (`name`, `rawName`, `vendor`, `driver`,
  `pciAddress` or DRM path, `vendorId`, `deviceId`, `revision`, `bootVga`).
- `systemdata.cpp`: `readCpu(paths, stop)` and `readGpus(paths, stop)`,
  called from `readMachineInfo()`; parsers for `amdgpu.ids`, udev database
  lines and one streamed `pci.ids` pass, each with a byte cap.
- **Steady state (#12).** Today `refresh()` copies `m_machine` into every
  poll and `updateDisplay()` schedules `fitText()` after every sample.
  Change both: the worker reads `MachineInfo` on the first poll only and
  later polls carry just what they need (the distro name for the System
  row); `fitText()` refits a label only when its text, width or font
  changed, so a sample that changes nothing refits nothing. Add a test-only
  counter of refits and machine-info copies per sample to prove it.
- `aboutwindow.cpp`: rename the box; the scaffold, growth and resize rules
  above; accessible names.
- No new libraries or frameworks (no libpci, libdrm, Solid or OpenGL).

## Tests

`tests/systemdata-test.cpp` fixtures, each a fake root:

- cpuinfo: Intel hybrid, AMD Ryzen, Arm with no `model name` but a board
  `model` in the devicetree and a generic `Processor` line (must say
  Unknown processor), odd spacing and marks, missing file, cancellation
  part-way.
- Favored cores: this machine (2: CPUs 1 and 4, CPPC 88); the same values
  from `cpuinfo_max_freq` when CPPC is missing; a hybrid with all P-cores
  equal (none, not 8); Intel hybrid with the masks removed (none); a Zen 5 +
  Zen 5c and a dual-CCD X3D fixture (none); non-hybrid Intel with favored
  cores (counted; real data needed); one core's value missing or SMT
  siblings disagreeing (none); favored cores with two threads (counted as
  cores); `acpi-cpufreq` without CPPC (none).
- Topology: this machine (8 P + 16 E, 24 threads, capacities 1024/1012/768);
  Alder Lake style (8 P with two threads each + 8 E: 16 cores, 24 threads);
  plain SMT (8 cores, 16 threads); no SMT (8, 8); a regular CPU with
  favored cores in `cpu_capacity` and no PMU masks (no P/E split); PMU masks
  that overlap, miss a CPU, or split SMT siblings (no split); offline CPUs
  (`present` minus `online`); missing topology files (counts unknown).
- GPUs: this machine's two, with connector and render entries to skip;
  `vgem`, `vkms` and `simpledrm` next to a real GPU (excluded) and
  `simpledrm` alone (listed); a non-PCI DRM card; no GPUs at all.
- Names: `amdgpu.ids` hit and miss (vendor ID in either case); udev present;
  udev absent with one `pci.ids` pass for several IDs; both absent;
  malformed and oversized files capped.
- Order: boot GPU first, two `boot_vga` flags (PCI order), none (PCI order),
  non-PCI cards last.
- **No driver-specific reads (#10, #15):** every forbidden path in the
  fixture (driver files such as `mem_info_vram_total`, `power/*`,
  `/proc/driver/nvidia/...`) is a *readable* sentinel file. Watch the
  fixture with inotify `IN_OPEN` during collection and fail on any event
  for a sentinel. Readable matters: inotify reports successful opens only,
  so an unreadable file would hide a failed attempt (checked:
  `EACCES` produced no event). A negative control in the same test
  deliberately opens one sentinel and must fail, proving the watch works.
- `tests/aboutwindow-test.cpp`: box title; scaffold present before data;
  zero, one, two and five GPUs ("GPU", "GPU 1"/"GPU 2", extra rows); at
  least four table rows at the opening size; a user-resized window keeps
  its size when data arrives; elision, tooltips and accessible names; a
  200-character GPU name doesn't raise the minimum width; steady-state
  counters show no machine-info copies and no refits on unchanged samples.

## Performance

Before and after, in one session, per `AGENTS.md`:

- `readMachineInfo()` worker time (a few runs) and time from launch to the
  first painted data; `/proc/cpuinfo` first-block versus whole-file read.
- Idle CPU with `tools/idle-cpu.sh`: unchanged or lower (#12 removes
  per-sample copies and refits).
- RSS and PSS after a minute.
- Resize drag (`tools/resize-bench.cpp`) with the taller box and the extra
  labels; if text fitting cost rises, cache full text widths per label.
- The `pci.ids` slow path on a fixture without udev data.

## Order of work

1. Data layer and fixture tests (CPU, topology, GPUs, names, order, no
   driver reads), measured.
2. Steady-state changes (#12) with their counters, measured.
3. Window: rename, scaffold, rows, sizing, elision, tooltips; screenshots
   in stock light, stock dark and Platinum.
4. Performance before and after; audit; the user's look on screen.

Claims: `data` for steps 1–2, `ui` for step 3.

## Decisions

Made by the user, 2026-12-02:

- GPU labels: "GPU" for one, "GPU 1", "GPU 2", … for several; no
  integrated or dedicated labels.
- GPU order: the boot GPU first.
- The CPU caption is **Processor**.
- Core and thread counts are shown, with P- and E-cores on hybrids and
  favored cores; exact wording under "Count wording" below.
- Layout B, caption rows.
- Names are cleaned.

- Favored cores are shown too (user's request; see "Favored cores"), only
  from a verified comparable core group (#14): Intel for now.
- Target: **x86_64 on the local machine.** Virtual machines are not a goal;
  Arm matters but comes later. Their issues are documented under "Known
  limits" and not acted on now (user's decision).

Follow from the audit, within those decisions: P/E split only on verified
Intel PMU masks (#7); Unknown processor rather than a board name (#11);
DRM cards only, scope stated (#13).

- **Count wording** (user's OK, 2026-12-02): two small lines under the
  processor name, leaving out any part that's unknown or zero:
  - Hybrid with favored cores (here): "24 cores (8 P + 16 E), 24 threads"
    and "2 favored cores".
  - Regular CPU with favored cores: "8 cores, 16 threads" and "2 favored
    cores".
  - No favored distinction: just the first line.

Nothing is open. The plan is ready to build.

## Known limits (documented, not acted on now)

User's decision, 2026-12-02: the target is x86_64 on the local machine.

**Virtual machines.** Not a goal.
- A GPU passed through to a VM (`vfio-pci`) or with no driver loaded has no
  DRM card, so it isn't listed. Listing it would mean enumerating PCI
  display-class devices instead (#13; the same two GPUs here).
- Inside a VM, the guest GPU (`virtio-gpu`, `vmwgfx`, `qxl`) shows as a
  plain GPU with the database name; the CPU model is whatever the
  hypervisor reports, and favored cores and P/E splits usually aren't
  exposed.

**Arm.** Wanted later; x86_64 first.
- `/proc/cpuinfo` on Arm usually has no `model name`, so the Processor
  shows Unknown processor (#11). The devicetree `model` names the board,
  not the CPU, and generic `Processor`/`Hardware` lines carry no identity.
  A real fix maps MIDR implementer/part numbers (`CPU implementer`, `CPU
  part`) to core names (Cortex-A76, …) with a verified table, and SoC names
  from other sources.
- big.LITTLE has no `cpu_core`/`cpu_atom` masks, so no P/E split is shown;
  Arm's per-core-type PMUs (`armv8_cortex_*` with `cpus` lists) are the
  likely equivalent and need verifying on real hardware.
- Favored cores: Arm cores usually report per-cluster maximums, which the
  favored rule would read as P/E-style tiers; check before enabling there.
- SoC GPUs are non-PCI DRM cards with no vendor database entry, so they
  show their driver name (for example `panfrost`, `msm`).

## Not in this plan

Live CPU/GPU usage, clocks, temperatures, power, VRAM (size or in use),
graphs, hotplugged eGPUs (the list is read at launch; a re-read on demand
can come with the live GPU work).
