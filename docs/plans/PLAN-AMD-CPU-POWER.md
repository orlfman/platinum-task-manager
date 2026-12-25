# Plan: AMD CPU power beyond RAPL

Written 2026-12-14 by Claude Code (Claude Opus 5.5) at the user's request
("add amd cpu power"). Audited by Codex twice on 2026-12-15 (`AUDIT.md`
#296–#304, #306–#310). **Second revision 2026-12-15 by Claude Code for the
re-audit (verified).** Section 3's selection and rediscovery rules were
settled on 2026-12-21 by Claude Code (Claude Opus 5.6) for #296 and verified
by Codex the same day. Only #307 and the RAPL part of section 3 are built, no AMD
source is. All open questions answered
2026-12-15 (section 9).

Read `AGENTS.md` first. There is no AMD CPU on the user's machine: every
source here can be tested only with fixtures, and stays labeled untested
until an AMD owner confirms it (section 12).

## 0. User decisions (2026-12-14, PLAN decision 39)

Add CPU power for AMD CPUs that the app can't read today, so the CPU page's
Power works on more AMD systems. Power is hidden only when no source can be
read (`docs/plans/PLAN-PREFERENCES.md` 4.5). APU power is CPU only, like MangoHud,
with MangoHud's "chip minus graphics" estimates kept as a labeled last
resort (2026-12-15). zenpower and `fam15h_power` are left out. Untested
until confirmed.

## 1. What today's code does

`src/cpu/cpudata.cpp` `discoverRapl()` / `readPower()` read only powercap package
zones: `intel-rapl:N`, and `intel-rapl-mmio:N` only when no `intel-rapl`
package zone exists. A locked `intel-rapl` zone gives `Access` even when
the MMIO alias is readable (`tests/cpudata-test.cpp` `powerUnavailable()`).
The kernel's RAPL driver registers `intel-rapl` zones on AMD families 17h,
19h and 1Ah too
([intel_rapl_msr.c](https://github.com/torvalds/linux/blob/v7.3/drivers/powercap/intel_rapl_msr.c#L481-L522)),
so Zen systems **should** work given read access; this has never run on AMD
(#303). `zenpower` and `k10temp` are read for temperatures only; amdgpu
`gpu_metrics` only for the GPU page's video engine (v1.3).

Not covered: RAPL locked with no rule, RAPL absent (some firmware, VMs),
APU systems without RAPL access. Older AMD (families 15h/16h) stays
uncovered by choice (4.2).

## 2. Sources and evidence

Pins: Linux v7.3; Mission Center `b1967a80` with Magpie (`gng`)
`513c7f3e` (powercap only); MangoHud v0.8.4 (`src/cpu.cpp` 692–701 and 740–800,
`src/amdgpu.cpp` 85–220); zenergy
[`2a40d24`](https://github.com/BoukeHaarsma23/zenergy/blob/2a40d24d9253298b3b7a7098e07895e72fef291c/zenergy.c);
btop [`56c14a4`](https://github.com/aristocratos/btop/blob/56c14a4f9c39a667cdfaaa76707a098e3569f885/src/linux/btop_collect.cpp#L1035)
(RAPL `intel-rapl:0` only). MangoHud (`Esocket0`) and btop read one socket
and don't validate multi-socket totals.

| Source | CPUs | Scope | Root | In kernel |
| --- | --- | --- | --- | --- |
| powercap `intel-rapl:N` package `energy_uj` (today) | Zen (17h/19h/1Ah) | package/socket | yes, unless a rule | yes |
| hwmon `zenergy`: `energyN_input` labeled `Esocket<N>` (µJ) | Zen | socket, the same CPU energy counters RAPL reads | no (0444) | no, out-of-tree |
| amdgpu `gpu_metrics` format 2 or 3 | APUs | see 4.3 | no | yes |
| hwmon `fam15h_power`: `power1_average` (µW) | families 15h, 16h | processor | no (0444) | yes; **left out (user, 2026-12-15)** |
| hwmon `zenpower` | Zen 1–2 (a fork may add Zen 3) | core + SoC rails | no | no; **left out (user)** |

Ruled out: `k10temp` (no power inputs in v7.3), `amd_energy` (removed),
battery `power_now` (whole laptop), `zenpower` (board-dependent accuracy
per its README; all its CPUs have RAPL; needs `k10temp` unloaded), and
`fam15h_power` (every read blocks, 10 ms by default, 4.2).

## 3. Source selection (#296, #307)

**Fix first, in today's code (#307):** the kernel names zones with a hex
ID (`"%s:%x"`,
[powercap_sys.c](https://github.com/torvalds/linux/blob/v7.3/drivers/powercap/powercap_sys.c#L550-L556)),
but `discoverRapl()` parses it as decimal (`src/cpu/cpudata.cpp` 775), so a
top-level `intel-rapl:a` is silently dropped, and a missing `name` also
shrinks the set without notice. Parse the ID as hex, and check the
selected prefix's coverage separately from reading its files: every
`package-N` (and `package-N-die-M`) exactly once, no zone with a missing
`name`. An incomplete set is `ReadFailed` ("incomplete RAPL zones"), never
filled from the other prefix. The expected package set comes from the CPU
topology (`physical_package_id`); a machine where topology can't be read,
or where RAPL zones are per die (`src/data/systemdata.cpp` 481–488 has no die IDs
yet), counts as unknown coverage, not as complete. Tests: IDs 9, a, 10; a
missing `name`; a repeated package; an expected package with no zone at
all; multi-die names. **Fixture fix first (#307):**
`tests/cpudata-test.cpp` 25–43 lists only package 0 in its topology but
940–955 expects zones 0 and 1 to sum to 3 W; give the fixture two packages
so its assertions survive the coverage check.

**Order** (RAPL first: in-tree, the same quantity as on Intel):

1. powercap RAPL, with today's prefix rule unchanged: if any `intel-rapl`
   package zone exists, that set is the RAPL source, locked or not; MMIO
   only when none exists. A locked RAPL set records `Access` (for
   Preferences) and moves on.
2. `zenergy` socket counters.
3. AMD APU `gpu_metrics` (gated, 4.3).

**"Readable" means** one complete read of every package/socket of that
source succeeds at discovery; that read is the first baseline, so the first
real sample already gives watts. A partial set is never used and aliases
are never summed.

**Errors and what they mean**, by source:

| errno or event | RAPL, zenergy | APU `gpu_metrics` |
| --- | --- | --- |
| `EACCES`, `EPERM` | `Access`; next source | `Access`; next source |
| `ENOENT`, `ENODEV`, source gone | `NoInterface` for it; rediscover | same |
| `EOPNOTSUPP` | `NoInterface` for it | same |
| `EIO`, `EBUSY`, short or malformed read | `ReadFailed`, shown at once (today's behavior, tests unchanged) | transient: no watts this interval ("—"); `ReadFailed` after 3 in a row |
| sentinel | — | transient, as above |
| device not active | — | no watts, keeps the selection, not counted (below) |

**First attempt, by source (#296, settled 2026-12-21):**

- RAPL zones exist but give a malformed read, or the set is incomplete:
  stop there and show it, as today. A broken RAPL isn't papered over with a
  weaker source.
- RAPL locked, or no RAPL zone at all: next source.
- zenergy denied, absent or declined: next source. A malformed zenergy read
  stops there, like RAPL.
- APU transient failure: presence stays "unknown" for the first and second
  attempts, on consecutive samples. The third attempt in total, not a third
  retry, makes it `ReadFailed`. After that, one attempt a minute.

**When nothing qualifies**, the reason shown is the strongest one any source
gave: `ReadFailed`, then `Access`, then `NoInterface`. A locked RAPL set with
nothing else present is therefore `Access`, never `NoInterface`, which means
that no source exists at all. Power is hidden for both, but Preferences
needs the difference. One gap in today's code: if the powercap directory
itself can't be listed, that counts as `NoInterface` until the next minute.

**When to discover again:** discovery runs only while the CPU page is
shown and sampling (Power is part of its Details, so this never depends on
the Power row being visible). There are three cases:

1. **At once**, with everything reset (Invalidation below): the "privileges
   changed" request, a fresh-open recheck that disagrees (Preferences 4.4b),
   a CPU topology change, page entry, and resuming from pause.
2. **A selected source that fails.** Every source keeps a handle on its
   directory from before its label is read, and opens its files only through
   that handle, never again by path. On sysfs the handle of a removed device
   gives `ENOENT` and a held file `ENODEV`, for good, even when a new device
   gets the same name (checked on Linux 7.3.9 with a dummy network device).
   So there are two kinds of failure:
   - **`NoInterface`: it is gone.** The set is dropped at once. Discovery runs
     on the next five samples, because a driver reload brings zones back
     soon, maybe one by one and under other names, then once a minute.
   - **Anything else, locked included: it is still the same one.** Its files
     are tried again on every sample and used as soon as they work. No
     discovery, except for locked MMIO zones, which may only be standing in
     while the primary zones are away.

   **Built for RAPL 2026-12-21** (`readPower()`, `loseRapl()`; tests
   `powerSearches()`, `powerFallbackDenied()`, `powerReturns()`,
   `powerReplacedUnseen()`, `powerReplacedDuringSearch()`, `powerErrors()`).
3. **No source, or a weaker one than RAPL selected:** once a minute, together
   with the fresh-open recheck. It lists `/sys/class/powercap` and
   `/sys/class/hwmon` again, and the PCI address, driver link and
   `runtime_status` of the APU, and compares them with the cache. It also
   compares device and inode of every file and hwmon directory in use, with
   `stat` and without reading. A rebind between two checks can restore every
   name, but it creates the sysfs files again, and those get new inodes. That
   is how a new module, a rebind or a new device is noticed. Only a
   difference runs discovery, with all old state dropped first. It never
   reads `gpu_metrics` and never wakes the GPU. An open of a locked RAPL file
   is part of it, so granted access is seen within a minute even without the
   Preferences request.

Between two checks the held handles cover a rebind as in case 2. For zenergy
that is the hwmon directory, which goes away with the driver. The APU's PCI
directory does not: it survives a rebind and would open the new driver's
file. So `gpu_metrics` itself stays open, and an `ENODEV` from it runs the whole
gate in 4.3 again before anything is reopened.

With MMIO selected and readable, primary zones that appear later are used
from the next page entry. Both count the same package energy.

**APU asleep:** `runtime_status` is read before every read anyway (4.3), so
sleep and wake are seen on the next sample. Asleep gives no watts and keeps
the selection; it isn't a failure and isn't counted. The first good read
after a wake is shown, since the APU fields are power, not energy. `EPERM`
from a read that raced with suspend is #312, still open.

**Invalidation:** any trigger of case 1 resets the selection, held
descriptors, timestamps and every per-package baseline together, under the
worker's generation number, so stale results are dropped. In case 2 the
baselines are already gone, because a failed read drops them, and a source
found again always starts with a new baseline.

**One hwmon scan, cached:** the temperature discovery already walks
`/sys/class/hwmon` (`src/cpu/cpudata.cpp` 511–545). Whichever consumer runs first
(temperature or power) fills one cache of candidates both use, including
`zenergy`; a cancelled scan publishes nothing. The same reset clears it.

**Snapshot (#309):** `CpuPowerReading` carries the source (Rapl, Zenergy,
AmdApu), the exact field used, its scope (package, socket, CPU rail, sum of
cores, all-core sum, estimate), whether it's averaged, and the presence
state (Preferences 4.5). The Power tooltip comes from those, and the page
refreshes it when any of them changes, even at equal watts.

## 4. Readers

### 4.1 zenergy (#297)

zenergy `2a40d24` reads the CPU's 32-bit energy counters, accumulates them
into 64 bits in a periodic worker, exports µJ, mode 0444. Each `Esocket<k>`
label reads through the first online CPU of NUMA node index `k`
([read path](https://github.com/BoukeHaarsma23/zenergy/blob/2a40d24d9253298b3b7a7098e07895e72fef291c/zenergy.c#L144-L177)),
and the label index is not the hwmon channel number
([labels](https://github.com/BoukeHaarsma23/zenergy/blob/2a40d24d9253298b3b7a7098e07895e72fef291c/zenergy.c#L274-L280)).
On one model branch it skips the periodic accumulation while the read
still masks to 32 bits
([L347](https://github.com/BoukeHaarsma23/zenergy/blob/2a40d24d9253298b3b7a7098e07895e72fef291c/zenergy.c#L347-L355)).

- Use only channels whose label is exactly `Esocket<k>` with `<k>` a
  decimal number, mapped by label, not by channel number; skip `Ecore*`.
- **Mapping, for every selected `k`, single socket included:** NUMA node
  `k` exists, has at least one online CPU, and all its CPUs share one
  `physical_package_id`; every package of the machine is covered exactly
  once. Otherwise zenergy is declined (next source). Topology that changed
  or can't be read after hotplug (`src/data/systemdata.cpp` 481–488, `src/cpu/cpudata.cpp`
  369–374) declines it until rediscovery.
- **Models on the non-accumulating branch** (listed from zenergy's source
  at the pinned commit) are declined: a wrap missed between two reads need
  not show as a decrease, so it can't be detected.
- Energy delta over the measured interval, like RAPL. A decrease, a gap or
  a change in the set re-baselines; no guessed wrap range.
- Tests: duplicate, malformed, missing and unreadable channels; label vs
  channel order; two sockets; two nodes in one package (declined); a node
  without online CPUs; a declined model; a decrease.

### 4.2 fam15h_power: left out (#298; user, 2026-12-15)

In v7.3 every read of `power1_average` scans all compute units with IPIs,
sleeps for `power1_average_interval` (default 10 ms, up to 1000 ms), and
scans again
([read path](https://github.com/torvalds/linux/blob/v7.3/drivers/hwmon/fam15h_power.c#L157-L253),
[default](https://github.com/torvalds/linux/blob/v7.3/drivers/hwmon/fam15h_power.c#L416-L442)),
and it only helps CPUs from about 2011–2015. Not read. Those machines keep
whatever RAPL gives them (nothing, on these families), so Power is hidden
there.

### 4.3 AMD APU `gpu_metrics` (#299–#301)

**Gate before touching the device (#301).** Reading `gpu_metrics` touches
the GPU's power management, so it is never probed just because RAPL is
locked:

- only when the CPU vendor is AMD, the device is bound to the in-tree
  `amdgpu` (the `driver` link, and `/sys/module/amdgpu/taint` without the
  out-of-tree `O` flag, so a substituted DKMS driver isn't trusted by its
  version string), and its PCI ID is in the producer table below; no
  reading of headers from unknown devices. Binding and identity are
  re-checked on discovery, on each generation change and after a rebind;
- `power/runtime_status` must be `active` before discovery and before each
  read. `power/control` = `on` is only a policy and never overrides a
  status of `suspended`, `suspending`, `resuming`, `error` or unknown
  ([control](https://github.com/torvalds/linux/blob/v7.3/drivers/base/power/sysfs.c#L100-L105),
  [status](https://github.com/torvalds/linux/blob/v7.3/drivers/base/power/sysfs.c#L149-L175));
- even then the read keeps the GPU awake a little longer: v7.3 uses
  `pm_runtime_get_if_active` but the matching put updates the autosuspend
  timer ([amdgpu_pm.c](https://github.com/torvalds/linux/blob/v7.3/drivers/gpu/drm/amd/pm/amdgpu_pm.c#L1777-L1797),
  [pm_runtime.h](https://github.com/torvalds/linux/blob/v7.3/include/linux/pm_runtime.h#L599-L603)),
  and v6.12 could resume on a race. **6.13 is the first release with
  if-active access** ([6.12](https://github.com/torvalds/linux/blob/v6.12/drivers/gpu/drm/amd/pm/amdgpu_pm.c#L1878-L1910),
  [6.13](https://github.com/torvalds/linux/blob/v6.13/drivers/gpu/drm/amd/pm/amdgpu_pm.c#L1817-L1846);
  Codex checked every tag through 7.3), so no reads before 6.13. Reads
  only while the CPU page is shown and sampling, and only when no stronger
  source was selected. **Shared quiet window:** this reader and the GPU
  page's history (`src/gpu/gpudata.cpp` 579–653, 1182–1231) use one per-device
  "last read" time and the same quiet deadline, so two readers taking
  turns can't keep postponing suspend;
- after a rebind or driver reload, the device is rediscovered (3).

**Producer table (#300).** Fields mean different things per producer:
Renoir copies socket power in **watts** but CPU rail and core power in mW
([renoir_ppt.c](https://github.com/torvalds/linux/blob/v7.3/drivers/gpu/drm/amd/pm/swsmu/smu12/renoir_ppt.c#L1391-L1396),
[smu12_driver_if.h](https://github.com/torvalds/linux/blob/v7.3/drivers/gpu/drm/amd/pm/swsmu/inc/pmfw_if/smu12_driver_if.h#L184-L190));
Van Gogh copies current values in v2.3 and averages in v2.4
([vangogh_ppt.c](https://github.com/torvalds/linux/blob/v7.3/drivers/gpu/drm/amd/pm/swsmu/smu11/vangogh_ppt.c#L1814-L1903));
SMU 13.0.5 fills socket and graphics but no CPU field
([smu_v13_0_5_ppt.c](https://github.com/torvalds/linux/blob/v7.3/drivers/gpu/drm/amd/pm/swsmu/smu13/smu_v13_0_5_ppt.c#L485-L505)).
Renoir v2.2 also writes **no graphics power**
([renoir_ppt.c](https://github.com/torvalds/linux/blob/v7.3/drivers/gpu/drm/amd/pm/swsmu/smu12/renoir_ppt.c#L1378-L1398)),
so its estimate is unavailable. SMU 13.0.4 pairs a filtered socket value
with a current `Power[0]`
([smu_v13_0_4_ppt.c](https://github.com/torvalds/linux/blob/v7.3/drivers/gpu/drm/amd/pm/swsmu/smu13/smu_v13_0_4_ppt.c#L275-L280));
SMU 13.0.5 calls `Power[0]` graphics while its firmware header says VDD
([smu_v13_0_5_ppt.c](https://github.com/torvalds/linux/blob/v7.3/drivers/gpu/drm/amd/pm/swsmu/smu13/smu_v13_0_5_ppt.c#L493-L495),
[header](https://github.com/torvalds/linux/blob/v7.3/drivers/gpu/drm/amd/pm/swsmu/inc/pmfw_if/smu13_driver_if_v13_0_5.h#L97-L105)).

Step 0 builds a table from the v7.3 producers, keyed by **producer (SMU IP
version), PCI ID, table revision and the kernel range** in which that
producer's code was checked: for each row, which fields exist, their unit,
scope (CPU rail, sum of cores, all-core sum) and time basis (current or
averaged). Rows that can't be settled from source (13.0.4's mixed time
bases for an estimate, 13.0.5's `Power[0]`) are left out. Only listed rows
are read; the tooltip wording comes from the table.

**Field rule: CPU only, direct fields first, estimates last (#299;
user, 2026-12-15).** First valid in this order, as the producer table
allows:

- v3.0: `average_all_core_power` (u32, mW); else the sum of
  `average_core_power[16]` if complete; else the **estimate**
  `average_apu_power − average_gfx_power` (MangoHud's v3 formula).
- v2.x: `average_cpu_power` (u16, CPU rail on Renoir); else the sum of
  `average_core_power[8]` if complete; else the **estimate**
  `average_socket_power − average_gfx_power`, only when the machine has no
  other AMD GPU (on "A + A" laptops socket power includes the discrete
  GPU), and only with units, scope and time basis from the producer table
  for **both** operands (Renoir reports socket power in W and has no
  graphics power at all, so no estimate there).
- **"No other AMD GPU" needs positive evidence (#308):** a cached PCI scan
  (`/sys/bus/pci/devices`, vendor 0x1002, class 0x03xxxx), refreshed on PCI
  topology change, must show exactly this device. DRM `cardN` alone isn't
  enough (`src/data/systemdata.cpp` 937–1001 lists only bound cards). A failed or
  incomplete scan skips the socket estimate; direct fields and the v3 APU
  estimate don't need this check.
- **Estimates** are labeled as such in the tooltip ("estimate: APU power
  minus graphics, includes the SoC"), are used only when no direct field or
  complete core sum exists, and are never clamped: the subtraction is done
  signed and wide after unit conversion, and a result below zero, or an
  unset operand, gives no reading that interval. A rail is labeled a rail
  ("CPU rail power"), a core sum a core sum. (MangoHud's
  v2 branch for this case actually assigns a temperature, so its code is
  not the reference here; the formula is.)
- The A + A rule applies to the socket estimate only; direct CPU fields
  are used with two GPUs present.

**Parsing:** exact sizes and offsets per revision (Codex's layout dump,
`AUDIT.md` 2026-12-15: v2.0 and v2.1 are both 120 bytes with different
offsets; v2.2 128, v2.3 152, v2.4 168, v3.0 264), checking the returned byte
count, the declared size and both revision bytes. Unset fields are all-ones
at their own width (the driver fills unused bytes with 0xFF,
[smu_cmn.h](https://github.com/torvalds/linux/blob/v7.3/drivers/gpu/drm/amd/pm/swsmu/smu_cmn.h#L51-L61)).
Zero is not a sentinel: a zero core is a valid idle core. A report is
unusable when **all the power fields the table lists for that row** are
zero (the header itself is never zero). A core sum is **complete** only
when every slot up to the package's **physical** core count is set,
counting offline cores (from the topology's core IDs, not the online count
in `src/data/systemdata.cpp` 606–631); trailing padding after that is allowed,
interior holes and core counts above the array are not; summed in 64 bits.
The read buffer is one byte larger than the largest accepted size, so an
oversized blob is detected, as `src/gpu/gpudata.cpp` 155–165 does.

**Scope note:** the firmware value may be current or averaged depending on
the producer; the tooltip says which, from the table.

### 4.4 Removed: zenpower

Left out by the user (section 2).

## 5. CPU page

- Power value as today. Tooltip by source and field (#309): "Package power
  from RAPL", "Socket power from zenergy", "CPU rail power from the
  graphics driver", "Sum of CPU core power from the graphics driver", or
  "CPU power from the graphics driver, estimate: APU power minus graphics,
  includes the SoC", plus "current" or "averaged" from the table. Tests:
  a direct field turning into an estimate and back at equal watts updates
  a hovered tooltip.
- Hidden only when no source can be read (Preferences 4.5), with the
  presence state carried through seeds and refreshes.

## 6. Preferences power row (#297, #304)

The row is about RAPL access only.

- RAPL present and locked, another source in use: the row still offers
  Turn On; its tooltip says "Power now comes from <source>; turning this on
  switches to the kernel's RAPL interface." (zenergy reads the same CPU
  counters, so it's the interface that changes, not the hardware.)
- No RAPL zone at all: "Not available on this CPU", no button.

## 7. Tests (fixtures only)

- zenergy and APU cases as listed in 4.1 and 4.3.
- APU: blobs for every listed (PCI ID, revision) pair; sentinels at the
  right width; zero vs all-zero; interior holes; core counts above the
  array; two GPUs with a positive direct CPU field (accepted) and a v2 case
  that only the socket estimate could fill (rejected because of the second
  GPU); estimates on one GPU (accepted, labeled), with a negative
  difference and with an unset operand (no reading); unknown PCI ID (never read,
  checked with an injected read counter); each runtime status; rebind.
- Selection: RAPL readable wins; locked primary with readable MMIO keeps
  `Access` (today's test) and falls through; partial package sets
  rejected; permanent vs transient failures; promotion back to RAPL after
  "privileges changed"; a locked source probed at most once a minute while a
  weaker one is in use; reset, suspend, hwmon cache invalidation; the first
  attempt and the reason order in 3; a module arriving, a rebind and a device
  added while a weaker source is selected.
- Intel unchanged: every existing RAPL test passes as is, plus the new
  #307 cases (3).
- Two collectors sharing one fixture policy (Preferences 4.4b).

## 8. Measurements (#302)

- **Fixtures** measure parser and selection cost only; fixture roots also
  turn off retained descriptors (`src/cpu/cpudata.cpp` 302–308), so they say
  nothing about live cost.
- **This Intel machine, Release, before and after:** sample CPU and wall,
  allocations, idle CPU, settled RSS/PSS, sample-to-screen latency,
  discovery and rediscovery cost, the once-a-minute fresh-open recheck;
  must be unchanged apart from the cached scans.
- **AMD hardware, from an owner, before anything is called supported:**
  per-read CPU and wall distributions including status reads, per-socket
  reads, denied discovery, recovery and double probes; GPU history running
  at the same time; idle and load at 2 s and 0.5 s; page switch, pause and
  hidden controls; cadence misses, wakeups and GPU runtime residency;
  Release before and after: allocations, app and thread CPU, settled
  RSS/PSS and sample-to-screen latency. The
  SMU keeps its metrics table for 5 ms
  ([amdgpu_smu.h](https://github.com/torvalds/linux/blob/v7.3/drivers/gpu/drm/amd/pm/swsmu/inc/amdgpu_smu.h#L44));
  on a miss SMU 14 asks the firmware for a fresh export
  ([smu_v14_0_0_ppt.c](https://github.com/torvalds/linux/blob/v7.3/drivers/gpu/drm/amd/pm/swsmu/smu14/smu_v14_0_0_ppt.c#L601-L612)),
  which is the cost that matters and can only be measured there.

## 9. Open questions for the user

1. ~~APU field~~ **Answered 2026-12-14: CPU only, like MangoHud.**
2. ~~zenpower~~ **Answered 2026-12-14: left out.**
3. ~~Confirmation~~ **Answered 2026-12-14: untested until an AMD owner
   confirms it (section 12).**
4. ~~Estimates~~ **Answered 2026-12-15: keep MangoHud's "chip minus
   graphics" estimates as a last resort, labeled "estimate" (4.3).**
5. ~~fam15h_power~~ **Answered 2026-12-15: dropped (4.2).**

## 10. Order of work (#304)

1. **#307 fix in today's `discoverRapl()`** (hex IDs, coverage). Small, its
   own commit, useful on its own.
2. Then, after the Preferences plan's step 1 (presence state, "privileges
   changed", generations) and before its step 3 (Power row hiding):
   - step 0: the APU producer table from the v7.3 sources;
   - the source field and snapshot details (3), selection, error table,
     rediscovery triggers and the shared hwmon cache; zenergy;
   - APU `gpu_metrics` (CPU only: direct fields, then labeled estimates).

## 11. Known limits

- No AMD hardware here; everything will be tested with fixtures only.
- Sources cover different things; only RAPL and zenergy measure the same
  package energy. On an APU the number changes meaning with access:
  package power from RAPL when it's readable; from `gpu_metrics`, CPU rail
  or core power, or a labeled estimate that includes the SoC, when it
  isn't. The tooltip says which.
- Multi-socket zenergy only where the socket mapping is proven.

## 12. Untested until confirmed (user, 2026-12-14; #303)

- Every AMD source counts as **untested** until an AMD owner confirms it,
  **each on its own**: RAPL on Zen, zenergy, each APU (PCI ID, revision,
  field) row of the producer table, the estimates included. A partial
  confirmation names what is still untested, fallbacks included.
- Until then `README.md` says so in one plain sentence, for example "CPU
  power on AMD processors hasn't been tested on real AMD hardware yet."
  The app shows no warning.
- **What counts as confirmed**, recorded in `AUDIT.md` (#303):
  - CPU model, kernel, driver, table revision, producer, the field and unit
    the app used, socket coverage, and where the reference came from;
  - the reference **of the same scope**, decoded or measured independently
    (for APU fields, an independent decode of the same `gpu_metrics` field,
    e.g. a hex dump read by hand or another tool); a package reading can't
    confirm a cores-only value, and checking a subtraction confirms only
    the estimate, not core power;
  - windows aligned within 100 ms, at least 10 per load, at idle, one busy
    thread and all cores busy (so the load actually moves the value);
  - per window, the error |app − reference|; the comparison tolerance is
    ±5% of the reference or ±1 W, whichever is larger, and windows where
    the reference is under 2 W are reported but don't count toward
    confirmation;
  - raw precision of both sides, and every discrepancy, not averaged away.
- Never claim a source in `README.md`, `PLAN.md` or a release note before
  its confirmation is recorded.
