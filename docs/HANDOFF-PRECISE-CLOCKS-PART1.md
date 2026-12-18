# Hand-off: precise clocks, part 1 — counters data layer and helper actions (Codex)

Written 2026-12-17 by Claude Code (Claude Opus 5.5). **For Codex (GPT 6.3
Astra, High)**; Codex builds both parts (user, 2026-12-17), Gemini audits.
**Start only after the final check of the plans and these two hand-offs
is recorded in `AUDIT.md` without blockers.** Build, then stop and hand
back. If something can't work as written, stop and ask. **Don't commit.**

## Read first

1. `AGENTS.md`: Performance rules, "The two exceptions", General rules
   (agents never change `perf_event_paranoid` or run the helper as root),
   Checks.
2. `PLAN.md` decisions 37 and 38.
3. `docs/PLAN-CPU-CLOCKS.md` (fifth revision) **§§2–3 and 3.9**: the
   specification for the data layer.
4. `docs/PLAN-PREFERENCES.md` (twelfth revision) **§4.0, §4.1, §4.3**: the
   helper's two counters actions.
5. `AUDIT.md` #283, #285, #306, #350–#352, #356–#358 for the reasons.
6. Code: `cpudata.{h,cpp}` (`readClocks()`, `readUsage()`,
   `calculateSpeed()`, `sample()`), `samplefile_p.h`, `privprotocol.*`,
   `privhelper.*`, `helpermain.cpp`, `tests/fixtures/clock-replay/`,
   `tests/cpudata-test.cpp`, `tests/privhelper-test.cpp`.

Claim `data` and `shared` (CMake, `tools/`).

## Build

### Clocks data layer (`docs/PLAN-CPU-CLOCKS.md` §3)

- A `ClockCounters` interface (§3.1) with the real perf implementation:
  one `aperf`/`mperf` group per online CPU, staged reads right after
  `/proc/stat`, exactly 40 bytes and `nr` 2.
- The reference (§3.2): CPUID 0x16 checked on every sampled online CPU
  from a short-lived probe thread (pool affinity untouched); the global
  rejection of #357.
- Interval clocks (§3.3), restarting CPUs, the summary rule and separate
  summary/cell inputs (§3.4), group states in a precise sample, reasons
  1–11, coverage; the snapshot carries source, reason and coverage with
  the values (`CpuSpeed`/`CpuSnapshot`).
- Lifetime rules the data layer owns (§3.7): generations, closing after
  reads in flight, the three kinds of bad endpoint, strikes, `ENODEV`
  retry, `EACCES` closing the set, partial pairs, paired baselines with
  usage, the minute access recheck both ways, descriptor pressure (#356:
  transient `SampleFile` errors not latched, groups released first).
  A `stopCounters()` entry point and a `privilegesChanged`-style reset
  for part 2 to call; the GUI side of the stop request is part 2.
- When counters are off or unavailable, results must match today's
  exactly (all existing speed tests unchanged).

### Helper counters actions (`docs/PLAN-PREFERENCES.md` §4.1)

- `privprotocol`: `counters-on` / `counters-off` with per-family payloads,
  exact counts, mixed requests refused, round trip both ways.
- `privhelper`: the `/proc` anchor and confined value access (`fstatfs`,
  `pread`, `pwrite` through `Operations`), parsing, the `/run` record via
  the shared publish/remove steps, Turn On and Turn Off exactly as
  written including every status rule, preflight per action family
  (`chmod` still only at RAPL publication, #358). `helpermain.cpp` opens
  only the anchors the action needs.

### What part 2 needs from part 1 (Gemini's final-check notes)

- A read-only `Priv::inspectCounters(rootfd, uid, gid)` next to
  `inspectPowerRule()`, returning the record state (absent / intact with
  ID and previous / changed / unknown) and the parsed live value or
  "unreadable", so the Preferences row uses the helper's own parser.
- `CpuReading` carries each cell's clock source and note (precise, too
  idle, unavailable this interval, plain sysfs), so cells and their
  tooltips refresh when the note changes at equal MHz.
- `CpuSpeed`/`CpuSnapshot` carry per-group coverage (n, m), the sample's
  source and reason, the idle-group "—" cause (low activity, restarting,
  failed), and the latest open attempt's access result **separately**
  from anything retained, for Preferences' "untested" and the checkbox
  note.

## Tests

Everything in clocks §3 and Preferences §4.1 that concerns the data layer
and helper: the 36-case table unchanged; Codex's mixed and
separate-inputs examples; every bad-endpoint kind, strike sequence and
retry; the minute recheck; #356's exhaustion and recovery; the global
reference rejection at and just above 1.01×; the offline replay extended
(calibrated deltas, broken endpoints, 0.5 s); all helper counters cases
in process on fixtures, both argv directions. Test binaries keep
`PR_SET_NO_NEW_PRIVS` and refuse EUID 0 or capabilities.

## Performance and checks

- `docs/PERFORMANCE.md`, Release, **agent arm of §3.9**: setting off (must
  equal today), access denied, fake working and failing counters, replay;
  worker CPU and wall, allocations, descriptor counts, stop latency.
- A `tools/` benchmark for the **user's live arm** (real counters, CAL
  deltas, energy, residency, aligned per-CPU turbostat), with the exact
  command in the CHANGELOG entry. Don't run it with changed permissions.
- AGENTS.md Checks: Release and leak-checked ASan/UBSan, all suites, no
  warnings with `-Wall -Wextra`.

## Deliver

`CHANGELOG.md` (list the interfaces part 2 uses), `PLAN.md` status,
`AUDIT.md` note on what the code addresses (pending audit), Claims
cleared. Uncommitted.
