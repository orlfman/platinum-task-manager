# Plan: AMD CPU temperatures

Started 2026-12-09 by Claude Code (Claude Opus 5.5) at the user's
request. Decision 31, from `AUDIT.md` #182. Revised the same day after
Gemini's audit (#183–#187). Built in the working tree on `6efde55`.
Regular desktop review is pending.

There is no AMD hardware here, so every rule below comes from how
established monitors already read AMD temperatures, with the kernel
driver breaking ties (`AGENTS.md`, Reference projects). That was the
user's instruction for this plan.

## 1. Today

`CpuCollector::Data::discoverTemperatures()` (`cpudata.cpp:437–500`)
keeps only hwmons named `coretemp` (Intel), and reads their
`Package id N` and `Core N` labels. On AMD it finds nothing:
- the Details Temperature value shows "Unavailable (no CPU temperature
  sensor)" (`cpupage.cpp:988`, `:1190`);
- per-core tooltips say "unavailable (no coretemp sensor)"
  (`cpupage.cpp:774`).

Package power already works on AMD, through `intel-rapl`, so
temperature is the gap.

## 2. What the references do

Pinned by Gemini's audit, 2026-12-09, with line numbers (`AUDIT.md`
#187).

| Project (license) | Version | Drivers | AMD package value | Per CCD / per core | Several nodes |
| --- | --- | --- | --- | --- | --- |
| **Kernel `k10temp`** (GPL-2.0-only: study only) | Linux v7.3 `091b06388b11`: `drivers/hwmon/k10temp.c`, `Documentation/hwmon/k10temp.rst`, `arch/x86/include/asm/amd/node.h`, `arch/x86/kernel/amd_node.c` | — | `Tctl` (temp1) always on Zen; `Tdie` (temp2) only on the offset models | `Tccd1`–`Tccd16` (temp3–temp18) on listed Zen models | one instance per node, node = PCI slot − 18h |
| **zenpower** (out of tree, GPL-2.0) | `ocerman/zenpower` `5e2f56fa` (v0.1.12) and the `aliemresenel/zenpower3` fork `a05f47c7` | hwmon name `zenpower` | temp1 `Tdie` (always), temp2 `Tctl`; on several sockets the labels become `cpu0 Tdie`, `cpu0 Tctl`, `cpu1 Tdie`… | `Tccd1`–`Tccd8` | binds the same PCI devices as `k10temp`, so they can't both bind |
| **KDE ksystemstats** (GPL-2.0-or-later / LGPL) | v6.8.4, `plugins/cpu/linuxcpuplugin.cpp:194–283` | `coretemp`, `k10temp` (no `zenpower`) | **`Tdie` if present, else `Tctl`**, by label; also accepts `temp1`/`temp2` for pre-Zen | `Tccd` parsed, not shown ("TODO How to map CCD temperatures to cores?"); its `tccd[8]` overflows beyond 6 CCDs | every chip attached to every CPU |
| **btop** (Apache-2.0) | v1.4.8, `btop_collect.cpp:492–647, 760–820` | any hwmon with temp inputs | **`Tdie`**; without it, the first of an unordered map whose name contains "cpu" or "k10temp", so it can pick a `Tccd` or an unrelated sensor | `Tccd` spread over core IDs by even division (a guess) | not handled |
| **htop** (GPL-2.0-or-later) | 3.5.3 as in htop-gpu `342dcaf9`, `linux/LibSensors.c:135–455`, `linux/LinuxMachine.c:766–804` | `coretemp`, `k10temp`, `zenpower`, `via_cputemp`, Arm zones, `acpitz` | **`Tctl`** by label; `Tdie` isn't matched and lands by channel number (on k10temp ≥ 5.7 it fills CPU 0's slot) | `Tccd` per CCD, mapped by a stated "Hypothesis" | not handled |
| **Mission Center / magpie** (GPL-3.0-or-later) | gng `1e0692e4`, `platform-linux/src/cpu/cpu.rs:79–126` | `k10temp`, `coretemp`, `zenpower` | `temp1_input`, no label check (`Tctl` on k10temp ≥ 5.7); parsed as unsigned, so it fails below 0 °C | none | first match only |
| **Resources** (GPL-3.0-or-later) | `45b4c122` (archived), `src/utils/cpu.rs:15–126` | `zenpower` > `coretemp` > `k10temp` > `ibmpowernv`, then thermal zones | first label containing "core", otherwise the first `temp*_input` | none | the last hwmon per driver name wins |

**Kernel facts (v7.3; GPL-2.0-only, read but not copied).**
- **Labels are only on Zen** (`k10temp.c:325–329, 464`). Pre-Zen
  (Family 10h–16h) has an unlabelled `temp1_input`.
- **`Tdie` exists only on six Family 17h model strings**
  (`:123–130, 537–546`):
  - Ryzen 5 1600X, Ryzen 7 1700X and 1800X: +20 °C;
  - Ryzen 7 2700X: +10 °C;
  - Threadripper 19xx and 29xx: +27 °C.

  There, `Tdie = Tctl − offset`. Elsewhere, `Tctl` carries no offset.
- **Label order has changed over time.** Linux 5.4 to 5.6 exposed
  `temp1 = Tdie` and `temp2 = Tctl` on all Zen 1 and 2 parts. 5.7
  (`b02c6857389d`) moved to `temp1 = Tctl`, with `temp2 = Tdie` on the
  offset models only.
- **What the documentation says:** `Tctl` is "non-physical" and meant
  for fan control; `Tdie` is the real die temperature.
- **`Tccd` registers come from zenpower** and are "not confirmed from
  chip datasheets" (`:10–13`). Current kernels reject a PCI error read
  (`k10temp.c:426`, `amd_node.c:119–129`). Older kernels and zenpower
  can still list a missing CCD.
- **Every read is an uncached SMN access** under a mutex (`:168–193`,
  `amd_node.c:105–129`). A failed SMN read of `Tctl` reads as 0 rather
  than an error.
- **Values can be negative** on one industrial part (model "3255").
- **Zen has no `crit` or `max`.**
- **Other AMD drivers:**
  - `k8temp` covers 2003–2008 K8 parts, unlabelled;
  - `fam15h_power` is power only;
  - `amd_energy` reported energy only, and was removed in 5.13.

## 3. Decision 31 (accepted by the user, 2026-12-09)

1. **Drivers, in priority order.** Use `coretemp` if any is present,
   otherwise `k10temp`, otherwise `zenpower`. Find each by its `name`
   attribute, never by index. Use only one driver group, so Intel and AMD
   readings, or `k10temp` and `zenpower`, never mix. The existing decoy
   test (`tests/cpudata-test.cpp:511`, a `k10temp` beside `coretemp`)
   keeps passing unchanged.
2. **The AMD package (node) temperature.** For each AMD hwmon:
   - Match labels, never channel numbers: `Tdie` or `Tctl`, and on
     zenpower with several sockets `cpu<N> Tdie` or `cpu<N> Tctl`, where
     `<N>` is a non-negative integer. **Use `Tdie` when it exists,
     otherwise `Tctl`.** This agrees with KDE, btop and the kernel's
     description, and survives the 5.7 swap and zenpower's order. htop,
     magpie and Resources show `Tctl`, which reads 10–27 °C high on the
     six offset models.
   - **Pre-Zen fallback**, only when the hwmon has **no `temp*_label`
     files at all** and has a `temp1_input`: use that. Never fall back
     when labels exist but none match, for example only `Tccd`, or
     `Package id 9`.
3. **No per-core sensors: no per-core temperature shown (user,
   2026-12-09).**
   - **Why there are none on AMD:**
     - `k10temp` and zenpower have no per-core sensors;
     - mapping `Tccd` to cores is admitted guesswork in htop and btop,
       KDE declines it, and magpie and Resources skip it;
     - the registers aren't confirmed by AMD.
   - **Definition.** `hasCoreTemperatureSensors` is true if and only if
     discovery found at least one per-core sensor (`sensor.core >= 0`).
     - It isn't `hasCoretemp`, which would keep an empty row on a
       package-only `coretemp`.
     - It isn't "some CPU has a sensor", which would break the ambiguous
       two-socket `Core 0` case (`cpudata-test.cpp:558`).
   - **When it's false, in Per core view:**
     - the °C row and its label aren't drawn, and the bars take that
       height, as the "%" row did in decision 23;
     - per-CPU tooltips have no Temperature line, and offline SMT
       siblings don't say "shared with";
     - accessible names and values omit temperature.
   - **The rule applies to every CPU,** not just AMD: an Intel VM or a
     system without `coretemp`, Arm, and any package-only `coretemp`.
   - **On Intel with per-core sensors**, a single core without one keeps
     today's "–" and its tooltip reason (#63 item 1).
   - **Geometry (#184):**
     - `CpuCoresView` recomputes its geometry whenever the flag changes.
     - `minimumRowHeight()` keeps decision 23's in-bar usage room
       (`2 * smallHeight + UsagePadding − 1`) and scales only the number
       rows below the bars (two rows, or one without °C).
     - The page's minimum height stays at the two-row value, so
       discovery never changes the window's minimum size.
     - The narrow-window rule hides whatever number rows exist, as
       before.
   - **No reads when there are no sensors.** All four core-read paths
     in `aboutwindow.cpp` check the flag:
     - `restartSampling()` (`:2346`);
     - `refresh()` (`:2759`);
     - `changeCpuView()` (`:2991–2995`);
     - `refreshCoreTemperatures()` (`:2998–3009`).

     When the flag flips:
     - **false to true** while Per core view is live, start
       `refreshCoreTemperatures()`;
     - **true to false**, clear the cached core readings and the pending
       and active reads.
   - **`Tccd` files are never opened.**
4. **No CPU temperature sensor at all: the Temperature value isn't shown
   (user, 2026-12-09).**
   - **What counts as "no sensor".** Discovery found no package, node or
     core sensor in any driver group: a VM, Arm, any machine without
     these drivers.
   - **What's hidden.** The Details Temperature caption and value.
   - **Layout.**
     - Temperature shares a 2×2 grid with Usage, Speed and Power
       (`cpupage.cpp:1159–1167`), so hiding it would leave a hole under
       Usage. **Power moves into Temperature's cell** (row 2, column 0).
     - The text "Unavailable (no CPU temperature sensor)" goes away.
   - **A sensor that exists but fails to read keeps the value,** as
     "Unavailable (could not read CPU temperature)".
   - **Before discovery (changed after #183): show "Reading…" as today.**
     Hide the value only once discovery reports no sensor.
     - Machines with sensors never see it pop in or move.
     - A machine without sensors sees it disappear once, after the first
       CPU sample.
     - The same goes for the °C row: it's drawn until discovery says
       there are no core sensors.
   - **Remember the last discovery result** in `CpuPage` and
     `AboutWindow` across `updateCpuPage(nullptr, false)`: page returns
     (`aboutwindow.cpp:1476`) and unminimize (`:2350`). Nothing re-hides
     or re-appears on those.
   - **Re-discovery** (CPU hotplug, `cpudata.cpp:299–304`) can show or
     hide it again.
   - **Tooltips.** When the value is hidden while its tooltip is open,
     close the tooltip (`QToolTip::hideText()` if the hover owns it,
     `graphhover_p.h:39–43`).
5. **Several nodes or sockets.**
   - There's one `k10temp` (or zenpower) per node. Zen 1 EPYC has four
     nodes per socket, and the driver exports no package ID, so don't
     guess a package.
   - **The node number** comes from the PCI address of the hwmon's
     parent:
     - read the basename of `readlink(hwmonN/device)`, or fall back to
       `PCI_SLOT_NAME=` in `device/uevent`;
     - parse `DDDD:BB:SS.F`;
     - accept `0x18 <= SS <= 0x1f`, and `node = SS − 0x18`;
     - if the address is missing, unparseable, out of range or a
       duplicate, number those hwmons after the valid ones, in numeric
       hwmon order.
   - **Sort nodes by number.** The Temperature value shows the hottest.
     The tooltip lists `Node N: X °C`, including a single node
     (`Node 0: 41 °C`), matching Intel's one-package
     `Package 0: 41 °C`.
   - **Two or more nodes get a note** (#188, user, 2026-12-09, shortened by the
     user on 2026-12-23 for its cost): "These aren't NUMA nodes.", after the
     node lines and before the limits line. EPYC's NPS setting can split one
     socket into several NUMA nodes, so the numbers need not match. A single
     node and Intel packages get no note.
   - **Data shape.** The temperature entry carries a kind, Package or
     Node, so the tooltip can say which. Intel keeps its per-package
     tooltip (#47).
6. **Wording.**
   - "no coretemp sensor" and "no CPU temperature sensor" go: with rules
     3 and 4 those cases show nothing.
   - "no sensor for this core" and "could not read CPU temperature"
     stay.
   - No driver or register names in the UI.
7. **Values.**
   - Millidegrees, rounded to whole °C like today. Signed parsing
     already works (`samplefile_p.h`, `cpudata.cpp:558–562`).
   - A read error is `ReadFailed`.
   - No `crit` or `max`.
8. **Cost.**
   - Discovery is the same one-time hwmon scan, plus a `device` link
     read per AMD hwmon.
   - Each CPU-page tick reads one input per node: one file on a desktop
     Ryzen, against 24 core files and 1 package file on this Intel
     machine.
   - Nothing runs off the CPU page, and machines without core sensors
     skip core reads.
   - The SMN read time on real AMD hardware can't be measured here.
9. **Out of scope** (`AGENTS.md` Target):
   - Arm and other `thermal_zone` sensors;
   - VMs;
   - K8 (`k8temp`);
   - AMD per-CCD values.

   `fam15h_power` and `amd_energy` aren't temperature drivers. With rules
   3 and 4, machines without sensors show no temperature at all.

## 4. Code layout

- **`cpudata.cpp`:**
  - driver-group priority;
  - the AMD branch, with label matching and the pre-Zen guard;
  - the PCI node number;
  - the sensor kind (Intel package, Intel core, AMD node);
  - `hasCoreTemperatureSensors` and "any sensor".
- **`cpudata.h`:**
  - the sample carries `hasCoreTemperatureSensors` and whether any
    sensor exists;
  - `CpuPackageTemperature` gains its kind;
  - `CpuCoreTemperatureReason::NoCoretemp` goes;
  - `CpuTemperatureReason::NoSensor` goes, or is kept only internally.
- **`cpupage.cpp`:**
  - in `CpuCoresView`: geometry, `minimumRowHeight()` and
    `labelHeight()`, paint, tooltips, `shares`, and accessibility, all
    gated as in rule 3;
  - in Details: hide the value and move Power into its cell, remember
    the flags across `setSampleView(nullptr, …)`, close an open
    tooltip, and add the node tooltip.
- **`aboutwindow.cpp`:** the four core-read gates, the flag transitions,
  and keeping state across `updateCpuPage(nullptr, false)`.
- **`tools/cpu-presets.h`:** drop `NoCoretemp` (`:89`), and set the new
  flags on every preset. The `amd-32` preset loses its fake per-core
  temperatures.
- **`tools/cpu-sample-bench.cpp`:** a `--root` option for fixture trees.
- **`docs/plans/PLAN-CPU-TAB.md` §6:** update the known limits.
- No other page and no other collector changes.

## 5. Tests (fixtures only)

Tests change on purpose and are never loosened.

**Existing assertions that change on purpose (#186):**
- `tests/cpudata-test.cpp:200` (`missingAndStop`): `NoCoretemp` becomes
  the no-core-sensors flag.
- `tests/cpupage-test.cpp:76–78` (`emptyAndSwitch`): "Reading…" before
  the first sample **stays as it is**, per rule 4.
- `tests/cpupage-test.cpp:403, 419` (`cachedLanguageAndLiveThreads`): the
  removed "no CPU temperature sensor" string is replaced with a
  still-existing reason.
- `tests/cpupage-test.cpp:222–308` (`livePerCoreAdapter`): set
  `hasCoreTemperatureSensors = true` on the hand-built snapshot.
- `tests/cpupage-test.cpp:1010–1022` (`tooltipAndLabelFormatting`): keep
  #63 item 1's `!contains("(package")` check through `NoCoreSensor` or
  `ReadFailed`, and test the hidden line separately.
- `tests/cpudata-test.cpp:511` (`temperatures`): the decoy `k10temp` stays
  ignored, unchanged.

**New fixture rows** (`tests/cpudata-test.cpp`):
- **A Zen 2+ desktop:** `Tctl` with `Tccd1` and `Tccd2` → `Tctl`, no
  core sensors, and **zero `IN_OPEN` events on the `Tccd` files**,
  watched with inotify on the fixture.
- **An offset model:** `Tctl` 70 and `Tdie` 50 → 50.
- **The 5.4–5.6 order** (`temp1 = Tdie`, `temp2 = Tctl`) → `Tdie`.
- **zenpower:**
  - zenpower's order → `Tdie`;
  - two-socket zenpower with `cpu0 Tdie` and `cpu1 Tdie` → two nodes;
  - zenpower alone → used;
  - zenpower with `k10temp` → `k10temp` only;
  - `coretemp` with `k10temp` → `coretemp` only (the existing `:511`
    test, plus a sensor-count check).
- **Pre-Zen:**
  - unlabelled `temp1_input` → used;
  - labels present but only `Tccd` → no fallback.
- **Package-only `coretemp`:** the package value is shown, with no core
  sensors.
- **Several nodes:**
  - four nodes on one socket, and two sockets with one node each →
    hottest shown, with `Node N` lines;
  - hwmon numbers out of node order → sorted by node;
  - a missing or invalid `device` → numbered after the valid ones;
  - a single node → `Node 0: X °C`, without the NUMA note;
  - two nodes → the note once, before the limits line (#188).
- **Values:**
  - a negative value (−5) → −5 °C;
  - a read error → `ReadFailed`.

**New page and window rows** (`tests/cpupage-test.cpp`,
`tests/aboutwindow-test.cpp`):
- No core sensors in Per core view:
  - no °C row, label or tooltip line;
  - no "shared with" on offline SMT siblings;
  - accessibility without temperature;
  - the bars take the height, and decision 23's usage room is
    unchanged;
  - the narrow-window rule still works;
  - the minimum height is unchanged.
- **No sensor at all:**
  - the Temperature caption and value are hidden after the first sample,
    "Reading…" before it, and Power sits in column 0;
  - an open tooltip closes when the value hides.
- **A read failure** keeps the value, with its reason.
- **Page switches and unminimize** don't re-hide or re-show anything.
- **Zero core-temperature reads without core sensors** on all four
  paths: page return, unminimize and cadence change, switching to Per
  core, and the follow-up read.
- **Hotplug re-discovery** turning core sensors on starts a read in
  Per core view. Turning them off clears the cached readings and hides
  the row.

**Mutations.** Show each failing, then restore and byte-compare:
- prefer `Tctl` over `Tdie`, and the offset row fails;
- match by channel number, and the 5.4–5.6 row fails;
- match labels exactly (no `cpu<N>` prefix), and the zenpower
  two-socket row fails;
- drop the driver priority, and the `coretemp` plus `k10temp` row fails;
- fall back to `temp1` when labels exist, and the `Tccd`-only row
  fails;
- read `Tccd`, and the zero-`IN_OPEN` row fails;
- sort by hwmon number, and the node-order row fails;
- leave `restartSampling()` ungated, and the page-return zero-reads row
  fails;
- draw the °C row without core sensors, and the hidden-row row fails;
- hide the value before discovery, and the "Reading…" row fails;
- forget the flags across `updateCpuPage(nullptr, false)`, and the
  page-switch row fails.

## 6. Measure

Paired Release runs against the base commit, pinned to one P-core:
- **The CPU-page tick on this Intel machine:** must be unchanged.
- **The tick on each AMD fixture**, through `ptm-cpu-sample-bench
  --root`: worker CPU and allocations. Fixture runs reopen files
  (`keepOpen = false`), unlike live runs; note that.
- **`ptm-resize-bench` and Per core paint**, with and without the °C
  row, and the Details layout with Temperature hidden.
- **Applications idle and startup:** unchanged.
- **Screenshots** from the CPU mockup presets, on stock Plasma light and
  dark at 100% and 150% (`AGENTS.md`): AMD one node, AMD several nodes,
  no sensors, and Intel unchanged.

## 7. Known limits after this

- No AMD per-core or per-CCD temperatures, so Per core view has no °C
  row on AMD. A possible later addition: per-CCD values in the tooltip,
  as "CCD N", with a plausibility cap for the false-valid case on older
  kernels and zenpower.
- Values on real AMD hardware are unverified here. **Ask Ryzen users to
  check.**
- A failed SMN read of `Tctl` reads as 0 °C in the kernel, and can't be
  told apart from a real 0.
- Arm, VMs and K8 show no temperature.

## 8. Steps

One step, with a handoff once the user accepts the plan.
