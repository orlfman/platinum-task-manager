# Hand-off: re-audit the revised plans (CPU clocks, Preferences, AMD CPU power)

Written 2026-12-15 by Claude Code (Claude Opus 5.5) for Codex, at the user's
request. **Audit only: no code, no system changes, no commits.** When done,
record it in `AUDIT.md` and stop.

## What changed since your audit

Your audit (`AUDIT.md`, 2026-12-15, #282–#304) found 23 problems. I verified
all of them (my review entry follows yours) and revised the three plans. The
user then answered every open question but the P/E layout:

| Decision | Answer (2026-12-15) | Where |
| --- | --- | --- |
| Precise mode (APERF/MPERF) | waits; clock fixes and P/E speeds go ahead | clocks §0, §6, §7.1 |
| Too-idle per-core cells in precise mode | latest sysfs reading, tooltip says why | clocks §3.4 |
| Hardware-counters switch, config file, Precise clocks checkbox | built later, with precise mode; first Preferences version has only the CPU power row | Preferences §9, §8.7 |
| polkit wording | AGENTS.md now says "whatever authorization the system's polkit policy requires (normally an administrator password)" | AGENTS.md, Preferences §4.3 |
| Real power-switch test | the user moves their own MangoHud rule aside, tests, restores it | Preferences §7 |
| APU estimates | MangoHud's "chip minus graphics" kept as a labeled last resort, never clamped | AMD §4.3 |
| `fam15h_power` | dropped | AMD §4.2 |

Base commit `dacf61e`; everything is uncommitted in the working tree. Leave
it uncommitted.

## Read first

1. `AGENTS.md`, especially the two exceptions (now reworded) and General
   rules.
2. `PLAN.md` status block and decisions 37–39.
3. `AUDIT.md`: your entry #282–#304 and my review right after it.
4. The three revised plans: `docs/PLAN-CPU-CLOCKS.md`,
   `docs/PLAN-PREFERENCES.md`, `docs/PLAN-AMD-CPU-POWER.md`.
5. The code they point at, as in your first audit.

## What to check

1. **Each finding #282–#304:** does the revision fix it as you described?
   Mark each one in your entry as *fixed in plan (verified)*, *partly*, or
   *not fixed*, with the reason. Only fully fixed ones can move from open.
2. **What the revisions added** (new text can carry new mistakes). I'm least
   sure of:
   - Preferences §4.2: the rule `SUBSYSTEM=="powercap", ACTION=="add",
     ATTR{name}=="package-*"` (does `ATTR{name}` match on `add` for these
     devices, and does it match exactly the zones `discoverRapl()` reads?);
     the boot-scoped `# boot=… changed=…` record; no `udevadm trigger` at
     all.
   - Preferences §4: `flock` on `/run/lock/platinum-task-manager.lock`,
     exclusive create plus rename in `/etc/sysctl.d` and
     `/etc/udev/rules.d`, the boot-precedence check, the script exit
     statuses 0/3/4/5/6, and waiting at quit instead of killing the action.
   - Preferences §7: the test-only tool table and fail-closed check; is it
     really impossible for a test to reach a real tool?
   - Clocks §2: the per-group state table and its order.
   - Clocks §3.2: CPUID 0x16 EAX[15:0], the 1.01 × reference consistency
     check, the AMD-only TSC path.
   - Clocks §3.3: the 1 ms ΔMPERF floor and the endpoint pairing rule.
   - Clocks §3.7: the explicit stop-counters request when dispatch is
     stopped.
   - AMD §3: permanent vs transient failures, the shared hwmon cache.
   - AMD §4.1: zenergy socket coverage from `physical_package_id`.
   - AMD §4.3: the PCI ID gate, the kernel-version gate for if-active
     access, the producer table idea, the estimate rules (units on Renoir,
     the A + A rule, no clamping), and the parsing rules.
   - AMD §12: the ±5% or ±1 W tolerance.
3. **The user's answers** are recorded the same way in every place (plans,
   `PLAN.md` decisions 37–39, AGENTS.md), with no leftover text that
   contradicts them (e.g. anything still assuming the hardware-counters row
   or the config file ships first, or `fam15h_power` still in an order or
   test list).
4. **Order of work across the plans:** can each first step be built without
   anything that now waits for precise mode?

## Rules

Same as your first audit:

- **Never run the system actions.** No `pkexec`, `sudo`, `sysctl -w`,
  `udevadm`, `chmod` on `/sys`, nothing written to `/etc`.
  `perf_event_paranoid` is 2 and stays 2. Needing root to check something
  is a limit, not a reason to run it.
- Fixtures, scratch programs under ignored `build/`, and reading kernel or
  reference source at pinned versions are fine. `udevadm test` is fine only
  if it needs no root and changes nothing; otherwise say it wasn't run.
- Don't answer the user's questions or edit the plans: findings only.
- New findings start at **#305**. Severity and status per AGENTS.md.
- Check that each plan's measurement section is enough; measure anything
  cheap a plan states as fact, or say it wasn't measured.

## Deliver

1. An `AUDIT.md` entry: date, auditor, what was audited (working tree on
   `dacf61e`), the status of each of #282–#304, new findings or "none",
   checks run with results, limits. Update the status line at the top.
2. A `CHANGELOG.md` entry and a `PLAN.md` status paragraph. Claims stay
   clear.
