# Gemini handoff for the independent Close Application audit

2026-12-25, Codex (GPT-6) to Gemini. **Audit only.** Review the uncommitted
working tree over `3f5e502`. Give a separate verdict on **#603, #607, #622
and #624**. Gemini already verified #623. Leave #604, #606 and #608 alone.

Read [AGENTS.md](../../AGENTS.md), [current claims](../../PLAN.md#claims)
and the [approved fifth version](../plans/PLAN-CLOSE-WINDOW-LIST.md).
Sections 3 and 4 are the specification. Gemini's earlier review verified
#617–#621 in the plan. Check that those protections made it into the code.
The [original handoff](HANDOFF-CLOSE-WINDOW-LIST.md) describes the state
before implementation. Both it and the plan are untracked. Read them directly.

Preserve all work and evidence. Use ignored scratch space for probes.
Limit repository edits to the audit and session records under AGENTS.md.
No fixes, staging, commit, push or installation. Leave `build/system` ready
for the user. Never signal the user's processes. Test actions only on
disposable children you launch.

## Check the restart evidence first

**Never restart, replace or signal the user's KWin.** Inspect
`build/close-607/restart.log` and the adjacent `restart.cpp`, `restart.py`
and `restart.sh`. Codex ran this before building. The real plugin reset
three rows, including the probe's own, to zero together. All three clients
survived and their rows returned about 263 ms later. This probe observed
the list, without initiating a Close.

Any repeat must use only a nested KWin child, private D-Bus and a separate
Wayland socket. Keep separate logs. **If our row stays while the others
disappear, or you find another incorrect assumption in the approved plan,
stop and tell the user.** Don't work around it.

## Recheck the fix for #624

Start with [Gemini's finding](../audits/2026/12/25.md#2026-12-25-antigravity-gemini-neon--independent-audit-of-close-without-a-window-list-623-verified-624-opened)
and [the follow-up](../audits/2026/12/25.md#2026-12-25-codex-gpt-6--cancel-by-default-on-plasma-624).
The changes since the first audit are in `windowListLost()`, `confirmEndTask()`
and `closeListButtons`. Compare with `build/close-624/aboutwindow-before.cpp`
and `test-before.cpp`. Check both Return cases against the previous code.

In a private nested KWin with the KDE platform theme, check the **active
top-level dialog** and send Return to its focused button. A child search
found the unused wrapper last time. On both missing-list and missing-plugin
paths, Return at either step must leave the child alive. Only explicitly
choosing End Task twice may end it. Inspect `build/close-624/live.cpp`,
`double-before.log`, `{live,missing}-{close,confirm,explicit}.log` and
`{preview,no-plugin}-{light,dark}.png`. Keep the first audit's evidence intact.
The original tests and measurements below give context for the recheck.

## Trace the implementation

From the repository root, check the actual diff, including any later edits.

```bash
git status --short
git diff 3f5e502 -- src/app/aboutwindow.cpp src/app/aboutwindow.h tests/aboutwindow-test.cpp
git diff 3f5e502 -- README.md docs/WORKAROUNDS.md docs/plans/PLAN-APP-CONTROL.md
```

- **#603** — Follow `createCloseWindowModel()` through loader failure, a
  null model and retry. Check the logged reason, nonblocking message,
  rebuild advice, default Cancel and Escape. Verify that a failed attempt
  sends nothing and leaves no list or timer behind.
- **#607** — Trace `closeWindowsChanged()`, `startClosingWindows()`,
  `advanceClose()` and `windowListLost()`. Challenge the 100 ms quiet
  period, first sight of our PID at creation or later, repeated samples
  and the 1 s cap. Check silent changes, resets, disappearance and rapid
  return, and changes inside `create()` or `closeWindow()`. Inspect
  cancellation through `SignalGuard` in `src/processes/appcontrol.cpp`.
  A worker must stop unsent signals. A request still preparing must get
  a fresh list and full wait. Check tray apps, our own row with siblings,
  quitting, hiding and minimizing. LibTaskManager stays required.
- **#622** — Trace the message button through `endApplication()` and
  `confirmEndTask()`. Change the selection, page, app name and PIDs,
  then remove the original ID. Verify fresh checks, fixture and busy
  guards, and that only the separate confirmation can authorize
  `SIGKILL`. Multiple stopped apps or another End Task in progress must
  give one OK-only message.
- **#623** was verified in the first audit. The wording for mixed requests is unchanged.

## Reproduce and report

Run these focused checks in Bash with the existing build trees. The
commands use the private GUI test session and keep leak checking on.

```bash
set -e
for cfg in release asan; do
    cmake --build "build/$cfg" --target about-window-test
    LSAN_OPTIONS="suppressions=$PWD/tests/lsan.supp" \
      bash tests/private-gui-session.sh "build/$cfg/about-window-test" -platform offscreen \
      closeMissingList closeLateList closeListLost closeFreshList closePluginRetry \
      closeListButtons closeSequence closeSettleCap closeCancellation closeQuitWhileWaiting \
      closeTeardown closeZeroTargets closeUnverifiedWindow closeWindowOfNewProcess \
      closeOwnRow closeRechecksIdentity
done
```

Check the [17 cases](../plans/PLAN-CLOSE-WINDOW-LIST.md#4-tests) against
the assertions. Independently challenge cases 1, 2, 5, 6, 7 and 14 with
the relevant safeguard removed in scratch copies. The
[implementation report](../audits/2026/12/25.md#2026-12-25-codex-gpt-6--close-without-a-usable-window-list)
maps cases to tests. In `build/close-607/`, see `faults.py` and
`faults-final.log` for nine expected failures, `final-{hide,cancel,confirm}.log`
for real child runs and `final-{preview,no-plugin}-{light,dark}.png` for the
stock Plasma previews. Some scripts overwrite files in that directory.

Check the [Release measurements](../performance/2026/12/25.md#2026-12-25-codex-gpt-6--close-without-a-usable-window-list).
Median trigger to child close event went from 104.7 to 104.5 ms. The
missing-list message took 1.01 s. Paired idle CPU differed by at most
0.01 percentage point. The executable grew by 30,664 bytes (0.81%).
The [dialog fix](../performance/2026/12/25.md#2026-12-25-codex-gpt-6--cancel-by-default-on-plasma-624)
adds another 72 bytes. The user has yet to accept the total of 30,736 bytes.

Codex's Release and leak-checked ASan/UBSan suites passed 26/26 each.
The separate native process action test skipped at both scales. Actual
LXQt, a Plasma upgrade and the user's desktop trial remain untested.

Distinguish your own checks from the existing evidence. Report findings
with priority, file and line, reproduction and impact, or explicitly say
none. Follow the [audit workflow](../../AGENTS.md#audits) for reservations,
dispositions, reports, index, register and session records. Keep required
user review outstanding. Run `python3 tools/check-audits.py` and
`git diff --check`, release claims and say what still needs the user.
