# Gemini handoff — independent audit of the Preferences implementation

2026-12-19, Codex (GPT-6). **Audit only.** Review the uncommitted
working tree against `5c43ef9` on main. Report defects and evidence,
then hand back. Leave the implementation, tests, plans and original
evidence intact. No staging, commits, install, privilege changes, real
pkexec/helper actions or interaction with the user's processes. Use the
test launcher, fixtures, private GUI session and ignored build scratch.

**Outcome, 2026-12-19.** Gemini completed this audit. The user accepted
#375 as a reasonable feature cost after the #376–#377 fixes. The original
audit instructions below are historical. See `AUDIT.md` for current status.

## Scope

Read `AGENTS.md` first, then the current status and Claims in `PLAN.md`.
Run these from the repository root. **Read both untracked widget files**
even if the diff omits them.

```bash
git status --short
git diff 5c43ef9 -- src tests CMakeLists.txt tools/clock-bench.cpp
cat src/preferences/prefwidgets.{h,cpp}
```

Derive expected behaviour from `docs/PLAN-PREFERENCES.md` §3b revision 15,
§§4.1–4.3 and §5, and `docs/PLAN-CPU-CLOCKS.md` §§3.2, 3.4 and 3.7.
See `docs/HANDOFF-PREFS-NEW-LOOK.md` for build scope and `AUDIT.md`
#370–#375 for history. #370–#374 were verified **in the plan**.
Give an independent implementation verdict for each. Trace real production
paths and challenge the tests with failure sequences they omit.

## #374 — unsupported event after successful discovery

1. Begin with Precise saved on, live 0, readable PMU files and valid
   references. Inject `ENOENT`, `EINVAL` and `EOPNOTSUPP` at the actual
   leader and member opens, including a later CPU and a per-CPU reopen.
   Trace `src/cpu/clockcounters.cpp` through `cpudata`, `AboutWindow`,
   Preferences and the CPU Speed tooltip. Check partial descriptor cleanup.
2. Expect row 4's reason during the one remaining whole-set retry next
   sample. Check success, a different failure, and exhaustion separately.
   A repeated unsupported open disables the switch with the unsupported
   hint and preserves the saved value. A held-group minute probe alone
   is inconclusive. Verify no event opens while disabled, including after
   minute checks, pause, navigation, policy changes and dialog reopen.
3. Check recovery on an observed change of online CPU IDs (try equal
   counts with different IDs) or restart. A healthy file read or stale
   worker result cannot clear a rejection. Verify warning and Turn Off
   independently. Exercise both directions of refresh, including a stricter
   dialog read followed by a permissive worker seed. Look for stale UI,
   leaked groups, lost updates and repeated stop/seed cycles.

## Other regression checks

- **#370, #373.** Cross support results with record and live values.
  Missing support replaces only Off. Distinguish transient read errors.
  Check every power/counter row, helper gates, missing rules directory,
  over 64 zones, Apply now versus Turn Off and warning visibility.
- **#371.** Check denial on open, probe, read and reopen. Distinguish
  external 0 → 2 from two denials at one allowed value. Test 2 → 0,
  unreadable live value, effective capability and its loss, reference
  rejection versus retryable verification, generation and session lifetimes.
  Count live reads and opens. Preferences discovery must open no event.
- **#372 and UI.** Check Loading, Checking, hint priority, independent
  save failure, accessible descriptions and saved position. Click, Space
  and accessibility activation must each issue one system action without
  moving the switch prematurely. Try cancellation, failure and uncertain
  completion. Inspect palette changes, wrapping and Details at both scales.
  Compare `build/prefs-new-look/index.html` with §3b. Check the 150% CTest
  list and whether the queued-fit test wait can conceal a real layout bug.

Focused starting points after verifying the build matches the tree:

```bash
build/release/cpu-data-test counterDiscovery counterErrors counterAvailability \
  counterRejection counterRecovery counterOfflineRetry counterRecheck
for scale in 1 1.5; do
  QT_SCALE_FACTOR=$scale bash tests/private-gui-session.sh \
    build/release/about-window-test -platform offscreen preciseLifecycle \
    preciseAvailability preferencesSwitchStates preferencesSwitchActions \
    preferencesLayout preferencesMinimumHeight
done
```

Prior Release and leak-checked ASan/UBSan suites passed 21/21 each.
See `build/prefs-new-look/*-final.log` and `*-testing/Temporary/LastTest.log`.
Distinguish prior evidence from your own runs and state coverage gaps.

## #375 — open P2, performance regression

Check the final revision 15 entry in `docs/PERFORMANCE.md` against raw
paired samples and harness code under `build/prefs-new-look/{logs,src}/`.
Recalculate medians and spread. Repeat the Release comparison on a quiet
machine if possible. These scripts use saved binaries. Verify provenance
and report any mismatch. Redirect the scripts' output paths to preserve
the original evidence:

```bash
g=build/prefs-new-look
out=$(mktemp -d build/gemini-prefs.XXXXXX)
for name in measure extra; do
  sed "s|[$]g/logs/|$out/|g" "$g/src/$name.sh" > "$out/$name.sh"
  bash tests/private-gui-session.sh bash "$out/$name.sh"
done
sed "s|$g/logs/|$out/|g" "$g/src/summary.py" | python3 -
bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen \
  python3 "$g/src/idle.py" > "$out/idle"
```

Check first policy paint (1.05 → 3.28 ms), reopen (278 → 532 µs),
width/height resize (188/129 → 267/209 µs GUI CPU), open PSS (+346 KiB),
Details and fake-action latency, and the extra 5.15 µs worker inspection.
Separate first paint from first populated paint. Account for CPU pinning,
busy event pumping, concurrent tests and shared pages. Check steady sampling,
allocations and descriptors. Working events were injected. Review whether
costs are avoidable in construction, layout, painting or refresh work.
Give a recommendation and its evidence. **Only the user can accept or
defer #375.** Keep it open pending that decision.

## Hand back

Record the reviewed tree, per-finding verdicts, any new numbered findings
with severity, file/line references, repro, expected and actual behaviour,
checks and limits in `AUDIT.md`. Record measurements or evidence reviewed
in `docs/PERFORMANCE.md`. Update `CHANGELOG.md` and `PLAN.md` status and
clear any claims taken. Lead the handback with remaining P1/P2 issues,
including #375, and separate user decisions from implementation defects.
