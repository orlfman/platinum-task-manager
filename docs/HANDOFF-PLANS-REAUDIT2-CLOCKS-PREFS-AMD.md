# Hand-off: second re-audit (CPU clocks, Preferences, AMD CPU power)

Written 2026-12-15 by Claude Code (Claude Opus 5.5) for Codex, at the user's
request. **Audit only: no code, no system changes, no commits.** When done,
record it in `AUDIT.md` and stop.

## What changed since your re-audit

Your re-audit (`AUDIT.md`, "re-audit of decisions 37–39") confirmed #293–#295,
#298 and #299 fixed, left 18 partly open and added #305–#310. I verified all
of them (my entry follows yours) and revised the three plans a second time.
Each plan's header says so. `PLAN.md` decisions 37–39 were rewritten without
the stale text. The user made no new decisions; only the P/E layout is open.

One change is my own call, not yours: under #284 I **dropped the AMD TSC
reference path** for precise clocks until an AMD owner can validate it
(clocks §3.2). Check that the plans are consistent with that.

Base commit `dacf61e`; everything is uncommitted. Leave it uncommitted.

## Read first

1. `AGENTS.md` (the two exceptions, General rules).
2. `PLAN.md` status block and decisions 37–39.
3. `AUDIT.md`: your re-audit entry and my review right after it.
4. The three plans, and the code they point at.

## What to check

1. **Every open finding:** #282–#292, #296, #297, #300–#310. Mark each one
   *fixed in plan (verified)*, *partly* or *not fixed*, with the reason.
   Leave #293–#295, #298, #299 as they are unless the new text broke them.
2. **Text added in this revision**, where I'm least sure:
   - Clocks §2: the 7-row table and the 9/3/4/2/9/7/2 test expectation.
   - Clocks §3.3–3.4: endpoint vs interval rules, the check order, the
     reason priority table, the per-core cell rules.
   - Clocks §3.7: zero-timeout `poll` for `POLLHUP` as the retired
     descriptor check; the stop request outside the hidden return.
   - Preferences §4.0: `flock -w 10`, expected state passed as argv and its
     validation, `ln` as no-replace publication, `cmp` validation,
     inode-checked deletion, the interrupted-run states.
   - Preferences §4.1: `systemd-sysctl --cat-config` as the precedence
     check, key normalization and globs, the `sysctl.extra` credential.
   - Preferences §4.2: the generated rule (`KERNEL!="intel-rapl:*:*"`,
     `ATTR{name}`, `a+r`), the recorded original modes, `udevadm settle`,
     undo only for unchanged zones in the same boot.
   - Preferences §4.3: the `PTM-START` / `PTM-RESULT` markers, and quit
     interception with a notification while the event loop keeps running.
   - Preferences §4.4b: the fresh-open recheck once a minute and on page
     entry, and its cost.
   - Preferences §7: the test isolation spec (copied fakes with hashes,
     empty `PATH`, private tree, checks at use).
   - AMD §3: the hex-ID fix as a separate first step, the error table by
     source, first-failure retries, the rediscovery triggers.
   - AMD §4.1: zenergy node-to-package mapping and declining
     non-accumulating models.
   - AMD §4.3: the in-tree `amdgpu` check through `/sys/module/amdgpu/taint`,
     the 6.13 gate, the shared quiet window, the producer table key, the
     PCI-based second-GPU check, physical core counts including offline
     cores, the oversized-blob check.
   - AMD §12: the confirmation rules (100 ms alignment, 10 windows per
     load, the 2 W cutoff).
3. **Consistency** across the three plans, `PLAN.md` decisions 37–39 and
   AGENTS.md, including the build order and what waits for precise mode.
4. **Build order:** can each first step (clocks step 1, the #307 fix,
   Preferences steps 0–3, AMD step 2) be built without anything that now
   waits?

## Rules

As before:

- **Never run the system actions.** No `pkexec`, `sudo`, `sysctl -w`,
  `udevadm` (except `udevadm test` if it needs no root and changes nothing),
  `chmod` on `/sys`, nothing written to `/etc`. `perf_event_paranoid` stays
  2. `systemd-sysctl --cat-config` only reads; running it is fine.
- Fixtures, scratch programs under ignored `build/`, and pinned upstream
  source are fine.
- Don't answer the user's questions or edit the plans: findings only.
- New findings start at **#311**. Severity and status per AGENTS.md.
- Check each plan's measurement section; measure anything cheap a plan
  states as fact, or say it wasn't measured.

## Deliver

1. An `AUDIT.md` entry: date, auditor, what was audited (working tree on
   `dacf61e`), the status of every finding listed above, new findings or
   "none", checks run with results, limits. Update the status line.
2. A `CHANGELOG.md` entry and a `PLAN.md` status paragraph. Claims stay
   clear.
