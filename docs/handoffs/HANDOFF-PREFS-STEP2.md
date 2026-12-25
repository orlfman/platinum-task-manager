# Hand-off: Preferences step 2, privileges-changed request and RAPL recheck

Written 2026-12-16 by Claude Code (Claude Opus 5.5) for Codex, at the user's
request ("step 2 now"). Build this, then stop and hand back. If something
can't work as written, stop and ask. **Don't commit**; the user decides
after seeing it.

Scope: `docs/PLAN-PREFERENCES.md` §4.4 and §4.4b, third revision
(2026-12-16), **RAPL only**. Not in scope: the Preferences window and menu
item (step 3), the power switch, root script, pkexec and its tests (step
4), perf groups and precise clocks, zenergy and APU sources. No system
changes: agents never change RAPL permissions on the real machine (AGENTS.md
General rules); access changes happen only in fixtures.

## Read first

1. `AGENTS.md`: Performance rules (including "The two exceptions"),
   Accuracy rules, Checks.
2. `PLAN.md` status and decision 38.
3. `docs/PLAN-PREFERENCES.md` §4.4, §4.4b (the spec), §4.5 (presence rules
   the result must follow), §7 (tests, measurements).
4. `AUDIT.md` #306 (the recheck), plus the RAPL-relevant parts of #285 and
   #296. Their perf and AMD parts stay open.
5. `docs/PLAN-CPU-TAB.md` around "Page or rate switch during a sample
   (#44)": the cancel-discard-seed mechanism the request should reuse.
6. Code at `753cb47`: `cpudata.cpp` `invalidateRapl()`, `discoverRapl()`,
   `readPower()`, `powerError()`, `keepOpen`; `samplefile_p.h`
   `SampleFile::read()`; `aboutwindow.cpp` `m_resetPowerOnNextSample`
   (1512–1578, 2420–2459, 2869, 2966), `collect()`, `applyResult()`;
   `tests/cpudata-test.cpp` `power()`, `powerRediscovery()`,
   `powerRetry()`; `tests/aboutwindow-test.cpp` `cpuPowerAcrossVisits`.

Claim `data` and `ui` before starting; clear them when you hand back.

## Build

### Privileges-changed request (§4.4)

- A window method, e.g. `AboutWindow::privilegesChanged()`, with no menu,
  button or D-Bus exposure yet. It behaves like a CPU page re-entry:
  cancel and discard the in-flight CPU task, set the power reset, and seed
  at once if the CPU page is being sampled. Otherwise it only sets the
  reset for the next CPU sample.
- No result read before the call may change what the page shows after
  it. The first result after the call shows the new state without
  waiting for the regular tick.
- Presence follows §4.5: a row hidden for `Access` appears once the seed
  reads successfully (showing "—" until the first watts), a row that lost
  access hides on the seed. No flicker, no stale frame, history timing
  unchanged (as in #318).

### Minute recheck (§4.4b)

- In `readPower()`, once per minute of boot time after the set was
  discovered or last rechecked, only on a sample whose held reads all
  succeeded: for each package, fresh `open(O_RDONLY | O_CLOEXEC)` of the
  same path, `fstat` the fresh and the held descriptor, close the fresh
  one. No read. Use the collector's clock so fixtures control time.
- Outcomes per set, first match: `EACCES`/`EPERM` → close all held
  descriptors, report `Access` for this sample (no watts), the existing
  per-sample reopen continues after; `ENOENT` or a device/inode mismatch
  → `invalidateRapl()`, no watts this sample, rediscover next sample; any
  other error → keep the set and baseline, retry in a minute, never shown
  as withdrawal; all match → nothing.
- Nothing on other samples except a time comparison. No allocation.
- Production `keepOpen` behavior is unchanged. Give fixtures a way to
  hold descriptors like production (a test-only collector option), since
  the recheck only means something with a held descriptor.

## Tests

- Data (`tests/cpudata-test.cpp`), with held descriptors: withdraw by
  `chmod 000` on a fixture `energy_uj` (skip if running as root):
  watts keep coming until 59 s, `Access` at 60 s, recovery after
  `chmod 0444` on the next sample. Replace a file (new inode) and remove
  one: rediscovery and a new baseline. Inject `EMFILE` (or another
  non-access error) on the fresh open: baseline and watts unchanged, retry
  a minute later. Two collectors on one fixture, only one sampling: the
  other performs no opens. A multi-package set where only one package
  loses access. The existing power tests still pass unchanged.
- Window (`tests/aboutwindow-test.cpp`, 100% and 150% like
  `cpuSplitAcrossSeeds`): `privilegesChanged()` on the CPU page with a
  sample in flight (hold the worker as in the #318 tests): the stale
  result is discarded, the seed shows the new presence, no stale frame.
  On another page and while paused: no sample until the CPU page is
  sampled again, then the new state. Grant and withdraw in both orders,
  Power tooltip hovered during a hide.

## Performance and checks

- Before/after in `docs/PERFORMANCE.md`, Release: `readPower()` CPU and
  wall on a normal sample and on a recheck sample (one package here, and
  a fixture with several), allocations; app CPU at 2 s and 0.5 s idle with
  the CPU page open (`tools/idle-cpu.sh`), which must not change
  measurably; privileges-changed to screen latency; RSS/PSS settled.
- AGENTS.md Checks: Release and leak-checked ASan/UBSan, all suites, no
  warnings with `-Wall -Wextra`, desktop file validation.
- No screenshots needed unless the page looks different; the hide and show
  are §4.5's, already reviewed.

## Deliver

`CHANGELOG.md` entry, `PLAN.md` status, Claims cleared, `AUDIT.md` note on
what of #306 (and the RAPL parts of #285 and #296) is addressed in the
working tree, pending audit. Say plainly what wasn't tested (real
permission changes, real second session). Leave everything uncommitted.
