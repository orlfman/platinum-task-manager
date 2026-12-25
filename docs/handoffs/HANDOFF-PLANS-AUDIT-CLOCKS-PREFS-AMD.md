# Hand-off: audit three plans (CPU clocks, Preferences, AMD CPU power)

Written 2026-12-14 by Claude Code (Claude Opus 5.5) for Codex, at the user's
request. **Done by Codex 2026-12-15 (#282–#304); plans revised by Claude Code the same day.** Audit only: no code, no system changes. When done, record it in
`AUDIT.md` and stop; the user decides what happens next.

## What to audit

All three are drafts written today, none audited, nothing built. Base commit
`dacf61e`; the plans and the doc edits below are uncommitted in the working
tree (leave them uncommitted).

| Plan | Decision | What it covers |
| --- | --- | --- |
| `docs/PLAN-CPU-CLOCKS.md` | 37 | Fixes for #278–#281, P and E speeds on hybrid CPUs, optional precise clocks from APERF/MPERF with automatic sysfs fallback |
| `docs/PLAN-PREFERENCES.md` | 38 | A Preferences window, the app's first config file, and two system switches through `pkexec`: `perf_event_paranoid` 0 and back, and RAPL read access by udev rule; Power hidden on the CPU page when no source can be read |
| `docs/PLAN-AMD-CPU-POWER.md` | 39 | AMD CPU power when RAPL can't be read: zenergy, APU `gpu_metrics` (CPU cores only), `fam15h_power`; zenpower left out; untested until an AMD owner confirms |

Also check the `AGENTS.md` edits that came with decision 38 ("The two
exceptions" under Performance rules, and the agents sentence under General
rules): do they say exactly what the plans need, no more?

## Read first

1. `AGENTS.md`, all of it, especially Performance rules, Accuracy rules and
   the two exceptions.
2. `PLAN.md` status block and decisions 36–39.
3. `AUDIT.md`: #278–#281 and today's entries from Codex and Claude about
   CPU Speed and the APERF/MPERF reference; `docs/PERFORMANCE.md` "CPU Speed
   audit, #278–#281" and "whole-machine APERF/MPERF follow-up to #278".
4. The three plans, then the code they touch: `cpudata.cpp`
   (`readClocks()`, `calculateSpeed()`, `readUsage()`, `discoverRapl()`,
   `readPower()`, the hwmon scan in `discoverTemperatures()`),
   `cpupage.cpp` (Details grid and Speed/Power tooltips, 1250–1330,
   1550–1640), `aboutwindow.cpp` (`SettingsMenu`, the CPU-page sample path
   around 2960–3070), `gpudata.cpp` (`video()`, runtime status helpers).

## Rules for this audit

- **Never run the system actions.** No `pkexec`, `sudo`, `sysctl -w`,
  `udevadm`, `chmod` on `/sys`, nothing written to `/etc`
  (AGENTS.md, General rules). `perf_event_paranoid` is 2 and stays 2.
  If a claim needs root to check, say so as a limit.
- Fixture experiments, scratch programs and reading kernel or
  reference-project source at pinned versions are fine; keep scratch files
  under ignored `build/`.
- Don't answer the user's open questions; flag where a question is missing
  or an answer is unsafe.
- Findings start at **#282**. Severity and status per AGENTS.md, Audits.
  Every finding names the plan section, the problem and a concrete fix.
- Performance: these are plans, so check that each one's measurement
  section is enough for AGENTS.md's Performance rules, and say which costs
  it would miss. Measure anything cheap that a plan states as fact, or say
  it wasn't measured.

## Where I'd look hardest

Things I'm least sure of. Not a limit: audit everything.

**CPU clocks**
- §2: do the #280/#281 rules match `calculateSpeed()` exactly, including
  rounding, ties and the idle-mean case?
- §3.1–3.3: `perf_event_open` group setup for the `msr` PMU (`read_format`,
  no exclude bits, `PERF_FLAG_FD_CLOEXEC`), the ΔMPERF floor, and the
  reference clock (CPUID 0x16 base vs TSC fallback; 3700 MHz here on both
  core types, `base_frequency` 3200000 on E-cores).
- §3.4: is all-or-nothing per sample right, and is the reason order
  complete (hotplug, suspend, multiplexing, `EMFILE`)?
- §3.7: lifetime with page-local Paused (decision 36) and hide/minimize;
  open/close cost on page switches.
- §3.9: does it measure the IPI and idle-power cost well enough
  (`/proc/interrupts` CAL, RAPL)?
- §4: P/E per-group rules, and whether `hybrid && plainOnline == 0` is the
  right test.

**Preferences**
- §4.3: `pkexec --disable-internal-agent /bin/sh -c '<script>' sh <action>`
  with a fixed script: any injection or TOCTOU left? `PATH` reset? Exit codes
  126/127 as described (check pkexec's man page/source)?
- §4.1: saving and restoring the previous `perf_event_paranoid`; file name
  ordering in `/etc/sysctl.d` against other `99-*` files; what happens if
  another sysctl.d file also sets it.
- §4.2: udev rule syntax (`KERNEL=="intel-rapl:*|intel-rapl-mmio:*"`),
  whether `udevadm trigger --action=change` runs the `RUN+=`, Turn Off
  restoring 0400 and then re-triggering so other rules re-grant; the
  user's existing `/etc/udev/rules.d/99-rapl-read.rules` (state "set outside
  this app").
- §3: the three states, and whether "set by this app" can be detected
  reliably.
- §4.5: the hide-Power rule and the Details reflow with Temperature; no
  flicker before the first reading.
- §5: KConfig file name and startup cost of the first persisted setting.

**AMD CPU power**
- §4.3: `gpu_metrics` v2.0–v2.4 and v3.0 layouts, exact sizes and field
  offsets from `kgd_pp_interface.h` v7.3; units (mW stated for v2.4 and
  v3.0, assumed for v2.0–2.3 from MangoHud); u16/u32 sentinels; whether
  `format_revision` 2/3 reliably means APU (no dGPU uses them); the A + A
  rule; `average_all_core_power` before `apu − gfx`.
- §4.3 cost: does reading `gpu_metrics` make the SMU export a fresh table
  on some APUs (latency, wakeups)? The plan doesn't measure that yet.
- §4.1: zenergy counter width and wrap, labels, multi-socket.
- §4.2: `fam15h_power` units, multi-node, driver quirks that disable it.
- §3: RAPL first, locked-RAPL fall-through and re-discovery after a
  Preferences change.
- §12: is the "untested until confirmed" rule concrete enough to follow?

**Across the plans**
- Contradictions between them (power row wording, Precise clocks switch
  location, step order and dependencies).
- Anything that breaks AGENTS.md: GUI-thread file access, waking devices,
  work nobody sees, new dependencies.

## Deliver

1. An `AUDIT.md` entry: date, auditor, what was audited (working tree on
   `dacf61e`, the three plans and the AGENTS.md edits), findings or
   "none", checks run with results, limits. Update the status line at the
   top.
2. A `CHANGELOG.md` entry and a `PLAN.md` status paragraph. Claims stay
   clear when you finish.
3. No edits to the plans themselves: findings only. The plan author fixes
   verified findings afterwards.
