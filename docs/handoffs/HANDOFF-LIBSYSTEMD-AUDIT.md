# Gemini handoff for the independent audit of #609

2026-12-25, Codex (GPT-6) to Gemini. **Audit only.** Give an independent
verdict on the libsystemd session checks in the working tree over `463e8d6`.
[#609](../audits/INDEX.md#finding-609) is in **Code recheck**. A clean audit
still leaves the user's End Task trial in the installed app outstanding.

Read [AGENTS.md](../../AGENTS.md) and the [current claims](../../PLAN.md#claims)
first. Use [the approved plan, sections 4–6](../plans/PLAN-LIBSYSTEMD.md#4-the-change)
as the specification. Gemini's earlier [recheck of #610–#613](../audits/2026/12/25.md#2026-12-25-antigravity-gemini-neon--recheck-of-plan-libsystemdmd-610-to-613-verified)
covered the plan. Review the implementation independently of [my build report](../audits/2026/12/25.md#2026-12-25-codex-gpt-6--libsystemd-session-checks-built-609).

Run from the repository root. **Read both new files explicitly.** They are
untracked and absent from the diff.

```bash
git status --short
git diff 463e8d6 -- src/processes/appcontrol.{h,cpp} tests/{aboutwindow,procpage}-test.cpp CMakeLists.txt README.md
cat src/processes/loginsessions.{h,cpp}
```

Preserve all uncommitted work, including Claude Code's corrected audit link
and the removal of “logind's own files” from `docs/WORKAROUNDS.md`. Leave
#603, #604, #606–#608 and the code for systems without systemd alone.
Use ignored scratch space for probes. No implementation edits, staging,
commit, push or live install. Leave `build/system` ready for the user.
Never signal a real user process. Only test actions on disposable children
you start.

## What to verify

1. Trace Close and End Task through `systemEndTaskSource()`, preparation and
   signal delivery. A target with neither display needs **exactly one**
   graphical session. Check both display variables, at most one count per
   action and reuse at delivery. No new work should run during sampling.
2. Check that `sd_uid_get_sessions(uid, -1, …)` includes closing sessions.
   Empty success includes a null list. A failed or changed second read,
   even after an empty first list, makes the count unknown. Count Wayland
   and X11, ignore tty, unspecified and web, and reject unknown types,
   failed lookups and foreign owners. Exercise unset callbacks.
3. Follow the view cut from `session-ID.scope` into the library. Check the
   terminated copy, empty and embedded-NUL rejection, ownership of all C
   allocations and cleanup on errors. Verify `desktopCritical()` requires
   a graphical type and `source.uid` and skips the scope lookup when unset.
4. Challenge `endTaskLogindState`, `systemLoginSessions`, `endTaskSessions`
   and `criticalCategories` with independent cases. Distinguish malformed
   IDs from the valid absent `ptmNoSuchSession999999`. Check both invalid
   UIDs and the dynamically chosen user with no sessions.
5. Check the required pkg-config and libsystemd dependency, private linkage
   on `about-system-data`, optional libudev, README instructions and project
   records. The privileged helper should have no new dependency.

## Measurements and the user's decision

**On 2026-12-25 the user accepted about 11 µs more per graphical count
and 5 µs more per login scope check.** Keep the owner check for every
session. The library asks for owner and type separately. Claude Code's
[isolated library timings](../performance/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--what-libsystemd-itself-costs-in-the-session-check-609)
put the library alone at 15.77–15.81 µs versus 15.91–15.99 µs for the full
count in that run. [Plan section 5](../plans/PLAN-LIBSYSTEMD.md#5-cost)
records the decision. Report any additional regression separately.

[Final Release comparison](../performance/2026/12/25.md#2026-12-25-codex-gpt-6--libsystemd-session-checks-built-609)
on a Core Ultra 7 270K Plus, CachyOS 7.4.0-3, systemd 263, Plasma Wayland,
one graphical session and one manager session. The action timings were
repeated after both test suites ended.

| Measurement | Before | Working tree |
| --- | ---: | ---: |
| Graphical session count | 5.30 µs | 16.18 µs |
| Login process scope check | 3.31 µs | 8.60 µs |
| First paint, offscreen | 30.38 ms | 30.20 ms |
| First filled Applications page | 139.32 ms | 139.21 ms |
| Timer to viewport paint, odd / even ticks | 6.19 / 97.43 ms | 6.21 / 96.31 ms |
| Idle CPU, one core | 2.66% | 2.60% |
| RSS / PSS, separate idle runs | 70,872 / 21,118 KiB | 79,652 / 29,667 KiB |
| Executable size | 3,766,888 bytes | 3,772,592 bytes |

Of the 8,549 KiB PSS gap, 8,541 KiB was file-backed. In two paired 30 s
runs with CPUs and launch order swapped, PSS changed by +249 and −361 KiB.
The original gap remains unexplained. The user's acceptance covers the two
action timings only.

For an independent repeat, use the [benchmark build command](HANDOFF-LIBSYSTEMD.md#measuring)
with a separate output name. Inspect `bench.cpp` first. It reads the login
process's scope without sending a signal. With tests stopped, alternate the
old and fresh binaries nine times on CPU 2 with `QT_HASH_SEED=0` and
`taskset -c 2`, passing the same `startplasma-wayland` PID. Each run takes
the median of 21 rounds of 500 calls. Check results 1 and 3 respectively
on this host. Compare medians across runs.

The ignored `build/libsystemd-609/` directory holds `before`, `bench-before`,
`actions.log`, `launch.log`, `idle-{before,after}.log` and `memory.log`.
Preserve these logs. The original `measure.sh` overwrites some of them.
Startup used 25 paired launches. Idle used `tools/idle-cpu.sh` for 150 s
after a 5 s warm-up at the default interval.

## Verification and handback

- Recheck Release and ASan/UBSan with leak checking per AGENTS.md. Both
  suites passed 25/25 here. The sanitizer launch and live read-only probe
  passed. Focused tests also passed with an empty `/run/systemd` in a private
  mount namespace. Scratch `DESTDIR` staging, launcher validation and
  uninstall passed for Release and system builds.
- `nativeProcessActions` skipped at both scales because it requires isolated
  KWin. Two graphical sessions were covered by fixtures only. LXQt and
  installed End Task remain untested.
- Report findings with file and line, reproduction, impact and evidence, or
  state explicitly that there were none. Distinguish your checks from the
  results above. Follow the [audit workflow](../../AGENTS.md#audits) for
  claims, reports, index and register. Run `python3 tools/check-audits.py`
  and `git diff --check`. Leave #609 awaiting the user's trial if the code
  passes and that trial is still outstanding.
