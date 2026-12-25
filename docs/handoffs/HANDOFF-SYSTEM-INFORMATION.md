# Hand-off: build "System Information" (CPU and GPUs)

Written 2026-12-02 by Claude Code (Claude Opus 5.5) for Gemini
(Antigravity), at the user's request. The plan is done and audited twice;
this note says how to build it.

## Read first

1. `AGENTS.md`: **Goals → Primary goal**, **Target** (x86_64 on the local
   machine), **Performance rules**, **Checks**. Performance is the primary
   goal; unmeasured work is not done.
2. `docs/PLAN-SYSTEM-INFORMATION.md`: the spec. Every rule in it is
   decided; don't change what the user sees without asking them.
3. `AUDIT.md` findings #7–#15: why the plan says what it says. Most of the
   traps below come from there.

## What to build

Rename the "System Memory" box to **System Information** and add a caption
row above the memory row: **Processor** (cleaned CPU name, then "24 cores
(8 P + 16 E), 24 threads" and "2 favored cores" on this machine) and one
column per GPU ("GPU" for one, "GPU 1", "GPU 2" for several, boot GPU
first). On this machine it should read:

| Processor | GPU 1 | GPU 2 |
| --- | --- | --- |
| Intel Core Ultra 7 270K Plus | AMD Radeon RX 9070 XT | Intel Graphics (Arrow Lake-S) |
| 24 cores (8 P + 16 E), 24 threads | | |
| 2 favored cores | | |

## Order of work

Follow the plan's "Order of work". Claim the area in `PLAN.md`'s Claims
table before each step (`data` for 1–2, `ui` for 3) and clear it when done.

1. **Data layer** in `systemdata.{h,cpp}`: `readCpu()` and `readGpus()`
   called from `readMachineInfo()`, with the fixture tests from the plan's
   Tests section in `tests/systemdata-test.cpp`. All paths through
   `SystemPaths::path()`.
2. **Steady state (#12):** `MachineInfo` goes through the worker once, and
   `fitText()` refits only labels whose text, width or font changed. Add
   the test-only counters. This should lower per-sample cost; measure it.
3. **Window** in `aboutwindow.{h,cpp}`: rename, scaffold before the first
   paint (both count lines), opening height from size hints with at least
   four table rows, growth only for an unresized window, elision, tooltips,
   accessible names. Screenshots in stock light, stock dark and the user's
   Platinum theme (`tools/preview-plasma-light.sh --screenshot …`,
   `tools/preview-plasma-dark.sh …`, `tools/preview-plasma.sh --theme
   current …`).
4. **Performance** before and after, then hand back for audit.

## Traps the audits found

- **Never wake a GPU (#10):** read only cached PCI identifiers (`vendor`,
  `device`, `revision`, `class`, the `driver` symlink, the path) and the
  name databases. No VRAM, no `/proc/driver/nvidia`, no `power/*`.
- **The no-wake test (#15):** forbidden fixture files must be *readable*
  sentinels, watched with inotify `IN_OPEN`, plus a negative control that
  opens one on purpose. inotify reports successful opens only (checked:
  `EACCES` produced no event).
- **P/E cores (#7):** only from Intel's `cpu_core`/`cpu_atom` masks after
  the plan's checks (intersect with `online`, disjoint, cover all online
  CPUs, SMT siblings together). Never from `cpu_capacity`.
- **Favored cores (#14):** only within a verified group of like cores, from
  CPPC `acpi_cppc/highest_perf` (fallback `cpuinfo_max_freq` under
  `intel_pstate`), with a complete reading for every core and agreeing SMT
  siblings. AMD and unknown topologies: none. This machine: CPUs 1 and 4.
- **No board names as CPU (#11):** no `model name` → "Unknown processor".
- **GPU inventory:** DRM cards only (`card<N>`, digits); `vgem`/`vkms`
  never; `simpledrm`/`efidrm`/`ofdrm` only when no real GPU. AMD names
  from libdrm `amdgpu.ids` by device and revision (7550/C0 = "AMD Radeon
  RX 9070 XT"), others from `/run/udev/data/+pci:<bdf>`, then one streamed
  `pci.ids` pass.
- **Nothing on the GUI thread touches the filesystem.** All reads happen in
  `readMachineInfo()` on the worker.
- **No new libraries** (no libpci, libdrm library, Solid, OpenGL).

## Your sandbox

In earlier audits your sandbox showed only a few processes in `/proc`,
and `QT_QPA_PLATFORM=offscreen` hung on `plasmashell --version`. So:

- Fixture tests (`ctest`) work anywhere: the fake roots don't need the
  real system.
- Checking against this machine's real `/sys`, `/run/udev` and `/proc`,
  idle CPU (`tools/idle-cpu.sh`), the resize benchmark, and the nested
  KWin preview screenshots may not work in the sandbox. If they don't, say
  so plainly in `CHANGELOG.md` and `PLAN.md` ("not measured: sandbox"),
  list the exact commands, and leave them as next work. Don't present
  unmeasured work as done (`AGENTS.md`).
- Every test instance gets its own `WAYLAND_DISPLAY` and is cleaned up
  (`docs/PERFORMANCE.md`). Never leave one running.

## Done means

- The plan's Tests and Performance sections are covered, or each gap is
  written down with the reason.
- Release `-Wall -Wextra` clean; `ctest --test-dir build/release` and
  `ctest --test-dir build/asan` (leak checking on, never
  `detect_leaks=0`) pass.
- Screenshots in light, dark and Platinum, or the reason they're missing.
- `CHANGELOG.md`, `PLAN.md` status and Claims, `docs/PERFORMANCE.md`
  updated per `AGENTS.md`.
- Don't install over the user's copy in `~/.local` and don't commit or
  push unless the user asks.
