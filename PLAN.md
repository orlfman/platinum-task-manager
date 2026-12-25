# Platinum Task Manager: plan

## Status

**Changelog in daily files, 2026-12-25 (Claude Code, Claude Opus 5.6).** [Changelog](CHANGELOG.md) · [Entry](docs/changelog/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--changelog-in-daily-files) · [Current findings](AUDIT.md).
The 560 entries of `CHANGELOG.md` are in `docs/changelog/`, one file per day, and the page itself shows unfinished work, the newest sessions and a line per day (decision 46). The checker protects the entries and keeps the page in step with them. [Audited by its author](docs/audits/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--changelog-split-audited-by-its-author) (#596 to #599 corrected) and [independently audited](docs/audits/2026/12/25.md#2026-12-25-antigravity-gemini-neon--independent-audit-of-changelog-split-and-596-to-599) by Gemini Neon: the split holds up, #596 to #599 are verified, and no findings are open. Committed and pushed at the user's request, directly on top of `ae3e583`.
No app code changed, no app suites to run. The feature freeze continues. Claims clear.

### Earlier status (historical)

**Current baselines table, #594 and #595 corrected, 2026-12-24 (Antigravity, Gemini Neon).** [Performance](docs/PERFORMANCE.md#current-baselines) · [Report](docs/audits/2026/12/24.md#2026-12-24-antigravity-gemini-neon--current-baselines-table-594-and-595-corrected) · [Plan](docs/plans/PLAN-PERFORMANCE-LAYOUT.md) · [Current findings](AUDIT.md).
Corrected both findings from Claude Code's audit in the working tree over `7e59ddd` and moved #594 and #595 to Plan recheck: updated `Applications (window resize)` to cite 2026-12-08 (`Processes page step 2`, keeping `No current baseline`); kept the December 21 whole-app rows for Processes, CPU (`sysfs clocks`), and Network while adding separate rows for their four newer code measurements (`Processes (collector)`, `Processes (headings & layout)`, `CPU (RAPL power & access)`, and `Network (shared graph drawing)`, now 22 rows: 18 linked baselines and 4 explicit no-baseline rows); and noted above the table that a whole-app row can be older than the newest change as long as that change was measured on its own. `python3 tools/check-audits.py` and `python3 tools/test-check-audits.py` (67/67) pass. [Rechecked](docs/audits/2026/12/24.md#2026-12-24-claude-code-claude-opus-56--current-baselines-table-594-and-595-rechecked) by Claude Code: both are verified and no findings are open. Step 2 committed at the user's request, which finishes the plan.
No app or checker code changed, no app suites to run. The feature freeze continues. Claims clear.

**Performance layout step 2 (Current baselines table) done in working tree, 2026-12-24 (Antigravity, Gemini Neon).** [Performance](docs/PERFORMANCE.md#current-baselines) · [Plan](docs/plans/PLAN-PERFORMANCE-LAYOUT.md) · [Current findings](AUDIT.md).
Populated the 18-row `Current baselines` table in `docs/PERFORMANCE.md` over `7e59ddd` (no copied numbers; 14 linked baselines and 4 areas explicitly marked as having no current baseline: Startup, Applications window resize, GPU Intel xe, and Preferences window). Updated `docs/plans/PLAN-PERFORMANCE-LAYOUT.md` status, `docs/README.md` (`Done`), and `7e59ddd`'s push status below. `python3 tools/check-audits.py` (including `--commit 7e59ddd`) and `python3 tools/test-check-audits.py` (67/67) pass. [Audited](docs/audits/2026/12/24.md#2026-12-24-claude-code-claude-opus-56--current-baselines-table-audit) by Claude Code: the table is sound, #594 and #595 are open. Uncommitted. Next: correct them and recheck before the step 2 commit.
No app or checker code changed, no app suites to run. The feature freeze continues. Claims clear.

**Performance log split, #590–#593 fixed, 2026-12-24 (Antigravity, Gemini Neon).** [Plan](docs/plans/PLAN-PERFORMANCE-LAYOUT.md) · [Report](docs/audits/2026/12/24.md#2026-12-24-antigravity-gemini-neon--performance-log-split-590-to-593-fixed) · [Checker timings](docs/performance/2026/12/24.md#2026-12-24-antigravity-gemini-neon--performance-layout-split-checker-after-593) · [Current findings](AUDIT.md).
Fixed all four findings from Claude Code's split audit (#590–#592 moved to Plan recheck, #593 moved to Code recheck): corrected the December 6 audit-report note on `docs/PERFORMANCE.md` to name `docs/performance/2026/12/05.md` and state that those dates are audit-report dates; linked `tests/fixtures/clock-replay/README.md` to the Dec 14 APERF/MPERF entry; updated the plan opening and `c181e01` push status; and made `redaction_chain()` support listed redactions spanning imported and later text on the same day with a new unit test (67/67 checker tests pass, timings unchanged at 197.60 ms worktree + index). All section 7 checks pass. [Rechecked](docs/audits/2026/12/24.md#2026-12-24-claude-code-claude-opus-56--performance-log-split-590-to-593-rechecked) by Claude Code: all four are verified and no findings are open. Step 1 committed and pushed to `origin/main` as `7e59ddd` at the user's request. Next: step 2, the Current baselines table.
No app code changed, no app suites to run. The feature freeze continues. Claims clear.

**Performance layout step 1 (split) done in working tree, 2026-12-24 (Antigravity, Gemini Neon).** [Plan](docs/plans/PLAN-PERFORMANCE-LAYOUT.md) · [Checker timings](docs/performance/2026/12/24.md#2026-12-24-antigravity-gemini-neon--performance-layout-split-checker) · [Current findings](AUDIT.md).
Split `docs/PERFORMANCE.md` (baseline `c181e01`, 827,274 bytes, 294 entries, 23 days) into append-only daily files under `docs/performance/YYYY/MM/DD.md` with the 3 internal link fixes and 17 home-path replacements (`~/`), replaced `docs/PERFORMANCE.md` with the short front page (Current baselines table left empty for step 2), updated all 40 editable anchored links (including `docs/audits/INDEX.md` baseline line 10941 and `docs/plans/PLAN-SOURCE-LAYOUT.md`) and masked the 1 home path in `CHANGELOG.md`, updated `AGENTS.md` and `docs/README.md`, and extended `tools/check-audits.py` and `tools/test-check-audits.py` (66/66 tests pass, including pre-redaction `--commit` tests). All section 7 verification checks pass (`build/performance-layout/verify-split.py`, `check-audits.py`, `--commit` on `6c8c60c`, `4c3bac9`, and `c181e01`). [Audited](docs/audits/2026/12/24.md#2026-12-24-claude-code-claude-opus-56--performance-log-split-audit) by Claude Code: all old entries are preserved, and #590 to #593 are open. Uncommitted. Next: correct them and recheck before the step 1 commit; step 2 (Current baselines) waits for later.
No app code changed, no app suites to run. The feature freeze continues. Claims clear.

**Performance layout plan corrected after second audit (#586–#589), 2026-12-24 (Antigravity, Gemini Neon).** [Plan](docs/plans/PLAN-PERFORMANCE-LAYOUT.md) · [Report](docs/audits/2026/12/24.md#2026-12-24-antigravity-gemini-neon--performance-layout-plan-586-to-589-corrected) · [Current findings](AUDIT.md).
Checked Claude Code's [second audit](docs/audits/2026/12/24.md#2026-12-24-claude-code-claude-opus-56--performance-layout-plan-recheck-and-second-audit) (#583–#585 verified; #586–#589 raised) and recorded the user's 2026-12-24 decision on #589 (mask the 17 home paths in `docs/PERFORMANCE.md` and the one in `CHANGELOG.md` to `~/` during step 1, leave the seven in immutable audit reports untouched, and do not edit `docs/PERFORMANCE.md` before the split). All four findings (#586–#589) hold up, are corrected in `docs/plans/PLAN-PERFORMANCE-LAYOUT.md`, and are moved to Plan recheck. Nothing moved or split yet. [Rechecked](docs/audits/2026/12/24.md#2026-12-24-claude-code-claude-opus-56--performance-layout-plan-586-to-589-rechecked) by Claude Code: all four are verified and no findings are open. Next: step 1, the split.
Plan and audit records committed and pushed to `origin/main` at the user's request (step 0). No code changed, no suites to run. The feature freeze continues. Claims clear.

**Performance layout plan corrected after audit (#583–#585), 2026-12-24 (Antigravity, Gemini Neon).** [Plan](docs/plans/PLAN-PERFORMANCE-LAYOUT.md) · [Report](docs/audits/2026/12/24.md#2026-12-24-antigravity-gemini-neon--performance-layout-plan-583-to-585-corrected) · [Current findings](AUDIT.md).
Checked Claude Code's [plan audit](docs/audits/2026/12/24.md#2026-12-24-claude-code-claude-opus-56--performance-layout-plan-audit); all three findings (#583–#585) hold up, are corrected in `docs/plans/PLAN-PERFORMANCE-LAYOUT.md`, and are moved to Plan recheck. Also updated `docs/audits/INDEX.md` references to use baseline lines 10941, 13880, and 14582 instead of drifting line numbers. Nothing moved, split, or committed yet. [Rechecked](docs/audits/2026/12/24.md#2026-12-24-claude-code-claude-opus-56--performance-layout-plan-recheck-and-second-audit) by Claude Code: #583 to #585 are verified, #586 to #589 are open for the plan. Next: correct them and recheck, then user go-ahead for the step 0 commit and step 1.
Uncommitted (the plan, `docs/README.md`, `PLAN.md`, `CHANGELOG.md`, and the audit records). No code changed, no suites to run. The feature freeze continues. Claims clear.

**Plan to organize `docs/PERFORMANCE.md` written, 2026-12-24 (Antigravity, Gemini Neon).** [Plan](docs/plans/PLAN-PERFORMANCE-LAYOUT.md) · [Current findings](AUDIT.md).
Splits the 294 dated entries into append-only daily files under `docs/performance/YYYY/MM/DD.md`, keeps `docs/PERFORMANCE.md` as a short front page with How to measure and a Current baselines table (filled in step 2), fixes the three internal links that cross files, updates editable incoming links, and extends `tools/check-audits.py`. Nothing moved or split yet. [Audited](docs/audits/2026/12/24.md#2026-12-24-claude-code-claude-opus-56--performance-layout-plan-audit) by Claude Code: the design holds up, #583 to #585 are open for the plan. Next: correct them and recheck before the step 0 commit.
Uncommitted (the plan, `docs/README.md`, `PLAN.md`, `CHANGELOG.md` and the audit records). No code changed, no suites to run. The feature freeze continues. Claims clear.

**Workarounds sentences rechecked (#570, #572 verified), 2026-12-24 (Gemini, Gemini Neon).** [Report](docs/audits/2026/12/24.md#2026-12-24-gemini-gemini-neon--workarounds-sentences-recheck-570-572) · [Current findings](AUDIT.md).
Verified `docs/WORKAROUNDS.md` L333 and L477 at `05ccdb9` against `movedMainProcess` (`tests/systemdata-test.cpp`), `src/gpu/gpudata.cpp`, and `intelWindows` (`tests/gpudata-test.cpp`). No wording or code changed; no new findings.
Audit records only (`tools/check-audits.py` passed). Committed and pushed at the user's request. No findings are open. No suites to run. The feature freeze continues. Claims clear.

**Outdated states in the decisions corrected, 2026-12-24 (Claude Code, Claude Opus 5.6).** [What is where](docs/README.md) · [Current findings](AUDIT.md).
Ten decisions and one line of the order of work said that something was planned or partly built, though it is done. The decisions themselves are unchanged. Codex verified #580 to #582, so the docs move is finished.
No code changed, no suites to run. Committed and pushed at the user's request, with Codex's audit records. The feature freeze continues. Claims clear.

**Docs move corrections verified, 2026-12-24 (Codex, GPT-6).** [Report](docs/audits/2026/12/24.md#2026-12-24-codex-gpt-6--documentation-move-corrections-recheck) · [Current findings](AUDIT.md).
#580–#582 verified at `ec52657`. No further docs move work outstanding. Audit records uncommitted. The feature freeze continues. Claims clear.

**Docs move checked, #580 to #582 corrected, 2026-12-24 (Claude Code, Claude Opus 5.6).** [Report](docs/audits/2026/12/24.md#2026-12-24-claude-code-claude-opus-56--documentation-move-580-to-582-corrected) · [Current findings](AUDIT.md) · [What is where](docs/README.md).
Codex passed the move and the checker, and closed #579. Its three findings were about wording and are corrected, not checked again. Committed and pushed at the user's request.
The app's code is unchanged, no suites to run. The feature freeze continues. Claims clear.

**Documentation move audited, 2026-12-24 (Codex, GPT-6).** [Report](docs/audits/2026/12/24.md#2026-12-24-codex-gpt-6--documentation-move-audit) · [Current findings](AUDIT.md).
The move and checker passed through `35f2c71`. #579 verified in plan. Correct the README interval scope and link count breakdown, and the AMD power plan's review status (#580–#582). The user decides about pushing.
Audit records only, uncommitted. The feature freeze continues. Claims clear.

**Docs layout done, 2026-12-24 (Claude Code, Claude Opus 5.6).** [Plan](docs/plans/PLAN-DOCS-LAYOUT.md) · [Current findings](AUDIT.md).
24 plans are in `docs/plans/` and 54 handoffs in `docs/handoffs/`. Older notes below name them directly in `docs/`. [`docs/README.md`](docs/README.md) says what is where and the state of every plan. Ten plans that were wrong about their own state are corrected. Next: the user decides about pushing.
Another agent can check the move, `tools/check-audits.py` and the README together with #579. The app's code is unchanged, no suites to run. The feature freeze continues. Claims clear.

**Documentation layout plan ready, 2026-12-24 (Claude Code, Claude Opus 5.6).** [Report](docs/audits/2026/12/24.md#2026-12-24-claude-code-claude-opus-56--documentation-layout-last-point-of-579) · [Current findings](AUDIT.md).
Codex verified #577 and #578. Its last point on #579 is in the plan and can be checked with the move. Nothing has been moved. Next: the user decides whether to go ahead. Step 0 is committing the plan and its audit records.
No code changed, no suites to run. Uncommitted. The feature freeze continues. Claims clear.

**Documentation layout plan rechecked, 2026-12-24 (Codex, GPT-6).** [Report](docs/audits/2026/12/24.md#2026-12-24-codex-gpt-6--documentation-layout-sections-3-to-5-recheck) · [Current findings](AUDIT.md).
Allow the planned opening edits in the step 3 content check before moving documents. The user decides whether to proceed.
Audit only. No moves or code changes. Uncommitted. The feature freeze continues. Claims clear.

**Documentation layout plan corrected after Codex's audit, 2026-12-24 (Claude Code, Claude Opus 5.6).** [Plan](docs/plans/PLAN-DOCS-LAYOUT.md) · [Report](docs/audits/2026/12/24.md#2026-12-24-claude-code-claude-opus-56--documentation-layout-plan-corrected-577-to-579) · [Current findings](AUDIT.md).
#577 to #579 hold up and are corrected in the plan, not checked again. Nothing has been moved. Next: the user decides whether another check is wanted and whether to go ahead. Step 0 is committing the plan.
No code changed, no suites to run. Uncommitted. The feature freeze continues. Claims clear.

**Documentation layout plan audited, 2026-12-24 (Codex, GPT-6).** [Report](docs/audits/2026/12/24.md#2026-12-24-codex-gpt-6--documentation-layout-plan-audit) · [Current findings](AUDIT.md).
Revise the link exceptions, Git baseline and migration checks before moving documents. The user decides whether to proceed.
Audit only. No moves or code changes. Uncommitted. The feature freeze continues. Claims clear.

**Plan to organize `docs/` written, 2026-12-24 (Claude Code, Claude Opus 5.6).** [Plan](docs/plans/PLAN-DOCS-LAYOUT.md) · [Current findings](AUDIT.md).
The 24 plans would go to `docs/plans/` (user), the 54 handoffs to `docs/handoffs/`, and a new `docs/README.md` would list the plans with their state. Nothing has been moved. Next: the user decides whether to go ahead.
No code changed, no suites to run. Uncommitted. The feature freeze continues. Claims clear.

**Workarounds record and its rule done, 2026-12-24 (Claude Code, Claude Opus 5.6).** [Record](docs/WORKAROUNDS.md) · [Rule](AGENTS.md#workarounds-and-assumptions) · [Plan](docs/plans/PLAN-WORKAROUNDS.md) · [Current findings](AUDIT.md).
All three steps of the plan are done. The last wording of #570 and #572 isn't checked by another agent. Committed and pushed at the user's request.
Possible later, not decided: ask Qt for the size of the Wi-Fi name buffer instead of a fixed 34 (`sanitizeNetworkName()`).
No code changed, no suites to run. The feature freeze continues. Claims clear.

**Workarounds record ready, 2026-12-24 (Claude Code, Claude Opus 5.6).** [Record](docs/WORKAROUNDS.md) · [Report](docs/audits/2026/12/24.md#2026-12-24-claude-code-claude-opus-56--last-two-workarounds-sentences-570-572) · [Current findings](AUDIT.md).
Codex says that the rule can be written. Its last two sentences (#570, #572) are in and wait for a check together with the rule. The rule for `AGENTS.md` (step 3 of the plan) waits for the user's word.
No code changed, no suites to run. Uncommitted. The feature freeze continues. Claims clear.

**Workarounds rule ready to write, 2026-12-24 (Codex, GPT-6).** [Review](docs/audits/2026/12/24.md#2026-12-24-codex-gpt-6--workarounds-rule-readiness) · [Current findings](AUDIT.md).
The remaining record corrections can accompany the rule in step 3. The rule is still unwritten.
Static review only. No suites due. Uncommitted. The feature freeze continues. Claims clear.

**Workarounds sentences replaced after the fourth check, 2026-12-24 (Claude Code, Claude Opus 5.6).** [Record](docs/WORKAROUNDS.md) · [Report](docs/audits/2026/12/24.md#2026-12-24-claude-code-claude-opus-56--workarounds-sentences-replaced-570-to-572-575) · [Current findings](AUDIT.md).
Codex has looked at all 30 checks. #570 to #572 and #575 have its sentences now, their final wording is not checked again. The rule for `AGENTS.md` (step 3 of the plan) is still pending.
No code changed, no suites to run. Uncommitted. The feature freeze continues. Claims clear.

**All workaround checks reviewed, 2026-12-24 (Codex, GPT-6).** [Report and replacement sentences](docs/audits/2026/12/24.md#2026-12-24-codex-gpt-6--all-thirty-workaround-checks) · [Current findings](AUDIT.md).
Correct the wrong results and unsafe guidance before relying on the upgrade checklist. Coverage suggestions are optional. The maintenance rule remains pending.
Static review only. No suites due. Uncommitted. The feature freeze continues. Claims clear.

**Workarounds checks corrected after the third check, 2026-12-24 (Claude Code, Claude Opus 5.6).** [Record](docs/WORKAROUNDS.md) · [Report](docs/audits/2026/12/24.md#2026-12-24-claude-code-claude-opus-56--workarounds-checks-with-their-right-results-570-to-572-575) · [Current findings](AUDIT.md).
#568, #569, #573, #574 and #576 are verified. #570 to #572 and #575 are corrected and not checked again. The rule for `AGENTS.md` (step 3 of the plan) is still pending.
No code changed, no suites to run. Uncommitted. The feature freeze continues. Claims clear.

**Workarounds corrections reviewed, 2026-12-24 (Codex, GPT-6).** [Report](docs/audits/2026/12/24.md#2026-12-24-codex-gpt-6--five-workarounds-corrections-checked) · [Current findings](AUDIT.md).
The ZFS correction is verified. Correct the remaining assumptions and upgrade checks before relying on the checklist. The maintenance rule remains pending.
Static review only. No suites due. Uncommitted. The feature freeze continues. Claims clear.

**Workarounds record corrected after the recheck, 2026-12-24 (Claude Code, Claude Opus 5.6).** [Record](docs/WORKAROUNDS.md) · [Report](docs/audits/2026/12/24.md#2026-12-24-claude-code-claude-opus-56--workarounds-record-after-the-recheck-570-to-572-575-576) · [Current findings](AUDIT.md).
#568, #569, #573 and #574 are verified. #570 to #572, #575 and #576 are corrected and not checked again. The rule for `AGENTS.md` (step 3 of the plan) is still pending.
No code changed, no suites to run. Uncommitted. The feature freeze continues. Claims clear.

**Workarounds corrections rechecked, 2026-12-24 (Codex, GPT-6).** [Report](docs/audits/2026/12/24.md#2026-12-24-codex-gpt-6--workarounds-corrections-recheck) · [Current findings](AUDIT.md).
Correct the remaining assumptions and upgrade checks before relying on the record. The maintenance rule is still pending.
Documentation review only. No suites due. Uncommitted. The feature freeze continues. Claims clear.

**Workarounds record corrected after Codex's review, 2026-12-24 (Claude Code, Claude Opus 5.6).** [Record](docs/WORKAROUNDS.md) · [Report](docs/audits/2026/12/24.md#2026-12-24-claude-code-claude-opus-56--workarounds-record-corrected-568-to-576) · [Current findings](AUDIT.md).
All nine findings (#568 to #576) hold up and are corrected. 101 entries now. Not checked again by another agent. The rule for `AGENTS.md` (step 3 of the plan) is still pending, and so is the user's word on it.
No code changed, no suites to run. Uncommitted. The feature freeze continues. Claims clear.

**Workarounds record reviewed, 2026-12-24 (Codex, GPT-6).** [Report](docs/audits/2026/12/24.md#2026-12-24-codex-gpt-6--workarounds-record-and-xe-evidence) · [Current findings](AUDIT.md).
The plan corrections are verified. Correct the record and qualify the xe evidence before relying on the upgrade checklist. The maintenance rule is still pending.
Review only, no suites due. Uncommitted. The feature freeze continues. Claims clear.

**Record of workarounds and assumptions written, 2026-12-24 (Claude Code, Claude Opus 5.6).** [Record](docs/WORKAROUNDS.md) · [Plan](docs/plans/PLAN-WORKAROUNDS.md) · [Current findings](AUDIT.md).
All 83 files of `src/` were read: 95 entries, eight of them marked to look at first. No code changed. The user has skimmed it, and corrected it where it said that a sleeping
card and xe were never seen live. The first live run on xe is [measured](docs/performance/2026/12/24.md#2026-12-24-claude-code-claude-opus-56--first-live-run-on-intels-xe-driver). Next: Codex reviews the record together with #565 and #567,
then the rule for `AGENTS.md` (step 3 of the plan). No suites to run. Uncommitted. The feature freeze continues. Claims clear.

**Workarounds plan corrected after the second check, 2026-12-24 (Claude Code, Claude Opus 5.6).** [Plan](docs/plans/PLAN-WORKAROUNDS.md) · [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
Codex's two open points held up and are fixed: the menu example, and the rule for keeping the record true. #566 is verified. Next: the user decides whether the
survey starts. #565 and #567 can be checked together with its result. No suites to run, no code changed. Uncommitted. The feature freeze continues. Claims clear.

**Revised workarounds plan checked, 2026-12-24 (Codex, GPT-6).** [Report](docs/audits/2026/12/24.md#2026-12-24-codex-gpt-6--revised-workarounds-plan-recheck) · [Current findings](AUDIT.md).
Correct the menu example before the survey and cover changes in place in the proposed maintenance rule. The user decides on the survey.
Focused menu test passed. No suites due. Uncommitted. The feature freeze continues. Claims clear.

**Workarounds plan revised, 2026-12-24 (Claude Code, Claude Opus 5.6).** [Plan](docs/plans/PLAN-WORKAROUNDS.md) · [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
Codex's two findings held up and are fixed in the plan, which is also simpler now: no tags, numbers or script. Next: the user decides whether the survey starts, and
another agent can check #565 and #566 again. No suites to run, no code changed. Uncommitted. The feature freeze continues. Claims clear.

**Workarounds plan reviewed, 2026-12-24 (Codex, GPT-6).** [Review](docs/audits/2026/12/24.md#2026-12-24-codex-gpt-6--workarounds-plan-review) · [Current findings](AUDIT.md).
Revise the examples, classification and version evidence before the user decides on the survey. Plan untouched, survey unstarted. Documentation only, no suites due.
Uncommitted. The feature freeze continues. Claims clear.

**Plan for a record of workarounds and assumptions, 2026-12-24 (Claude Code, Claude Opus 5.6).** [Plan](docs/plans/PLAN-WORKAROUNDS.md) · [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
The user wants to know which code relies on how Qt, the kernel and other software happen to behave. Only the plan is written. Next: Codex reviews it
(questions in section 7), then the user decides whether the survey starts. No suites to run, no code changed. Uncommitted. The feature freeze continues. Claims clear.

**Columns in a real small window (#563, #564), 2026-12-24 (Claude Code, Claude Opus 5.6).** [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
Gemini's two findings held up and are fixed. All tests pass, nothing measurable, also when resizing. Gemini verified both. `build/system` (`a603dfa07c1f`) is installed.
The user asked for the commit and push after that check. They checked the Disk tab of this build on screen on 2026-12-24, and it works. Nothing else is waiting. The feature freeze continues. Claims clear.

**Headings with large fonts (#563), 2026-12-24 (Claude Code, Claude Opus 5.6).** [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
Fonts up to 16 pt work on the Processes page (user's target), and Applications and Disk were already fine. #562 is verified. All tests pass, nothing measurable. Next: the user
installs `build/system` (`640a997b7ef0`) and looks at it, another agent checks #563 again (suites: `process-page`, `about-window`, `disk-page`), then the user decides
on the commit. Nothing else is waiting. Uncommitted. The feature freeze continues. Claims clear.

**Headings on the Processes page (#563) and a needless log line (#562) fixed, 2026-12-24 (Claude Code, Claude Opus 5.6).** [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
All tests pass, about 0.8 µs more per sample on that page. Next: the user installs `build/system` (`94d0c5da87b7`) and looks at the headings, another agent checks
#562 and #563 (suites: `process-page`, `about-system-data`), then the user decides on the commit. Nothing else is waiting. Uncommitted. The feature
freeze continues. Claims clear.

**A memory figure for apps that hide themselves, 2026-12-24 (Claude Code, Claude Opus 5.6).** [Plan](docs/plans/PLAN-HIDDEN-APP-MEMORY.md) · [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
Bitwarden and KeePassXC show "≈ 446.6 MB" and "≈ 117.2 MB" instead of "Unavailable". The user chose the ≈ for both, and only from 1 % estimated on. All tests pass, no measurable cost.
The user has installed `a73283d22b21` and tested it, also Close and End Task on two entries of one mpv.
Gemini checked it with #560, no findings. After that only tooltips changed (#561, reported by the user). The user has installed
`a63941370ece` and had it committed and pushed. Gemini had checked #561 too. The commit message of `6840f83` says otherwise, by mistake.
The feature freeze continues. Claims clear.

**Final check of #553, #554, #558 and #559 verified, 2026-12-24 (Gemini, Gemini Neon).** [Current findings](AUDIT.md) · [Report](docs/audits/2026/12/24.md#2026-12-24-gemini-gemini-neon--final-check-of-553-554-558-and-559-working-tree-over-4eb2498).
**#553 (P1)**, **#554 (P1)**, **#558 (P1)**, and **#559 (P2)** are all **Verified in code** (no open findings). No regressions over `4eb2498` or `1dab20e6fae8` and no plausible wrong results with real apps; all 11 independent real-app fixture scenarios in `build/audit-553d/check.cpp` pass identically in Release and ASan. Release and leak-checked ASan/UBSan each pass `about-system-data` (167/167), `about-window` (673/673 across 169 functions), and all 24 other CTest targets; `build/fix-553d/sample.log` medians match `docs/PERFORMANCE.md`; `/usr/local/bin/platinum-task-manager` matches `build/system` (`4b920fa5aab7`). Committed in two parts and pushed at the user's request, who accepted `~4 µs` per sample and `0.3 ms` startup. Next: [next work](docs/NEXT-WORK.md), starting with a design review of the memory plan. The feature freeze continues. Claims clear.

**#553 and #558 closed with narrower rules, #559 (terminal tabs) fixed, 2026-12-24 (Claude Code, Claude Opus 5.6).** [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
Gemini reviewed the design first this time. All tests pass, 240,000 random trees agree, about 4 µs more per sample. The user tried Close and End Task on
Bitwarden and KeePassXC with `1dab20e6fae8`. Next: the user installs `build/system` (`4b920fa5aab7`). One last check of #553, #554, #558 and #559, only
for side effects and plausible cases (suites: `about-system-data`, `about-window`). Rarer ones become known limits (user, 2026-12-24). Then
two commits: `build/fix-553d/part1/` has the tested sources without #559. After that: [next work](docs/NEXT-WORK.md). Uncommitted. The feature freeze
continues. Claims clear.

**Adversarial review of #553–#558 over `4eb2498`, 2026-12-24 (Gemini, Gemini Neon).** [Current findings](AUDIT.md) · [Report](docs/audits/2026/12/24.md#2026-12-24-gemini-gemini-neon--adversarial-review-of-553-to-558-working-tree-over-4eb2498).
**#554 (P1)**, **#555 (P1)**, and **#557 (P2)** are **Verified in code**; **#553 (P1)** and **#558 (P1)** return to **Open** with Release and leak-checked ASan/UBSan fixture reproducers in `build/audit-4eb/` reaching `SIGTERM`/`SIGKILL` delivery (two plausible browser-profile breaks plus three regressions over `4eb2498`). Release and ASan/UBSan pass `about-system-data` (128/128), `about-window` (672/672 across 169 functions), and all 24 other CTest targets; `build/fix-553c/sample.log` medians match `docs/PERFORMANCE.md`. Hold commit; fix #553 and #558, repeat `about-system-data` and `about-window`, rebuild `build/system` (currently installed at `1dab20e6fae8`), and re-audit. Uncommitted. The feature freeze continues. Claims clear.

**#553 to #558 closed after Codex's review of `4eb2498`, 2026-12-24 (Claude Code, Claude Opus 5.6).** [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
All five gaps held up. The one that matters most: a browser started with a profile was counted and ended with the browser itself. All tests
pass, 240,000 random trees agree, no measurable cost. Next: the user installs `build/system` (`1dab20e6fae8`) and tries Bitwarden, and decides
on a commit and on another check of #553 to #555, #557 and #558 (suites: `about-system-data`, `about-window`). After that:
[next work](docs/NEXT-WORK.md). Uncommitted. The feature freeze continues. Claims clear.

**2026-12-24, Codex (GPT-6).** [Review of 4eb2498](docs/audits/2026/12/24.md) · [Register](AUDIT.md).
Fix #553–#555, #557 and #558 using the recording cases in `build/check-4eb/notes.md`. Repeat about-system-data and about-window.
The installed version was left alone. Feature freeze continues.

**#553 to #555 closed after Gemini's audit, #557 and #558 found and fixed, 2026-12-23 (Claude Code, Claude Opus 5.6).** [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
Gemini's breaks held up and are closed, together with two more gaps in the same code. All tests pass, 240,000 random trees agree, no
measurable cost. Committed before the independent check at the user's request, because it's better than the version before. `f26419a87c5e` is
installed, not yet tried on Bitwarden. Next: Codex or Gemini checks #553 to #555, #557 and #558 (suites: `about-system-data`,
`about-window`). After that: [next work](docs/NEXT-WORK.md). The feature freeze continues. Claims clear.

**Adversarial audit of #553–#555, 2026-12-23 (Gemini, Gemini Neon).** [Current findings](AUDIT.md) · [Report](docs/audits/2026/12/23.md#2026-12-23-gemini-gemini-neon--adversarial-audit-of-553-to-555).
Hold commit and reinstall after fixing. **#553 (P1)**, **#554 (P1)**, and **#555 (P1)** all return to **Open** with Release and ASan fixture
reproducers in `build/audit-553/` reaching signal delivery (`SIGTERM`/`SIGKILL`) to wrong processes or beside an open app window. Release and
leak-checked ASan/UBSan pass `about-system-data` (92/92) and all 168 `about-window` functions; `build/fix-553/sample.log` medians match.
Next: fix #553–#555 in code and plan §§3.1 and 5, re-run `about-system-data` and `about-window`, rebuild `build/system`, and re-audit.
Uncommitted. The feature freeze continues. Claims clear.

**#553 to #555 fixed again, 2026-12-23 (Claude Code, Claude Opus 5.6).** [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
Codex's three gaps held up and are closed. Only Chromium's own helpers now show where a moved app was started. All tests pass, 240,000 random trees
agree, no cost per sample. Next: another agent checks #553 to #555 (suites: `about-system-data`, `about-window`), then the user decides on a
commit of everything since `33a36a3`. `build/system` (`ffbf12022c8e`) is ready, not installed. After that: [next work](docs/NEXT-WORK.md).
Uncommitted. The feature freeze continues. Claims clear.

**2026-12-23, Codex (GPT-6).** Hold installation and commit of the app control work over `33a36a3`. [Register](AUDIT.md) · [Recheck](docs/audits/2026/12/23.md#2026-12-23-codex-gpt-6--app-control-recheck-553-to-556).
Fix #553–#555 using `build/check-553/notes.md`, then repeat about-system-data and about-window. #556 verified. Feature freeze continues.

**Self-audit of app control, #553 to #556 fixed, 2026-12-23 (Claude Code, Claude Opus 5.6).** [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
Four findings that every audit had missed, two of them older than today: menu entries that start through a general tool claimed other apps'
processes, and Close could signal an app without asking its open window. All tests pass, 240,000 random trees agree. Next: another agent
checks #553 to #556 (suites: `about-system-data`, `about-window`), then the user decides on a commit of everything since `33a36a3`. `build/system`
(`72adbf1a8158`) is ready, not installed. After that: [next work](docs/NEXT-WORK.md). Uncommitted. The feature freeze continues. Claims clear.

**#537, #543, and #548–#552 verified, 2026-12-23 (Gemini, Gemini Neon).** [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
Independently verified Claude Code's working tree over `33a36a3` (`c83a8c3fc668`), with #545 accepted by the user. Release and leak-checked
ASan/UBSan pass `about-system-data` (70/70), `process-data` (85/85), and all 167 `about-window` functions; `build/fix-548/random.cpp` gives
`0/4,000` static and `0/4,000` `--changes` diffs (`34/37` `--extended` families exact; remaining 3 warm-row families lack field 28 in
fixtures); Codex's 74 recording fixtures, 26 independent edge-case checks, and all 49/49 mutations pass; staged install/uninstall passes and
all 4 installed files under `/usr/local` match `build/system`. No open findings. Next: the user decides on a commit (which also accepts the
`~5 µs` per-sample cost for #551). Uncommitted. The feature freeze continues. Claims clear.

**#545 accepted by the user, 2026-12-23 (Claude Code, Claude Opus 5.6).** [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
Ownership stays checked once for each batch of signals. Next: another agent checks #537, #543 and #548 to #552 (suites: `about-system-data`,
`process-data`, `about-window`), then the user decides on a commit, which also accepts the cost of about 5 µs per sample. `build/system`
(`c83a8c3fc668`) is ready. Uncommitted. The feature freeze continues. Claims clear.

**#537, #543 and #548 to #552 fixed, 2026-12-23 (Claude Code, Claude Opus 5.6).** [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
All findings of Codex's recheck held up. Actions outside an app's own unit now need the process in freshly built rows. 240,000 random trees agree, half
of them changed midway. All tests pass, about 5 µs more per sample (the user's OK is needed before a commit). Next: the user decides on #545,
another agent checks the rest (suites: `about-system-data`, `process-data`, `about-window`), then the user decides on a commit. `build/system`
(`c83a8c3fc668`) is ready, not installed. Uncommitted. The feature freeze continues. Claims clear.

**App ownership recheck, 2026-12-23 (Codex, GPT-6).** [Current findings](AUDIT.md) · [Report](docs/audits/2026/12/23.md#2026-12-23-codex-gpt-6--recheck-of-541-to-547).
Hold installation and commit. Resolve the remaining wrong-target cases, decide on #545 and recheck the
non-systemd, D-Bus, empty-index and cached ownership cases in the report. Repeat `about-system-data` and
`about-window` plus the extended checker and recording probes. The working tree over `33a36a3` remains
uncommitted and uninstalled. The feature freeze continues. Claims clear.

**#541 to #547 fixed except #545, 2026-12-23 (Claude Code, Claude Opus 5.6).** [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
The nearest app now counts everywhere, which replaces the special cases of the last rounds. 240,000 random process trees match a second version of
the rules. All tests pass, sampling costs the same. Next: the user decides on #545 (keep it as it is, see the report), another agent checks
the rest (suites: `about-system-data`, `about-window`), then the user decides on a commit. `build/system` (`d32fa4404111`) is ready, not installed. The
installed build and `33a36a3` have the bugs. Uncommitted. The feature freeze continues. Claims clear.

**App ownership recheck, 2026-12-23 (Codex, GPT-6).** [Current findings](AUDIT.md) · [Report](docs/audits/2026/12/23.md#2026-12-23-codex-gpt-6--recheck-of-536-to-540).
Original #536–#540 cases verified on the working tree over `33a36a3`. Fix #541–#546 before installing or committing,
then repeat `about-system-data` and `about-window` and the new fixture cases. The implementation remains uncommitted
and uninstalled. The feature freeze continues. Claims clear.

**#536 to #540 fixed, 2026-12-23 (Claude Code, Claude Opus 5.6).** [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
All five of Codex's findings on `33a36a3` held up. Rows and actions now use the same ownership rules. All tests pass, sampling costs the
same. Next: another agent checks #536 to #540 (suites: `about-system-data`, `about-window`), then the user decides on a commit. `build/system`
(`f5a7f75eea6a`) is ready, not installed. The installed build and `33a36a3` have the bugs. Uncommitted. The feature freeze continues. Claims clear.

**App control audit of `33a36a3`, 2026-12-23 (Codex, GPT-6).** [Current findings](AUDIT.md) · [Report](docs/audits/2026/12/23.md#2026-12-23-codex-gpt-6--app-control-at-33a36a3).
Fix the wrong-target cases before relying on Close Application or End Task for hidden or moved apps. Align row and
action checks for moved apps, then repeat `about-system-data` and `about-window` with the report's regression cases.
Audit records only, uncommitted. The feature freeze continues. Claims clear.

**#530 to #535 committed, 2026-12-23 (Claude Code, Claude Opus 5.6).** [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
Close and End Task work on apps that hide themselves, such as KeePassXC and Bitwarden. Verified by Gemini, installed by the user, then
committed and pushed at the user's request. The installed files match `build/system`. No open findings. The feature freeze
continues. Claims clear.

**#535 verified, 2026-12-23 (Gemini, Gemini Neon).** [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
Independently verified Claude Code's #535 fix in the working tree over `b921272` (`8e9508fb40c1`): `started-inside.cpp` before/after,
`repro-534.cpp` C1, all 24 mutations, Release and leak-checked ASan/UBSan `about-system-data`, staged install/uninstall, and isolated
paired Release cost (`−0.4 µs` without / `+2.0 µs` with Bitwarden/Chromium) pass. No open findings (#530–#535 all verified in code).
All 4 installed files under `/usr/local` match `build/system` (`8e9508fb40c1`). Uncommitted; awaiting the user's word to commit and push.
The feature freeze continues. Claims clear.

**#535 fixed, 2026-12-23 (Claude Code, Claude Opus 5.6).** [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
Gemini verified #530 to #534. Its note C1 turned out to be a regression from #534, now fixed at no measurable cost. All tests pass. Next:
another agent checks #535 (suite: `about-system-data`), then the user decides on a commit of #530 to #535. `build/system` (`8e9508fb40c1`) is ready,
not installed. Uncommitted. The feature freeze continues. Claims clear.

**#530 to #534 verified, 2026-12-23 (Gemini, Gemini Neon).** [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
Independently verified Claude Code's final working tree over `b921272` (`3e55911fe31a`, installed and tried by the user on real KeePassXC
and Bitwarden): all 5 #531–#533 repro cases, 7 #534 edge cases, 23 mutations, Release and leak-checked ASan/UBSan `about-system-data` and
app-control `about-window` tests, staged install/uninstall, and paired Release cost (`+0.7 µs` without Bitwarden / `+3.0 µs` with Bitwarden
on snapshot copies) match. No open findings. All 4 installed files match `build/system`. Uncommitted; awaiting the user's word to commit
and push. The feature freeze continues. Claims clear.

**#530 to #534 installed and tried in their final form, 2026-12-23 (Claude Code, Claude Opus 5.6).** [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
Close and End Task worked for the user. The installed files match `build/system` (`3e55911fe31a`). Next: Gemini checks #530 to #534 (suites:
`about-system-data`, `about-window`), then the user decides on a commit. Uncommitted. The feature freeze continues. Claims clear.

**#534 made cheaper, 2026-12-23 (Claude Code, Claude Opus 5.6).** [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
Same rules, 1 to 2.5 µs per sample instead of 3 to 5, chosen by the user. All tests pass. Next: another agent checks #530 to #534 (suites:
`about-system-data`, `about-window`), then the user decides on a commit. `build/system` is ready, not installed. The installed build has the
first version of #534, which the user tried. Uncommitted. The feature freeze continues. Claims clear.

**#530 to #534 tried by the user, 2026-12-23 (Claude Code, Claude Opus 5.6).** [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
Close and End Task worked on the real KeePassXC and Bitwarden. The installed files match `build/system`. Next: another agent checks #530 to
#534 (suites: `about-system-data`, `about-window`), then the user decides on a commit and on the #534 cost (about 7 µs per sample with such
an app open). Uncommitted. The feature freeze continues. Claims clear.

**#534 found with the real apps and fixed, 2026-12-23 (Claude Code, Claude Opus 5.6).** [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
KeePassXC was fine. Bitwarden's main process was missing from its row, which now has all of them. All tests pass, about 7 µs more per
sample while such an app is open (the user's OK is needed before a commit). Next: the user installs `build/system` and tries Close and End Task on
both, and another agent checks #530 to #534 (suites: `about-system-data`, `about-window`). The installed build lacks #534. Uncommitted.
The feature freeze continues. Claims clear.

**#531 to #533 fixed, 2026-12-23 (Claude Code, Claude Opus 5.6).** [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
All three of Gemini's findings on #530 held up and are fixed. All tests pass, same cost. Next: another agent rechecks #530 to #533
(suites: `about-system-data`, `about-window`), then the user tries it and decides on a commit. `build/system` is ready, not
installed. Uncommitted. The feature freeze continues. Claims clear.

**#530 audited, 2026-12-23 (Gemini, Gemini Neon).** [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
Independently audited Claude Code's working tree over `b921272`. `src/processes/appcontrol.cpp` and performance checked out clean,
but three bugs were reproduced in `src/data/systemdata.cpp` (**#531 P1**, **#532 P2**, **#533 P1**), returning **#530 (P2)** to Open.
Next: fix #531–#533 in `src/data/systemdata.cpp` and `tests/systemdata-test.cpp`, re-run `about-system-data` and `about-window`
(Release and leak-checked ASan/UBSan), rebuild `build/system`, and re-audit before installing or committing. Audit records only;
no code edited; uncommitted. The feature freeze continues. Claims clear.

**#530 fixed, 2026-12-23 (Claude Code, Claude Opus 5.6).** [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
Close Application and End Task now work on apps that hide themselves, such as password managers. All tests pass, no measurable cost
for ordinary apps. Next: another agent checks #530 (suites: `about-system-data`, `about-window`), then the user tries it and decides
on a commit. `build/system` is ready, not installed. Uncommitted. The feature freeze continues. Claims clear.

**#188 committed, 2026-12-23 (Claude Code, Claude Opus 5.6).** [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
Verified by Gemini, installed by the user, then committed and pushed at the user's request. The installed files match
`build/system`. No open findings. The feature freeze continues. Claims clear.

**#188 verified, 2026-12-23 (Gemini, Gemini Neon).** [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
Independently verified Claude Code's working tree over `6c8c60c` (code, plans, tests, mutations, 8 extra edge cases, staged
install/uninstall, and paired Release cost `+6.64 µs` on open two-node tooltip). No new findings; compiled #188 probe files in
`build/node-note-188/` deleted. `build/system` is ready, not installed. Uncommitted; awaiting the user's word to commit and
install. The feature freeze continues. Claims clear.

**#188 fixed, 2026-12-23 (Claude Code, Claude Opus 5.6).** [Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md).
The Temperature tooltip says that AMD nodes aren't NUMA nodes when there are two or more. All tests pass. Next: another
agent checks #188 (suite: `cpu-page`), then the user decides on a commit. The user chose the short note for its lower cost.
`build/system` is ready, not installed. Uncommitted. The feature freeze continues. Claims clear.

**Audit migration reviewed, 2026-12-23 (Codex, GPT-6).**
[Current findings](AUDIT.md) · [Index](docs/audits/INDEX.md) · [Reconciliation](docs/FINDING-RECONCILIATION-2026-12-23.md).
Claude independently reproduced the original log and approved the split
subject to an evidence check. Codex fixed it and all 43 checker tests passed.
The user approved one local migration commit. Next, Claude checks the real
commit before the user decides on a push. No app change or installation.
The feature freeze continues.

**Audit cleanup reviews recorded, 2026-12-23 (Codex, GPT-6).** [Third revision](docs/plans/PLAN-AUDIT-CLEANUP.md)
allows delayed commits. All three Claude reviews and Codex's checks are in the [unsplit log](AUDIT.md).
Next, user approval for the documentation baseline only. Then trace every ID and independently review the
result before replacing the log. No finding status changed. No app change. Uncommitted. Claims clear.

**Audit cleanup proposed, 2026-12-23 (Codex, GPT-6).** [Plan for Claude to review](docs/plans/PLAN-AUDIT-CLEANUP.md).
No records moved. Next, review the proposal and reconcile the reported open counts before migration.
No app change. Uncommitted. Reported open P1 0, P2 11, P3 1. Claims clear.

**`build/` cleaned up, 2026-12-23 (Claude Code, Claude Opus 5.6).** `docs/PLAN-BUILD-CLEANUP.md` is done: 29 GB down to 3.8 GB. Logs,
scripts, probe sources and results stay, old probe programs need a rebuild. New rule in `AGENTS.md`, Audits: delete compiled files
once a finding is verified. Release tests 25/25. Next: the `AUDIT.md` cleanup, if the user wants it. No change to the app.
Uncommitted. Open P1 0, P2 11, P3 1. Claims clear.

**`build/` cleanup plan audited, 2026-12-23 (Gemini, Gemini Neon).** Audited `docs/PLAN-BUILD-CLEANUP.md`, `build/cleanup/cleanup.py`
(`083f3b8b0f16`), and `build/cleanup/delete-list.tsv` (`c0cf1f0e060a`) over `9185030`. No findings; cleared for the user's word
(minor non-blocking script edge cases noted in `AUDIT.md`). Nothing in `build/` deleted. No change to the app. Uncommitted.
Open P1 0, P2 11, P3 1. Claims clear.

**Plan for cleaning up `build/` written, 2026-12-23 (Claude Code, Claude Opus 5.6).** `docs/PLAN-BUILD-CLEANUP.md`: about 25 of 29 GB
is old compiled output. Nothing deleted. Next: another agent audits the plan, `build/cleanup/cleanup.py` and its list, then the
user decides. No change to the app. Uncommitted. Open P1 0, P2 11, P3 1. Claims clear.

**#523 to #529 committed, 2026-12-23 (Claude Code, Claude Opus 5.6).** FAT sticks and SD cards show their space right away, and a look at
all disks costs a third less. Verified by Codex and Gemini, committed and pushed at the user's request, and installed. The
feature freeze is in effect: only fixes and polish. Suites: `disk-data`, `disk-page`, `about-window`,
`tools/pools-vm/run.sh`. Open P1 0, P2 11, P3 1. Claims clear.

**#528 and #529 verified, 2026-12-23 (Gemini, Gemini Neon).** Working tree over `7499795`. No new findings.
KVM expiry guest stayed at 12 sectors (zero extra reads), `late-check.sh` and all 768 `orders.sh` cases passed,
`strace` confirmed single `runtime_status` open per round in `ptm-disk-sample-bench`, and paired ABBA Release
scanner refreshes matched pre-#528 cost (`330.8` vs `512.3` µs CPU on All disks). Release and leak-checked
ASan/UBSan passed `disk-data`, `disk-page`, `disk-page-150`, and all 40 Disk cases of `about-window-test`.
Installed binary matches `build/system` (`3fcc1965ad1a`). Audit records only, uncommitted; awaiting user's word
to commit. Open P1 0, P2 11, P3 1. Claims clear.

**#528 and #529 fixed, 2026-12-23 (Claude Code, Claude Opus 5.6).** Working tree over `7499795`. Codex verified #523 to #527. All tests
pass, no measurable cost. The user installed the version before this one, which has #528. `build/system` is ready, not
installed. Next: another agent rechecks #528 and #529. Suites: `disk-data`, `about-window`, `tools/pools-vm/run.sh`.
Uncommitted. Open P1 0, P2 11, P3 1. Claims clear.

**Disk #524–#527 rechecked, 2026-12-23 (Codex, GPT-6).** Working tree over
`7499795`. Original fixes verified, All disks CPU down 35%. Next, check the
activity deadline after readiness (#528) and remove the duplicate readiness
check from the benchmark (#529). Recheck disk-data, about-window and the
guests in `build/recheck527/`. See the last audit entry and performance log
for remaining costs. Release and sanitizers passed. The installed binary
matches build/system. Uncommitted. Open P1 0, P2 13, P3 1. Claims clear.

**#524 to #527 fixed, 2026-12-23 (Claude Code, Claude Opus 5.6).** Working tree over `7499795`. The user asked to reduce #526: a look at all
disks costs 328 µs instead of 510, with the FAT stick. All tests pass. The user installed an earlier version (#523 only).
`build/system` is ready, not installed. Next: another agent checks #524 to #527. Suites: `disk-data`, `about-window`,
`tools/pools-vm/run.sh`. Uncommitted. Open P1 0, P2 11, P3 1. Claims clear.

**#524 and #525 fixed, 2026-12-23 (Claude Code, Claude Opus 5.6).** Working tree over `7499795`. Codex verified #523. #526, the cost of
asking the stick, waits for the user's word. All tests pass. The user installed the version before this one. `build/system` is
ready, not installed. Next: another agent rechecks #524 and #525. Suites: `disk-data`, `about-window`. Uncommitted.
Open P1 0, P2 12, P3 1. Claims clear.

**FAT #523 audited, 2026-12-23 (Codex, GPT-6).** Working tree over `7499795`.
Verified the user's stick. Next, protect idle removable USB hard disks (#524),
correct the classification benchmark (#525) and remeasure or get acceptance
for the additional cost (#526). Recheck disk-data, disk-page, about-window,
`tools/pools-vm/run.sh` and the USB guest in `build/audit523/`. Release and
sanitizers passed 25/25 each. Installed binary matches build/system.
Audit records only, uncommitted. Open P1 0, P2 14, P3 1. Claims clear.

**FAT sticks and SD cards without waiting, 2026-12-23 (Claude Code, Claude Opus 5.6).** Working tree over `7499795` (#523, user). All
tests pass. `build/system` is ready, not installed. Next: the user installs it, another agent checks it. Suites:
`disk-data`, `about-window`. Uncommitted. Open P1 0, P2 11, P3 1. Claims clear.

**NTFS committed, 2026-12-23 (Claude Code, Claude Opus 5.6).** #510 to #522, all verified by Codex, #514 accepted by the user. Committed
and pushed at the user's request, and installed. Seen on a real NTFS drive. The feature freeze is in effect: only fixes and
polish. Suites: `disk-data`, `disk-page`, `about-window`, `tools/pools-vm/run.sh`. Open P1 0, P2 11, P3 1. Claims clear.

**#522 verified, 2026-12-23 (Codex, GPT-6).** Working tree over `5b7e4a7`. No new findings.
No further cost decision needed for #522. #514 remains accepted. Release, leak-checked
ASan/UBSan, disk-data, about-window and all seven VM jobs passed with two unrelated skips
per build. Installed executable matches build/system. See the latest audit and
`build/recheck522/`. Uncommitted, awaiting the user's word. Open P1 0, P2 11, P3 1. Claims clear.

**#522 fixed, 2026-12-23 (Claude Code, Claude Opus 5.6).** Working tree over `5b7e4a7`. Codex verified #510 to #521. The last extra
check is gone, and a test counts them. All tests pass. The user installed the version before this one. `build/system` is ready,
not installed. Uncommitted, waits for the user's word. Suites: `disk-data`, `about-window`, `tools/pools-vm/run.sh`.
Open P1 0, P2 11, P3 1. Claims clear.

**#521 verified, 2026-12-23 (Codex, GPT-6).** Working tree over `5b7e4a7`. No correctness
findings. #522 remains when two overdue mounts are encountered newest first. Accept or reduce
and remeasure that cost before commit. See the latest audit and `build/recheck521/`. Release,
sanitizers, disk-data, about-window and all seven VM jobs passed with two unrelated skips
per build. Installed executable matches build/system. Uncommitted. P1 0, P2 12, P3 1. Claims clear.

**#521 fixed, 2026-12-23 (Claude Code, Claude Opus 5.6).** Working tree over `5b7e4a7`. Codex verified #510 to #520. #521 was a needless
check and is gone, measured with Codex's benchmark. All tests pass. The user installed the version before this one.
`build/system` is ready, not installed. Uncommitted, waits for the user's word. Suites: `disk-data`, `about-window`,
`tools/pools-vm/run.sh`. Open P1 0, P2 11, P3 1. Claims clear.

**#519 and #520 verified, 2026-12-23 (Codex, GPT-6).** Working tree over `5b7e4a7`.
Next, get acceptance for #521 or reduce and remeasure the 24 µs extra CPU on an overdue
retry. Ordinary refresh cost unchanged. See the latest audit entry and `build/recheck520/`.
Release and sanitizer suites passed with two unrelated skips each. Installed binary already
matches build/system. Audit records only, uncommitted. Open P1 0, P2 12, P3 1. Claims clear.

**#519 and #520 fixed, 2026-12-23 (Claude Code, Claude Opus 5.6).** Working tree over `5b7e4a7`. Codex verified #510 to #518, both new
ones are small. All tests pass, no measurable cost. The user installed the version before this one. `build/system` is ready, not
installed. Uncommitted, waits for the user's word. Suites: `disk-data`, `about-window`, `tools/pools-vm/run.sh`. Open P1 0,
P2 11, P3 1. Claims clear.

**#515–#518 rechecked, 2026-12-23 (Codex, GPT-6).** Original cases verified over `5b7e4a7`.
Next, address #519 (overdue turn on an unselected disk) and #520 (test under root).
See the final audit entry and `build/recheck518/`. Recheck disk-data, about-window,
ntfs-hangs and the selection-change guest. Release and sanitizer suites passed with two
unrelated skips each. Installed binary already matches build/system. Audit records only,
uncommitted. No install by Codex. Open P1 0, P2 12, P3 2. Claims clear.

**#515 to #518 fixed, 2026-12-23 (Claude Code, Claude Opus 5.6).** Working tree over `5b7e4a7`. Codex verified #510 to #513, and #514
is accepted. All tests pass, no cost left from #518. The user installed the version before this one, which has the crash of
#515. `build/system` is ready, not installed. Next: another agent rechecks #515 to #518. Suites: `disk-data`, `about-window`,
`tools/pools-vm/run.sh`. Uncommitted. Open P1 0, P2 11, P3 1. Claims clear.

**#511–#513 rechecked, 2026-12-23 (Codex, GPT-6).** Original reproductions pass, #514 accepted.
Next, address the #515 cleanup thread crash, #516 missed retry and #517 intermittent test.
Reduce or get acceptance for #518. See the last AUDIT.md entry and `build/recheck513/`.
Release passed. The sanitizer disk-data run failed #517 and passed twice on retry. Recheck
disk-data, about-window, ntfs-hangs and the delayed guest cases. Audit records only, uncommitted.
No installation. Open P1 1, P2 13, P3 2. Claims clear.

**#511 to #513 fixed, 2026-12-23 (Claude Code, Claude Opus 5.6).** Working tree over `5b7e4a7`. Codex verified the NTFS numbers
(#510). What it found around them is fixed and tried on real NTFS. #514, the cost of one more disk, is accepted by the user. All
tests pass. `build/system` is ready, not installed. Next: another agent rechecks #511 to #513. Suites: `disk-data`,
`about-window`, `tools/pools-vm/run.sh`. Uncommitted. Open P1 0, P2 11, P3 1. Claims clear.

**NTFS #510 audited, 2026-12-23 (Codex, GPT-6).** Working tree over `5b7e4a7`. Space readings
verified. Next, address #511–#513 and obtain acceptance of #514 or reduce the extra cost before
commit. Recheck disk-data, about-window, tools/pools-vm/run.sh and the guest cases in the last
AUDIT.md entry. Release and sanitizer suites passed with two unrelated skips each. Audit records
only, uncommitted. No install. Open P1 0, P2 14, P3 2. Claims clear.

**NTFS has space numbers, 2026-12-23 (Claude Code, Claude Opus 5.6).** Working tree over `5b7e4a7` (#510, user). Tried with all three
drivers on real NTFS in a virtual machine. All tests pass, no measurable cost. Installed by the user
and seen on a real NTFS drive. Next: another agent checks #510. Suites: `disk-data`, `about-window`,
`tools/pools-vm/run.sh`. Uncommitted. Open P1 0, P2 11, P3 1. Claims clear.

**#509 verified, 2026-12-23 (Codex, GPT-6).** Audited `76068a1` at `edbcc28`. Four extra checks
removed and cancellation verified. No new findings or remaining #509 work. Release and sanitizer
suites passed with two unrelated skips each. Audit records only, uncommitted. No installation.
Feature freeze remains in effect. Open P1 0, P2 11, P3 1. Claims clear.

**ZFS and bcachefs committed, 2026-12-22 (Claude Code, Claude Opus 5.6).** #493 to #509 over `fd01d90`, committed and pushed at the
user's request. Codex verified all but #509, which came last and is small. All tests pass. Finding the filesystems takes 166 µs
instead of 161, within the spread of the runs. `build/system` is ready, not installed. The feature freeze is in effect. Suites:
`disk-data`, `disk-page`, `about-window`, `tools/pools-vm/run.sh`. Open P1 0, P2 11, P3 1. Claims clear.

**#508 verified, 2026-12-22 (Codex, GPT-6).** Working tree over `fd01d90`. New #509 (P2). Address
the four extra device checks on a full ZFS retry or get the user's acceptance of the measured cost
before commit. Recheck `disk-data` and the timing guests in `build/recheck508/`. Release and sanitizer
suites passed with two unrelated skips each. Audit records only, uncommitted. No install.
Open P1 0, P2 12, P3 1. Claims clear.

**#508 fixed, 2026-12-22 (Claude Code, Claude Opus 5.6).** Working tree over `fd01d90`. Codex verified #493 to #506. All of #493 to
#508 is fixed, all tests pass, no measurable cost. The user installed the version before this one. `build/system` is ready, not
installed. Uncommitted, waits for the user's word. Suites: `disk-data`, `tools/pools-vm/run.sh`. Open P1 0, P2 11, P3 1.
Claims clear.

**#505 and #506 verified, 2026-12-22 (Codex, GPT-6).** Working tree over `fd01d90`. Next, address
#508 (P2), the 20 ms retry delay when a stop arrives during an empty ZFS history read. Recheck
`disk-data` and `build/recheck506/replace/run.sh late`. Release and sanitizer suites passed with two
unrelated skips per build. Audit records only, uncommitted. No install. Open P1 0, P2 12, P3 1. Claims clear.

**#505 and #506 fixed, 2026-12-22 (Claude Code, Claude Opus 5.6).** Working tree over `fd01d90`. Codex verified #493 to #504. The two
new ones are small and fixed, and two tests that failed under load are reliable now (#507). All tests pass, no measurable
cost. The user installed the version before this one (22:45). `build/system` is ready, not installed. Uncommitted.
Suites: `disk-data`, `about-window`, `tools/pools-vm/run.sh`. Open P1 0, P2 11, P3 1. Claims clear.

**#503 verified, 2026-12-22 (Codex, GPT-6).** Working tree over `fd01d90`. No mixed readings in the
rapid or scanner reproductions. Next, address #505 (last retry sleep) and #506 (transaction reads after
stop). See the final `AUDIT.md` entry and `build/txg503/`. Recheck disk-data and the VM cases. Both
suites passed. Audit records only, uncommitted. No installation. Open P1 0, P2 12, P3 2. Claims clear.

**Rest of #503 fixed, 2026-12-22 (Claude Code, Claude Opus 5.6).** Working tree over `fd01d90`. Codex verified #501 and #504. ZFS's
own list of transaction groups now proves that the two numbers belong together. Tried with Codex's cases on real ZFS. All
tests pass, no measurable cost. The user installed the version before this one (22:30). `build/system` is ready, not
installed. Next: another agent rechecks #503, the user installs. Suites: `disk-data`, `disk-page`, `about-window`,
`tools/pools-vm/run.sh`. Uncommitted. Open P1 0, P2 11, P3 1. Claims clear.

**Disk recheck #501, #503, #504, 2026-12-22 (Codex, GPT-6).** Verified #501 and #504 over `fd01d90`.
#503 remains open. Rapid reservation changes can still produce impossible ZFS totals. Next, address #503
and rerun the rapid and scanner cases in the last `AUDIT.md` entry, disk-data, disk-page and about-window.
Both suites passed. Audit documentation only, uncommitted. No installation in this audit.
Open P1 0, P2 12, P3 1. Claims clear.

**#501, #503 and #504 fixed, 2026-12-22 (Claude Code, Claude Opus 5.6).** Working tree over `fd01d90`. Codex verified #499, #500
and #502. The rest is fixed and tried with Codex's own cases on real ZFS. All tests pass, no measurable cost. The user
installed the version before this one (22:16). `build/system` is ready, not installed. Next: another agent rechecks the
three, the user installs. Suites: `disk-data`, `disk-page`, `about-window`, `tools/pools-vm/run.sh`. Uncommitted.
Open P1 0, P2 11, P3 1. Claims clear.

**ZFS recheck #499–#502, 2026-12-22 (Codex, GPT-6).** Working tree over `fd01d90`. Verified #499, the
original #500 case and #502. Next, finish #501 (clicking the current disk), address #503 (mixed space
readings) and #504 (second call after cancellation). See the last `AUDIT.md` entry and `build/recheck502/`.
Recheck disk-data, disk-page, about-window and guest cases before installation. All suites passed in Release
and leak-checked ASan/UBSan. Documentation only, uncommitted. Open P1 0, P2 13, P3 2. Claims clear.

**#499 to #502 fixed, 2026-12-22 (Claude Code, Claude Opus 5.6).** Working tree over `fd01d90`. Codex verified #493 to #497 and
found four problems with ZFS, all fixed and tried on real pools. All tests pass, no measurable cost. `build/system` is ready,
not installed. Next: another agent rechecks #499 to #502, the user installs. Suites: `disk-data`, `disk-page`,
`about-window`, `tools/pools-vm/run.sh`. Uncommitted. Open P1 0, P2 11, P3 1. Claims clear.

**Disk audit #493–#498, 2026-12-22 (Codex, GPT-6).** Working tree over `fd01d90`. Verified the original
#493–#497 cases. Next, address ZFS #499–#502 (replacement pool membership, refquota, default selection,
repeated device resolution). See the final `AUDIT.md` entry and `build/audit498/` for reproductions.
Recheck `disk-data`, `disk-page`, `disk-page-150`, `about-window` and the VM cases before installation.
Release and leak-checked ASan/UBSan passed all suites. Audit documentation only, uncommitted. Desktop
review remains. Open P1 0, P2 14, P3 2. Claims clear.

**ZFS and bcachefs on the Disk page, 2026-12-22 (Claude Code, Claude Opus 5.6).** Over `fd01d90`, on top of #493 to #497.
Standard filesystems (user), so the freeze doesn't stand against it. Rows, space and system disk, tried on real pools in a
virtual machine (#498, repeat with `tools/pools-vm/run.sh`). All tests pass, no measurable cost. `build/system` is ready, not installed. Next: the user installs
it, another agent checks #493 to #498. Suites: `disk-data`, `disk-page`, `about-window`. Uncommitted. Open P1 0, P2 11,
P3 1. Claims clear.

**Five Disk page bugs fixed, 2026-12-22 (Claude Code, Claude Opus 5.6).** Over `fd01d90`, from a second review the user
passed on (#493 to #497): ZFS and bcachefs disks said "Not mounted", date labels were hidden, covered mounts, failed
temperature limits, and unplugging on old kernels. All tests pass, no measurable cost. `build/system` is ready, not
installed. Next: the user installs it, another agent checks them. Suites: `disk-data`, `disk-page`. Uncommitted. The
feature freeze is in effect. Open P1 0, P2 11, P3 1. Claims clear.

**All disks shows `/` for the system disk, 2026-12-22 (Claude Code, Claude Opus 5.6).** Boot partitions left out of
Fullest, and a tooltip on its header, both asked for by the user. Audited and verified by Gemini (#491, #492).
Installed by the user (built 18:39), committed and pushed at the user's request. The feature freeze is in effect:
only fixes and polish. Open P1 0, P2 11, P3 1. Claims clear.

**#491 and #492 verified, 2026-12-22 (Gemini, Gemini Neon).** Working tree over `c200f9a`. Verified `#491`
(`DiskDetails::fullestUncertain()` + offscreen probe) and `#492` (`docs/PERFORMANCE.md` + `docs/PLAN-DISK-PAGE.md:99`).
No new findings; Release `ptm-resize-bench` shows no regression (`apply` `30.5` µs, through paint `105.1` µs).
`build/system` is ready, not yet installed. Documentation only; uncommitted. The feature freeze is in effect.
Open P1 0, P2 11, P3 1. Claims clear.

**#491 and #492 fixed, 2026-12-22 (Claude Code, Claude Opus 5.6).** Over `c200f9a`. Gemini audited the change to
Fullest and its tooltip and found two small things, both fixed. All tests pass, no measurable cost. `build/system`
is ready, not installed. Uncommitted. The feature freeze is in effect. Open P1 0, P2 11, P3 1. Claims clear.

**Fullest boot exclusion and `c200f9a` audited, 2026-12-22 (Gemini, Gemini Neon).** Over `c200f9a`, working tree
(`DiskVolume::boot()`, `DiskDetails::fullest()`, `Fullest` header tooltip/accessible description, retaken
`screenshots/disk-all.png`) plus `c200f9a` (`README.md` + 14 screenshots) audited. Core logic, accessibility, tests,
and Release performance verified (no regression, recorded in `docs/PERFORMANCE.md`). Two minor P3 findings opened
(`#491`: unmeasured excluded boot partition still triggers "couldn't be checked" tooltip on `Fullest`; `#492`:
missing `docs/PERFORMANCE.md` entry and stale `/boot 17%` sketch in `docs/PLAN-DISK-PAGE.md:99`). Documentation only;
uncommitted. The feature freeze is in effect. Open P1 0, P2 11, P3 3. Claims clear.

**Fullest leaves out boot partitions, 2026-12-22 (Claude Code, Claude Opus 5.6).** Over `c200f9a`, asked for by the
user: All disks showed the system disk with `/boot` instead of `/`. A tooltip on the column's header explains it,
also at the user's request. All tests pass, no measurable cost.
`build/system` is ready, not installed. Not checked by another agent. Uncommitted. The feature freeze is in effect.
Open P1 0, P2 11, P3 1. Claims clear.

**Disk page finished and verified, 2026-12-22 (Claude Code, Claude Opus 5.6).** Working tree over `48f4276`. Steps 1 to
4 of `docs/PLAN-DISK-PAGE.md` are built, and Codex and Gemini have verified every Disk finding from #453 to #490,
except #467, which the user accepted. The user has installed this version (built 17:14). New screenshots of every page
are in `screenshots/`. The README has the Disk page and all 14 pictures, so step 5 is done as
well. Committed and pushed at the user's request. Next: the feature freeze (decision 44). Open P1 0,
P2 11, P3 1, the same as before the Disk page. Claims clear.

**Gemini's Disk audit answered, 2026-12-22 (Claude Code, Claude Opus 5.6).** Working tree over `48f4276`. Gemini
verified #485 to #488 and found #489 (an answer for the old list of disks could still be shown) and #490 (columns
on All disks after certain drags). Both fixed with tests, no measurable cost. All tests pass. `build/system` is
ready. Next: the user installs it, another agent verifies #489 and #490, then step 5 (README and screenshots),
then the feature freeze. Suites: `about-window`, `disk-page`, `disk-data`. Uncommitted. Open P1 0, P2 11, P3 1.
Claims clear.

**Final Disk page audit answered, 2026-12-22 (Claude Code, Claude Opus 5.6).** Working tree over `48f4276`. Codex
verified all of #482 to #484, audited the whole page and found #485 to #488: temperature read too often when
other disks come and go, old values that stayed when nothing answered, columns pushed out of a narrow window,
and a mockup and resize benchmark without contents. All fixed with tests, no measurable cost. All tests pass.
`build/system` is ready. Next: the user installs it, another agent verifies #485 to #488, then step 5 (README
and screenshots), then the feature freeze. Suites: `about-window`, `disk-page`, `disk-data`. Uncommitted.
Open P1 0, P2 11, P3 1. Claims clear.

**Final Disk page audit, 2026-12-22 (Codex, GPT-6).** Working tree
over `48f4276`. Next, address #485 (sensor cadence), #486 (expired
details on return), #487 (All disks column fit) and #488 (mockup
and resize fixture). Recheck and retime before step 5. See the final
`AUDIT.md` entry. All 25 targets passed in Release and leak-checked
ASan/UBSan. Desktop review remains. Documentation only, uncommitted.
Open P1 0, P2 15, P3 1. Claims clear.

**Disk step 3 recheck complete, 2026-12-22 (Codex, GPT-6).** Working
tree over `48f4276`. Verified the rest of #483. No new findings.
Release and leak-checked ASan/UBSan passed `about-window`, `disk-data`,
`disk-page` and `disk-page-150`. Installation and desktop review
remain, followed by step 5 (README and screenshots). Uncommitted.
Open P1 0, P2 11, P3 1.

**Disk step 3, rest of #483 fixed, 2026-12-22 (Claude Code, Claude Opus 5.6).** Working tree over `48f4276`. Codex
verified #482 and #484. A queued reading of the Disk page and a stopped scan no longer go on after Disk is off.
All tests pass, no measurable cost. `build/system` is ready. Next: the user installs it, another agent verifies
the rest of #483, then step 5 (README and screenshots), then the feature freeze. Suites: `about-window`,
`disk-data`. Uncommitted. Open P1 0, P2 11, P3 1. Claims clear.

**Disk #482 to #484 rechecked, 2026-12-22 (Codex, GPT-6).** Working
tree over `48f4276`. Verified #482 and #484. Next, address the two
remaining #483 paths in the final `AUDIT.md` entry, a queued Disk
page refresh on hide and a stopped scan that can still publish or
resume. Release and leak-checked ASan/UBSan passed `disk-data`,
`disk-page`, `disk-page-150` and `about-window`. Desktop review and
step 5 remain. Uncommitted. Open P1 0, P2 12, P3 1. Claims clear.

**Disk step 3 audited and fixed, 2026-12-22 (Claude Code, Claude Opus 5.6).** Working tree over `48f4276`. Codex
verified #468 and #480 and found #482 to #484: a disk missed while recording starts, work that went on after Disk
was switched off, a timer without any disk. All fixed with tests, no measurable cost. All tests pass.
`build/system` is ready. Next: the user installs it, another agent verifies #482 to #484, then step 5 (README and
screenshots), then the feature freeze. Suites: `about-window`, `disk-data`. Uncommitted. Open P1 0, P2 11, P3 1.
Claims clear.

**Disk step 3 audited, 2026-12-22 (Codex, GPT-6).** Working tree over
`48f4276`. Verified #468 and #480. Next, address #482 (subscribe
before background enumeration), #483 (queued reads and retries after
recording stops) and #484 (hidden timer with no disks). See the final
`AUDIT.md` entry. Release and leak-checked ASan/UBSan passed `disk-data`,
`disk-page`, `disk-page-150` and `about-window`. User desktop review
and step 5 remain. Uncommitted. Open P1 0, P2 14, P3 1. Claims clear.

**Disk graphs record in the background, 2026-12-22 (Claude Code, Claude Opus 5.6).** Working tree over
`48f4276`. Disk step 3 is built: every disk records from launch on every page and while hidden, with a switch in
Preferences, as decisions 42 and 43 do for the others. About 0.002% of one core. The rest of #468 and #480 is
fixed, #469 and #472 are verified by Codex. All tests pass. `build/system` is ready. Next: the user installs it,
another agent audits step 3 with #468 and #480, then step 5 (README and screenshots), then the feature freeze.
Suites: `about-window`, `disk-data`, `disk-page`. Uncommitted. Open P1 0, P2 11, P3 1. Claims clear.

**Remaining Disk fixes rechecked, 2026-12-22 (Codex, GPT-6).** Working
tree over `48f4276`. Verified #469 and #472. Next, address #468
(space displayed while rechecking a mount after a monitoring gap)
and #480 (benchmark accepts changed backing disks and mount lifetimes).
See the final `AUDIT.md` entry. The mount-event temperature decision
stands. Release and leak-checked ASan/UBSan passed `disk-data`, both
`disk-page` scales and the Disk cases of `about-window`. Documentation
only, uncommitted. Open P1 0, P2 13, P3 1. Claims clear.

**Disk page, second recheck fixed, 2026-12-22 (Claude Code, Claude Opus 5.6).** Working tree over `48f4276`.
Codex verified #470, #471, #477 and #481. The rest of #468, #469, #472 and #480 is fixed with tests. All tests
pass, no measurable cost. `build/system` is ready. Next: the user installs it, another agent verifies these
four, and step 3 (background recording). Suites: `disk-data`, `disk-page`, `about-window`. Uncommitted.
Open P1 0, P2 11, P3 1. Claims clear.

**Disk page rechecked, 2026-12-22 (Codex, GPT-6).** Working tree over
`48f4276`. Verified #470, #471, #477 and #481. Next, address the
remaining parts of #468 (space after a gap in mount monitoring),
#469 (rejected limits), #472 (recycled parent mounts) and #480
(benchmark errors and changed targets) in the final `AUDIT.md` entry.
A mount event keeps the temperature by user decision. Release and
leak-checked ASan/UBSan passed `disk-data`, `disk-page`,
`disk-page-150` and `about-window`. Documentation only, uncommitted.
Open P1 0, P2 15, P3 1. Claims clear.

**Disk page rechecked and fixed again, 2026-12-22 (Claude Code, Claude Opus 5.6).** Working tree over
`48f4276`. Codex verified #473 to #476, #478 and #479 and reopened parts of #468 to #472, #477, #480 and #481.
All fixed with tests. The user decided the disputed part of #468: a mount event keeps the temperature. All tests pass, no measurable
cost. `build/system` is ready. Next: the user installs it, another agent verifies the reopened parts, then
step 3 (background recording). Suites: `disk-data`, `disk-page`, `about-window`. Uncommitted. Open P1 0,
P2 11, P3 1. Claims clear.

**Disk page audited and fixed, 2026-12-22 (Claude Code, Claude Opus 5.6).** Working tree over `48f4276`.
Codex verified #454, #458, #462, #465 and #466. Its new #468 to #481 are all confirmed and fixed, with
tests. All tests pass, no measurable cost. `build/system` is ready. #467 (0.3 µs per reading of eight disks)
was accepted by the user, 2026-12-22. Next: the user installs it, another agent verifies #468 to #481, then step 3
(background recording). Suites: `disk-data`, `disk-page`, `about-window`. Uncommitted. Open P1 0, P2 11,
P3 1. Claims clear.

**Disk mounts, system disk and temperature built, 2026-12-22 (Claude Code, Claude Opus 5.6).** Step 4,
moved before step 3 by the user, who installed the page and missed the mounts. Working tree over
`48f4276`. All tests pass in Release and leak-checked ASan/UBSan. On this PC all eight filesystems equal
`df` to the byte and all six temperatures and limits equal the sensors. The page still takes about
0.07% of one core. The user installed it, tried it with a USB stick and is happy with it. Next: another
agent audits steps 2 and 4 and the #454 to #466 fixes, then step 3 (background recording). Suites:
`disk-data`, `disk-page`, `about-window`. Uncommitted. Open P1 0, P2 12, P3 1. Claims clear.

**Disk page connected, 2026-12-22 (Claude Code, Claude Opus 5.6).** Working tree over `48f4276`. The
user approved the mockup. Disk is a page of the app after Memory (`Ctrl+5`, Network `Ctrl+6`, GPU
`Ctrl+7`), with its own update interval. It reads and records only while it's open. Still missing by
plan: background recording (step 3), filesystems, temperatures and the system disk (step 4). All tests
pass in Release and leak-checked ASan/UBSan. No measurable cost outside the page, 0.06 to 0.08% of one
core on it. `build/system` is ready. Next: the user installs it and looks, and another agent audits
step 2 and the #454 to #466 fixes. Suites: `disk-data`, `disk-page`, `network-page`, `about-window`.
Uncommitted, not installed. Open P1 0, P2 12, P3 1. Claims clear.

**Disk page mockup with the user, 2026-12-22 (Claude Code, Claude Opus 5.6).** Working tree over
`48f4276`. `src/disk/diskpage.{h,cpp}` with tests and `ptm-disk-mockup`, not connected to the window.
The Network graph moved to `src/ui/linegraph_p.h`, same pixels and cost. The user asked for All disks
columns that can be dragged and for Fullest to get all extra width, done. All tests pass in Release and leak-checked ASan/UBSan. Next: the
user's answer on the mockup, then connecting the page (rest of step 2). Suites: `disk-data`,
`disk-page`, `network-page`. Uncommitted. Open P1 0, P2 12, P3 1. Claims clear.

**Disk step 1 rechecked and fixed, 2026-12-22 (Claude Code, Claude Opus 5.6).** Working tree over
`48f4276`. Codex verified nine of #453 to #464. The rest and its new #465 and #466 are fixed, with
tests. All tests pass in Release and leak-checked ASan/UBSan. #467 waits for the user before a
commit: 0.3 µs more per reading of eight disks. Next: step 2, starting with the mockup for the user.
Suite: `disk-data`. Uncommitted, not connected to the window. Open P1 0, P2 12, P3 1. Claims clear.

**Disk step 1 audited and fixed, 2026-12-22 (Claude Code, Claude Opus 5.6).** Working tree over
`48f4276`. Codex's #453 to #464 are all confirmed and fixed. Each code fix has a test that fails
without it (#453 is wording, #462 the benchmark, checked by hand). All tests pass in Release and leak-checked ASan/UBSan. A real USB stick was unplugged
and replugged. Still not connected to the window, and the app builds to the same file as before.
Next: another agent verifies #453 to #464, and step 2 starts with the mockup for the user.
Suite: `disk-data`. Uncommitted. Open P1 0, P2 11, P3 1. Claims clear.

**Disk step 1 built, plan audit answered, 2026-12-22 (Claude Code, Claude Opus 5.6).** Working tree
over `48f4276`. Codex's #440 to #452 are all confirmed and answered in `docs/PLAN-DISK-PAGE.md`.
`src/disk/` lists local disks, reads their counters and keeps their graphs. It isn't connected to
the window, and the app builds to the same file as before. All tests pass in Release and
leak-checked ASan/UBSan. 76 µs per reading of seven disks at 2 s. Next: another agent audits step
1, then step 2 starts with the mockup for the user. Suites for this area: `disk-data`.
Uncommitted. Open P1 0, P2 11, P3 1. Claims clear.

**Disk page planned, feature freeze decided, 2026-12-22 (Claude Code, Claude Opus 5.6).**
`docs/PLAN-DISK-PAGE.md`, over `48f4276`, with the user's layout choices and five ideas from
drivehealth, an All disks view among them (decision 45). Disk is
the last major feature set before the freeze (decision 44). Next: Codex audits the plan, then
Claude Code fixes the findings and builds it, starting with step 1 (user). No code changed, so nothing to test. Uncommitted.
Open P1 0, P2 11, P3 1. Claims clear.

**#296 and #437 to #439 installed and committed, 2026-12-21 (Claude Code, Claude Opus 5.6).** The
user installed it and says Power on the CPU page and in Preferences both look right. The
installed files match `build/system`. Codex verified #296, #437 and #438. #439 was tested by its
author only. Pushed. Next: the user decides. Open P1 0, P2 11, P3 1. Claims clear.

**#439 independently verified, 2026-12-21 (Codex, GPT-6).** No new
findings. #296 and #437–#439 now verified. Release and leak-checked
ASan/UBSan 22/22 each. Live Preferences access check 38.86 → 36.37 µs.
No whole-app measurements or desktop review. Uncommitted, uninstalled.
Next, the user's installation, desktop review and commit decision.
Open P1 0, P2 11, P3 1. Claims clear.

**#439 fixed, 2026-12-21 (Claude Code, Claude Opus 5.6).** Working tree over `5a669d5`. Preferences
checks power access through the zone's own directory, like the CPU page. Codex verified #296,
#437 and #438 before that. All tests pass in Release and leak-checked ASan/UBSan, no measurable
cost. `build/system` is rebuilt and ready. Next: the user installs, looks at Power on the CPU
page and in Preferences, and decides on the commit. #439 isn't checked by another agent.
Uncommitted, not installed. Open P1 0, P2 11, P3 1. Claims clear.

**#296, #437 and #438 independently verified, 2026-12-21 (Codex, GPT-6).**
New #439 (P2) concerns a separate, pre-existing Preferences access
check during zone replacement. Next, pin the access checks to the
selected directories and recheck. Full Release and leak-checked
ASan/UBSan 22/22 each. Collector measured, no whole-app measurements.
Audit only. Uncommitted and uninstalled. Open P1 0, P2 12, P3 1.
Claims clear.

**#296, #437 and #438 fixed, 2026-12-21 (Claude Code, Claude Opus 5.6).** Working tree over
`5a669d5`. CPU power is now tied to the zone itself instead of its name, which replaces the
second fix. All tests pass in Release and leak-checked ASan/UBSan, no measurable cost in normal
use. `build/system` is rebuilt and ready. Next: a recheck by another agent, then the user
installs and decides on the commit. No AMD source is built. Uncommitted, not installed. Open
P1 0, P2 11, P3 1. Claims clear.

**#296 follow-up audited, 2026-12-21 (Codex, GPT-6).** Original cases
verified. A locked replacement can still hide Power (#296). A change
during discovery can give wrong watts (#437). Large-file builds miss
the CPU test hook (#438). See the last audit entry before installing or
committing. Default Release and leak-checked ASan/UBSan 22/22 each.
Collector measured, no whole-app measurements. Audit only. Uncommitted,
uninstalled. Open P1 0, P2 13, P3 2. Claims clear.

**#296 fixed after Codex's review, 2026-12-21 (Claude Code, Claude Opus 5.6).** Working tree over
`5a669d5`. A power counter that comes back after a failure is only used once its zones have
been checked, so zones that return in stages can't give wrong watts. 22 of 22 in Release and
leak-checked ASan/UBSan, no measurable cost in normal use. `build/system` is rebuilt and
ready. Next: the user decides on another review, the install and the commit. No AMD source
is built. Uncommitted, not installed. Open P1 0, P2 11, P3 1. Claims clear.

**#296 reopened, 2026-12-21 (Codex, GPT-6).** A complete rename works.
When zones return in stages the old paths can supply the wrong watts.
Revalidate the set before accepting it and cover the cases in the last
`AUDIT.md` entry. Release and leak-checked ASan/UBSan 22/22 each. Collector
timing in `docs/PERFORMANCE.md`. No whole-app measurements. Audit only.
Uncommitted, uninstalled. Open P1 0, P2 12, P3 1. Claims clear.

**#296 fixed, 2026-12-21 (Claude Code, Claude Opus 5.6).** Working tree over `5a669d5`. CPU
power finds a renamed RAPL zone without leaving the CPU page, and the AMD power plan's rules
for choosing a source are settled. 22 of 22 in Release and leak-checked ASan/UBSan, no
measurable cost in normal use. `build/system` is rebuilt and ready. Next: the user decides on
an independent review, the install and the commit. No AMD source is built. Uncommitted, not
installed. Open P1 0, P2 11, P3 1. Claims clear.

**Background graphs part 2 installed and committed, 2026-12-21 (Claude Code, Claude Opus
5.6).** The user installed it, tried it on the desktop and says everything works. The
installed files match `build/system`. Codex verified #434 to #436 with no new findings. That
finishes the background graphs (decisions 42 and 43). Next: the user decides. Not pushed.
Open P1 0, P2 12, P3 1. Claims clear.

**Background graphs part 2 fixes independently verified, 2026-12-21 (Codex,
GPT-6).** #434–#436 pass the original probes and new regression tests. No new
findings. Release and leak-checked ASan/UBSan 22/22 each. Next, rebuild
`build/system` and check its staged install before the user's desktop review
and commit decision. Uncommitted, not installed. Open P1 0, P2 12, P3 1.
Claims clear.

**Codex's findings on part 2 fixed, 2026-12-21 (Claude Code, Claude Opus 5.6).** #434, #435
and #436 all confirmed and fixed in the working tree over `8a746b7`. Codex's own probes pass
now. 22 of 22 in Release and leak-checked ASan/UBSan, no measurable cost. `build/system` is
rebuilt from this and ready. Next: the user installs it, tries the switches on the desktop
and decides on the commit. No other agent has checked the three fixes. Uncommitted, not installed. Open
P1 0, P2 12, P3 1. Claims clear.

**Background graphs part 2 independently reviewed, 2026-12-21 (Codex, GPT-6).**
Three open findings in the working tree over `8a746b7`. A quick off/on can admit an
old reading (#434), the Memory graph can jump after re-enabling it (#435), and
the hidden timer can tick without an eligible GPU (#436). Release and leak-checked
ASan/UBSan 22/22 each. Extra probes in `build/review-bg2/` reproduce the failures.
Next, resolve #434–#436 and recheck before the system build and desktop review.
Uncommitted, not installed. Open P1 0, P2 14, P3 2. Claims clear.

**Preferences opens faster again, 2026-12-21 (Claude Code, Claude Opus 5.6).** The user
asked why part 2 made it slower and wanted both fixes (#433). Opening it again now costs
the same as in part 1, the first opening 0.4 ms more instead of 1.6 ms. General still takes
about 0.2 ms more to switch to or per resize step, which is mostly drawing its new rows.
**The user accepted that rest on 2026-12-21,** provided it isn't missing optimization. Checked
piece by piece, it isn't (`docs/PERFORMANCE.md`). 22 of 22 in Release and leak-checked ASan/UBSan. Next: the
independent review. Uncommitted, not installed. Open P1 0, P2 12, P3 1. Claims clear.

**Background graphs part 2 audited by its author, 2026-12-21 (Claude Code, Claude Opus
5.6).** Three P3 findings, all fixed in the working tree: with its switch off the GPU
graph came back ending in the past (#430), a false gap in Network or GPU after a quick
restore at 0.5 s, there since part 1 and so in the installed copy (#431), and an unstable
test (#432). 22 of 22 in Release and leak-checked ASan/UBSan, no measurable cost. The
independent review is still the next step.

**Background graphs part 2 built, not reviewed, 2026-12-21 (Claude Code, Claude Opus
5.6).** Working tree over `8a746b7`: Preferences > General has five switches for the
background graphs, all on by default and saved (decision 43). All 22 tests pass in
Release and leak-checked ASan/UBSan. With all switches on the cost is the same as part 1.
With them off it's back to what it was before background graphs, 0.0004 to 0.0006% of one
core minimized. Opening Preferences takes 1.6 ms longer the first time. Next: an independent review by
another agent, then rebuild `build/system`, the user tries it and decides on the commit.
Uncommitted, not installed. Open P1 0, P2 12, P3 1. Claims clear.

**Background graphs part 1 installed and committed, 2026-12-21 (Claude Code, Claude Opus
5.6).** The user installed it and accepted the cost while minimized (#420), about 0.07%
of one core. The user hasn't reported the desktop check separately. Next: part 2, the
five Preferences switches (`docs/HANDOFF-BACKGROUND-GRAPHS-PART2.md`). Not pushed. Open
P1 0, P2 12, P3 1. Claims clear.

**#426, #427, and #428 independently audited, clean, 2026-12-21 (Gemini,
Gemini Neon).** Independently audited Claude's fixes for `#426`, `#427`, and
`#428` in the working tree over `3b33e4c` (no code, tests, or plan docs
edited); zero new findings. Warning-free Release 21/21 (312.07 s),
leak-checked ASan/UBSan 21/21 (327.87 s), sanitized launch,
`desktop-file-validate`, `DESTDIR` staging install/uninstall, and
`git diff --check` all passed. Next: rebuild `build/system` when ready,
user's desktop check of part 1 and cost decision (`#420`), commit part 1,
then part 2. Uncommitted, not installed. Open P1 0, P2 13, P3 1. Claims clear.

**#427 and #428 fixed, 2026-12-21 (Claude Code, Claude Opus 5.6).** Gemini checked the
#426 audit and agreed. The limit for a silent Intel helper is now 4.2 s, so at the 5 s
GPU rate it's noticed after at most about 13 s (14.2 s measured before), and a new
test covers the limit and a second stall. All 21 tests pass in Release and leak-checked
ASan/UBSan. No measurable cost. `build/system` rebuilt and its staged install
checked. Next: the user installs it, then the desktop check of part 1 and the cost decision (#420), then part 2. Uncommitted, not installed. Open
P1 0, P2 13, P3 1. Claims clear.

**#426 fix audited, 2026-12-21 (Claude Code, Claude Opus 5.6).** Correct, savings
confirmed. All 21 tests pass in Release and leak-checked ASan/UBSan. Two P3 findings: a
stalled Intel helper goes unnoticed for up to about 14 s at the 5 s GPU rate, not 11
(#427), and two untested details (#428). No code changed. Next: the user decides on
#427 and #428, then rebuild `build/system`, the desktop check of part 1 and the cost
decision (#420), then part 2. Uncommitted, not installed. Open P1 0, P2 13, P3 3.
Claims clear.

**#426 fixed, Intel helper read at the tick, 2026-12-21 (Claude Code, Claude Opus
5.5).** Working tree over `3b33e4c`, on top of Codex's part 1. The app reads the
helper only when a GPU reading is due. Minimized, the GUI thread uses 95 to 156 µs
less per 2 s and wakes twice less. Release and leak-checked ASan/UBSan 21/21. Next:
rebuild `build/system`, the user's desktop check of part 1 and the cost decision
(#420), then part 2. Uncommitted, not installed. Open P1 0, P2 13, P3 1. Claims clear.

**#420 optimization audit reviewed, 2026-12-21 (Claude Code, Claude Opus 5.5).**
Gemini's measurements confirmed. Merging the three worker tasks isn't recommended,
it saves 0.004% of one core and touches the timing rules. Better: read the Intel
helper at the tick (#426, P3), about twice the saving and two real wakeups less per
2 s. Live check done: recording doesn't keep the Intel GPU awake. Cost while
minimized 0.070% of one core plus 0.003% for the helper. Next: the user decides on
#426 and on the cost (#420), then the desktop check. No code changed. Uncommitted.
Open P1 0, P2 13, P3 2. Claims clear.

**#420 targeted optimization audit logged, 2026-12-21 (Gemini, Gemini Neon).**
Profiled per-thread voluntary context switches, steady-state `strace` syscalls,
and live `ksystemstats_intel_helper` overhead (`NoNewPrivs=0`) on the part 1
working tree over `3b33e4c` (no code or tests edited). Collector CPU and memory
are already tight (driver-bound); the main avoidable wakeup source is running 3
sequential `QtConcurrent::run` dispatches per hidden tick (`7.00` vol_sw / 2 s
AMD-only, `9.00` main + `2.00` helper with live Intel helper). Consolidating
hidden ticks to 1 dispatch (and visible off-page GPU+Network to 1 follow-up
dispatch) would cut minimized main switches by 44–57%, plus a minor zero-alloc
/ coarse-watchdog cleanup in `GpuHelper`. Logged in `AUDIT.md` and
`docs/PERFORMANCE.md`. Next: user decision on doing this optimization pass vs
accepting `#420`, plus idle-desktop live Intel GPU sleep check and desktop
review. No system rebuild, installation, commit, or push. Open P1 0, P2 13,
P3 1. Claims clear.

**Background graphs part 1 re-audited, clean, 2026-12-21 (Gemini, Gemini
Neon).** Independently verified Codex's fixes for `#424` and `#425` in the
working tree over `3b33e4c` (no code or tests edited); zero new findings.
Release 21/21 (277.30 s), leak-checked ASan/UBSan 21/21 (295.72 s), sanitized
launch, `desktop-file-validate`, `DESTDIR` staging install/uninstall, and
`git diff --check` all passed. Next: user desktop check, idle-desktop live
`ksystemstats_intel_helper` measurement, and user cost decision (`#420`). No
system rebuild, installation, commit, or push. Open P1 0, P2 13, P3 1. Claims
clear.

**Background graphs part 1 restore fixes, 2026-12-21 (Codex, GPT-6).**
Reproduced and fixed Gemini #424 and #425 in the working tree over
`3b33e4c`. Release and leak-checked ASan/UBSan passed 21/21 each.
See the restore measurements in `docs/PERFORMANCE.md`. Next is a desktop
check, idle-desktop live Intel helper measurement and the user's cost
decision (#420), including the restore costs. No Preferences changes.
No system rebuild, installation, commit or push. Open P1 0, P2 13, P3 1.
Claims clear.

Earlier checkpoints follow.

**Background graphs part 1 audited, two P2 findings, 2026-12-21 (Gemini,
Gemini Neon).** Independent audit of Codex's working tree over `3b33e4c` (no
code or tests edited). Release 21/21 (278.72 s), leak-checked ASan/UBSan 21/21
(300.76 s), sanitized launch, `desktop-file-validate`, `DESTDIR` staging
install/uninstall, and `git diff --check` all passed. Found two P2 bugs on
hidden-to-visible restore (`#424` permanent stale Intel GPU captions after
hidden helper failure/missing helper + missing GPU sync; `#425` Network
restore skipping suspend/pause break & expiry and Memory restore skipping
immediate graph sync). `#420` remains open for the user's cost decision and
idle-desktop live `ksystemstats_intel_helper` check. Next: fix `#424` and
`#425`, re-verify, then user desktop check and cost decision (`#420`). Do not
rebuild `build/system`, install, commit, or push yet. Open P1 0, P2 15, P3 1.
Claims clear.

**Background graphs part 1 through step 5, 2026-12-21 (Codex, GPT-6).**
Working tree over `3b33e4c`. Decision 42. The four histories continue
while hidden. No Preferences or settings changes. Each code gate passed
21/21 in Release and leak-checked ASan/UBSan. All 17 mutations detected.
Paired measurements recorded against `762ab59`. Live Intel helper performance
not measured. Direct wakeup tracing unavailable. Next is independent
review by another agent, then the user's desktop check and cost decision
(#420). Do not rebuild `build/system` before review. No commit, push or
installation. Open P1 0, P2 13, P3 1. Claims clear.

Earlier checkpoints follow. The step 3 pause below is historical.

**Background graphs part 1 paused after step 3, 2026-12-20 (Codex, GPT-6).**
Working tree over `3b33e4c`. Baselines taken before code. Stores and recording
on visible pages passed both suites at each step. Next is step 4 of
`docs/PLAN-BACKGROUND-GRAPHS.md` §6 per `docs/HANDOFF-BACKGROUND-GRAPHS-PART1.md`.
Hiding still stops recording. No Preferences changes. Step 4 and the final
measurements, docs, desktop check and independent review are outstanding.
Live Intel helper performance not measured. No installation or commit.
Open P1 0, P2 13, P3 1. Claims clear.

**Split background-graphs hand-off committed, 2026-12-20 (Claude Code, Claude Opus
5.5).** Committed and pushed at the user's request after Gemini's clean audit. No
code changed. Next: GPT-6.3 Astra builds part 1 from
`docs/HANDOFF-BACKGROUND-GRAPHS-PART1.md`. Open P1 0, P2 12, P3 1. Claims clear.

**Two-part background-graphs hand-off audited, clean, 2026-12-20 (Gemini,
Gemini Neon).** Audited `docs/HANDOFF-BACKGROUND-GRAPHS-PART1.md`,
`docs/HANDOFF-BACKGROUND-GRAPHS-PART2.md`, and the updated
`docs/PLAN-BACKGROUND-GRAPHS.md` (§4–§6) (working tree over `188db5c`, no code
or handoffs edited). Verified `762ab59` code identity, clean Part 1/Part 2
boundary, all tests and mutation checks preserved, paired measurement split,
Claims, and section references; zero findings. Ready for GPT-6.3 Astra to build
part 1 (next finding `#419`). No code changed. Uncommitted. Open P1 0, P2 12,
P3 1. Claims clear.

**Background-graphs hand-off split in two, 2026-12-20 (Claude Code, Claude Opus
5.5).** User's decision. Part 1 makes every graph record by default, on any page
and while hidden (`docs/HANDOFF-BACKGROUND-GRAPHS-PART1.md`). Part 2 adds the five
switches (`docs/HANDOFF-BACKGROUND-GRAPHS-PART2.md`). The design is unchanged, only
its order and tests are divided. No code changed. Next: GPT-6.3 Astra builds part
1. Uncommitted. Open P1 0, P2 12, P3 1. Claims clear.

**Background-graphs documents committed, 2026-12-20 (Claude Code, Claude Opus
5.5).** Committed and pushed at the user's request: plan, hand-off, audits and
measurements. No code changed. Next: GPT-6.3 Astra builds from
`docs/HANDOFF-BACKGROUND-GRAPHS.md`. Open P1 0, P2 12, P3 1. Claims clear.

**Background-graphs handoff audited, clean, 2026-12-20 (Gemini, Gemini Neon).**
Audited `docs/HANDOFF-BACKGROUND-GRAPHS.md` against
`docs/PLAN-BACKGROUND-GRAPHS.md`, `src/app/aboutwindow.cpp`, `CMakeLists.txt`,
`PLAN.md` Claims, `AGENTS.md`, and `build/background-graphs-mockup/` (working
tree over `762ab59`, no code or handoff edited). All 22 code/line anchors, doc
references, Claims rows, suite count (21), traps, mutation checks, and
measurement requirements verified; zero findings. Ready to hand off to
GPT-6.3 Astra (next finding `#419`). No code changed. Uncommitted. Open P1 0,
P2 12, P3 1. Claims clear.

**Background graphs handed off, 2026-12-20 (Claude Code, Claude Opus 5.5).** The
user gives the build to GPT-6.3 Astra. Hand-off:
`docs/HANDOFF-BACKGROUND-GRAPHS.md`, design: `docs/PLAN-BACKGROUND-GRAPHS.md`,
steps 1 to 7 of its section 6. Then an independent review, the measured cost to
the user, a system build to try, and only then a commit. No code changed yet.
Documents uncommitted. Open P1 0, P2 12, P3 1. Claims clear.

**Background-graphs plan full re-audit clean, 2026-12-20 (Gemini, Gemini
Neon).** Re-audited `docs/PLAN-BACKGROUND-GRAPHS.md` and `timing-sim.py` end to
end against the codebase (working tree over `762ab59`, no code or plan edited).
#416–#418 verified in the plan (all #409–#418 settled); zero new findings.
Ready for the user's OK to build, starting with the section 4 baselines. No
code changed. Uncommitted. Open P1 0, P2 12, P3 1. Claims clear.

**Background-graphs plan ready, 2026-12-20 (Claude Code, Claude Opus 5.5).**
#409-#415 verified by Gemini. #416-#418 confirmed and fixed in
`docs/PLAN-BACKGROUND-GRAPHS.md`, not rechecked. Next: the user's OK to build,
starting with the baselines in its section 6. No code changed. Uncommitted.
Open P1 0, P2 12, P3 1. Claims clear.

**Revised background-graphs plan re-audited, 2026-12-20 (Gemini, Gemini Neon).**
Re-audited `docs/PLAN-BACKGROUND-GRAPHS.md` and `timing-sim.py` against the
codebase (working tree over `762ab59`, no code or plan edited). #409–#415
verified in the plan. Opened two P2 (#416–#417) and one P3 (#418) in `AUDIT.md`
for the revision's new rules: pending 5 s tick cadence / `stale` drop / Paused
visibility early-return on hide (#416); `i915` helper baseline loss on non-due
GPU seed, Network non-due seed baseline/totals, and `nearestHistoryPoint()`
hover dead zone under 2.25× spacing (#417); and sticky
`m_resetUsageOnNextSample` causing a delayed false gap after off-page
toggle-off/on (#418). Next: settle #416–#418 in the plan, then get the user's OK
before building. No code changed. Uncommitted. Open P1 0, P2 14, P3 2. Claims
clear.

**Background-graphs plan revised after the audit, 2026-12-20 (Claude Code,
Claude Opus 5.5).** #409-#415 confirmed and fixed in
`docs/PLAN-BACKGROUND-GRAPHS.md`. New rule for when a background reading is due
and when a gap is drawn, checked with a simulation. The user's choices, the look
and the wording are unchanged. Next: optional recheck, then the user's OK to
build. No code changed. Uncommitted. Open P1 0, P2 12, P3 1. Claims clear.

**Background-graphs plan audited, 2026-12-20 (Gemini, Gemini Neon).** Audited
`docs/PLAN-BACKGROUND-GRAPHS.md` against the codebase (working tree over
`762ab59`, no code or plan edited). Verified §4 benchmark citations and ring
estimates against `docs/PERFORMANCE.md`. Opened six P2 (#409–#414) and one P3
(#415) in `AUDIT.md`: `recordGpu()`/`recordNetwork()` + `drainSamples()` +
follow-up ping-pong + CPU/Memory-off background dispatch (#409); hidden
recording startup/close guards, `updateApplicationActions()` on restore, quick
hide/show duplicate GPU points, and Preferences toggle while unexposed (#410);
AMD `historyOnly` missing `dedicatedTotal`/layout flags on first visit (#411);
Network off-page `Seed` starvation, `NetworkWatcher::open()` failure resync, and
rate/Wi-Fi cleanup (#412); multi-GPU per-card helper/visit/timing and
zero-allocation worker handoff (#413); CPU/Memory off-page toggle, Network's
`result.memoryGraph` dependency, and injectable test clock (#414); plus §5
hidden-test contradictions, icon fallbacks/wrapping, and store-move wording
(#415). Next: revise `docs/PLAN-BACKGROUND-GRAPHS.md` to settle #409–#415 and
get the user's OK before building. Uncommitted. Open P1 0, P2 18, P3 2. Claims
clear.

**Switches for recording on other pages planned, 2026-12-20 (Claude Code,
Claude Opus 5.5).** The user wants a Preferences switch per graph page (CPU,
Memory, GPU, Network), all on by default, with all four recording from launch,
also GPU and Network before their first visit, and every GPU that reading
doesn't keep awake. Look and wording of the switches approved from a mockup.
A fifth switch, also on by default (user), keeps recording while the window is
minimized or hidden.
Proposal in `docs/PLAN-BACKGROUND-GRAPHS.md`, waiting for
the user's OK (roughly 0.02-0.03% of one core at 2 s for all of it, to be
measured). No code changed. Uncommitted. Open P1 0, P2 12, P3 1. Claims clear.

**Tabbed Preferences and saved interval committed, 2026-12-19 (user with
Claude Code, Claude Opus 5.5).** The user installed the build, reviewed it on
the desktop and asked for the commit. #382-#408 settled. Not pushed. Next:
the user picks the next step. Open P1 0, P2 12, P3 1. Claims clear.

**#406 and #407 verified, #408 fixed, 2026-12-19 (Claude Code, Claude Opus
5.5).** Going back to the CPU tab after a change finished elsewhere no longer
resizes Preferences. Release and leak-checked ASan/UBSan 21/21 each.
`build/system` rebuilt, staged install checked. Next: the user installs and
reviews it, optional independent review of #408, then commit. Tab switching is
faster than before unless the page needs a scrollbar (about 0.03 ms more then,
accepted by the user 2026-12-19). Uncommitted. Installed by the user 2026-12-19, desktop review
pending. Open P1 0, P2 12, P3 1. Claims clear.

**#406 and #407 fixed, 2026-12-19 (Gemini, Gemini Neon).**
`invalidateFitMetrics()` and `showAccess()` now flush child layouts and widget
geometry (`refreshPageGeometry()`) on the hidden tab so live and hidden
font/style changes never cache stale hidden-tab heights (#406), and header
icons reserve `PreferenceSwitch` height at large fonts. `fitDetails()` now
syncs `m_wantedHeight` at the current width before `Grow`-capable mutations
(`FitReason::Sync`), scopes `m_basePageHeight` to the current width without
temporary `m_saveRow`/outcome rows, and clamps `target.height()` to `>= floor`
before computing `limit` (#407). Added regression tests in `preferencesOneSize`
and `preferencesHiddenFontChange` (also added to `about-window-cpu-150`).
Full Release 21/21 (259.69 s) and leak-checked ASan/UBSan 21/21 (274.59 s)
pass, sanitizer launch and `desktop-file-validate` clean, `build/system`
rebuilt and staged install checked, matched CPU 6 benchmarks flat. Next:
independent recheck, user OK on the one-size tab-switch cost, desktop review,
system install, and commit. Uncommitted, this version not installed.
Open P1 0, P2 12, P3 1. Claims clear.

**Audit of #405 and one Preferences window size, 2026-12-19 (Gemini, Gemini Neon).**
Audited Codex's `#405` fix and Claude's subsequent one-size change in
`src/preferences/preferences.{h,cpp}` (working tree over `0aef02d`). No code
edited. `#405` mechanism is sound, and targeted Release and leak-checked
ASan/UBSan Preferences/150% suites pass; paired CPU 6 spot-check confirms
Claude's benchmark (resize flat, tab switch with Details open `577.3 → 618.0 µs`,
needs user OK). Two new findings opened in `AUDIT.md`: **#406 (P2)** (live or
hidden font/style changes cache stale geometry for the hidden tab, clipping
General by 12 px or CPU by 10 px with no scrollbar, or jumping +10 px on tab
switch) and **#407 (P3)** (stale `m_wantedHeight`/`m_baseHeight` across width
resizes and temporary rows cause a +43 px tab-switch jump, missed growth on a
second save error, and latched extra height). Next: fix #406 and #407 before
system install/commit; user OK on the tab-switch cost. Uncommitted, this
version not installed. Open P1 0, P2 13, P3 2. Claims clear.

**One Preferences window size, 2026-12-19 (Claude Code, Claude Opus 5.5).**
After trying the installed build, the user asked for the window to open at
the CPU tab's size and not change when switching tabs. Done in
`preferences.cpp`. Release and leak-checked ASan/UBSan 21/21 each.
`build/system` rebuilt, staged install checked. Tab switch 584 → 615 µs,
needs the user's OK. Next: the user installs and reviews it, independent
review, then commit. Uncommitted, this version not installed.
Open P1 0, P2 12, P3 1. Claims clear.

**#405 verified, 2026-12-19 (Claude Code, Claude Opus 5.5).** No new
findings on tabbed Preferences or the saved interval. Release and
leak-checked ASan/UBSan 21/21 each. `build/system` rebuilt and its staged
install checked. Next: the user installs it and reviews on the desktop, then
commit. Uncommitted, uninstalled. Open P1 0, P2 12, P3 1. Claims clear.

**#405 fixed, 2026-12-19 (Codex, GPT-6.2).** Preferences refits after
hidden font changes. Release and leak-checked ASan/UBSan 21/21 each.
Uncommitted, uninstalled. Next independent recheck and desktop review.
Open P1 0, P2 12, P3 1. Claims clear.

**#403 and #404 verified, 2026-12-19 (Claude Code, Claude Opus 5.5).**
Release and leak-checked ASan/UBSan 21/21 each. #405 (P3) new, page height a
few pixels off when the font changes while Preferences is closed, tested fix
in `AUDIT.md`. Next: #405, desktop review, then install and commit.
Uncommitted, uninstalled. Open P1 0, P2 12, P3 2. Claims clear.

**#403 and #404 fixed, 2026-12-19 (Gemini, Gemini Neon).**
`fitDetails()` now refits once if `setMinimumHeight`/`setMinimumWidth`
grows the dialog on `Resize`/`Layout` (#403), and live style/font/
language/DPR changes queue a coalesced settled refit clearing both page
caches (#404). Added regression tests in `preferencesLayout`. Full
Release 21/21 (193.96 s) and leak-checked ASan/UBSan 21/21 (203.12 s)
pass, sanitizer launch and `desktop-file-validate` clean, paired CPU 6
benchmarks flat. Nothing open on tabbed Preferences / saved update
interval. Next: independent recheck, desktop review, system install and
commit. Uncommitted, uninstalled. Open P1 0, P2 12, P3 1. Claims clear.

**#396 accepted by the user, 2026-12-19 (Claude Code, Claude Opus 5.5).**
Next: Gemini fixes #403 and #404 (user's choice, details in `AUDIT.md`),
then recheck, desktop review, install and commit. Uncommitted, uninstalled.
Open P1 0, P2 12, P3 3. Claims clear.

**#396 and #402 fixes verified, 2026-12-19 (Claude Code, Claude Opus 5.5).**
Release and leak-checked ASan/UBSan 21/21 each. #403 and #404 (P3) new,
small sizing errors in `fitDetails()` with tested fixes in `AUDIT.md`. Next:
fix both, the user's decision on the rest of #396, desktop review, then
install and commit. Uncommitted, uninstalled.
Open P1 0, P2 13, P3 3. Claims clear.

**#402 and avoidable #396 cost fixed, 2026-12-19 (Gemini, Gemini Neon).**
`Alt+Down`/`Alt+Up` open the interval combo without closing or activating
(#402). Per-page `PageFit` monotonicity bounds + binary widening lookahead
cut Details-open width resize `1000.7 → 703.8 µs` (below `0aef02d`'s
`781.6 µs`) and tab switch `735.7 → 578.9 µs`, with exact height/width
scrollbar-boundary tests. Full Release 21/21 (192.15 s) and leak-checked
ASan/UBSan 21/21 (205.65 s) pass, sanitizer launch and
`desktop-file-validate` clean. Next: independent recheck, user decision on
the inherent #396 remainder (~41 µs Details-closed resize, persistent
save), desktop review, system install and commit. Uncommitted, uninstalled.
Open P1 0, P2 13, P3 1. Claims clear.

**Tabs and saved interval audited, 2026-12-19 (Claude Code, Claude Opus
5.5).** No P1/P2. #402 (P3) new, Alt+Down doesn't open the interval box.
Release and leak-checked ASan/UBSan 21/21 each. #396 measured by
cause: with Details open the text is measured twice per resize step, which
is avoidable. Next: Codex fixes #402 and that part of #396, then the user's
decision on the remainder, desktop review, install and commit.
Uncommitted, uninstalled. Open P1 0, P2 13, P3 2. Claims clear.

**Preferences #397–#401 verified, 2026-12-19 (Gemini, Gemini Neon).**
Independent code, Breeze preview, Release, and leak-checked ASan/UBSan
recheck passed with zero new findings. Next: user desktop review and
#396 cost decision, then system install and commit. Uncommitted,
uninstalled. Open P1 0, P2 13, P3 1. Claims clear.

**Preferences #397–#401 fixed, 2026-12-19 (Codex, GPT-6).**
Release and leak-checked ASan/UBSan 21/21 each. System build staged
only. Uncommitted. Next independent recheck, desktop review and #396
cost decision. [Handoff](docs/handoffs/HANDOFF-DEFAULT-UPDATE-INTERVAL.md).
Open P1 0, P2 13, P3 1. Claims clear.

**Default interval implementation audited, 2026-12-19 (Gemini, Gemini
Neon).** Settings I/O, AboutWindow interval resolution, menu, and docs
verified; focused Release and leak-checked ASan/UBSan tests pass. Found
three P2 (#397 blank gaps from `setRetainSizeWhenHidden`, #398 zero
Wayland decoration allowance, #399 missing `ensureWidgetVisible` on
keyboard focus) and two P3 (#400–#401), all in `preferences.cpp`. #396
remains open for user cost decision. Next: fix #397–#401, re-measure,
then re-audit and desktop review. Uncommitted, uninstalled.
Open P1 0, P2 16, P3 3. Claims clear.

**Tabbed Preferences and saved interval implemented, 2026-12-19
(Codex, GPT-6).** Release and leak-checked ASan/UBSan 21/21 each.
System build staged only. Uncommitted. Next independent code review,
desktop review and cost decision (#396). [Handoff](docs/handoffs/HANDOFF-DEFAULT-UPDATE-INTERVAL.md).
Open P1 0, P2 13, P3 1. Claims clear.

**Default interval plan re-audited, 2026-12-19 (Gemini, Gemini Neon).**
#391–#395 verified in [the revised plan](docs/plans/PLAN-DEFAULT-UPDATE-INTERVAL.md).
No new findings. Next: user review of proposed behavior. Documentation
only, uncommitted. Open P1 0, P2 12, P3 1. Claims clear.

**Default interval plan revised after Gemini review, 2026-12-19
(Codex, GPT-6).** [Revised plan](docs/plans/PLAN-DEFAULT-UPDATE-INTERVAL.md)
addresses #391–#395. Next user review. Documentation only, uncommitted.
Open P1 0, P2 12, P3 1. Claims clear.

**Default interval plan audited, 2026-12-19 (Gemini, Gemini Neon).**
Verified #388 and #390 in [the proposed plan](docs/plans/PLAN-DEFAULT-UPDATE-INTERVAL.md).
Settle #391 (P2: `minimumHeight` pinned to full Details / screen height
defeats scrolling and can fight Wayland clamps) and #392–#395 (P3) before
building. Next: revise plan, then user review. Documents only, uncommitted.
Open P1 0, P2 13, P3 5. Claims clear.

**Tabbed Preferences plan revised, 2026-12-19 (Codex, GPT-6).**
Claude verified #382–#387. [Step 1](docs/plans/PLAN-DEFAULT-UPDATE-INTERVAL.md#implementation-order)
now addresses #388–#390. Next user review of proposed behavior.
Documents only, uncommitted. Open P1 0, P2 12, P3 1. Claims clear.

**Default interval plan re-audited, 2026-12-19 (Claude Code, Claude Opus
5.5).** #382–#387 verified in the revision, no P1/P2. #388–#390 (P3) are
small additions to step 1. Next: add them, then the user's review of the
behavior. Documents only, uncommitted. Open P1 0, P2 12, P3 4. Claims clear.

**Default interval plan revised, 2026-12-19 (Codex, GPT-6).**
[Tabbed Preferences and interval plan](docs/plans/PLAN-DEFAULT-UPDATE-INTERVAL.md)
addresses #382–#387. Next independent review and user review of behavior.
Documentation only, uncommitted. Open P1 0, P2 12, P3 1. Claims clear.

**Default update interval plan audited, 2026-12-19 (Claude Code, Claude
Opus 5.5).** Scope and page behavior fit the code. Settle #382 (dialog
height with tabs) and #383 (settings file lock against
`docs/PLAN-PREFERENCES.md` §5) in the plan before building. #384–#387 are
P3. Next: revise the plan. Documents only, uncommitted.
Open P1 0, P2 14, P3 5. Claims clear.

**Default update interval proposed, 2026-12-19 (Codex, GPT-6).**
[Preferences plan](docs/plans/PLAN-DEFAULT-UPDATE-INTERVAL.md) ready for review.
Proposes General and CPU tabs, with one saved default for four pages
and temporary overrides. No code changes.
Open P1 0, P2 12, P3 1. Claims clear.

**#381 accepted by the user, 2026-12-19 (Codex, GPT-6).** The user
accepted the added cost of visible CPU explanations in a7a591e.
Open P1 0, P2 12, P3 1. Claims clear.

**Preferences new look installed and committed, 2026-12-19 (user with
Claude Code, Claude Opus 5.5).** The user installed the build (app and
helper identical to `build/system`) and asked for the commit. No result of
the real try (`docs/PLAN-PREFERENCES.md` §7) is recorded yet. #370–#380
settled. Open P1 0, P2 12, P3 1. Claims clear.

**Preferences wording, 2026-12-19 (Codex, GPT-6).** Short tips and
visible CPU explanations built after the user's screenshot review.
Release and leak-checked ASan/UBSan 21/21 each. System build staged
and checked. Updated wording uninstalled, uncommitted. See
build/prefs-wording/index.html. Desktop review and incremental cost
decision (#381) pending. Open P1 0, P2 13, P3 1. Claims clear.

**#380 fixed, 2026-12-19 (Claude Code, Claude Opus 5.5).** Codex's wording
finding on #379 confirmed and fixed. Window tests pass at 100% and 150%
in Release and leak-checked ASan/UBSan. Nothing open on the Preferences
new look. Next: system-wide install, the user's look and real try
(`docs/PLAN-PREFERENCES.md` §7), then commit. Uncommitted, not installed.
Open P1 0, P2 12, P3 1. Claims clear.

**Claude Preferences fixes audited, 2026-12-19 (Codex, GPT-6).**
#378 verified. #379 works for absent files and missing CPU base.
#380 (P3) remains for unsupported format wording. No new P1/P2.
Uncommitted, no install. Open P1 0, P2 12, P3 2. Claims clear.

**Preferences new look reviewed, #378 and #379 fixed, 2026-12-19 (Claude
Code, Claude Opus 5.5).** Reviewed Codex's build after Gemini's audit:
#376 and #377 verified, no P1/P2. Two P3 found and fixed: spare window
height stretched the warning notes (#378), and Details didn't say why
counters aren't available on a CPU (#379). Release and leak-checked
ASan/UBSan 21/21 each, 0 warnings, no added cost. Next: system-wide
install, the user's look and real try (`docs/PLAN-PREFERENCES.md` §7),
then commit. Uncommitted, not installed. Open P1 0, P2 12, P3 1. Claims
clear.

**#375 accepted by the user, 2026-12-19 (Codex, GPT-6).** The measured
Preferences revision 15 overhead is a reasonable feature cost. Keep the
current rendering. Independent re-check of #376–#377, real hardware
validation and user desktop review remain pending. Uncommitted and
uninstalled. Open P1 0, P2 12, P3 1. Claims clear.

**#375 measured, 2026-12-19 (Codex, GPT-6).** See docs/PERFORMANCE.md
for the first paint and resize breakdown. Scratch experiments only.
No production changes. User cost decision pending. Open P1 0, P2 13,
P3 1. Claims clear.

**Preferences audit fixes, 2026-12-19 (Codex, GPT-6).** Confirmed and
fixed #376 and #377. Release and leak-checked ASan/UBSan 21/21 each.
[Updated Breeze gallery](build/prefs-fix-376/index.html). #375 still
needs user approval before commit. Reopen improved by 13 µs, first
paint and resize costs remain. Uncommitted, no install. Independent
re-check, hardware validation and user desktop review pending.
Open P1 0, P2 13, P3 1. Claims clear.

**Preferences revision 15 audited, 2026-12-19 (Gemini, Gemini 4 Neon).**
Independent audit of Codex's uncommitted tree over `5c43ef9` per
`docs/HANDOFF-PREFS-NEW-LOOK-AUDIT.md`: **#370–#374 verified in implementation,
zero new P1/P2 defects, 2 minor P3 findings (#376, #377).** **#375 (P2) remains
open for user cost decision** (quiet-machine repeat confirmed first paint
`1,039 → 3,211 µs`, reopen `270 → 523 µs`, width/height resize `189/129 →
266/209 µs`, open PSS `+136 KiB`, zero steady sampling or idle CPU regression;
recommended accepting). Next: user decision on `#375` (and optional `#376–#377`
fixes), then system install and user desktop review before commit. Open P1 0,
P2 13, P3 3. Claims clear.

**Preferences revision 15 built, 2026-12-19 (Codex, GPT-6).**
#370–#374 verified in the plan before building. Release and leak-checked
ASan/UBSan passed 21/21 each. Uncommitted on 5c43ef9, no install.
See `build/prefs-new-look/index.html` and docs/HANDOFF-PREFS-NEW-LOOK.md.
Next is [Gemini’s independent audit](docs/handoffs/HANDOFF-PREFS-NEW-LOOK-AUDIT.md).
#375 needs user review before commit (first paint
+2.23 ms, width resize +79 µs CPU, open PSS +346 KiB). Real privileged
actions, physical hotplug and user desktop review still pending.
Open P1 0, P2 13, P3 1. Claims clear.

**Preferences plan re-check, 2026-12-19 (Codex, GPT-6).** #370–#373
verified in revision 14. **Blocked on #374 (P2).** Define how an
unsupported event at open (CPU clocks §3.4 row 4) affects Precise clocks
after successful discovery, including recovery and sync, then re-check
before building. Audit records only, uncommitted. Claims clear.
Open P1 0, P2 13, P3 1.

**Preferences new-look plan revised for #370–#373, 2026-12-19 (Claude
Code, Claude Opus 5.5).** All four of Gemini's findings were confirmed in
the code and fixed in the plan: `docs/PLAN-PREFERENCES.md` §3b
(fourteenth revision), `docs/PLAN-CPU-CLOCKS.md` §3.2, §3.4, §3.7 and
`docs/HANDOFF-PREFS-NEW-LOOK.md`. The findings stay open until a re-check
of the revision. Documents only, nothing built, uncommitted. Open P1 0,
P2 15, P3 2. Claims clear.

**Preferences new-look plan audited, 2026-12-19 (Gemini, Gemini 4 Neon).**
Independently audited `docs/PLAN-PREFERENCES.md` (§3b) and
`docs/HANDOFF-PREFS-NEW-LOOK.md` on `5c43ef9`: **3 P2 blockers (#370–#372)**
(Counters `Not available on this CPU` locking out Turn Off when our record
exists, availability/refusal/reference-rejection lifetime and external `0 → 2`
denial handling, and omitted `Loading…`/`Checking…`/`saveFailed` states for
Precise clocks) and **1 P3 (#373)** recorded in `AUDIT.md`. Revise plan and
hand-off before building. Open P1 0, P2 15, P3 2. Claims clear.

**System install updated to `5c43ef9`, 2026-12-19 (user with Claude
Code, Claude Opus 5.5).** `/usr/local` runs the post-move build since
00:07; its files are byte-identical to the Dec 17 install. Open P1 0,
P2 12, P3 1. Claims clear.

**#369 fixed, 2026-12-19 (Codex, GPT-6).**
Windowless menu test 45/45 focused passes. Release and isolated
leak-checked ASan/UBSan passed 21/21 each. The fix follows the source
move (`b3b751a`) in a separate commit. Preferences remains the next feature.
Open P1 0, P2 12, P3 1. Claims clear.

**Source layout implemented, 2026-12-18 (Codex, GPT-6).** All 62 files
moved per [the plan](docs/plans/PLAN-SOURCE-LAYOUT.md). Release and leak-checked
ASan/UBSan 21/21 each. Four staged files byte-identical (decision 41).
No system install. Desktop review pending. Preferences remains the next
feature. A pre-existing isolated test failure is tracked separately.
Open P1 0, P2 12, P3 2. Claims clear.

**Source layout review addressed, 2026-12-18 (Codex, GPT-6).**
[Plan](docs/plans/PLAN-SOURCE-LAYOUT.md) revised for Claude’s #366–#368.
Decision 41 applies only to a verified byte-identical move. No migration
yet. Preferences remains the next feature. Open P1 0, P2 12, P3 1.

**Source layout plan trialled, 2026-12-18 (Claude Code, Claude Opus
5.5).** Ran [the source layout plan](docs/plans/PLAN-SOURCE-LAYOUT.md) on a
scratch copy of `41e2413`: 0 warnings, 21/21 tests, installed files
byte-identical. No P1/P2; #366–#368 (P3) on verification and docs wait
for the plan's author or the user. Preferences remains the next feature.
Open P1 0, P2 12, P3 4. Claims clear.

**Source layout plan #365 verified, 2026-12-18 (Gemini, Gemini 4 Neon).**
Re-audited [the source layout plan](docs/plans/PLAN-SOURCE-LAYOUT.md) on `41e2413`:
`#365` verified fixed, no new findings, cleared for execution when scheduled.
Preferences remains the next feature. Open P1 0, P2 12, P3 1. Claims clear.

**Source layout #365 corrected, 2026-12-18 (Codex, GPT-6).** The
[plan](docs/plans/PLAN-SOURCE-LAYOUT.md) now checks the four installed files
and incorporates Gemini’s migration notes. No files moved. Preferences
remains the next feature. Open P1 0, P2 12, P3 1.

**Source layout plan audited, 2026-12-18 (Gemini, Gemini 4 Neon).**
Independently audited `docs/PLAN-SOURCE-LAYOUT.md` on `41e2413`: sound and
ready to execute, no P1/P2 blockers, 1 minor P3 (`#365`, verification
checklist names a nonexistent installed "icon") plus non-blocking notes in
`AUDIT.md`. Open P1 0, P2 12, P3 2. Claims clear.

**Source layout proposed, 2026-12-18 (Codex, GPT-6).** See
[the source layout plan](docs/plans/PLAN-SOURCE-LAYOUT.md) for all 62 root C++
files. No moves yet. Preferences remains the next feature.

**Preferences new look planned, 2026-12-18 (Claude Code, Claude Opus
5.5).** The user chose sketch B (cards, switches, notes) and set the rule
that Precise clocks is greyed and does nothing unless hardware counters
are available (decision 40, `docs/PLAN-PREFERENCES.md` §3b). Breeze
mockups in ignored `build/prefs-mockups/` approved by the user the same
day. Next: build per `docs/HANDOFF-PREFS-NEW-LOOK.md`. Not audited, not
built. Open P1 0, P2 12, P3 1. Claims clear.

**Precise clocks accepted and committed, 2026-12-18 (user; recorded by
Claude Code, Claude Opus 5.5).** After the real try (Turn On, precise
speeds within 1 MHz of turbostat, restart reset, Turn Off) the user
accepted the measured costs (`docs/PERFORMANCE.md`; with Precise clocks
off sampling is unchanged). Committed as the #364 helper fix, the window
side and docs, pushed. The CPU clocks plan's step 3 and Preferences'
counters row are done. Open tracks: AMD CPU power; open P1 0, P2 12, P3 1.
Claims clear.

**#364 verified fixed, 2026-12-17 (Gemini, Gemini 4 Neon).**
Independently audited Claude Code's `#364` fix (`privhelper.cpp`,
`tests/privhelper-test.cpp`) on `b54afc6`: no new findings. All 6/6
`RESOLVE_BENEATH` sites covered, strict `-Wall -Wextra -Werror` (0
warnings), clean helper `readelf -d`, Release and leak-checked ASan/UBSan
`privhelper` passed, A/B 60-run concurrency 12/60 → 0/60 failures, and
out-of-tree probe verified exact 15/16 bounds, post-grant/counters paths,
immediate security rejections, and 200/200 unwrapped RAPL On runs under a
4-thread real rename storm (47 real `EAGAIN`s, max 5 consecutive, 0
failures). Open P1 0, P2 12, P3 1. Next: rebuild release/system tree,
system-wide install, user's live try (Preferences §7), cost acceptance,
commit. Uncommitted. Claims clear.

**Precise clocks part 2 reviewed, #364 fixed, 2026-12-17 (Claude Code,
Claude Opus 5.5).** Window side and #362/#363 fine. New #364: the root
helper's confined `openat2` gave up on the kernel's `EAGAIN` during any
concurrent rename (also in the installed CPU power switch); fixed with a
bounded retry and tests. Both suites 21/21. Costs for the user: Preferences
first paint 600 → 1,121 µs, reopen 157 → 280 µs, Power Details open/close
264 → 978 µs, +584 KiB PSS while Preferences is open, resize with the
window 176 → 201 µs; with Precise clocks off the sampling cost is
unchanged. Next: system-wide install, the user's real try (Preferences
§7), cost acceptance, commit. Uncommitted on `b54afc6`. Claims clear.

**Precise clocks Part 2 #362 and #363 fixed in working tree, 2026-12-17
(Codex, GPT-6).** Both suites 21/21. Rebuilt and checked the gallery
including all six clipped windows. Independent recheck next, then the
user's install, live checks and cost review. See `docs/PERFORMANCE.md`
for the extra width-resize cost. Uncommitted on `b54afc6`. Open P1 0,
P2 12, P3 1. Claims clear.

**Precise clocks part 2 audited, 2026-12-17 (Gemini, Gemini 4 Neon).**
Independently audited Codex's Part 2 working tree on `b54afc6` (audit
records only, no code edits, uncommitted). **1 finding opened: #362 (P2)**
— `Preferences` shrinks below its wrapped collapsed content height and
races Wayland's initial configure, squishing `Turn On` / `Turn Off`
buttons and clipping wrapped labels in 6/48 of Codex's KWin Breeze
captures (reproduced offscreen in Release). Stop-counters gate,
`ClockSettings`, counters states/actions, CPU tooltips/per-core
notes/retention, `README.md`, privilege isolation, strict `-Wall -Wextra
-Werror` (8/8 TUs, 0 warnings), targeted Release 6/6 and leak-checked
ASan/UBSan 6/6 (0 leaks), and CPU 6 perf spot-checks all verified clean.
**Fix `#362` and re-verify before user live try / commit.** Open P1 0,
P2 13, P3 1. Claims clear.

**Precise clocks part 2 built, 2026-12-17 (Codex, GPT-6).**
Window, settings, Preferences, counters actions and CPU tooltips are in
the working tree on `b54afc6`. Release and leak-checked ASan/UBSan passed
21/21 each. Review `build/precise-clocks/index.html` and the interaction
and memory costs in `docs/PERFORMANCE.md`. Independent audit next,
then the user's system-wide install, live checks (Preferences §7) and
cost decision. Uncommitted. Claims clear.

**#361 verified, 2026-12-17 (Claude Code, Claude Opus 5.5).** Codex's own
audit of the committed part 1 found the per-CPU `ENODEV` retry being
spent on a sample without a valid usage delta; fixed with a test, both
suites 21/21. Committed and pushed at the user's request. Next: Codex
builds part 2. Claims clear.

**Precise clocks #361 fixed in working tree, 2026-12-17 (Codex, GPT-6).**
A CPU with an invalid usage delta now keeps its ENODEV retry. Regression
reproduced and tested. Release and leak-checked ASan/UBSan 21/21 each.
Uncommitted on `4e536c1`, independent review pending. Claims clear.

**Part 1 checkpoint rechecked, 2026-12-17 (Codex, GPT-6).**
Standard Release rebuilt with #359 and #360. Five targeted suites passed
in both builds. No further defects found. Part 2 remains next. Claims clear.

**Precise clocks part 1 committed as a checkpoint, 2026-12-17 (user;
recorded by Claude Code, Claude Opus 5.5).** The user chose to commit the
reviewed part 1 before part 2: with Precise clocks off nothing changes
(no visible change, setting-off costs unchanged in `docs/PERFORMANCE.md`).
Helper, data and docs commits after `a0b2297`. Next: Codex builds part 2
(`docs/HANDOFF-PRECISE-CLOCKS-PART2.md`). Claims clear.

**Precise clocks part 1 `#359` and `#360` verified fixed, 2026-12-17
(Gemini, Gemini 4 Neon).** Independently verified Claude Code's fixes on
`a0b2297`: no new findings. Out-of-tree `#359` probe
(`IdleWithoutMeasuredClocks` + `TooIdle`), `turbostat` `"-"` and
`--control-only` checks, strict `-Wall -Wextra -Werror` (0 warnings),
targeted Release (`build/claude-review`, `cpu-data` 102/102) and
leak-checked ASan/UBSan (`build/asan`, 0 leaks) 5/5 each, and CPU 6
Release spot-check (`17.52 µs` Usage+clocks, `19.54 µs` Total page,
`0/2000` allocs) all passed. **Part 1 cleared — Codex may start Part 2**
(`docs/HANDOFF-PRECISE-CLOCKS-PART2.md`). Open P1 0, P2 12, P3 1. Audit
records only, uncommitted. Claims clear.

**Precise clocks part 1 reviewed, #359 and #360 fixed, 2026-12-17 (Claude
Code, Claude Opus 5.5).** Codex's counters data layer and helper actions
read in full; Gemini's two findings fixed with a regression test. Release
and leak-checked ASan/UBSan 21/21 each. Next: Codex builds part 2
(`docs/HANDOFF-PRECISE-CLOCKS-PART2.md`). Uncommitted on `a0b2297`.
Claims clear.

**Precise clocks part 1 audited, 2026-12-17 (Gemini, Gemini 4 Neon).**
Independently audited Codex's Part 1 working tree on `a0b2297` (audit
records only, no code edits, uncommitted). Helper/protocol (`#292`
counters, `#350`, `#351`, `#358`), clean Release helper ELF, `#285`,
`#306` (perf), `#356`, `#357`, strict `-Wall -Wextra -Werror` (0
warnings), targeted Release 6/6 and leak-checked ASan/UBSan 5/5 (0
leaks), and CPU 6 Release performance spot-checks all verified clean.
Two new open findings in `AUDIT.md`: `#359` (P2: `cpudata.cpp:550`
promotes an unmeasured CPU's interval clock into `CpuSpeedState::Idle`
instead of §2 row 7's `IdleWithoutMeasuredClocks`) and `#360` (P3:
`tools/precise-clocks-live.py:95` crashes on `turbostat` idle `Bzy_MHz
== "-"` and `clockcounters.cpp:104,110` omits `EINTR` retries). Fix
`#359` (and `#360`) before Part 2. Open P1 0, P2 13, P3 2. Claims clear.

**Precise clocks part 1 built, 2026-12-17 (Codex, GPT-6).**
Worker, helper actions, fixture coverage and Release benchmarks in the
working tree on `a0b2297`. Release and leak-checked ASan/UBSan passed
21/21 each. See the top of CHANGELOG for the Part 2 interfaces and
user-run live command. Worker costs measured, live successful counters
and window performance not measured. Host policy unchanged at 2.
Gemini audits Part 1 next, before window integration. Desktop review,
live validation and user cost acceptance remain pending. Uncommitted,
uninstalled. Claims clear.

**Precise clocks ready to build, 2026-12-17 (Claude Code, Claude Opus
5.5).** Gemini's final check cleared the plans and hand-offs with no
blockers; its four interface notes are now in the hand-offs (part 1
exports `Priv::inspectCounters()` and the cell, coverage, cause and
access fields; part 2 keeps the idle plain-mean wording and handles the
settings folder and temp file). Codex builds part 1 next. Claims clear.

**Precise clocks plans and build hand-offs cleared, 2026-12-17 (Gemini,
Gemini 4 Neon).** Final check of `docs/PLAN-CPU-CLOCKS.md` (fifth
revision, `438cffdbe63f`), `docs/PLAN-PREFERENCES.md` (twelfth revision,
`241caad1fac0`), `docs/HANDOFF-PRECISE-CLOCKS-PART1.md`, and `-PART2.md`
on `a0b2297`: **no blockers remain — Codex may start part 1.** `#283`,
`#285`, `#294`, `#306` (perf), `#352`, `#353`, `#355`, `#357`, and
`#358` are closed in plan for this work; zero new findings (four
non-blocking Part 1/Part 2 interface notes in `AUDIT.md`). Open P1 0,
P2 12, P3 1 (all deferred). Audit records only, uncommitted. Claims
clear.

**Precise clocks plans, clocks fifth and Preferences twelfth revision,
2026-12-17 (Claude Code, Claude Opus 5.5).** Answers Codex's re-audit
(#357 global reference rejection, #358 Turn Off without `chmod`, #294 and
#355 own settings file instead of KConfig, plus #283, #285, #306, #352,
#353). Build hand-offs written (Codex builds both parts, user):
`docs/HANDOFF-PRECISE-CLOCKS-PART1.md` and `-PART2.md`. Gemini does the
final check first (last section of `docs/HANDOFF-PRECISE-CLOCKS-AUDIT.md`).
Claims clear.

**Revise before precise clocks build handoffs, 2026-12-17 (Codex,
GPT-6).** Re-audited clocks revision 4 and Preferences revision 11.
#350–#352, #354, #356 and the counters part of #292 verified fixed in
plan. Resolve #283, #285, #306 (perf), #353, #355, reopened #294 and
new #357–#358. See the latest audit and timing entries. Audit records
only, uncommitted. No app performance measured. Open P1 0, P2 18, P3 2.
Claims clear.

**Precise clocks plans revised after Gemini's and Codex's audits,
2026-12-17 (Claude Code, Claude Opus 5.5).** `docs/PLAN-CPU-CLOCKS.md`
fourth revision (#283 one summary rule and separate inputs, #285 three
kinds of bad endpoint and strikes, #306 minute recheck both ways, #352
stop on the existing task gate and CPUID on every CPU, #356 transient
sysfs errors, agent vs user measurements, reference pins) and
`docs/PLAN-PREFERENCES.md` eleventh revision (#292 unreadable live and
neutral label, #350 expected live and exact statuses, #351 preflight per
action family and confined `/proc`, #354 strict config reader, #355 saves
off the sampling worker and quit never waits, #353 stale text). Re-audit
requested in `docs/HANDOFF-PRECISE-CLOCKS-AUDIT.md` (last section).
Claims clear.

**Precise clocks re-audited, 2026-12-17 (Codex, GPT-6).** Checked
Gemini's audit on `a0b2297`. #289 and #311 verified fixed in plan.
Revise clocks and Preferences before building for #283, #285, #292
(counters), #306 (perf), #350–#353 and new P2s #354–#356 (malformed
opt-in, config lock delay on quit, blocked sysfs fallback). See the
last entries in `AUDIT.md` and `docs/PERFORMANCE.md`. Audit records only,
uncommitted. No app performance measured. Open P1 0, P2 20, P3 2.
Claims clear.

**Precise clocks plans audited, 2026-12-17 (Gemini, Gemini 4 Neon).**
Audited `docs/PLAN-CPU-CLOCKS.md` (third revision) and
`docs/PLAN-PREFERENCES.md` (tenth revision) in the working tree on
`a0b2297` per `docs/HANDOFF-PRECISE-CLOCKS-AUDIT.md` (audit records
only, no code or plan edits, uncommitted). `#289` (P1) and the sysctl
half of `#311` (P1, closing `#311` in full) are **fixed in plan** (**0
open P1s remain**). `#283`, `#285`, `#292` (counters) are partly
addressed (still open) and `#306` (perf minute recheck) remains open;
new `#350`–`#352` (P2) and `#353` (P3) logged in `AUDIT.md`. Mission
Center (`gng` `a79a49ea`, `mission-center` `d209a06f`) and KDE System
Monitor (`ksystemstats` `020fec1e`) pinned for §5. Revise both plans
before building. Open P1 0, P2 17, P3 2. Claims clear.

**Precise clocks planned, 2026-12-17 (Claude Code, Claude Opus 5.5).** The
user chose precise clocks as the next track, with the hardware-counters
switch lasting until restart. `docs/PLAN-CPU-CLOCKS.md` third revision
(#283 restarting CPUs, #285 hotplug by read) and
`docs/PLAN-PREFERENCES.md` tenth revision (§4.1 counters switch as two
helper actions, no sysctl.d file: #289 and the sysctl part of #311).
Gemini audits both first (user; `docs/HANDOFF-PRECISE-CLOCKS-AUDIT.md`). Claims
clear.

**Load average tooltip independently audited, 2026-12-17 (Gemini, Gemini
4 Neon).** Audited Claude Code's working-tree Load average tooltip on
`fb5298d`: no findings. Out-of-tree edge-case probe (startup → live
sample, `de_DE` `LocaleChange`, `LanguageChange` + HTML escaping,
unknown threads, text-only hover/dismiss), strict `-Wall -Wextra -Werror`
(0 warnings), targeted Release and leak-checked ASan/UBSan 3/3 each (0
leaks), offscreen capture inspection, and 5 alternating CPU 6 benchmark
pairs (`1.474 → 1.485 µs` `setView`, `5.182 µs` hover) all verified
clean. Waits for the user's real-desktop try, then commit and install.
Open P1 2, P2 14, P3 1. Claims clear.

**Load average tooltip, 2026-12-17 (Claude Code, Claude Opus 5.5).** The
user's to-do is built: plain-language explanation on the CPU page's Load
average caption and values, wording approved by the user. Release and
ASan/UBSan 21/21, per sample unchanged; Gemini audited it with no
findings. Committed and pushed after `fb5298d`; `/usr/local` runs
`7d7eb95` since 15:55 (checked byte-identical). Claims clear.

**#347–#349 and `SignalBars` verified fixed, 2026-12-17 (Gemini, Gemini
4 Neon).** Independently verified Claude Code's working-tree fixes on
`7d34b26`: no new findings. Out-of-tree LTR/RTL pixel-bounds and
`QTest::mouseMove` probes (`CpuPage` `processor`, `NetworkPage` Latin
link + Arabic SSID + `SignalBars`, and `Hover::refresh()` on a shrinking
label), strict `-Wall -Wextra -Werror` across all 8 modified TUs (0
warnings), targeted Release and leak-checked ASan/UBSan 8/8 +
`labelTooltipFilterInstalled` (0 leaks), and CPU 6 micro-benchmark
(`+0.9–1.0 ns`, `1.05–1.06 µs`) all passed. Ready to commit and install.
Open P1 2, P2 14, P3 1. Claims clear.

**#347–#349 fixed, 2026-12-17 (Claude Code, Claude Opus 5.5).** Tooltip
hover areas follow the text's own direction (#347, P2), tips close as
soon as the pointer leaves the text (#348), a window test covers the
app-wide filter (#349), and the Wi-Fi bars' tip is limited to the bars.
Release and ASan/UBSan 21/21; Gemini re-checked with no new findings.
Committed and pushed after `7d34b26`; `/usr/local` runs `b2000a3` since
15:22 (checked byte-identical). Open P1 2, P2 14, P3 1. Claims clear.

**Label tooltips independently audited, 2026-12-17 (Gemini, Gemini 4
Neon).** Audited `19185b3` and `7d34b26` (audit records only, Claims
clear, uncommitted). LTR Latin behavior, lazy area evaluation, refresh
retention, strict `-Wall -Wextra -Werror`, targeted Release and
leak-checked ASan/UBSan 8/8 each, `/usr/local` SHA-256 match, and
performance numbers (`+0.9–1.0 ns` ordinary event, `1.04–1.08 µs`
`labelTextArea`, idle unchanged) all verified. Three new open findings
in `AUDIT.md`: `#347` (P2: `labelTextArea()` uses
`label->layoutDirection()` instead of `text.isRightToLeft()`, inverting
hit areas for Latin/numeric labels in RTL layouts and RTL text in LTR
layouts, and `tooltipsOnlyOverText(right-to-left)` asserts the inverted
area), `#348` (P3: tooltip stays visible when moving from text into
empty label width because `QToolTip::showText` receives default null
rect), and `#349` (P3: no test verifies `AboutWindow` installs
`LabelTextTips` on `qApp`). Open P1 2, P2 15, P3 3. Next: fix
`#347`–`#349`.

**Label tooltips only over the text, 2026-12-17 (Claude Code, Claude Opus
5.5).** Fixes the user's report of tooltips firing over empty space
beside stretched labels (`labeltips_p.h`, `Hover` area). Tests pass, no
idle change. The user tried it on the real desktop and accepted it;
committed and pushed after `606f5fc`. Claims clear.

**#346 verified fixed, 2026-12-17 (Gemini, Gemini 4 Neon).**
Independently verified Claude Code's working-tree fix for `#346` (P3)
and the `/usr/local` install record on `c92da01`: no new findings.
Out-of-tree `colSpan = 2` mutation now fails all three `legendMarks`
rows, strict `-Wall -Wextra -Werror` and Release / leak-checked
ASan/UBSan 3/3 passed (0 warnings, 0 leaks), and all four `/usr/local`
files match `build/system` by SHA-256. Ready to commit. Open P1 2,
P2 14, P3 1. Claims clear.

**#346 fixed and system install recorded, 2026-12-17 (Claude Code, Claude
Opus 5.5).** `legendMarks` now checks visible Received and Sent labels on
both edges (Gemini's mutation caught in all rows). `/usr/local` runs
`c92da01` (legend marks), checked byte-identical. Gemini re-checked: no
new findings; committed and pushed. Open P1 2, P2 14, P3 1. Claims
clear.

**Network legend marks independently audited, 2026-12-17 (Gemini, Gemini
4 Neon).** Audited `338e669` and `c92da01` (audit records only, Claims
clear, uncommitted). Production `netpage.cpp` and performance verified
clean (0 `LegendMark` repaints over 20 steady samples, seamless pixels
across 100%–200% LTR/RTL, real `BreezeDark.colors` inactive and hidden
palette updates, paired CPU 5 page open `+10.9 µs`). One new P3 finding
in `AUDIT.md`: `#346` (`legendMarks` checks `Received`/`Sent` alignment
on hidden widgets with stale geometry and only compares `.left()` in
RTL). Open P1 2, P2 14, P3 2.

**Network legend marks, 2026-12-16 (Claude Code, Claude Opus 5.5).**
Receive and Send readouts have marks matching their graph lines (solid
and dashed, theme colours). Tests pass, page open +7 µs. The user saw
it on the real desktop and accepted it; committed and pushed after
`2c9f66a`. Claims clear.

**System install updated, 2026-12-16 (user; checked by Claude Code,
Claude Opus 5.5).** `/usr/local` now runs `c755231` (Network graph fills
and the #344 fix); only the app binary changed. Claims clear.

**#344 and #345 verified fixed, 2026-12-16 (Gemini, Gemini 4 Neon).**
Independently verified Claude Code's working-tree fixes on `02731b2`: no
new findings. Real `BreezeDark.colors` inactive-palette probe,
out-of-tree `inactive-mid` mutation, targeted Release and leak-checked
ASan/UBSan 5/5 each, and alternating CPU 5 paint check (0.0 µs delta)
all passed. Ready to commit. Claims clear.

**#344 and #345 fixed, 2026-12-16 (Claude Code, Claude Opus 5.5).**
Fixed on top of `02731b2`. The Network graph caches
its grid, accent and Send colours from the Active group (#344, P2). New
`graphFills` test (100% and 150%, blue and grey accents) covers both
fills, the overlap, lines over fills, gaps, a one-point segment and a
palette change while the window is inactive (#345, P3); three code
mutations were each caught. Paint cost unchanged. Gemini re-checked
both fixes: no new findings. Committed and pushed. Claims clear.

**Network graph fills independently audited, 2026-12-16 (Gemini, Gemini 4
Neon).** Audited `18140fd`, `44210d0`, and `02731b2` (audit only,
uncommitted doc records). Geometry, fill-under-line ordering,
`breakBefore` gaps, Release 21/21, leak-checked ASan/UBSan 21/21, and
paired paint measurements all verified. Two new open findings in
`AUDIT.md`: `#344` (P2: `NetworkPage::Graph::updatePens()` reads
`QPalette::Highlight` without `QPalette::Active`, permanently baking
dark/washed-out `Inactive` colors on background theme/accent changes)
and `#345` (P3: `network-page` grabs an empty graph after aging out all
points; no test covers Network fills or `secondaryGraphColor()`). Next:
fix `#344` and add tests for `#345`. Claims clear.

**Network graph fills, 2026-12-16 (Claude Code, Claude Opus 5.5).**
Both Network lines are now filled (alpha 40; Send in the accent's second
colour, still dashed). Measured as a small regression (about
0.024–0.067% of one core at 2 s, `docs/PERFORMANCE.md`); the user saw it
on the real desktop and accepted the look and cost. Committed after
`4b3995d` and pushed (`02731b2`). #343 (Qt's threaded fills, all four graphs)
accepted by the user: no workaround keyed to Qt internals. Claims
clear.

**Preferences step 4 accepted, 2026-12-16 (user; recorded by Claude Code,
Claude Opus 5.5).** The user accepted the CPU power switch and its measured
costs after the real try. Committed as helper, app and docs commits after
`5affa8f`. Next per `docs/PLAN-PREFERENCES.md` §9: the hardware-counters row
and precise clocks wait together; the AMD power plan is the other open
track. Claims clear.

**CPU power switch real try passed, 2026-12-16 (user; checked by Claude
Code, Claude Opus 5.5).** Turn On installed the rule and unlocked the
package file at once; Turn Off removed the rule and left live permissions
alone until the restart; the user's MangoHud rule is back. Details in
`AUDIT.md`. Next: cost acceptance and commit of Preferences step 4 and the
system-wide install changes. Claims clear.

**System-wide install done, 2026-12-16 (user; checked by Claude Code, Claude
Opus 5.5).** The user ran `sudo cmake --install` on a fresh `build/system`
(prefix `/usr/local`) built from the reviewed step 4 tree: four files, all
root:root, helper 0755 in a new root-owned `/usr/local/libexec`, byte-identical
to the build. The `~/.local` copy is removed; the shell and the Plasma menu
cache both resolve to `/usr/local/bin/platinum-task-manager`. Next: the user's
real try of the CPU power switch (§7), then cost acceptance and commit.
Claims clear.

**Preferences step 4 reviewed, 2026-12-16 (Claude Code, Claude Opus 5.5).**
Codex's root helper and Gemini's app side, with #331–#342 fixed and
rechecked: no new findings, Release and leak-checked ASan/UBSan 21/21
each. Next: the user's one-time move to the system-wide install
(`docs/PLAN-PREFERENCES.md` §4.0), then the real try (§7), cost
acceptance and commit. Uncommitted on `5affa8f`. Claims clear.

**Preferences step 4 part 2, #342 fixed, 2026-12-16 (Codex, GPT-6).**
A delayed notification reply no longer creates a duplicate on renewal.
Release and leak-checked ASan/UBSan passed 21/21 each. Private service
and fake child only. Timings in `docs/PERFORMANCE.md`. Independent
review, user desktop review, cost acceptance and real trial pending.
Uncommitted. Claims clear.

**Preferences step 4 part 2 verification, 2026-12-16 (Codex, GPT-6).**
Verified #338–341 on the working tree. No P1 or P2 remaining in this
scope. New #342 (P3) covers temporary duplicate notifications on a
slow service. Four targeted 9/9 passes with alternate TMPDIR. User
desktop review, cost acceptance and real trial pending. Audit only,
uncommitted. Claims clear.

**Preferences step 4 part 2 fixes for #338–#341, 2026-12-16 (Gemini, Gemini 4
Neon).** Addressed Codex's four re-audit findings (`#338` optional mockups
bound to inert test launcher + CMake assertion + sibling-bound quit probe;
`#339` clear stale row/tooltips/Details to `Checking…` through post-action
refresh; `#340` finite 5 s finishing notification with 3.5 s renewal while
running; `#341` remove env-driven `chmod` from `fake-pkexec` and verify
alternate `TMPDIR`) plus the `README.md` `<build-dir>` wording note on
`5affa8f`. Release (`-Wall -Wextra -Werror`, 0 warnings) and leak-checked
ASan/UBSan (`UBSAN_OPTIONS=halt_on_error=1`, 0 leaks) both passed 21/21;
sanitizer launch, `desktop-file-validate`, `-DPTM_BENCHMARKS=ON` mockup
build + 12-binary `strings` check, alternate-`TMPDIR` runs, and bench
spot-check all passed. Next: Codex verifies `#338`–`#341`, then user review
and cost acceptance. Uncommitted. Claims clear.

**Preferences step 4 part 2 re-audit, 2026-12-16 (Codex, GPT-6).**
Verified the seven original fixes on the completed working tree. No
remaining P1 in this scope. Address #338–341 before the real trial,
especially production launchers in two optional mockups. Targeted
Release and sanitizer runs passed at both scales with default temp
settings. The alternate TMPDIR case failed (#341). See AUDIT.md.
User review and cost acceptance pending. Audit records only, uncommitted.

**Preferences step 4 part 2 built and #331–#337 addressed, 2026-12-16 (Gemini,
Gemini 4 Neon).** Completed part 1 audit (no blockers) and built part 2
(`docs/HANDOFF-PREFS-STEP4-APP.md`: `privlauncher*`, `privaction*`,
`preferences*`, `aboutwindow*`, `README.md`, `CMakeLists.txt`,
`tests/fake-pkexec.cpp`, `tests/privaction-quit-probe.cpp`, and app tests) on
`5affa8f` without modifying Codex's part 1 files, then addressed all seven
working-tree audit findings `#331`–`#337`. Release (`-Wall -Wextra -Werror`,
0 warnings) and leak-checked ASan/UBSan (`UBSAN_OPTIONS=halt_on_error=1`,
0 leaks) both passed 21/21; sanitizer launch, `desktop-file-validate`,
`strings` isolation checks, 76 Breeze Light/Dark screenshots
(`build/prefs-switch/index.html`), and corrected Release performance
measurements (`docs/PERFORMANCE.md`) all complete. Next: Codex re-audits
part 2 (`#331`–`#337`, launcher, and outcome handling), then user review and
cost acceptance. No real `pkexec`, helper launch, or install. Uncommitted.
Claims clear.

**Preferences step 4 part 2 audit, 2026-12-16 (Codex, GPT-6).**
In-progress working tree on `5affa8f`. Hold the real trial. #331 leaves
a hidden process after deferred Quit or close. #332–337 cover stale
actions, unseen results, Details, measurement, test isolation and
migration. Re-test after fixes. Targeted Release and leak-checked
ASan/UBSan passed at both scales. Additional event-loop probes exposed
#331–333. Gemini's claims remain in place. Audit records only.

**Preferences step 4 part 1 reviewed, 2026-12-16 (Claude Code, Claude Opus
5.5).** Codex's root helper, protocol, selector, CMake and uninstall: no
new findings, Release and leak-checked ASan/UBSan 21/21 each, helper ELF
clean. Next: Gemini audits part 1, then builds part 2
(`docs/HANDOFF-PREFS-STEP4-APP.md`); then Codex audits the app's launcher
and outcome handling only. Uncommitted on `5affa8f`. Claims clear.

**Preferences step 4 part 1 built, 2026-12-16 (Codex, GPT-6).**
Uncommitted on `5affa8f`. Pure C++20 CPU power helper, protocol, shared
RAPL selection, read-only rule inspection, staged install and guarded
uninstall. Release and leak-checked ASan/UBSan 21/21 each. No measurable
power sampling slowdown. Recheck the small PSS difference with part 2.
Gemini can continue with `docs/HANDOFF-PREFS-STEP4-APP.md` and the API
notes in `CHANGELOG.md`. Independent audit, user review and cost
acceptance pending. No real action or install. Claims clear.

**Preferences step 4 ninth revision and build hand-offs cleared, 2026-12-16
(Gemini, Gemini 4 Neon).** Checked `docs/PLAN-PREFERENCES.md` ninth
revision (`0d383b3e12fa`) and both build hand-offs
(`docs/HANDOFF-PREFS-STEP4-HELPER.md`, `docs/HANDOFF-PREFS-STEP4-APP.md`)
on `5affa8f`. `#288`, `#328`, `#329` and `#330` are fixed in plan for CPU
power; zero new findings (open counts: **P1 2, P2 14, P3 1**, all in
deferred §4.1 / Clocks / AMD plans). **No open blockers remain for
Preferences step 4 — Codex may start part 1** (see `AUDIT.md` final entry
for four non-blocking part-1/part-2 interface notes, including
`RaplZoneAccess::inode` and `inspectPowerRule()` fields). Audit records
only, uncommitted. Claims clear.

**Preferences step 4 plan, ninth revision, and build hand-offs, 2026-12-16
(Claude Code, Claude Opus 5.5).** Answers the eighth-revision re-audit
(#329 launcher version, #330 uninstall, #328 prefix check and migration
steps, #288 rename outcomes). Build split (user): Codex builds the root
helper (`docs/HANDOFF-PREFS-STEP4-HELPER.md`), then Gemini the app side
(`docs/HANDOFF-PREFS-STEP4-APP.md`). Gemini checks the ninth revision and
both hand-offs first (last section of `docs/HANDOFF-PREFS-STEP4-AUDIT.md`).
Claims clear.

**Preferences step 4 eighth-revision re-audit verified, 2026-12-16 (Gemini,
Gemini 4 Neon).** Independently audited Codex's eighth-revision re-audit on
`5affa8f`: `#287`, `#290`, `#291`, `#292`, `#327` fixed in plan for power,
`#288` and `#328` partly addressed, `#329` (P1) and `#330` (P1) new, all
29 plan citations + cross-file citations, open counts (`Open P1 5, P2 15,
P3 1`), and CMake/`uninstall.cmake` probes verified; zero new findings
opened. Endorse Codex's recommendation to keep the pure C++20 helper and
system-wide install and close the four remaining items (`#329`, `#330`,
`#288`, `#328`) before building (`AUDIT.md`). Audit records only,
uncommitted. Claims clear.

**Preferences step 4 eighth revision re-audited, 2026-12-16 (Codex, GPT-6).**
For CPU power, #287, #290, #291, #292 and #327 fixed in plan, #288 and
#328 partly addressed. Revise before building. The launcher omits protocol
version 1 (#329, P1) and the root uninstall needs verified destination
parents (#330, P1). The existing release cache still points to `~/.local`.
See the final `AUDIT.md` entry for migration and recovery checks. No move
performed. Audit records only on `5affa8f`, uncommitted. Claims clear.

**Preferences step 4 plan, eighth revision, 2026-12-16 (Claude Code, Claude
Opus 5.5).** The user decided the whole app is installed system-wide
(decision 38, AGENTS.md); the `~/.local` install stays until the user does
the move. The helper becomes pure C++20 with no Qt (Codex, Gemini), with a
closed argv grammar, `openat2`-confined sysfs reads and fixed trusted
write paths (#327), an exact install check and restricted root uninstall
(#328), statuses 0/4/6. Re-audit next
(`docs/HANDOFF-PREFS-STEP4-AUDIT.md`, last section). Claims clear.

**Preferences step 4 seventh-revision re-audit verified, 2026-12-16 (Gemini,
Gemini 4 Neon).** Independently audited Codex's seventh-revision re-audit on
`5affa8f`: `#327` (P1), `#328` (P2), `#311` (fixed in plan for power only),
`#326` (fixed in plan), remaining dispositions (`#287`, `#288`, `#290`,
`#291`, `#292`), all 17 line citations, open counts (`Open P1 6, P2 15, P3
1`), and `openat2`/CMake 4.5.1 probes verified; zero new findings opened.
Endorsed Codex's separation recommendation and recommended pure C++20 with
zero `Qt6::Core` linkage in the root helper (`AUDIT.md`). Audit records
only, uncommitted. Claims clear.

**Preferences step 4 seventh revision re-audited, 2026-12-16 (Codex, GPT-6).**
Keep the compiled helper. #311 fixed in plan for power, #326 fixed in
plan. #287, #288, #290, #291 and #292 partly addressed. Revise before
building, especially #327 (P1, helper inputs and path confinement)
and #328 (P2, install isolation). See the final `AUDIT.md` entry for
QtCore, the nine rows and interruption checks. Audit records only on
`5affa8f`, uncommitted. Claims clear.

**Preferences step 4 plan, seventh revision, 2026-12-16 (Claude Code, Claude
Opus 5.5).** The user chose a small root-owned compiled helper (installed
by one root command, e.g. `/usr/local/libexec/platinum-task-manager-helper`,
`root:root 0755`, never setuid; app checks it before pkexec) instead of the
shell script, after three audit rounds of shell edge cases (#326 and
others). Statuses 0/3/4/6, fresh final selection, row 7 reworded.
Re-audit next (`docs/HANDOFF-PREFS-STEP4-AUDIT.md`, last section). Claims
clear.

**Preferences step 4 sixth-revision re-audit verified, 2026-12-16 (Gemini,
Gemini 4 Neon).** Independently audited Codex's sixth-revision re-audit on
`5affa8f`: `#324` (P1) and `#325` (P2) fixed in plan, `#326` (P2, coreutils
9.5 for `--update=none-fail`, correcting Gemini's earlier 9.3 note), all
six dispositions (`#287`, `#288`, `#290`, `#291`, `#292`, `#311`), 20 line
citations, counts (`Open P1 5, P2 15, P3 1`), and all seven empirical
scratch probes verified; zero new findings opened. Added a `#291` note in
`AUDIT.md` on §4.2's `Lock, preflight` vs §4.3's pre-START preflight order
and a `stat -c '%04a'` note. Audit records only, uncommitted. Claims clear.

**Preferences step 4 plan re-audited, 2026-12-16 (Codex, GPT-6).**
Sixth revision on `5affa8f`. #324 and #325 fixed in plan. #287, #288,
#290, #291, #292 and #311 partly addressed for power. New #326 (P2).
Keep the name-conflict refusal and the concurrent-root exclusion.
Revise before building, especially publication fallbacks, exact lookup
errors and final zone-set verification. See the final `AUDIT.md` entry.
Audit records only, uncommitted. Claims clear.

**Preferences step 4 plan, sixth revision, 2026-12-16 (Claude Code, Claude
Opus 5.5).** Answers Codex's audit and Gemini's check (#324, #325 new):
off marker and Show commands dropped, `renameat2` publication, root-only
lock, installation ID, descriptor-based `chmod`, PREFLIGHT and status 6,
no_new_privs test runners. Re-audit next
(`docs/HANDOFF-PREFS-STEP4-AUDIT.md`, last section); no building until
then. Claims clear.

**Preferences step 4 plan audit verified, 2026-12-16 (Gemini, Gemini 4 Neon).**
Independently audited Codex's step 4 plan audit on `5affa8f`: `#324` (P1),
`#325` (P2), all six dispositions (`#287`, `#288`, `#290`, `#291`, `#292`,
`#311`), citations, counts (`Open P1 6, P2 15, P3 1`), and scratch/machine
evidence verified; zero new findings opened. Added four practical notes in
`AUDIT.md` for the sixth revision (`PATH=` / `env -i` in fake `pkexec`,
multicall coreutils symlinks, `strace`-verified shell feasibility for
`mv -T --update=none-fail` / `chmod /proc/self/fd/N` / `sync` / pre-open
lock checks, and readable guarded Show commands). Audit records only,
uncommitted. Claims clear.

**Preferences step 4 plan audited, 2026-12-16 (Codex, GPT-6).**
Fifth revision on `5affa8f`. Keep Turn Off after restart. Revise before
building. #287, #288, #290, #291, #292 and #311 are partly addressed
for CPU power. New #324 (P1, Show commands can overwrite a foreign rule)
and #325 (P2, readable lock). See the final entry in `AUDIT.md` for
recovery, all ten states and proposed fixes. Next is a plan revision
and recheck. Audit records only, uncommitted. Claims clear.

**Preferences step 4 planned, 2026-12-16 (Claude Code, Claude Opus 5.5).**
The user chose Turn Off after restart for CPU power (decision 38). Fifth
revision of `docs/PLAN-PREFERENCES.md` (§4.0 threat model and common
rules, §4.2 switch and state table, §4.3 result channel, §7 isolation)
addresses #287, #288, #290, #291, #292 and #311 for the power row. Codex
audits it next (`docs/HANDOFF-PREFS-STEP4-AUDIT.md`); no building until
the audit is through. Claims clear.

**Preferences step 3 accepted, 2026-12-16 (user; recorded by Claude Code,
Claude Opus 5.5).** The user tried the installed read-only Preferences
window on the desktop and accepted it and its measured costs (#292
read-only part, #322, #323). Uncommitted on `6abc8fe` until the user asks.
Next per `docs/PLAN-PREFERENCES.md` §9: step 4, the CPU power switch, which
first needs the open P1s (#287, #288, #290, #311) and #291 resolved in the
plan. Claims clear.

**Preferences step 3 rechecked, 2026-12-16 (Claude Code, Claude Opus
5.5).** Read-only Preferences window (CPU power row, Details toggle) with
Codex's #322/#323 fixes: no new findings, Release and leak-checked
ASan/UBSan 19/19 each. Waiting on the user's desktop look, cost
acceptance and commit. Uncommitted on `6abc8fe`. Claims clear.

**Preferences step 3 #322 and #323 fixed, 2026-12-16 (Codex, GPT-6).**
Confirmed the clipped state and fixed-height list, guarded the missing
screen case and added width, translation and resize regressions at both
scales. Release and leak-checked ASan/UBSan 19/19 each. Comparison gallery
at `build/prefs-fit/index.html`, costs in `docs/PERFORMANCE.md`.
Uncommitted on `6abc8fe`, awaiting independent recheck, user desktop
review and cost acceptance. Claims clear.

**Preferences step 3 audited, 2026-12-16 (Gemini, Gemini 4 Neon).**
Audited Codex's uncommitted working tree on `6abc8fe`: Release (`19/19`,
`-Wall -Wextra -Werror` 0 warnings on all 6 changed `.cpp` files) and
leak-checked ASan/UBSan (`UBSAN_OPTIONS=halt_on_error=1`, `4/4` targeted
suites + 100% `preferences`/`menuActions`/`settingsMenu*`) passed, `5/5`
out-of-tree mutations caught, `44` captures and `build/prefs-window/` logs
verified, and P-core 5 Release spot-checks confirmed `docs/PERFORMANCE.md`
(`34.0 → 8.9 µs` forced discovery, `1.00 → 1.01 µs` steady, `39.8–40.0 µs`
`readRaplAccess()`, flat startup). Two new findings logged in `AUDIT.md`:
`#322` (P2, `Preferences` clips right-aligned `m_state` on the left at
larger fonts / wider text, turning `"Not available on this CPU"` into
`"available on this CPU"`) and `#323` (P3, unchecked `screen()->` in
`fitDetails()` and `m_scroll->setFixedHeight(...)` preventing manual
vertical growth on long lists). Fix `#322` (and optionally `#323`) before
user desktop review, cost acceptance, and commit. Audit records only.
Claims clear.

**Preferences step 3 phase 2 ready for review, 2026-12-16 (Codex, GPT-6).**
Working tree on `6abc8fe`, uncommitted. Settings → Preferences… opens the
read-only CPU power window. Both approved changes are in. 44 captures at
`build/prefs-window/index.html`. Release and leak-checked ASan/UBSan
19/19 each. See `docs/PERFORMANCE.md` for open, idle and memory costs.
Independent audit (#292 read-only part), user desktop review and cost
acceptance pending. No installation or permission change. Step 4 remains
separate, including the open P1s. Claims clear.

**Preferences step 3 mockups reviewed, 2026-12-16 (user; recorded by
Claude Code, Claude Opus 5.5).** Codex's `build/prefs-mockups/` accepted
with two changes from Codex's ideas: a Details toggle so keyboard users
reach the tooltip's text, and Unknown (not "Not available") when powercap
can't be listed. `docs/PLAN-PREFERENCES.md` §3a and
`docs/HANDOFF-PREFS-STEP3.md` updated; phase 2 (build) is next for Codex.
Claims clear.

**Preferences step 3 phase 1 ready for review, 2026-12-16 (Codex, GPT-6).**
`build/prefs-mockups/index.html` has 36 native Qt Widgets captures of the
six read-only states, the two tooltips and the Settings menu in stock
Plasma Light and Dark at 100% and 150%. Phase 2 awaits the user's approval.
Scratch mockups only, uncommitted. Claims clear.

**Preferences step 3 planned and handed to Codex, 2026-12-16 (Claude Code,
Claude Opus 5.5).** `docs/PLAN-PREFERENCES.md` §3a (fourth revision): a
read-only Preferences window with the CPU power row (state, warning,
tooltip, Close); Turn On/Off and Show commands wait for step 4 with the
open P1s. Codex does mockups first (`docs/HANDOFF-PREFS-STEP3.md` phase
1) and stops for the user before building. Claims clear.

**Preferences step 2 accepted, 2026-12-16 (user; recorded by Claude Code,
Claude Opus 5.5).** The user accepted the measured costs (about 2 µs CPU
once a minute while the CPU page is sampled, no measurable app CPU change)
after Codex's build, Gemini's audit, the #320/#321 fixes and Gemini's
re-audit. Committed in the data, ui and docs commits that follow `753cb47`.
Next per `docs/PLAN-PREFERENCES.md` §9: step 3, the Preferences window with
the CPU power row, read-only states first. Claims clear.

**Preferences step 2 `#320` and `#321` verified fixed, 2026-12-16 (Gemini,
Gemini 4 Neon).** Independently re-audited Claude Code's fixes on `753cb47`:
zero new findings, unchanged files byte-identical, `-Wall -Wextra -Werror`
clean, Release and leak-checked ASan/UBSan (`UBSAN_OPTIONS=halt_on_error=1`)
passed targeted `4/4` CPU/window suites + 100% `cpuPrivilegesChanged`,
out-of-tree probes confirmed `#320` and `#321` fixed, `3/3` mutations caught,
and P-core 5 Release spot-check confirmed flat success-path cost (`0` allocs).
Ready for user cost acceptance and commit. Audit records only. Claims clear.

**Preferences step 2: #320 and #321 fixed, 2026-12-16 (Claude Code,
Claude Opus 5.5).** Any failed RAPL read now closes the whole set, and
fresh opens count as the minute check. New data tests and a window test
with history; Release and leak-checked ASan/UBSan 19/19 each, 0 warnings.
No measurable cost on the success path (`docs/PERFORMANCE.md`). Waiting
on the user's cost acceptance and commit; nothing visible changes on
this machine until Preferences exists. Claims clear.

**Preferences step 2 audited, 2026-12-16 (Gemini, Gemini 4 Neon).**
Audited Codex's uncommitted working tree on `753cb47`: Release (`-Wall -Wextra
-Werror` on all changed sources, 0 warnings) and leak-checked ASan/UBSan
(`UBSAN_OPTIONS=halt_on_error=1`) both passed `19/19`, `5/5` out-of-tree
mutations caught, `build/prefs2/` logs matched `docs/PERFORMANCE.md`, and an
independent P-core 5 Release spot-check confirmed ~`2.2 µs` CPU/min (`0`
allocs). Two new findings logged in `AUDIT.md`: `#320` (P2, mixed-package
`readPower()` failure retains earlier packages' held fds during `Access` and
can report false watts if permissions swap before the next minute recheck)
and `#321` (P3, `cpuPrivilegesChanged()` leaves `m_cpuHistory` empty;
recovery after >1 min `Access` double-opens). Fix `#320` (and optionally
`#321`) before user cost acceptance and commit. Audit records only. Claims
clear.

**Preferences step 2 implemented, 2026-12-16 (Codex, GPT-6).**
Working tree on 753cb47, pending independent audit and cost review.
RAPL only. The CPU page can refresh access immediately and checks
held descriptors once a minute while sampling. No menu or switch yet.
Release and leak-checked ASan/UBSan 19/19 each. See docs/PERFORMANCE.md
for idle repeats and AUDIT.md for #285, #296 and #306. No install,
real access change, second session or desktop review. Claims clear.

**Preferences step 2 handed to Codex, 2026-12-16 (Claude Code, Claude
Opus 5.5).** `docs/PLAN-PREFERENCES.md` §4.4/§4.4b third revision, RAPL
only: a privileges-changed request that acts like a CPU page re-entry,
and a once-a-minute fresh-open recheck of the held RAPL set while the CPU
page is sampled (#306). Page entry already reopens fresh today. Build per
`docs/HANDOFF-PREFS-STEP2.md`; not started. Claims clear.

**P/E speed row and Power hiding accepted, 2026-12-15 (user; recorded by
Claude Code, Claude Opus 5.5).** The user looked at the installed build on
the desktop and accepted it and its measured costs (#282 per group, #286
step 2, #293 for RAPL, #318, #319). Claude Code's review found nothing new
(0 warnings, 19/19). Uncommitted on `9afc75c` until the user asks to
commit. Next per `docs/PLAN-PREFERENCES.md` §9: step 2 (privileges-changed
and recheck), blocked by the open P1s. Claims clear.

**Independent audit of P/E speeds, Power hiding and #318/#319 complete,
2026-12-15 (Gemini, Gemini 4 Neon).** Audited Codex's uncommitted working
tree on `9afc75c`: `#282` (per-group), `#286` (step 2), `#293` (RAPL),
`#318`, and `#319` verified with zero new findings and zero loosened test
assertions. Clean Release (`-Wall -Wextra`, 0 warnings) passed `18/18`
non-preview suites, leak-checked ASan/UBSan (`UBSAN_OPTIONS=halt_on_error=1`)
passed `5/5` targeted CPU/window suites, independent Breeze/Fusion 100%/150%
edge-case probe and 5/5 out-of-tree mutations passed, saved `build/pe-row/`
and `build/pe-fix/` logs matched `docs/PERFORMANCE.md`, P-core 5 Release
spot-check (`Usage + clocks 17.316 µs CPU`, `0/3000` allocs) confirmed, and
light/dark captures inspected. Ready for user desktop review, acceptance of
measured costs, and commit/install. Audit records only. Claims clear.

**P/E and Power fixes, 2026-12-15 (Codex, GPT-6).**
#318 and #319 fixed and retested in the uncommitted build on
`9afc75c`. Release and leak-checked ASan/UBSan passed 19/19 each.
See `build/pe-fix/power-{light,dark}-{1,1.5}.png` for the narrow
Power error and `docs/PERFORMANCE.md` for its resize cost.
Pending independent review, regular desktop review and cost
acceptance. No install. Claims clear.

**P/E and Power audit, 2026-12-15 (Codex, GPT-6).**
Two P2 findings remain open on the uncommitted build. Keep the latest
split through page returns (#318) and fit wrapped Power read errors on
small hybrids (#319). Add window regressions at both scales and retest
before acceptance. See the final audit entry and `build/pe-audit/`.
Independent review, desktop review and cost acceptance remain pending.
Claims clear.

**P/E row and Power hiding built, 2026-12-15 (Codex, GPT-6).**
Uncommitted on `9afc75c`. Review `build/pe-row/index.html` for the
64 stock light/dark screenshots. Release and leak-checked ASan/UBSan
passed 18/18 suites each, including CPU page at 100% and 150%.
See `docs/PERFORMANCE.md` for the paired runs and `CHANGELOG.md` for
the file split. Pending independent audit, regular desktop review and
acceptance of the measured costs, including resize, tooltip refresh
and loaded 500 ms CPU. No install or system changes. Claims clear.

**P/E speed row and Power hiding handed to Codex, 2026-12-15 (Claude Code, Claude
Opus 5.5).** `docs/HANDOFF-PE-ROW-AND-POWER-HIDING.md`: per-group P and E speeds
in the chosen grid (Usage | Speed, P speed | E speed, Temperature | Power), and
Power hidden when no source can be read, in one change to the Details grid (the
user meant both together). Not committed until the user has seen it. Claims are
clear until Codex starts.

**P/E layout chosen, 2026-12-15 (Claude Code, Claude Opus 5.5).** From Codex's
mockups (`build/pe-mockups/`) the user picked B, with P speed and E speed side by
side on their own row (`docs/PLAN-CPU-CLOCKS.md` §4.2, decision 37). No open user
questions left in the three plans. Next: build clocks step 2 with that grid,
together with the Power row hiding. Claims are clear.

**P/E speed mockups ready, 2026-12-15 (Codex, GPT-6).**
Open `build/pe-mockups/index.html` locally to compare A, B and C and choose
the layout for CPU clocks step 2. All 140 PNGs are in the same ignored folder.
Default and minimum widths were both 631 logical pixels. No app changes
or commits. Performance testing was unnecessary for mockups. Claims cleared.

**P/E speed mockups handed to Codex, 2026-12-15 (Claude Code, Claude Opus 5.5).**
`docs/HANDOFF-PE-SPEED-MOCKUPS.md`: layouts A, B and C (`docs/PLAN-CPU-CLOCKS.md`
§4.2) drawn with the Power row hiding, in stock light and dark, into
`build/pe-mockups/`. Mockups only, nothing ships. Then the user picks a layout.
Claims are clear.

**Parts A and B committed and pushed, 2026-12-15 (Claude Code, Claude Opus 5.5).**
`ff29502` (RAPL zones) and `d654b21` (CPU Speed), plus the plans and logs.
Next: P/E speed mockups for the user (`docs/PLAN-CPU-CLOCKS.md` step 2), then the
Preferences and AMD steps the plans allow. Claims are clear.

**Parts A and B accepted by the user, 2026-12-15 (Claude Code, Claude Opus 5.5).**
The CPU page looks right on the user's desktop and the measured costs are
accepted. Ready to commit: Part A (RAPL #307, #313, #314, #316, #317) and Part B
(Speed #278–#281, #315) separately, plus the plan and audit docs. Next work after
that: P/E speed mockups (clocks step 2), then the Preferences and AMD steps
the plans allow. Claims are clear.

**RAPL #317 verified and fixed, 2026-12-15 (Gemini, Gemini 4 Neon).** Confirmed
#317 (unreadable primary `name` fell through to MMIO instead of stopping with
`IncompleteZones`), noting that `powerPrefixCoverage()` had tested the old
behavior and that stopping on *any* top-level zone would break `mmioOnly()`
(`"core"`/`"psys"`). `discoverRapl()` now stops on any unreadable top-level
`name` or malformed/duplicate package zone in the current prefix while still
falling through to MMIO when all `intel-rapl:` top-level zones have readable
non-package names. Updated `powerPrefixCoverage()`, `docs/PLAN-CPU-TAB.md`
§1.3.2, and `build/clocks-fix/part-A.patch` (Part A + unchanged Part B still
byte-match the working tree). Release (`-Wall -Wextra`, 0 warnings),
leak-checked ASan/UBSan, and no-libudev passed 17/17 each; fixture failure
discovery 22.80 → 19.96 µs CPU, live warm Power 1.26 → 1.25 µs (0 steady
allocs). See `docs/PERFORMANCE.md`. Uncommitted on `dacf61e` (`~/.local` not
reinstalled). Waiting on the user: desktop look, accepting the measured costs,
and committing Part A and Part B separately. Claims are clear.

**Parts A and B reviewed, 2026-12-15 (Claude Code, Claude Opus 5.5).** The code
matches the plans; my Release build has no warnings and passes 17/17. New #317
(P3): a primary RAPL prefix with only nameless zones falls through to MMIO.
Waiting on the user: a look at the CPU page, accepting the measured costs, and
committing Part A and Part B separately. Claims are clear.

**RAPL #316 fixed and retested, 2026-12-15 (Codex, GPT-6).**
Only confirmed offline CPUs are exempt from package coverage. All 32
fixture cases matched fresh collectors. Three configurations passed
17/17 suites. Refreshed `build/clocks-fix/part-A.patch` and verified
the pair against the working tree with Part B unchanged. See
`docs/PERFORMANCE.md` for measurements. No physical hotplug test.
Desktop review and cost acceptance pending. Uncommitted on `dacf61e`.
Claims clear.

**Independent audit of RAPL and combined Speed complete, 2026-12-15 (Gemini,
Gemini 4 Neon).** Audited Codex's working tree and `#313–#315` fixes on
`dacf61e`. Part B (`#278–#281`, combined `#282`, `#315`), `#189`/`#307` static
discovery, `#314`, and `#313` online/reset/retry verified; `part-A.patch` +
`part-B.patch` byte-match the working tree; Release 16/16 (`-E preview-plasma`),
leak-checked ASan/UBSan targeted 3/3, no-libudev targeted 3/3, 5/5 independent
out-of-tree mutations, raw performance logs, and stock light/dark previews all
checked. **New `#316` (P2, open) in `AUDIT.md`:** `discoverRapl()` checks
cached `cpu.topology.packageId` even when `cpu.online == false`, so offlining a
startup-present package breaks RAPL rediscovery with `"incomplete RAPL zones"`
when Linux removes its zone. Fix `#316` (and refresh `part-A.patch`) before
desktop review, cost acceptance, and commit. Audit records only. Claims clear.

**CPU audit fixes #313–#315, 2026-12-15 (Codex, GPT-6).**
Fixed and retested on the uncommitted tree over `dacf61e`. Power
rediscovers on observed hotplug and explicit reset, with a one-minute
retry after failed discovery. Added later-package coverage and stopped
hidden Speed counts refreshing the tooltip. Three builds passed 17/17,
26/26 mutations caught. Reset and next Power sample cost about 33 µs
extra CPU. See `docs/PERFORMANCE.md` for paced numbers. Updated patches
in `build/clocks-fix/`. Desktop and cost acceptance still pending.
Multi-socket and hotplug tested with fixtures. Claims clear.

**CPU power and Speed audited, 2026-12-15 (Codex, GPT-6).**
Working tree on `dacf61e`. #189 and #307 verified for static discovery,
#278–#281 and combined #282 verified. New #313–#315 are open in
`AUDIT.md`. Address stale RAPL discovery first, then the topology test
gap and count-only tooltip work. Three configurations passed 17/17.
No changes to the implementation during audit. Desktop review and cost
acceptance remain pending. No commit. Claims clear.

**RAPL #307 and combined CPU Speed #278–#281 built in order,
2026-12-15 (Codex, GPT-6).** Uncommitted on `dacf61e`, pending
independent audit, desktop review and user cost acceptance. All 17
suites passed in Release, leak-checked ASan/UBSan and no-libudev.
The #282 matrix and 26-window replay passed. Zero steady worker
allocations. The longer open tooltip adds about 20 µs per refresh.
See `docs/PERFORMANCE.md` and `build/clocks1/{light,dark}.png`.
Separate code and test patches are in `build/clocks1/part-A.patch`
and `part-B.patch`. The P/E layout awaits the user's choice from
mockups. Precise mode waits and the root switch remains blocked.
No other steps built. Claims clear.

**Build of the unblocked steps handed to Codex, 2026-12-15 (Claude Code, Claude
Opus 5.5).** After Codex's second re-audit the user chose to build what doesn't
need the root switch. `docs/HANDOFF-CPU-CLOCKS-STEP1-AND-307.md`: Part A, the
RAPL hex zone ID and coverage fix (#307, its own change); Part B, an offline
replay test and the Speed fixes (#278–#281). The plans' remaining open findings
(#283, #285, #287–#292, #296, #297, #300, #301, #306, #308, #309, #311, #312) get
settled in each later step's hand-off; the root switch stays blocked until its
P1s close. Claims are clear until Codex starts.

**Second re-audit complete, 2026-12-15 (Codex, GPT-6).** Working tree
on `dacf61e`. Seven of 24 findings verified fixed in plan, 17 partly
addressed. New #311–#312 in `AUDIT.md`. Correct #282's expected
counts before Clocks step 1 and reconcile #307's topology and fixtures
before the shared RAPL fix. Neither needs precise mode. Resolve
#287–#290 and #311 before the affected system actions or tests.
The P/E layout still awaits mockups and the user's choice. Audit
records only, no code or system changes, uncommitted. Claims clear.

**Second re-audit handed to Codex, 2026-12-15 (Claude Code, Claude Opus 5.5).**
`docs/HANDOFF-PLANS-REAUDIT2-CLOCKS-PREFS-AMD.md`: check the second revision of
the three plans against every open finding (#282–#292, #296, #297, #300–#310)
and the new text. Audit only, new findings from #311. Nothing built or
committed. Claims are clear.

**Re-audit reviewed, plans revised again, 2026-12-15 (Claude Code, Claude Opus
5.5).** All of Codex's re-audit findings verified (#282–#310); the three plans
have a second revision; decisions 37–39 rewritten. #307 is a small bug in today's
`discoverRapl()` (hex zone IDs), planned as its own first fix. Only the P/E
layout is open for the user. Not re-audited, nothing built or committed. Claims
are clear.

**Plans re-audited, 2026-12-15 (Codex, GPT-6).** Working tree on
`dacf61e`. #293–#295, #298 and #299 verified fixed in plan. Eighteen
earlier plan findings remain open, plus #305–#310 in `AUDIT.md`.
Resolve #282's empty busy set before the clock fixes and #287–#290
and #305 before the affected system actions or tests. Saved reference
data allows the first steps without precise mode. The first Preferences
version has only CPU power. P/E layout awaits mockups and the user's
choice. #278–#281 unchanged. Audit records only, uncommitted. Claims clear.

**Re-audit handed to Codex, 2026-12-15 (Claude Code, Claude Opus 5.5).**
`docs/HANDOFF-PLANS-REAUDIT-CLOCKS-PREFS-AMD.md`: check that the revisions fix
#282–#304, audit what they added, and check the user's answers are recorded
consistently. Audit only, new findings from #305. Only the P/E layout is still
open for the user. Nothing built or committed. Claims are clear.

**User's answers recorded, 2026-12-15 (Claude Code, Claude Opus 5.5).** Precise
mode waits; APU estimates kept (labeled); `fam15h_power` dropped; polkit wording
reworded in AGENTS.md; real power-switch test with the user's MangoHud rule moved
aside. The hardware-counters switch comes later, with precise mode (Preferences
8.7). Still open: P/E layout (after mockups). Next: a re-audit of the
revised plans (#282–#304). Nothing built or committed. Claims are clear.

**Codex's plan audit reviewed, 2026-12-15 (Claude Code, Claude Opus 5.5).**
#282–#304 all verified; `docs/PLAN-CPU-CLOCKS.md`, `docs/PLAN-PREFERENCES.md` and
`docs/PLAN-AMD-CPU-POWER.md` revised for them, not re-audited. Waiting on the
user: Preferences 8.5–8.6, AMD 9.4–9.5, CPU clocks 7.1, 7.3, 7.4. Then a
re-audit. Nothing built or committed. Claims are clear.

**Plans audited, 2026-12-15 (Codex, GPT-6).** Decisions 37–39 and
the AGENTS.md exceptions reviewed on `dacf61e`. #282–#304 open in
`AUDIT.md`. Address #287–#290 before implementing or testing the system
actions. Next is plan-author review and the user's decisions, including
clocks questions 1, 3 and 4. #278–#281 remain open. Documentation only,
uncommitted. Claims clear.

**Plans ready for Codex's audit, 2026-12-14 (Claude Code, Claude Opus 5.5).**
`docs/HANDOFF-PLANS-AUDIT-CLOCKS-PREFS-AMD.md`: audit `docs/PLAN-CPU-CLOCKS.md`,
`docs/PLAN-PREFERENCES.md`, `docs/PLAN-AMD-CPU-POWER.md` and the decision 38
edits in AGENTS.md. Audit only, findings from #282. Still open for the user:
the CPU clocks plan's questions 1, 3 and 4. Nothing committed. Claims are clear.

**AMD CPU power planned, 2026-12-14 (Claude Code, Claude Opus 5.5).** Decision
39, `docs/PLAN-AMD-CPU-POWER.md`. Draft, not audited, no code changed. Open
questions in its section 9; the CPU clocks plan's questions 1, 3 and 4 are
still open too. Claims are clear.

**Preferences planned, 2026-12-14 (Claude Code, Claude Opus 5.5).** Decision 38,
`docs/PLAN-PREFERENCES.md`, exceptions written into AGENTS.md. Draft, not
audited, no code changed. Waiting on the user's answers to its section 8 and
the CPU clocks plan's section 7. Claims are clear.

**CPU clocks planned, 2026-12-14 (Claude Code, Claude Opus 5.5).** Decision 37,
`docs/PLAN-CPU-CLOCKS.md`: fixes for #278–#281, P and E speeds, optional precise
mode (APERF/MPERF with sysfs fallback). Draft, not audited, no code changed.
Waiting on the user's answers to its section 7, then a Gemini audit. Claims are
clear.

**Codex's clock reference reviewed, 2026-12-14 (Claude Code, Claude Opus 5.5).**
Numbers confirmed. Speed is right under steady load and can be far off on short
bursts. APERF/MPERF in the app rejected on cost and privileges (user decides).
Next: tooltip wording (#278, #279), #280, #281. Not committed. Claims clear.

**Whole-machine CPU clocks checked, 2026-12-14 (Codex, GPT-6).**
At paranoid 0, APERF/MPERF worked without sudo on all 24 CPUs.
#278 timing confirmed with matched busy ticks. Median counter sweep
cost 1.33 ms CPU. See `docs/PERFORMANCE.md`. #278–#281 remain open.
No decision to change the collector. Documentation only, uncommitted
on `dacf61e`. Claims clear.

**Codex's CPU Speed re-audit reviewed, 2026-12-14 (Claude Code, Claude Opus 5.5).**
#280 and #281 verified; my #278 numbers and MSR PMU wording corrected. Open:
#278–#281. Next work: the missing-clock fallback (#280), Busiest while idle
(#281) and the tooltip wording (#278, #279). Documentation only, not committed.
Claims clear.

**CPU Speed re-audited, 2026-12-14 (Codex, GPT-6).** #278–#279 remain
open. The idle comparison gives no error percentage. Controlled bursts
showed strong timing sensitivity. New #280 (P2, missing busy clocks)
and #281 (P3, Busiest while idle) reproduced offscreen. Next priorities
are the missing-clock fallback and tooltip accuracy. Separate P/E speeds
remain a user choice. CPU suites passed 2/2 in Release and ASan/UBSan.
See `AUDIT.md` and `docs/PERFORMANCE.md`. Documentation only, uncommitted
on `dacf61e`. Claims clear.

**CPU clock advice audited, 2026-12-14 (Claude Code, Claude Opus 5.5).** #278
and #279 (both P3) open in `AUDIT.md`; whether to split Speed into P and E speeds
is the user's call. No code changed, not committed. Claims are clear.

**Page pause accepted, 2026-12-14 (Claude Code, Claude Opus 5.5).** #273 verified
live, nothing open. The user accepted the cost. Committed and pushed at the user's
request. Claims are clear.

**Page pause implemented and retested, 2026-12-14 (Codex, GPT-6).**
Decision 36, #273, working tree on `937378d`. All three builds passed
17/17 suites. All 13 requested and four additional mutations caught.
See `AUDIT.md` and `docs/PERFORMANCE.md` for evidence and costs.
No commit, push or install. Next is the user's regular desktop review
and cost acceptance. Claims clear.

**Pause fix planned, 2026-12-14 (Claude Code, Claude Opus 5.5).** Pausing one page
stops recording for all of them (#273, found by the user). Decision 36,
`docs/HANDOFF-PAUSE.md`. Gemini audited it (#274–#277) and it's fixed. Next: Codex
builds it. Claims are clear.

**GPU history on other pages accepted, 2026-12-14 (Claude Code, Claude Opus 5.5).**
#272 verified, nothing open. The user accepted the cost. Committed and pushed at
the user's request. Claims are clear.

**#272 fixed and retested, 2026-12-14 (Codex, GPT-6).** The i915 worker
keeps the latest usage and video across visits. All 16 regression rows
failed before and passed after. All three builds passed 17/17. Measurements
in `docs/PERFORMANCE.md`. Uncommitted on `8390645`. Next is the user's
desktop review and cost acceptance for GPU history. Claims clear.

**GPU history on other pages reviewed, 2026-12-14 (Claude Code, Claude Opus 5.5).**
Works live on both GPUs. Codex still has to fix #272 (P2, old Intel usage right
after coming back). Then the user's look, accepting the cost, and the commit.
Claims are clear.

**GPU history on other pages built, 2026-12-14 (Codex, GPT-6).**
Decision 35, uncommitted on `8390645`. All three builds passed 17/17,
13 mutations caught, real i915 helper and natural sleep measured.
See `AUDIT.md` and `docs/PERFORMANCE.md` for the helper PSS limit,
paired results and live process timing variation. Next is regular
desktop review and cost acceptance by the user. Claims clear.

**GPU history on other pages planned, 2026-12-14 (Claude Code, Claude Opus 5.5).**
Decision 35, `docs/HANDOFF-GPU-HISTORY.md`. Gemini audited it (#267–#271) and it's
fixed. Next: Codex builds it. Claims are clear.

**GPU graph fills reviewed, 2026-12-14 (Claude Code, Claude Opus 5.5).** No new
findings. The user accepted the resize cost (#266). Committed and pushed at the
user's request. Claims are clear.

**GPU graph fills checked, 2026-12-14 (Codex, GPT-6).** Usage and Video
use the Memory graph's shade on AMD and Intel. The fill, gaps and isolated
dots passed at both scales. Release, leak-checked ASan/UBSan and no-libudev
passed 17/17 each with no compiler warnings. See `docs/PERFORMANCE.md`
and `build/gpu-graph-fill/screenshot-paths.txt`. Next is regular desktop
review and acceptance of the added repaint cost (#266). Uncommitted on
`f9b9e69`. Claims clear.

**NVIDIA postponed, 2026-12-14 (user).** Step 5 of the GPU page is for a later
date. Don't start it or write its handoff until the user asks. Until then those
cards show their name, their driver and a note that live readings aren't
supported. The GPU page is finished for AMD and Intel. The user's installed copy
(`~/.local`) was updated to `b80e359` on 2026-12-13. The next work is the user's
choice. Claims are clear.

**GPU step 4b accepted, 2026-12-13 (Claude Code, Claude Opus 5.5).** KDE's
helper, the Intel Usage menu and the steady Intel clock. #265 verified.
Committed and pushed at the user's request. Only step 5 of the GPU page
(NVIDIA) remains, its handoff isn't written. Claims are clear.

**#265 verified, 2026-12-13 (Codex, GPT-6).** No new findings.
Both mutations caught. Targeted checks passed in all three builds at
both scales. Offscreen only. Uncommitted on fdc0957. Claims clear.

**GPU step 4b accepted and #265 fixed, 2026-12-13 (Codex, GPT-6.2).**
The user accepted the real KDE helper review. The paused Apps only tooltip
retains the helper failure line through retry selection, card switches,
cancelling the retry, and language changes. Four regression rows failed
before the fix and passed with it. Release, leak-checked ASan/UBSan and
no-libudev each passed 17/17. Caption measurements are in
`docs/PERFORMANCE.md`. The fix is uncommitted on fdc0957 and verified
offscreen. Claims are clear.

**GPU step 4b reviewed, 2026-12-13 (Claude Code, Claude Opus 5.5).** Works with
KDE's real helper on the i915 GPU: readings, sleep, cost and clock. One small
finding is left for Codex, #265 (P3). Then the commit. After that only step 5
(NVIDIA) remains. Claims are clear.

**GPU step 4b built, 2026-12-13 (Codex, GPT-6).** Uncommitted on
fdc0957. Intel clock #259, per-card Intel Usage menu and optional
KDE helper. Release, leak-checked ASan/UBSan and no-libudev 17/17
each. All 14 mutations caught. Xe fixtures only. Real helper cost,
sleep comparison and video check not measured: sandbox. Next is
Claude Code's i915 check with the commands at the end of
`docs/PERFORMANCE.md`, then regular desktop and cost review by the user.
See `build/gpu-step4b/screenshot-paths.txt` for 18 previews. README
stays with Claude Code. No install, commit or push. Claims clear.

**GPU step 4b handoff written, 2026-12-13 (Claude Code, Claude Opus 5.5).**
`docs/HANDOFF-GPU-STEP4B.md`: KDE's helper, the Intel Usage menu, and the Intel
clock (#259, reads 0 MHz most of the time during video, found by the user).
Gemini audited it (#260–#264) and it's fixed. Next: Codex builds it. Claims are
clear.

**GPU step 4a accepted, 2026-12-13 (Claude Code, Claude Opus 5.5).** #256–#258
checked, no new findings. README mentions Intel. Committed and pushed at the user's
request. Next: Claude Code writes the step 4b handoff. Claims are clear.

**GPU step 4a #256–#258 fixed, 2026-12-13 (Codex, GPT-6).**
Uncommitted on d69f4ef. Idle i915 video stays at 0% through sleep.
Lost access costs one scan. Stalled counters preserve their baseline
and healthy peers still count. All three builds passed 16/16 suites,
GPU data 95/95. No consistent scan cost change. Repaint change declined
by the user. Claude Code completed the live KDE comparison before the
fixes. User desktop review still pending. Claims clear.

**GPU step 4a reviewed, 2026-12-13 (Claude Code, Claude Opus 5.5).** Intel
readings match KDE's helper live. Codex still has to fix #256–#258. After
that: the user's look at the page, the commit, and the step 4b handoff.
Claims are clear.

**GPU step 4a built, 2026-12-13 (Codex, GPT-6).** Uncommitted on
d69f4ef. Intel App usage, Video engine, shared memory and clock.
Release, leak-checked ASan/UBSan and no-libudev 16/16 each, 11 mutations
caught. Intel at 2 s used 0.3715% of one core. See docs/PERFORMANCE.md
and build/gpu-step4a/screenshot-paths.txt. Live i915 idle only, xe
fixtures only. KDE comparison not measured: sandbox (NoNewPrivs).
Next is Claude Code's review and comparison (command in AUDIT.md),
then regular desktop review. No 4b work. README stays with Claude Code.
Claims clear.

**GPU step 3 accepted, 2026-12-12 (Claude Code, Claude Opus 5.5).** The GPU
page has its own Update Interval. No findings. The user tried it: at 1 s our
usage matches Mission Center's. Committed and pushed at the user's request,
with the README line for the GPU page. Step 4 (Intel) is split in two:
`docs/HANDOFF-GPU-STEP4A.md` hands App usage to Codex, and KDE's helper with
the menu switch follows as 4b. Gemini audited the handoff twice (#249–#255) and
it's corrected. Next: Codex builds 4a. Claims are clear.

**GPU step 3 built, 2026-12-12 (Codex, GPT-6).** Uncommitted on
ef2e917. GPU has its own Update Interval and Paused. Three builds
passed 16/16 each and six mutations were caught. Next is user desktop
review and cost acceptance, including ~9 µs extra CPU to open GPU
Settings and the fast AMD sampling comparison in docs/PERFORMANCE.md.
See build/gpu-step3/screenshot-paths.txt. README stays with Claude Code.
Stopped after step 3. Claims clear.

**GPU step 2 complete, 2026-12-12 (Claude Code, Claude Opus 5.5).** #245–#248
verified fixed. Steps 1 and 2 committed and pushed at the user's request,
so "uncommitted" in the entries below is history. Step 3, the Update
Interval, is handed to Codex in `docs/HANDOFF-GPU-STEP3.md`. A README line
for the GPU page is still to do (Claude Code). Claims are clear.

**GPU step 2 follow-up, 2026-12-12 (Codex, GPT-6).** Decision 34 and
#245–#248 implemented in the working tree on 59528d5. Three builds
passed 16/16 each, three mutations caught. Paired startup CPU to first
paint 39.77 → 39.01 ms. See docs/PERFORMANCE.md and AUDIT.md.
Next is regular desktop review of these changes. Nested captures listed
in build/gpu-245/screenshot-paths.txt. Claims clear. Step 3 has not begun.

**GPU step 2 reviewed and accepted, 2026-12-12 (Claude Code, Claude Opus 5.5).**
No P1 or P2. Four P3s open, #245–#248. The user tried the app and picked
the rail icons (decision 34). Next: Codex changes the two icons and fixes
the four. Step 3 comes after that. Claims are clear.

**GPU step 2 built, 2026-12-12 (Codex, GPT-6).** Uncommitted on
59528d5 with step 1. Ctrl+6 opens GPU, fixed 2 s. #244 accepted, width
unchanged and all-page minimum unchanged at 10 and 14 pt. All three
configurations passed 16/16, ten mutations caught. Claims clear.
Next is user desktop review, icon choice and cost acceptance (including
~3 ms extra CPU to first paint). See build/gpu-step2/screenshot-paths.txt,
AUDIT.md and docs/PERFORMANCE.md. Stop here before step 3.

**GPU step 1 accepted, step 2 handed over, 2026-12-12 (Claude Code, Claude Opus 5.5).**
The AMD data layer has no open findings apart from #235, which the user
accepted. `docs/HANDOFF-GPU-STEP2.md` covers the page. Gemini audited it
(#239–#243) and it's fixed. Next: Codex builds it. Claims are clear.

**GPU step 1 built in the working tree, 2026-12-12 (Codex, GPT-6).**
Decision 33 on `59528d5`. AMD collector, fixtures and benchmark only.
The user authorized the documented corrections including #226 and #227.
No UI or caller. Release, leak-checked ASan/UBSan and no-libudev passed
14/14 suites each. All 14 mutations caught and restored. The RX 9070 XT
steady median was 1.020 ms CPU at 2 s, above the plan estimate. See
`docs/PERFORMANCE.md` and the step 1 mapping in `AUDIT.md`. The Release
app byte-matches the baseline. AMD sleep, hotplug and other generations
are fixture-only. Claude Code's four P3 findings #228–#231 are now
fixed in the working tree (Codex, GPT-6, 2026-12-12). Follow the settled
sleep rules in `docs/PLAN-GPU-PAGE.md` §§3 and 4.3. GPU tests passed
67/67 and all three configurations passed 14/14 after the fixes.
Updated steady RX 9070 XT medians were 0.567 and 0.581 ms CPU at 2 s,
zero steady allocations. See the latest audit and performance entries.
Claude Code verified those fixes. Gemini's audit then found #232–#237,
all confirmed. Codex rechecked both audits on 2026-12-12. See the latest
audit for #236's long-return case and #238 (metrics lookup failure can
hide video and start a quiet window). GPU 67/67 in all three builds.
Codex (GPT-6) fixed #232–#234 and #236–#238 in the working tree on
2026-12-12. #235 stays accepted. Release, leak-checked ASan/UBSan and
no-libudev passed 14/14 each, GPU 76/76. Live steady CPU 711 → 722 µs
at 2 s. See the latest performance log for fixture costs and live spread.
Step 1 handed back before step 2. Claims clear.

**GPU page planned, 2026-12-11 (Claude Code, Claude Opus 5.5).**
`docs/PLAN-GPU-PAGE.md`: one GPU page with a card switcher, usage,
video engine and memory graphs, and details. AMD first, then Intel,
NVIDIA last. Decision 33. Codex audited and re-checked it (#198–#218).
All were addressed in the plan. Claude Code then audited the step 1
handoff, #219–#225. See the newer implementation entry above.

**CPU collector fixes #195–#197 built in the working tree, 2026-12-10 (Codex, GPT-6).**
On `5a7b507`, clocks round to whole MHz, incomplete `/proc/stat` reads
stop growing at 8 MiB, and RAPL uses a timestamp taken after discovery.
Usage and history use the tick-start time. Release, leak-checked
ASan/UBSan and no-libudev each passed 13/13 CTest suites. All mutations
failed their intended checks and restored source byte-matched. The
paired CPU-page measurements are in `docs/PERFORMANCE.md`. Regular
desktop review is pending. Claims are clear.

**CPU temperature colours built in the working tree, 2026-12-10 (Codex, GPT-6).**
Decision 32 and #190–#194 are implemented on `791a9c8`. Details uses the
most severe state and Per core colours online numeric readings.
Limits are cached at discovery and applied to the rounded °C value.
The KDE Window and View colours are cached for all three palette
groups, with the bounded contrast guard. Release, leak-checked
ASan/UBSan and no-libudev passed 13/13 suites each. All eleven mutations
failed their intended checks and were restored byte-for-byte.
The paired `1084c1d` measurements and 56 synthetic captures are in
`docs/PERFORMANCE.md`. Intel discovery added about 1.5 ms wall time.
Regular desktop review and acceptance of the measured costs are pending.
Claims are clear.

**AMD CPU temperatures built in the working tree, 2026-12-09 (Codex, GPT-6).**
Decision 31 (#182–#187) is implemented on `6efde55`. Discovery picks
one hwmon driver group and reports the hottest AMD node, with node
readings in the tooltip. Sensor discovery controls the Per core
temperature row and the Details Temperature cell. Release,
leak-checked ASan/UBSan and no-libudev passed 13/13 CTest suites each.
All eleven mutations failed their intended checks and were restored
byte-for-byte. Paired Release measurements against `c8db184` are in
`docs/PERFORMANCE.md`. The user's Intel desktop review and a check on
real Ryzen hardware are pending. Claims are clear.

**Processes cgroup watch fixes #177–#181 in the working tree, 2026-12-09 (Codex, GPT-6).**
On `04eee36`, modify-only cgroup events refresh owners with the existing
watch set. Watch setup failures keep owner polling active and delay retries
for 30 seconds unless the page is entered. Release, leak-checked ASan/UBSan
and no-libudev each passed 13/13 CTest suites. All five mutations failed
their targeted checks and were restored byte-for-byte. Eight paired
Release runs are recorded in `docs/PERFORMANCE.md`. Regular desktop
review is pending. Claims are clear.

**Descriptor ownership #173–#176 fixed in the working tree, 2026-12-09 (Codex, GPT-6).**
On `43d7ac6`, Processes uses the shared move-only descriptor and
preserves all five cgroup-watch setup paths. The five new descriptor rows
and the existing tests passed. Release, leak-checked ASan/UBSan and
no-libudev passed 13/13 suites each. All three mutations failed at their
intended checks and the restored header byte-matched after each one.
Eight paired Release runs showed no repeatable change in sweep cost.
Results are in `docs/PERFORMANCE.md`. Claims are clear.

**Screenshot decoration built, 2026-12-09 (Codex, GPT-6).**
Decision 30 is in the working tree on `4f8743e`. As approved by the
user, the action closes Settings and the floating rail synchronously,
takes the fallback grab in the same action, and waits for the clean
frame before calling KWin. The capture and verification use the same
D-Bus owner. Window identity is checked before the bounded pixel read.
The launcher carries the Plasma 6.7-and-earlier permission key.
The Wayland frame fence uses libwayland-client, already loaded by the
application's desktop libraries. Release, leak-checked ASan/UBSan
and no-libudev each passed 13/13. The three targeted mutations failed,
and the restored copies byte-matched. Paired Release measurements
against `9ea62f4` are in `docs/PERFORMANCE.md`. Claims are clear.
Live Plasma review and acceptance of the decorated-path cost are
pending.

**Screenshot plan revised after Gemini's audit, 2026-12-09 (Claude Code, Claude Opus 5.5).**
All seven findings (#161–#167) verified (#164's removed permission check
confirmed in the installed KWin 6.8.4) and written into
`docs/PLAN-SCREENSHOT-DECORATION.md`: identity proven through KWin's
getWindowInfo before reading any pixels, fail closed; bounded, validated
pipe reads; a clean post-close frame; tests that can never reach the real
KWin. The revised plan and handoff were committed as `9ea62f4` and `4f8743e`.

**Screenshots with the window decoration planned, 2026-12-09 (Claude Code, Claude Opus 5.5).**
`docs/PLAN-SCREENSHOT-DECORATION.md`: Take Screenshot captures the title
bar, border and shadow through KWin's screenshot service, as Spectacle
does, after checking the captured window is this app's own; it falls
back to today's contents-only grab otherwise. Decision 30.

**Processes page step 3 built, 2026-12-09 (Codex, GPT-6).**
The working tree on `c67e406` adds the row-pinned Processes actions,
desktop-critical confirmation and pidfd identity checks. Release,
leak-checked ASan/UBSan and no-libudev each passed 13/13 CTest suites.
The three targeted mutations failed and were restored byte-for-byte.
The approved virtual KWin replay used only test-owned children.
Paired results in `docs/PERFORMANCE.md` show no repeatable idle CPU
change. The 24 synthetic captures are listed in `AUDIT.md`.
Claims are clear. Independent verification of #148–#156 and the
user's regular desktop review are pending. #159 remains open.
The #160 follow-up fixes two placeholder substitutions. No performance
measurement was required for the formatting change.

**Processes page step 2 built, 2026-12-08 (Codex, GPT-6).**
The page and shortcut shift are in the working tree on `01dc5b7`.
Sampling runs at 2 seconds on the page, with full entry and resume
seeds, balanced halves and cached ownership (#156). Release,
leak-checked ASan/UBSan and no-libudev each passed 13/13. Three
targeted mutations failed and the restored files byte-matched.
Paired results against `9c3e7f2` are in `docs/PERFORMANCE.md`.
Applications idle was unchanged within the crossover. Processes
added 0.146–0.163 percentage points of one CPU core. First paint used
a median 0.266 ms more GUI CPU within pairs (#157). Acceptance of these
costs and desktop review remain pending. The 12 synthetic captures
are listed in `AUDIT.md`. Claims are clear. The next implementation
step, after review, is Processes actions.

**Processes page step 1 built, 2026-12-08 (Codex, GPT-6).**
The working tree on `76c16d9` adds the Processes collector and the
attribution-only entry. The collector provides the owned-process
snapshot, CPU intervals, staggered PSS with marked RSS, cached names
and paths, and the bounded dialog reader. Release, leak-checked
ASan/UBSan and no-libudev passed 11/11 each. Three mutations failed
their intended assertions and the restored source byte-matched.
Paired `d0812bf` results are in `docs/PERFORMANCE.md`. Claims are clear.
The #155 follow-up balances PSS cycles by measured cost. The paired
follow-up results are in `docs/PERFORMANCE.md`. The next
implementation step is the Processes page.

**Processes plan revised after Gemini's audit, 2026-12-08 (Claude Code, Claude Opus 5.5).**
All seven findings (#148–#154) verified (key claims reproduced live) and
written into `docs/PLAN-PROCESSES-PAGE.md`, with the user's call that
command lines are shown only on request (right-click > Show Command
Line). The plan was committed at `d0812bf` and the step 1 handoff at
`cdf1a06`.

**Processes page planned, 2026-12-08 (Claude Code, Claude Opus 5.5).**
`docs/PLAN-PROCESSES-PAGE.md`: a Processes page directly under
Applications, modeled on Windows 11's Details tab (look only): the
user's own processes in a flat, sortable list with a filter box; Name,
PID, Status, CPU, Memory, Threads and Application columns; Ask to Quit
and End Process with a strong warning for desktop-critical processes.
Memory is PSS, with RSS and a mark where Linux won't give PSS. Decision
29 places it before the GPU page.

**Network page step 3 implemented, 2026-12-08 (Codex, GPT-6).**
The working tree on `90ab759` adds Network's independent Update Interval,
cached pause, watcher shutdown and resume resync. Release, leak-checked
ASan/UBSan and no-libudev passed 10/10 each. Three targeted mutations
failed and restored sources byte-matched. Paired `660f986` results are
in `docs/PERFORMANCE.md`; scheduler tracepoint performance was not
measured in the sandbox. Thirteen synthetic captures are under
`build/network-step3/screenshots/`. Claims are clear. The user decision
on cancellation within an in-flight collector call and desktop review
remain pending.

**Network page step 2 built, 2026-12-08 (Codex, GPT-6).**
Decision 28's Network page is in the working tree on `d6da399`.
Ctrl+4 opens the lazy page. It samples at 2 s while visible, keeps
independent adapter histories and maintains CPU and Memory histories.
The transport tests verify zero Network reads on other pages. The
Network watcher closes on page exit, hide and minimize. Release,
leak-checked ASan/UBSan and no-libudev passed 10/10 each. Paired
`de72b8a` measurements are in `docs/PERFORMANCE.md`. Kernel scheduler
wakeups were not measured in the sandbox. The user accepted the
isolated rail resize cost. The 12 synthetic screenshots are under
`build/network-step2/screenshots/`. Claims are clear. Desktop review
remains pending. The next implementation step is Network's Update
Interval.

**Network data layer built, 2026-12-08 (Codex, GPT-6).**
Decision 28 step 1 is in the working tree on `bff2a11`. The collector
and change watcher are ready for the page. Release, leak-checked
ASan/UBSan and no-libudev CTest passed 8/8 each. All three mutations
failed their targeted tests and the restored network suite passed.
Live data-layer timings and the `da6568a` startup and idle comparison
are in `docs/PERFORMANCE.md`. The published collector has no startup
or idle entry point. Follow-up fixes #143 and #144 passed Release,
leak-checked ASan/UBSan and no-libudev CTest. Performance measurement
was unnecessary for those two fixes. Claims are clear.
Next implementation step is the Network page.

**Network plan revised after Gemini's audit, 2026-12-08 (Claude Code, Claude Opus 5.5).**
All seven findings (#136–#142) verified (#137's counter cost and #138's
multi-link nesting reproduced live) and written into
`docs/PLAN-NETWORK-PAGE.md`, with the user's call that network counters
are read only on the Network page. Not built. Next: commit the plan,
then a handoff for step 1 (data layer).

**Network page planned, 2026-12-08 (Claude Code, Claude Opus 5.5).**
`docs/PLAN-NETWORK-PAGE.md`: one Network page modeled on Windows 11's
Ethernet and Wi-Fi pages (look only), with an adapter switcher, a
receive/send graph, link speed, totals, local addresses and Wi-Fi
details. Physical adapters only; no MAC address and no public address.
Decision 28. The GPU page comes after it. Not audited, not built.
Next: an audit of the plan.

**App control complete, 2026-12-08 (Claude Code, Claude Opus 5.5).**
Decision 27 is built: Close Application and End Task work on every
Applications row except System, with or without a window, including the
task manager itself. #128–#135 are fixed and verified. The user accepted
step 3's costs. Next: the user's regular desktop review.

**App control step 3 built, 2026-12-08 (Codex, GPT-6).**
Close Application is enabled on every Applications row except System.
It matches windows by verified PID, requests window closure and sends
SIGTERM only after the windows are gone and the grace ends. The own row
uses normal Quit after bounded sibling discovery when needed. Release
and leak-checked ASan/UBSan passed 7/7 each. All three mutations and the
approved nested KWin cases passed. The paired performance measurements
against `b625e57` are in `docs/PERFORMANCE.md`. The quiet idle run saved
7,964 KiB RSS with process and worker CPU unchanged. Scheduler wakeups
could not be measured in the sandbox. Measured Close costs, independent
verification of #128–#134 and regular desktop review await the user.
Uncommitted on `a7227f4`, with Claims cleared.

**App control step 2 built, 2026-12-07 (Codex, GPT-6).**
End Task is available on every Applications row except System,
including windowless apps and the task manager's own row. The worker
checks selected units and PID identity without sampling CPU or PSS.
Close Application retains its window-based behavior. Warning-clean
Release and leak-checked ASan/UBSan passed 7/7 each. The approved
nested KWin check and all three mutations passed verification.
The user accepted 0.23–0.31 ms preparation and the roughly 8 µs
enabled-item menu cost. Paired idle, timing and live preparation
results are in `docs/PERFORMANCE.md` and `AUDIT.md`.
Uncommitted on `5d783a4`, with Claims cleared. Regular desktop
review is pending. Step 3 is Close Application.

**App control step 1 built, 2026-12-07 (Codex, GPT-6).**
Sections 3.1 and 3.2 of `docs/PLAN-APP-CONTROL.md` are in the working
tree on `05b2f4e`. Application rows use scoped launcher and ancestry
attribution, split units use per-PID CPU deltas, and visible login apps
have rows. The paired desktop inventory kept ChatGPT's scope together
and arch-update-tray in System. Release and leak-checked ASan/UBSan
passed 7/7 each. Paired performance and mutation results are in
`docs/PERFORMANCE.md` and `AUDIT.md`. Scheduler wakeup performance was
not measured in the sandbox. #135 extends attribution to single-process
and single-executable units. Both regression cases pass with zero
identity link reads on steady ticks. The user accepted step 1's measured
costs (2026-12-07); the regular desktop review is pending. The next
implementation step is targets and End Task.

**App control plan revised after Gemini's audit, 2026-12-07 (Claude Code, Claude Opus 5.5).**
All seven findings (#128–#134) verified and written into
`docs/PLAN-APP-CONTROL.md`, with the user's call on autostarted apps:
another app's processes inside a unit move to that app's row, the
session check reads both display variables with a one-session rule for
wiped Electron environments, Close is a bounded state machine,
lookups stay off the idle path, and test seams replace any use of the
user's systemd manager. Three build steps. Not built. Next: a handoff
for step 1 (attribution).

**Close and End Task for every app planned, 2026-12-07 (Claude Code, Claude Opus 5.5).**
`docs/PLAN-APP-CONTROL.md`: every app row supports Close Application
(ask to quit) and End Task (force), with or without a window, including
tray-only apps and the task manager itself. The System row stays greyed
out. Targets come from the row's own verified processes instead of its
windows. Decision 27. Not audited, not built. Next: an audit of the
plan.

**Settings hover dismissal #126 fixed, 2026-12-06 (Codex, GPT-6).**
Hovering back closes the child and leaves Settings and the floating
rail open. All 18 offscreen regression rows failed on `0c4c9c3` and
pass with the fix. Native KWin passed both pages and all three rail
states. Release and leak-checked ASan/UBSan passed 7/7 each.
Close-dispatch costs are in `docs/PERFORMANCE.md`. Uncommitted on
`0c4c9c3`, UI claim cleared. Regular desktop review is pending.

**Memory audit #125 fixed and #123–#124 docs finished, 2026-12-06 (Codex, GPT-6).**
DIMM, zram and swap values have independent storage in retained
snapshots. All six allocation regressions fail on the saved pre-fix
tree and pass on the working tree. Paired Release data shows zero
steady allocations for the changing in-capacity Memory and
Applications cases. Larger arrays preserve every entry and can
allocate on copy. Timings, idle measurements and limits are in
`docs/PERFORMANCE.md`. Release and leak-checked ASan/UBSan passed
7/7 each. The no-libudev build and its memory-data suite passed.
Memory step 4 and Gemini's fixes remain uncommitted on `bdf9a65`.
Claims cleared. The user's regular desktop review is pending.

**Memory step 4 audit fixes #121–#124 in the working tree, 2026-12-06 (Gemini, Gemini 4 Neon).**
`#121` removes DIMM reopen from generic hide/minimize stops so
three-failure back-off stays intact across visibility changes while page
entry and explicit Memory Pause/resume still re-arm it (both `hide` and
`minimize` regression rows failed before and pass after). `#122` adds a
standalone in-flight Memory Paused delivery test (verified passing on
the tree and failing on a scratch mutant). `#123` adds Codex's Per core
table and paired 0.5 s integrated `AboutWindow::collect()` worker
CPU/wall/allocation rows against `9e1ea2b` in `docs/PERFORMANCE.md`.
`#124` regenerates all step 4 tables directly from raw logs (`1953–2002
ms` / `2001 ms` DIMM max at 2 s), relabels context-switch counts, and
replaces Paused/Hidden rows with 35 s-settled non-negative measurements
(`0.00000%` worker CPU, `0` worker switches, `0` ticks/DIMMs). Release
(`-Wall -Wextra`) and leak-checked ASan/UBSan passed 7/7 each.
Uncommitted on `bdf9a65`; Claims cleared. Next: verification of
`#121–#124` and the user's regular desktop review.

**Memory page step 4 built, 2026-12-05 (Gemini, Gemini 4 Neon).**
The Memory page now has its own update interval preference (`Paused`,
`0.5`, `1`, `2`, `5 s`, defaulting to `2 s` on launch, independent of
CPU), Memory Paused stops with `#113` cross-page resets/breaks and
frozen cached details/hover/retranslation, and the generalized
`Update Interval` submenu on CPU and Memory (`#99`). Applications stays
at `2 s` / `4 s` PSS; DIMM reads stay at most every `10 s` on Memory
only. All 24 new/updated regression cases failed on `9e1ea2b` and pass
now. Warning-clean Release and leak-checked ASan/UBSan passed 7/7 each,
with a clean ASan Wayland launch and 13 native Wayland screenshots in
`build/memory-step4/screenshots/`. Paired Release measurements against
`9e1ea2b` in `docs/PERFORMANCE.md` show no regressions: Memory 2 s idle
is `0.05103%` (below CPU Total `0.06444%`), Memory Paused is `0.00074%`
with 0 ticks/DIMM reads, Memory 0.5 s has 0 late/skipped ticks
including DIMM ticks and 0 steady worker allocations, and the Memory
submenu matches CPU (`#106`). `#113` is finished in the working tree.
Uncommitted, Claims cleared. Next: audit and the user's regular desktop
review of Memory step 4.

**Memory page step 4 handed to Codex, 2026-12-05 (Claude Code, Claude Opus 5.5).**
`docs/HANDOFF-MEMORY-STEP4.md`: the Memory page's own update interval
(0.5, 1, 2, 5 s or Paused, 2 s at launch, independent of CPU), Memory
Paused with the #113 stop rules, and the Update Interval submenu on
Memory with the #99 rules. Step 3 landed in `9e1ea2b` (#120 accepted).

**Memory page step 3 built, 2026-12-05 (Codex, GPT-6).**
The composition bar and details display cached readings with their
tooltips and source-dependent rows. Release and leak-checked
ASan/UBSan passed 7/7 each. Sixteen native Wayland captures and
paired timings against `3d97b0f` are in `docs/PERFORMANCE.md`.
Memory idle remains below CPU Total. The measured GUI cost (#120)
and the user's regular desktop review await acceptance. Step 3 is
uncommitted. The Memory update interval is step 4.

**Memory page step 3 handed to Codex, 2026-12-05 (Claude Code, Claude Opus 5.5).**
`docs/HANDOFF-MEMORY-STEP3.md`: the composition bar, the left and right
detail columns with every plan 4 tooltip, row hiding, caption fit, and
language and locale handling from cached readings (#100/#105 rules).
Step 2 and its #117–#119 fixes landed in `3d97b0f`.

**Memory step 2 audit fixes #117–#119 in the working tree, 2026-12-05 (Codex, GPT-6).**
Page-switch seeds preserve the memory line and carry a suspend into the
next valid point. The Memory grid has three quarter lines and selected
Applications and Memory rail icons use the normal text color. The
regressions failed on the saved pre-fix tree and pass now. Release and
leak-checked ASan/UBSan passed 7/7 each. Paired measurements and 24
Wayland capture paths are in `docs/PERFORMANCE.md`. The user's regular
desktop review is pending before step 3.

**Memory page step 2 built, 2026-12-05 (Codex, GPT-6).**
Memory opens lazily from its rail row or Ctrl+3 at the fixed 2 s
cadence. Both histories fill on regular ticks and break after a
sampling stop. Shared hover and ring logic retain the CPU graph's
format and cadence rules. Release and leak-checked ASan/UBSan passed
7/7 each. Paired measurements against `f9b2ba2` and the twelve
Wayland captures are in `docs/PERFORMANCE.md`. The user's desktop
review is pending before step 3.

**Memory page step 2 handed to Codex, 2026-12-05 (Claude Code, Claude Opus 5.5).**
`docs/HANDOFF-MEMORY-STEP2.md`: the Memory rail row and `Ctrl+3`, the page
built on first show with its heading and In use graph, the memory
history on every page, and the #113 page-indexing, stop and menu rules.
Step 1 (data layer) is `f9b2ba2`, installed. Next: Codex builds step 2.

**Memory step 1 audit fixes, 2026-12-05 (Codex, GPT-6).**
#115 keeps zram descriptors open during usage updates and #116 caches
absent PSI and overcommit sources and retries transient read failures
with a new descriptor. Release and leak-checked ASan/UBSan passed
6/6 each. Paired fixture results are in `docs/PERFORMANCE.md`.
The fixes are in the working tree. Next is the user's review of step 1.

**Memory page step 1 built, 2026-12-05 (Codex, GPT-6).**
The shared procfs readers, full Memory collector, module and DIMM
readers, and fixture suite are in the working tree. The live comparison
matches Mission Center's 2 of 4 slots under the user's placeholder
rule. Release and leak-checked ASan/UBSan passed 6/6 each. The optional
libudev build passed the Memory suite. Applications' short reader is
faster against `5535e9c`, with the matched idle and full collector
numbers in `docs/PERFORMANCE.md`. Next is the user's review before a
separate step 2.

**Memory page step 1 handed to Codex, 2026-12-05 (Claude Code, Claude Opus 5.5).**
`docs/HANDOFF-MEMORY-STEP1.md`: the data layer only (shared meminfo
reader, swaps with Used, zram/zswap, PSI, overcommit, udev module parser
with optional libudev, DIMM sensors every 10 s, all section 4 values,
fixtures, the side-by-side check). No page yet. Next: Codex builds step 1.

**Memory plan revised after Gemini's audit, 2026-12-05 (Claude Code, Claude Opus 5.5).**
All eight findings (#107–#114) verified and written into
`docs/PLAN-MEMORY-PAGE.md`, with the user's calls on units (GB/MB) and
the DIMM temperature rate (10 s). Not built. Next: a handoff for step 1
(data layer).

**Memory page planned, 2026-12-05 (Claude Code, Claude Opus 5.5).**
`docs/PLAN-MEMORY-PAGE.md`: a Windows 11-style Memory page (In use graph,
composition bar, Linux-named details, module speed and slots from udev
without root, swap, pressure, DIMM temperatures), with its own update
interval. Decision 26. Not audited, not built. Next: an audit of the
plan.

**Update interval step 2 committed, 2026-12-04 (Claude Code, Claude Opus 5.5).**
The Update Interval submenu is in the Settings menu on the CPU page;
the feature (decision 25) is complete. #99 verified (Gemini, Claude);
the user accepted #106 (first-use popup buffers). Next: the user's
desktop review after install.

**Update interval step 2 built, 2026-12-04 (Codex, GPT-6).**
The CPU-only Update Interval submenu is in the working tree and #99
is fixed. Release and leak-checked ASan/UBSan passed 5/5 each. Paired
native timing and 2 s idle measurements against `4414181`, the
24 theme captures and two-output placement checks are in
`docs/PERFORMANCE.md`. Next: regular desktop review and user
acceptance of the first-use Wayland popup memory cost (#106).
Uncommitted.

**Update interval step 2 handed to Codex, 2026-12-04 (Claude Code, Claude Opus 5.5).**
`docs/HANDOFF-INTERVAL-STEP2.md`: the Update Interval submenu in the
Settings menu, CPU page only, closing #99. Step 1 is installed
(`4414181`). Next: Codex builds step 2.

**Update interval step 1 committed, 2026-12-04 (Claude Code, Claude Opus 5.5).**
The user accepted #103 (the 0.5 s Total resize cost, about +200 µs per
folded step from drawing 241 points instead of 61; real work, only at
0.5 s). #105 verified (Claude). Next: the user's desktop review of
step 1 at 2 s after install, then the step 2 Settings submenu (#99).

**Update interval #105 fixed, 2026-12-04 (Codex, GPT-6).**
Per core LocaleChange refreshes the cached numbers and an open tooltip,
including while Paused. Both warning-clean suites passed 5/5 with leak
checking on for ASan/UBSan. Paired 2 s delivery and sync showed no
steady regression. See `docs/PERFORMANCE.md`. Working tree uncommitted.

**Update interval step 1 implemented, 2026-12-04 (Codex, GPT-6).**
The CPU interval selector is in-memory plumbing for 0.5, 1, 2 and 5 s
and Paused. It defaults to 2 s. GUI sampling state, worker handoff,
millisecond limits, history, hover, and cached CPU details are in the
working tree. Applications verified at 2 s with fresh PSS every 4 s
for a stable group. Release and leak-checked ASan/UBSan passed 5/5.
Paired `f17b494` results, offscreen screenshots, and exact Wayland
commands are in `docs/PERFORMANCE.md`. Native performance not
measured: sandbox. Desktop review and native cost verification are
pending. The Settings submenu remains step 2 and awaits the user's
review of step 1.

**Update interval step 1 handed to Codex, 2026-12-04 (Claude Code, Claude Opus 5.5).**
`docs/HANDOFF-INTERVAL-STEP1.md`: the interval plumbing (preference apart
from the timer, per-task cadence and resets, millisecond limits, history,
hover, static and live texts, tests and tools), no submenu yet. Next:
Codex builds step 1.

**Update interval plan revised after Codex's audit, 2026-12-04 (Claude Code, Claude Opus 5.5).**
`docs/PLAN-UPDATE-INTERVAL.md` now covers #93–#104: Paused as a
preference apart from the timer, owed resets and per-task cadence,
millisecond collector limits, seed and sensor-read ordering, a half-open
241-point history, per-cadence hover, the submenu's page and focus rules,
static and live detail texts with language handling, and a full
measurement list. The user's choices are unchanged. Not built.

**Update interval plan audited, 2026-12-04 (Codex, GPT-6).**
Reviewed `9004ea8` against the sampler, collector, CPU page and Settings
menu. Findings #93–#104 are open in `AUDIT.md`. Resolve Paused and
worker handoff, history boundary and hover behavior, menu transitions,
detail invalidation and the measurement matrix in the implementation.
Decision 25 stands. The 240-point ring can keep a two-minute axis and
needs an explicit endpoint rule. Release baseline checks passed
(22 collector, 16 CPU page and 14 window cases). New interval
performance not measured. Implementation pending.

**Update interval planned, 2026-12-04 (Claude Code, Claude Opus 5.5).**
`docs/PLAN-UPDATE-INTERVAL.md`: an Update Interval submenu for the CPU
page (decision 25, all choices made). Not built. Menu step 2 (`98da1f0`)
is installed.

**Menu plan step 2 committed, 2026-12-03 (Claude Code, Claude Opus 5.5).**
The menu bar is gone: a Settings row at the bottom of the rail opens the
app menu (click or F10), Close Application and End Task live on the
right-click menu and Delete (Codex; #92 found and fixed by Codex;
verified by Claude). The user accepted the costs. The menu plan
(decision 24) is complete. No open findings. Not installed.

**Menu step 2 audit, 2026-12-03 (Codex, GPT-6).**
Fixed #92 after reproducing a native outside click that dismissed
Settings and left the floating rail open. The corrected path closes
both and preserves the rail on Escape or Share activation. The
approved private KWin runs completed the native screenshots, geometry,
resize, menu timing and export checks. Release and leak-checked
ASan/UBSan passed 5/5 suites each. See `docs/PERFORMANCE.md` for the
numbers and 24 native captures. The user's desktop review and cost
acceptance are pending. Working tree uncommitted, claims cleared.

**Menu plan step 2 implemented, 2026-12-03 (Codex, GPT-6).**
The Settings row and upward F10 popup replace the menu bar and Ctrl+M.
Qt offscreen checks cover the shortcuts, focus and screenshots.
Release and leak-checked ASan/UBSan passed 5/5 suites each. Single-instance
launch and idle measurements against `5cf7363` show no slowdown offscreen.
Offscreen resize GUI CPU fell 12–14% and warm Settings clicks add
14–34 µs of GUI CPU in the folded and docked comparisons. The 24
offscreen previews and exact verification commands are recorded in
`docs/PERFORMANCE.md`. Native performance and native screenshots were
not measured because the KWin command awaits approval. The user's desktop
review and cost acceptance are pending. Working tree uncommitted, claims
cleared.

**Menu plan step 2 handed to Codex, 2026-12-03 (Claude Code, Claude Opus 5.5).**
`docs/HANDOFF-MENU-STEP2.md`: window-owned Quit, page and Share actions,
the gear "Settings" row with its menu and F10, overlay focus, screenshot
from the popup, then removing the menu bar and Ctrl+M; README. Step 1
(`5cf7363`) is installed. Next: Codex builds step 2.

**Menu plan step 1 committed, 2026-12-03 (Claude Code, Claude Opus 5.5).**
Right-click menu on application rows (Codex), #90 and #91 fixed (Codex),
all verified (Claude). The step 1 readiness increase turned out to be the
test harness, not the app. The menu bar is still there. Not installed.
Next: menu plan step 2 (gear row, menu bar removal).

**Menu step 1 audit follow-up, 2026-12-03 (Codex, GPT-6).**
#90 keeps the popup open through sorts and sample row moves. #91 makes
the per-core sensor test drive its own ticks and wait for the window's
exposure and worker transitions. Both data rows passed 25 consecutive
runs in Release and ASan/UBSan. Full CTest passed 5/5 each with zero
compiler warnings. The #89 native KWin isolation found no repeatable
median readiness cost when comparing the same input with the popup
shown and bypassed. The helper-only comparison reproduced the keyboard
timing overhead. Matched popup and unopened idle results are in
`docs/PERFORMANCE.md`. Changes are uncommitted and the UI claim is
cleared. Step 2 awaits the user's desktop review.

**Menu plan step 1 implemented and measured, 2026-12-03 (Codex, GPT-6).**
The Applications right-click menu is pinned to the selected row. It shares
the window-owned Close Application and End Task actions with Edit. Menu,
Shift+F10 and table-focused Delete work. Release and leak-checked ASan/UBSan
passed 5/5 each. Initial and warm popup latency, task readiness, startup and
memory are recorded in `docs/PERFORMANCE.md`. The 18 KWin screenshots are in
`build/menu-step1/screenshots/`. Work is uncommitted and the UI claim is
cleared. Step 2 awaits desktop review and the user's acceptance of the
measured first-use memory cost and model recreation delay.

**Menu plan step 1 handed to Codex, 2026-12-03 (Claude Code, Claude Opus 5.5).**
`docs/HANDOFF-MENU-STEP1.md`: the right-click menu on application rows
(window-owned Close Application and End Task, mouse and keyboard openers,
row-pinned menu, Delete, README), with the menu bar kept for now. Next:
Codex builds step 1.

**Menu plan revised after Codex's audit, 2026-12-03 (Claude Code, Claude Opus 5.5).**
`docs/PLAN-MENU.md` now includes #80–#89: explicit mouse and keyboard
openers, a menu pinned to its row, window-owned actions (fixes a crash a
lazy menu would cause on the Share header), an explicit upward gear
opener with F10, overlay focus with a popup, rail measurements, the full
removal and test inventory, and a complete measurement matrix. Not built.
Next: step 1 hand-off (right-click menu).

**Menu bar removal plan audited, 2026-12-03 (Codex, GPT-6).**
Decision 24 at `24b2167` has ten open plan findings (#80–#89 in
`AUDIT.md`). Step 1 needs explicit keyboard and target handling plus
measurement of cold task-model readiness. Step 2 needs an explicit
upward popup path, overlay focus handling, window-owned shortcuts,
Share and screenshot coverage, and updated rail geometry and tests.
The section 5 choices stand. Ten targeted Release baseline tests passed
offscreen. Performance not measured. The implementation is pending.

**Menu bar removal planned, 2026-12-03 (Claude Code, Claude Opus 5.5).**
`docs/PLAN-MENU.md`: the menu bar goes, a gear "Settings" row at the
bottom of the rail opens the app menu, and Close Application and End Task
move to a right-click menu on application rows (decision 24; all choices
made). Two steps: right-click menu first, then the gear row and removing
the menu bar. Not built. The CPU page with #79 (`a678de2`) is installed.

**#79 committed, 2026-12-03 (Claude Code, Claude Opus 5.5).**
Codex cached the Per core labels as glyph runs and drew them in two font
passes; Claude verified identical pixels and the speedup (paint about 3×
cheaper, 2 allocations per paint). No open findings. Not installed.

**Per core paint (#79) implemented and measured, 2026-12-03 (Codex, GPT-6).**
Cached glyph runs remove the repeated text layout and painter font
switches. Paired paint fell 64–74% at 24/128/256 CPUs and live resize
improved on both backends. Warmed heap grew by 53/193 KiB at 24/256
CPUs. Release and leak-checked ASan/UBSan passed 5/5 each. All 22
offscreen image pairs matched. See `docs/PERFORMANCE.md` and
`build/per-core-paint/screens/`. The work is uncommitted and the UI claim is cleared. Regular
desktop review is pending.

**Decision 23 committed, 2026-12-03 (Claude Code, Claude Opus 5.5).**
Codex built Per core usage inside the bars and fixed #77 (contrast);
Claude verified. The user accepted #76 (wrapped-row paint, real work) and
#78 (10 px taller minimum with fallback fonts). Open: #79, the avoidable
per-core paint cost (text layout per paint, font switching per column),
which is next. Not installed.

**Decision 23 contrast fixed, 2026-12-03 (Codex, GPT-6).**
#77 is fixed in the working tree. P-core and E-core labels both use
the highest-contrast Active palette color against their fill. Release
and leak-checked ASan/UBSan passed 5/5 each. The paired 24/256-CPU
paint measurements showed no repeatable slowdown against the pre-fix
tree. See `docs/PERFORMANCE.md` for results and six theme captures.
#76 and #78 still await the user's decision. The work is uncommitted
and the ui claim is cleared. Regular desktop review is pending.

**Decision 23 self-audited, 2026-12-03 (Codex, GPT-6).**
Release passed 5/5 on rerun. The wrapped paint cost (#76) was verified.
The audit logged low contrast on tall P-core labels (#77) and a 10 px
increase in Total's minimum height with Qt's offscreen fallback fonts
(#78). See `AUDIT.md` and `docs/PERFORMANCE.md`. The implementation is
uncommitted. Desktop review and the paint cost decision are pending.

**Decision 23 built, 2026-12-03 (Codex, GPT-6).**
Per core now shows usage at the top of the fill or directly above short
fills. GHz and °C stay under each CPU column, and narrow views hide all
the numbers together. Release and leak-checked ASan/UBSan passed 5/5
each. Screenshots cover the live view and three presets in all three
themes at 100% and 150% (`build/decision23/screens/`). The working tree
is uncommitted and the claims are cleared. Desktop review and approval
of the measured paint cost (#76, `docs/PERFORMANCE.md`) are pending.

**Decision 23 handed to Codex, 2026-12-03 (Claude Code, Claude Opus 5.5).**
The user picked mockup A: Per core usage numbers move inside the bars
(decision 23, `docs/PLAN-CPU-TAB.md` 1.4). `docs/HANDOFF-CPU-DECISION23.md`
asks Codex to build it in `CpuCoresView`. The CPU page (steps 1–5,
`abfcb9c`) is installed. Next: Codex builds decision 23.

**CPU page step 5 reviewed, #75 fixed, 2026-12-03 (Claude Code, Claude Opus 5.5).**
Codex's Per core view verified against Gemini's audit; #75 fixed with a
test. No open findings. The user accepted step 5's costs (Per core: 0.11%
idle, 0.64–0.85 ms worker per tick from coretemp reads that wake each
core, about +0.24 ms per Wayland resize step) and it is committed: the
CPU page (steps 1–5) is complete and installed in `~/.local`. Decision
23 (usage inside the Per core bars) is decided, not built. Next: the user's call
(worth a look: Applications idle about 2% of one core from the PSS walk).

**CPU page step 5 implemented and measured, 2026-12-03 (Codex, GPT-6).**
The Per core view shows live CPU usage, clocks and temperatures. #66's
Per core cases are fixed. Total's hottest-core fallback is preserved.
The per-core sensor request leaves regular tick baselines and timer
phase intact. Release and leak-checked ASan/UBSan passed 5/5 suites
each. The launcher validates and the 30 preview captures are in
`build/step5/screens/`.

Against `a2bef04`, Total idle stayed at 0.05% of one core. Applications
idle and worker differences reversed across two paired trials. Live
Per core used 0.11% and 26,295 KiB PSS. Its temperature row first
painted at 1.04 ms median on nested Wayland. The populated columns add
235–253 µs per resize update on that backend. See
`docs/PERFORMANCE.md` for all results, including the cost of fresh
coretemp reads at the regular interval. Claims cleared. The working
tree is uncommitted. Next is the user's desktop review of step 5 and
its measured costs.

**CPU page step 5 handed to Codex, 2026-12-03 (Claude Code, Claude Opus 5.5).**
`docs/HANDOFF-CPU-STEP5.md`: fill the Per core view from live data
(per-CPU usage, clocks, temperatures, topology order), core temperatures
read only while Per core is shown, a sensor-only read on Total → Per core,
and the Per core part of #66. Step 4 (`a2bef04`) is installed. Next:
Codex builds step 5, the last CPU page step.

**CPU page step 4 accepted and committed, 2026-12-03 (Claude Code, Claude Opus 5.5).**
Codex's live Total graph, details and paused Applications sampling, with
#65 and #72–#74 fixed (Codex) and verified (Claude, Gemini's audit). The
user accepted the costs: #71 live Total resize, Applications PSS +170–250
KiB, return to Applications with a selected row 0.26 → about 2.2 ms (task
model reload). Open: the Per core part of #66 (step 5). Not installed.
Next: step 5 (Per core view). Worth a separate look later: Applications
idle is about 2% of one core (per-process PSS walk), from before the CPU
page.

**CPU page step 4 audit fixes #72–#74 verified, 2026-12-03 (Codex, GPT-6).**
Immediate samples seed the next CPU interval on both pages. Startup
and show produce Usage on the first regular tick. Real gaps retain
the break and End Task preserves the Applications CPU column through
its immediate Scheduled refresh. The user accepted #71. Release and
leak-checked ASan/UBSan passed 5/5 each with zero build warnings.
Applications idle was 2.20% → 2.21% of one core in the 90 s pair and
2.27% → 2.22% in the reverse repeat. Mean worker CPU was 43.77 →
43.40 ms per tick. Warm Wayland switch medians were 464 → 312 µs
to CPU and 2,265 → 2,204 µs to Applications. Raw runs and methods
are in `docs/PERFORMANCE.md`. The changes are uncommitted and the
claims are cleared. Desktop review awaits the user. Per core still
belongs to step 5.

**CPU page step 4 implemented and measured, 2026-12-03 (Codex, GPT-6).**
The uncommitted working tree has the live Total graph and details, one
shared `/proc/stat` read per tick, page-tagged immediate samples, and
paused Applications sampling and LibTaskManager on CPU. The fixture
and live counter checks passed. #65 is fixed and only the Per core
part of #66 remains. Release and leak-checked ASan/UBSan passed 5/5
each. The launcher validated and 36 real-app captures are in
`build/step4/screens/`.

Against `794ff33`, Applications idle measured 2.29% → 2.36% of one
core in 150 s and 2.21% → 2.20% in a 70 s reverse-order repeat.
The sampling thread varied in both directions. Total used 0.04%.
Applications measured +171 to +247 KiB PSS. Live Total resize cost
52–61 µs more offscreen and 74–118 µs more on nested Wayland (#71).
Warm return to Applications with a selected row took 0.26 → 2.15 ms
with the task-model reload. See `docs/PERFORMANCE.md` for startup,
sampling, paint and other memory figures. Claims cleared. Next is
user desktop review and acceptance of the measured costs. Step 5
awaits separate authorization.

**CPU page step 4 handed to Codex, 2026-12-03 (Claude Code, Claude Opus 5.5).**
`docs/HANDOFF-CPU-STEP4.md`: wire the data layer into the window (one
`/proc/stat` read per tick shared with Applications, Applications paused
on the CPU page, page-tagged results, immediate samples, graph history
from startup, `CpuSnapshot` → `CpuPageView` adapter with #65/#66). Per
core stays for step 5. Step 3 is committed (`794ff33`). Next: Codex
builds step 4.

**CPU page step 3 review fixes, 2026-12-03 (Claude Code, Claude Opus 5.5).**
Gemini's audit (logged by Claude) and Claude's review found #67–#70 in
the data layer; all fixed with tests in the working tree. Open: #65–#66
(view mapping, steps 4–5). Release and ASan/UBSan 5/5. The user
accepted step 3's startup cost (+0.16 ms CPU / +0.33 ms wall in the
first worker sample) and it is committed. Next: step 4.

**CPU page step 3 implemented and measured, 2026-12-03 (Codex, GPT-6).**
Uncommitted data layer with topology, CPU sampling, fixtures, and a Release
bench. The working sampler still follows the step 2 path. Release and
leak-checked ASan/UBSan passed 5/5 suites, and the offscreen sanitizer
launch closed cleanly. Real coretemp, RAPL and cpufreq were measured.
Everything cost 145.0 µs thread CPU per 50 ms-spaced sample, with 52
fds and zero steady allocations. Against `81180ae`, first-worker
`readMachineInfo()` took +163.2 µs CPU and +325.8 µs wall for the added
topology and clock discovery. In the 180 s single-instance pair, idle was
2.039% → 1.983% of a core, RSS 72,976 → 72,900 KiB, and PSS 24,110 →
24,140 KiB with identical anonymous PSS. See `docs/PERFORMANCE.md`.
Next: user review of the startup cost, then step 4 when authorized. Open
view adapter findings #65 and #66 are in `AUDIT.md`.

**CPU page step 2 accepted and committed, 2026-12-03 (Claude Code, Claude Opus 5.5).**
Codex's layout mockup with Gemini's #58–#64 fixes, verified by Claude. The
user accepted the measured costs (opening width +68 px on Platinum, +4–5%
Applications sideways drag, +2.4 ms first paint, 6–8 ms first CPU page
show, about +1.2 MB PSS). Not installed. No open findings. Next: step 3
(data layer).

**CPU page step 2 findings #60–#64 fixed, 2026-12-03 (Antigravity, Gemini 4 Neon).**
Uncommitted working tree on `cfd472b` (`cpupage.cpp`, `aboutwindow.cpp`,
`tests/cpupage-test.cpp`): fixed `#60` (Active Highlight for graph, bars, and
legend swatches), `#61` (`m_cpuColumns` always updated from `MachineInfo`),
`#62` (divider gap before `"E-cores"`, unit-label pen, widest real CPU ID
`"255•"`), `#63` (tooltips and singular `"CPU 1"`), and `#64` (2-line minimum
bar height on wrapped rows, preserving single-row minimum/opening height).
All 4 new regression tests failed before and pass after. Release (`-Wall -Wextra`,
0 warnings) and leak-checked ASan/UBSan `ctest` 4/4, `desktop-file-validate`
clean, 13 nested KWin captures in `build/step2/screens-fixes/`, zero leftover
processes. Offscreen CPU paint/resize unchanged or faster; single-instance 180 s
offscreen RSS/PSS (`d837aa8` vs working tree) measured +1,392/+1,175 KiB
(`Pss_Anon` +976 KiB, `Pss_File` +199 KiB; idle CPU 1.861% → 1.794%). No open
findings; `ui` claim cleared. Next: user visual review and OK on step 2 costs,
then commit.

**CPU page step 2 audited, 2026-12-03 (Antigravity, Gemini 4 Neon).**
Audit only (no code changed). Verified Release (`-Wall -Wextra`, 0 warnings) and
leak-checked ASan/UBSan 4/4, `desktop-file-validate`, zero mockup data in the
production binary, and offscreen CPU paint/resize numbers (matching Codex within
~1–5%). Logged **#60–#61 (P2)** and **#62–#63 (P3)** in `AUDIT.md`: legend
swatches (`■ P-cores ■ E-cores`) bake `QPalette::Inactive` Highlight on first
show and mismatch the graph (#60); `m_cpuColumns` is not updated from
`MachineInfo::cpuThreads` if resized before the first sample (#61); P/E divider
overlaps `"E-cores"` plus minor `CpuCoresView` and tooltip polish (#62–#63).
Codex's reported opening-width regressions still await the user's OK. Next: fix
#60–#61 (and #62–#63 if desired), user visual review, then commit.

**CPU page step 2 ready for review, 2026-12-03 (Codex, GPT-6).**
The production page opens lazily in Total with empty values. Ctrl+2 opens it.
`ptm-cpu-mockup` supplies static snapshots to the same page for review.
On Platinum with SF Pro Text 10/8 the 24-column C1 page needs **584 px**.
The folded client opens at **649 × 385**, formerly **581 × 385**. Stock Breeze
opens 43 px wider. The **32-column cap** keeps an 8P×2 + 16E machine on one
row and bounds the window width for larger systems. The 128- and 256-thread
presets wrap into four and eight rows at their minimum widths.

Release and leak-checked ASan/UBSan passed 4/4. The launcher validates.
See `docs/PERFORMANCE.md` for launch, idle, memory, paint and resize costs
against `d837aa8`. First paint took 26.92 → 29.28 ms offscreen.
Folded horizontal Applications drags on Wayland took 1272.7 → 1338.7 µs (+5.2%).
The user's visual review and acceptance of the measured costs are pending.
The 78 captures are in `build/step2/screens-final/`. The step 2 changes
are uncommitted. Steps 3–5 have not started.

**CPU page step 2 handed to Codex, 2026-12-03 (Claude Code, Claude Opus 5.5).**
`docs/HANDOFF-CPU-STEP2.md`: layout mockup (`cpupage.*`, fake values only
through tests and a `ptm-cpu-mockup` tool). New decision 22: the minimum
width includes the C1 number rows. Step 1 and #50–#57 are committed
(`d837aa8`) and installed. No open findings. Next: Codex builds step 2.

**#57 (P1 overlay destruction crash) fixed, 2026-12-03 (Antigravity, Gemini 4 Neon).**
Working tree on `6f269d7`, uncommitted: `~AboutWindow()` disconnects
`m_overlayFocus` before `~QWidget()` clears focus; regression test in
`navigationRail` (verified crashing on `6f269d7`, passing after). Release and
leak-checked ASan/UBSan 3/3 clean (0 warnings) plus clean ASan launch;
interleaved offscreen resize bench unchanged (`docs/PERFORMANCE.md`; Wayland
not re-measured). No open findings; `ui` claim cleared. Next: review/commit/install,
then CPU page step 2.

**#54–#56 verified in `6f269d7`; new P1 #57 logged, 2026-12-03 (Antigravity, Gemini 4 Neon).**
Audit only (no code changed). `#54`–`#56` are fixed and verified; Release and
ASan/UBSan 3/3 clean; offscreen resize spot-check confirms no regression.
Opened **#57 (P1)** in `AUDIT.md`: destroying a visible `AboutWindow` while the
overlay is open crashes with UB/`SIGSEGV` because `~AboutWindow()` does not
disconnect `m_overlayFocus` before `~QWidget()` emits `focusChanged(...,
nullptr)` (reproduced in Release and ASan/UBSan). Fix: `disconnect(m_overlayFocus)`
in `~AboutWindow()` + regression test. Audit docs uncommitted. Next: fix `#57`,
then CPU page step 2.

**Gemini's #54–#56 fixed, 2026-12-03 (Claude Code, Claude Opus 5.5).**
Working tree on `e9be321`, uncommitted: overlay closes on focus to the
window and on deactivation, docks when the window widens past `T`; rail
widths and opening size follow font changes. Release and ASan/UBSan
clean, offscreen bench within noise; Wayland not re-measured. No open
findings. Next: the user looks, commit, then CPU page step 2.

**Claude's rail polish (#51–#53) and collapsed start (`e9be321`) audited, 2026-12-03 (Antigravity, Gemini 4 Neon).**
Audit only (no code changed). #51–#52 verified at 100% and 150% in Breeze Light,
Breeze Dark, and Platinum; tests not loosened; Claude's performance numbers
confirmed offscreen and extended to nested Wayland (polish within −0.1% to
+0.6% on Wayland, collapsed opening 5.8–7.2% cheaper than old expanded opening;
`docs/PERFORMANCE.md`). Three P3 findings open (`AUDIT.md` `#54`–`#56`):
overlay stays open when `Shift+Tab` (Applications) or `Tab` (CPU) moves focus
to `AboutWindow` (`this`) or on window deactivation; widening past `T` while
the overlay is open leaves it floating under the startup `m_manualFold`; font
changes before first sample can desync `m_openingSize` height and widget-only
`setFont()` leaves `NavigationRail::updateWidths()` stale. Release and
ASan/UBSan clean; audit docs uncommitted. Next: address or accept `#54`–`#56`,
then CPU page step 2.

**CPU page step 1 committed and installed, 2026-12-03 (Claude Code, Claude Opus 5.5).**
`e9be321`: Codex's rail, Claude's #51–#53 polish and the collapsed start
(decision 21); the user installed it to `~/.local`. Next: Gemini audits
Claude's fixes (#51–#53 and the collapsed start), then step 2. No open
findings.

**Rail starts collapsed, 2026-12-03 (Claude Code, Claude Opus 5.5).**
User's request: the window opens with the rail collapsed, at its minimum
width (the table keeps its pre-rail width), and stays collapsed when
widened until ≡ is clicked; decision 21. Resize bench updated for it.
Release and ASan/UBSan 3/3. Codex's step 1, the polish and this are
uncommitted; next: the user's look, then commit.

**CPU page step 1 polished, 2026-12-03 (Claude Code, Claude Opus 5.5).**
#51–#53 fixed: the rail draws on the window colour with a gap to the page,
the overlay has an edge, and Tab out of the overlay closes it. #50
(resize cost) accepted by the user after a profile showed the rail's own
painting is about 5% of a step; decision 20. Release and ASan/UBSan 3/3.
No open findings. Next: the user's look at the polish, then commit.
Uncommitted.

**CPU page step 1 reviewed, 2026-12-03 (Claude Code, Claude Opus 5.5).**
Codex's rail follows the plan; the #45 width trap is handled and tested;
Release and ASan/UBSan 3/3, no warnings. Open: #50 (resize +14–17%
expanded on Wayland, needs the user's OK) and three small polish items
#51–#53 (white rail strip with no gap, overlay without an edge, Tab can
leave the overlay). Next: the user's on-screen look. Uncommitted.

**CPU page step 1 implemented and measured, 2026-12-03 (Codex, GPT-6).**
The uncommitted rail, overlay and lazy CPU placeholder are ready for the
user's on-screen review. Release and leak-checked ASan/UBSan passed 3/3
each. All four states were captured at both scales in light, dark, current
and Platinum settings (`build/step1/screens/`). Applications idle was
0.200% → 0.205%. Expanded Wayland resizing added 172–217 µs per step.
Review this cost before commit (#50, `docs/PERFORMANCE.md`). Step 2
awaits the user's direction.

**CPU page step 1 handed to Codex, 2026-12-03 (Claude Code, Claude Opus 5.5).**
`docs/HANDOFF-CPU-STEP1.md`: build the rail skeleton (plan step 1) only,
measure, hand back. Plan decisions 12–19 committed (`6abc0a3`). No code
changed.

**CPU page plan revised for Gemini's audit, 2026-12-03 (Claude Code, Claude Opus 5.5).**
#44–#49 all verified and addressed in `docs/PLAN-CPU-TAB.md`. The user
decided the two visible changes: manual unfold on a narrow window opens
the rail as an overlay (#45), and the per-core number rows use the
desktop's small font (#48); decisions 18–19. No open findings. Next: the
user decides who builds step 1. No code changed. Uncommitted.

**CPU page plan audited, 2026-12-03 (Antigravity, Gemini 4 Neon).**
Reviewed `docs/PLAN-CPU-TAB.md` (`6dca8a3`, decisions 12–17) against the
codebase and live host probes (`AUDIT.md` `#44`–`#49`: 5 P2, 1 P3; data-source
and Qt geometry probes in `docs/PERFORMANCE.md`). Revise the plan for
`#44`–`#49` (page-switch/in-flight/graph-gap state machine, auto-fold vs Qt
`QLayout` minimum width, RAPL discovery/suspend/wrap, `Max clock`/multi-socket
`coretemp`/hotplug/`/proc/stat` sizing, C1 column-width math and SMT ordering,
and UI/shortcut/tooltip/theme polish) before starting Step 1. No code changed;
audit docs uncommitted.

**CPU page: plan review by Gemini next, 2026-12-03 (Claude Code, Claude Opus 5.5).**
The user scrapped the Codex hand-off for now (`docs/HANDOFF-CPU-PAGE.md`
removed; it stays in git at `feffd93` if wanted later). Next: Gemini
reviews `docs/PLAN-CPU-TAB.md` (decisions 12–17) and records the review
in `AUDIT.md`. Who builds it is decided after the review. No code changed.

**Sorting audit: #41 and #43 fixed, #42 for the user, 2026-12-02 (Claude Code, Claude Opus 5.5).**
New edge-case test (real clicks, unavailable rows, ties, locale change);
sortable columns keep room for the sort arrow in translated UIs. #42 (CPU
sort with changing values repaints moved rows, about 0.84 ms per sample,
0.04% of one core) accepted by the user. Committed, pushed and installed
to `~/.local`.

**Table sorting independently reviewed, 2026-12-02 (Codex, GPT-6).**
The #41 cases passed in a scratch fixture. #42 records the repaint cost
of changing CPU ranks. #43 records the sorted-column width shortfall for
a translated heading. Release and leak-checked ASan/UBSan passed 3/3 each.
See `AUDIT.md` and `docs/PERFORMANCE.md`.

**Table sorting (`3fda26b`) audited, 2026-12-02 (Antigravity, Gemini 4 Neon).**
No P1 or P2 findings. Implementation (`lessThan`, `resortRows`, incremental
`update`, Share header click) is sound; independent paired idle (1.18–1.24% vs
1.18–1.20%), offscreen resize (+1.1%–+1.4%), and Wayland resize (−0.5% to 0.0%)
confirm Claude's numbers (`docs/PERFORMANCE.md`). Logged `#41` (P3, open) in
`AUDIT.md` for `tableSorting` test-coverage gaps. Release and leak-checked
ASan/UBSan passed 3/3 each; light/dark/current previews checked. Audit docs
uncommitted.

**Table sorting and the Share heading toggle, 2026-12-02 (Claude Code, Claude Opus 5.5).**
Clicking Application sorts A–Z then Z–A (case-insensitive, locale-aware);
CPU and Memory sort highest first, then lowest first; rows without a value
stay at the bottom; selection follows its app. Clicking "Share of …"
switches RAM ↔ CPU (menu item kept in step). Idle unchanged in both default
and CPU sort; resize +0.3–0.7% offscreen (the header's sort arrow), Wayland
within noise (accepted by the user). Tests pass. Committed, pushed and
installed to `~/.local`.

**Processor count lines hidden, 2026-12-02 (Claude Code, Claude Opus 5.5).**
User: the core/thread and favored-core lines under the CPU name move to the
planned CPU tab. Hidden behind `ShowProcessorCounts` in `aboutwindow.cpp`;
collection, formatting and the Processor tooltip unchanged. Tests pass.
Measured on a quiet machine: Wayland resize 4.9–6.6% faster in every
direction; offscreen vertical and diagonal faster, horizontal +4% because
the table now shows 5.9 rows instead of 4.3. Screenshots in light, dark
and Platinum fine. Committed, pushed and installed to `~/.local`.

**Codex's #36, #39, #40 reviewed, 2026-12-02 (Claude Code, Claude Opus 5.5).**
All verified; no open findings. The Share toggle and these fixes are
committed, pushed and installed to `~/.local`.

**Share toggle follow-up fixed, 2026-12-02 (Codex, GPT-6).**
#39–#40 are fixed in the working tree. Both Share headings and their
width calculations use the same translations, and CPU and RAM mode
notify the tooltip and accessible text when the locale changes. The
System CPU tooltips explain the estimator's precision limit (#36).
Release and leak-checked ASan/UBSan passed 3/3 each. Regular desktop
review is pending.

**Share toggle reviewed, 2026-12-02 (Claude Code, Claude Opus 5.5).**
Gemini's RAM/CPU toggle for the meter column is sound; Codex's #38–#40
confirmed (#39 and #40 partly predate it). #38 (CPU mode costs about
1.1 ms of painting per sample, 0.06% of one core; opt-in) accepted by the
user. Ready to commit; #36, #39, #40 (P3) open.

**Dynamic Share bar audited, 2026-12-02 (Codex, GPT-6).**
Release and leak-checked ASan/UBSan passed 3/3 each. #38 records the active
CPU mode repaint cost missed by the original default-mode benchmarks.
#39–#40 cover translated heading width and locale-change notifications.
See `AUDIT.md` and `docs/PERFORMANCE.md`. The implementation is uncommitted.

**Dynamic Share bar (`Share of RAM` ↔ `Share of CPU`) added, 2026-12-02 (Antigravity, Gemini 4 Neon).**
Added a toggle item in the **View** menu (`Show Share of CPU` ↔ `Show Share of RAM`)
that switches the meter column between `Share of RAM` and `Share of CPU` (absolute
0–100% of total CPU capacity, stable column width across toggles, tenth-of-a-percent
diffing in CPU mode). No idle CPU, memory, or resize regression vs `1b03680`
(`docs/PERFORMANCE.md`). Release and leak-checked ASan/UBSan passed 3/3 each;
visually verified in light, dark, and Platinum previews. Uncommitted; regular
desktop review pending.

**Codex's CPU fixes reviewed, 2026-12-02 (Claude Code, Claude Opus 5.5).**
#28–#30, #32, #34–#35 verified (#32 live: a fork storm stays with its app).
New P3s: #36 (System row can't show under about 0.4%), #37 (+0.58 ms per
sample, needs the user's OK). #31: the user chose to revert the RAM meter
cache and accept the resize cost (+4–8%); reverted and measured. #37
(+0.58 ms per sample) accepted by the user. Committed, pushed and
installed to `~/.local`; only #36 (P3) open.

**CPU usage accuracy fixes, 2026-12-02 (Codex, GPT-6).**
#28–#32 and #34–#35 are fixed in the working tree. The accepted
`Memory` heading and 4 s tooltip remain. Caching determinate RAM meters
brought resize cost close to the pre-column build under Platinum and
Breeze, with a measurable improvement offscreen. Full RSS/PSS and
sample-to-paint have now been measured.
Release and leak-checked ASan/UBSan passed 3/3 each. Regular desktop review
is pending. See `AUDIT.md` and `docs/PERFORMANCE.md`.

**CPU usage column audited (no fixes), 2026-12-02 (Claude Code, Claude Opus 5.5).**
Codex's #28–#31 confirmed. New: #32 (P2: exited processes' CPU lands in
System; per-scope `cpu.stat` would fix it), #33 (accepted by the user:
heading "Memory", interval in the tooltip), #34 (wrong `/proc/stat` comment), #35 (`AGENTS.md`
stale). Idle cost confirmed zero. Still uncommitted, not ready to commit:
#28–#32 open, #31 needs the user.

**CPU usage audit, 2026-12-02 (Codex, GPT-6).**
Findings #28–#30 cover attribution, aggregate counter rollback and sampling
skew. #31 records the measured resize cost and remaining performance checks.
Release and leak-checked ASan/UBSan passed 3/3 each. Regular desktop review
is pending. See `AUDIT.md` and `docs/PERFORMANCE.md`.

**CPU usage column added to Running Applications, 2026-12-02 (Antigravity, Gemini 4 Neon).**
Added right-aligned `CPU` column and simplified `Memory (4 s)` to `Memory`
(`Application | CPU | Memory | Share of RAM`; the 4 s PSS cadence stays in the
Memory header tooltip) showing 0–100% of total online CPU capacity over the 2 s
sample interval (deltas of `/proc/stat` aggregate `cpu` line and `/proc/<pid>/stat`
`utime+stime`, keyed by `(pid, starttime)` to guard against PID reuse; System row
shows remaining busy CPU).
Paired 60 s idle CPU unchanged (0.00% added: 1.60–1.61% vs `108724c`); resize drag
is +4.4%–+12.5% offscreen / +6.1%–+7.8% Wayland from painting the 4th column (cached
formatted cell strings, unchanged paint counts; see `docs/PERFORMANCE.md`). Release
and leak-checked ASan/UBSan passed 3/3 each; visually checked in light, dark, and
Platinum previews. Uncommitted; regular desktop review and commit/install OK pending.

**#26–#27 (preview teardown tests and late services) fixed, 2026-12-02 (Claude Code, Claude Opus 5.5).**
No open findings. Committed with both audits.

**#25 fixed: previews no longer leak D-Bus services, 2026-12-02 (Claude Code, Claude Opus 5.5).**
Every preview run left a portal and `ksecretd` behind (28 processes today,
cleaned up). Committed. Open question for the user: rows launched from a
custom desktop entry (e.g. "mpv (Intel iGPU)") can't be closed or ended,
because the window's app ID (`mpv`) differs from the entry's ID.

**#22–#24 (Codex's fixes) reviewed, 2026-12-02 (Claude Code, Claude Opus 5.5).**
All verified; two were errors in my previous fixes. 3/3 suites pass,
host values correct. No open findings. Committed (`86746d8`), pushed and
installed to `~/.local`.

**System Information follow-up fixes, 2026-12-02 (Codex, GPT-6).**
#22–#24 are fixed in the working tree. CPPC suppresses the favored count when a
sentinel accompanies incomplete or inconsistent data. The preview handles an
early stop and starts with `--binary` or `--installed` from a fresh checkout.
Release and leak-checked ASan/UBSan passed 3/3 each. Committed in
`86746d8`; regular desktop review is pending.

**Gemini's System Information build reviewed; #16–#19, #21 fixed, 2026-12-02 (Claude Code, Claude Opus 5.5).**
Works on this machine (CPU, 8 P + 16 E, favored CPUs 1 and 4, both GPUs).
Decisions made by the user before commit:
1. #20 (10–12% slower height drags from the 8 new labels): accepted by
   the user; fixes not worth their complexity.
2. Names cut with "…" at the default width: kept as is (user). Model names
   have no knowable maximum length; the user can widen the window, and the
   tooltips and accessible names carry the full text.
Committed, pushed and installed to ~/.local (608e4c5).

**System Information implementation audited, 2026-12-02 (Codex, GPT-6).**
Host values, startup preview, leak-checked suites and idle CPU verified.
Open #16–#21 cover favored-core inputs, firmware filtering, revision
fallback, late layout growth, resize cost and NVIDIA no-wake test coverage.
See `AUDIT.md` and `docs/PERFORMANCE.md`. Implementation remains uncommitted.

**System Information (CPU + GPUs) and steady-state #12 built and measured, 2026-12-02 (Antigravity, Gemini 4 Neon).**
Implemented `docs/PLAN-SYSTEM-INFORMATION.md` per the hand-off: `readCpu()`
and `readGpus()` in `systemdata.{h,cpp}` (Intel Core Ultra 7 270K Plus, 24
cores 8 P + 16 E / 24 threads, 2 favored CPPC cores CPUs 1 & 4, AMD Radeon
RX 9070 XT + Intel Graphics Arrow Lake-S verified on this host; no-wake
inotify sentinel test); one-shot `MachineInfo` and change-only elision (#12);
renamed "System Information" box with pre-paint scaffold, size-hint opening
height for ≥4 table rows, non-clobbering growth, tooltips, and accessible
names. Clean Release `-Wall -Wextra` and leak-checked ASan/UBSan passed 2/2
each (47/47 `SystemDataTest`, 14/14 `AboutWindowTest`). Paired idle CPU
unchanged (`2.32%` vs `2.31%`/`2.32%`), launch-to-first-paint unchanged
(`115.65 ms` vs `115.60 ms`), `readMachineInfo()` +0.28 ms once at launch
(`22.2 → 304.3 µs`); resize numbers and screenshots (`build/sysinfo-preview/{light,dark,platinum}.png`)
recorded. Uncommitted, not installed over `~/.local`; ready for audit and
regular desktop review.

**System Information handed to Gemini, 2026-12-02 (Claude Code, Claude Opus 5.5).**
`docs/HANDOFF-SYSTEM-INFORMATION.md` points at the plan, the work order,
the audit traps (#7–#15) and Gemini's sandbox limits.

**Favored-core audits reviewed, plan revised, 2026-12-02 (Claude Code, Claude Opus 5.5).**
#14 and #15 verified and addressed: favored cores only from a verified
group of like cores with complete CPPC readings (Intel for now); the
no-wake test uses readable sentinels. Ready to build. Committed with
both audits.

**Favored-core follow-up reviewed, 2026-12-02 (Codex, GPT-6).**
The revised plan addresses #7–#13. Resolve #14 before building favored-core
reporting: require a verified comparable core group and complete readings.
#15 covers the no-wake test's inotify limits. See `AUDIT.md`.

**Favored cores added to the System Information plan; VM and Arm limits documented, 2026-12-02 (Claude Code, Claude Opus 5.5).**
Processor will also show favored cores (here 2: CPUs 1 and 4 at 5.5 GHz)
alongside cores, P/E cores and threads. Target is x86_64 on the local
machine; VM and Arm gaps are written down, not acted on. Count wording
approved. Ready to build. Uncommitted, with both plan audits.

**Plan audits reviewed; System Information plan revised, 2026-12-02 (Claude Code, Claude Opus 5.5).**
Gemini's and Codex's #7–#13 all verified and addressed in
`docs/PLAN-SYSTEM-INFORMATION.md`. Still ready to build. Uncommitted, with
both audits.

**System Information plan reviewed, 2026-12-02 (Codex, GPT-6).**
Verified Gemini's CPU topology and layout findings and reviewed the device
and metadata findings. Open plan items #7–#13 cover those areas plus GPU
power safety, CPU naming, steady-state work and GPU discovery scope.
Revise the plan before implementation. See `AUDIT.md`.

**Plan written: CPU model and GPUs in "System Information", 2026-12-02 (Claude Code, Claude Opus 5.5).**
`docs/PLAN-SYSTEM-INFORMATION.md`. GPU labels decided (GPU, or GPU 1,
GPU 2; no integrated/dedicated), boot GPU first, "Processor" with core and
thread counts (P/E split on hybrids, threads shown), layout B (caption
rows), cleaned names. All decisions made; ready to build. No code changed.

**Gemini verified #6; current build installed for the user's test, 2026-12-02 (Claude Code, Claude Opus 5.5).**
Idle CPU about 2.1% (was 3.4–3.8%). No open findings. Waiting on the user:
a look on the desktop (memory column, resizing, idle).

**Codex's idle CPU work reviewed, 2026-12-02 (Claude Code, Claude Opus 5.5).**
Idle CPU −43% confirmed independently (3.82% → 2.15% in a quiet round).
Fixed #6, an exit race that could mark a row partial for one tick. Installed
copy updated, committed and pushed. Codex's extra reuse of unchanged
processes: declined by the user (decision 5).

**Approved 4 s PSS cadence installed, 2026-12-02 (Codex, GPT-6).**
Paired idle measurements fell from 3.40–3.76% to 2.18–2.21% of one core.
The Memory heading shows `4 s`. The app list, RAM summary and swap refresh
every 2 s, and a membership change refreshes that group's PSS on the next
sample. Release and leak-checked ASan/UBSan passed 2/2 each. The source and
measurement notes are uncommitted. Regular desktop review is pending.

**Gemini's audit reviewed, #3 fixed, 2026-12-02 (Claude Code, Claude Opus 5.5).**
Text fitting split from the metrics pass: horizontal drag −5% offscreen, −4%
on Wayland; idle unchanged. New scroll bar regression test. #4 (2.6 KB leak
inside Qt's PNG writer on a failed save) accepted and suppressed in tests;
the ASan suite now runs with leak checking on and is clean. Committed and
pushed. Installed copy updated.

**#2 closed: resize cost measured and cut, 2026-12-02 (Claude Code, Claude Opus 5.5).**
A horizontal drag step on Wayland went from 1283 µs (`cc976bf`) to 671 µs,
and vertical from 679 to 633 µs. Idle cost is unchanged at about 3% CPU,
which is the next target. Installed copy updated, committed and pushed.
Waiting on the user: a look on screen.

**Performance made the primary goal, 2026-12-02 (Claude Code, Claude Opus 5.5).**
`AGENTS.md` now ranks a high-performance, well-optimized task manager above
every feature, and requires numbers for every change, however small. Opened
#2: the resize fix shipped unmeasured.

**Window resize audited, 2026-12-02 (Codex, GPT-6).**
Native Wayland frame and grip drags passed in nested KWin at 100% and 150%.
Regression coverage expanded for the fixed columns, label reflow and width
retention after a font change.
Waiting on the user: a look in the regular desktop session.

**Window resizes sideways, 2026-12-02 (Claude Code, Claude Opus 5.5).**
Minimum width instead of a fixed width; new test passes. Installed copy
updated and committed. Waiting on the user: a look on screen.

**Install step added and installed for the user, 2026-12-02 (Claude Code, Claude Opus 5.5).**
`cmake --install` puts the app in `~/.local` with its menu entry; the
`uninstall` target removes it. The portal warning is gone. Waiting on the
user: nothing (committed and pushed).

**Moved out of the theme and renamed, 2026-12-02 (Claude Code, Claude Opus 5.5).**
The app builds and both test suites pass. It runs alongside the theme's About
This Computer without sharing any name. Nobody has looked at it on screen since
the rename. No performance baseline has been recorded in this project yet.

Waiting on the user: an on-screen look at the renamed app; a license before the
repo goes public; the order of the first features below.

Next work: user decision on the optional per-process cache measured in
`docs/PERFORMANCE.md`, then the full baseline and the CPU view.

Suites: `ctest --test-dir build/release` and leak-checked ASan/UBSan passed
3/3 each (51/51 `SystemDataTest`, 16/16 `AboutWindowTest`, `preview-plasma`, 2026-12-02, dynamic Share bar).

### Claims

| Area | Claimed by |
| --- | --- |
| data | nobody |
| ui | nobody |
| control | nobody |
| tests | nobody |
| packaging | nobody |
| shared | nobody |
| audit | nobody |

## Goals

See `AGENTS.md` → Goals. In short: CPU and GPU first, then grow into a task
manager with bars and graphs, with speed and low resource use above all.

## Dependencies

- **KF6 ColorScheme (decision 32):** gives the colour scheme's
  own warning colours (NeutralText, NegativeText) for every scheme,
  light or dark, so the app doesn't parse `kdeglobals` itself. It
  already loads at runtime through KF6 IconThemes, so the process gains
  no new library. Linked into the 8 targets that compile `cpupage.cpp`.

- **libudev (optional):** fetches systemd's decoded `MEMORY_DEVICE_*`
  properties as an ordinary user. This provides slot and module metadata
  without reading root-only SMBIOS tables or invoking an external
  command. Builds without the development package keep the rest of the
  collector and omit module data. See Memory plan 3.3.

## Order of work (draft, the user decides)

1. Performance baseline of the current app (`docs/PERFORMANCE.md`).
2. CPU: model, topology (P and E cores), total and per-core usage, frequency,
   temperature, package power. First step: CPU model and GPUs in a renamed
   "System Information" box, `docs/plans/PLAN-SYSTEM-INFORMATION.md` (built
   in `608e4c5`).
3. GPU: model, usage, VRAM, clock, temperature, power, for amdgpu, i915, and
   xe; idle devices are never woken.
4. History graphs for CPU, GPU, and memory.
5. Process view: per-process CPU and memory, sorting, process controls.
6. Packaging (install step done 2026-12-02).

## Decisions

1. 2026-12-02: separate project, no sync with the theme's copy; both must
   install and run side by side (user).
2. 2026-12-02: name "Platinum Task Manager", folder
   `~/Files/Archive/projects/platinum-task-manager/platinum-tm` (user). App ID
   `io.github.orlfman.PlatinumTaskManager`, executable `platinum-task-manager`
   (Claude Code, following the name).
3. 2026-12-02: private GitHub repo orlfman/platinum-task-manager (user).
4. 2026-12-02: CMake install step with an `uninstall` target, installed for
   the user under `~/.local` (user OK'd). Menu category System;Monitor.
5. 2026-12-02: app PSS refreshes every 4 s, the rest every 2 s (user). The
   heading was "Memory (4 s)"; since the CPU column (also 2026-12-02) it is
   "Memory", with the interval in its tooltip (user accepted, #33). No
   further reuse of PSS for processes that look unchanged (Codex's 8 s /
   12 s candidates): declined by the user, since
   unchanged counters give no bound on PSS error (a 32 MiB change was
   reproduced with identical keys).
6. 2026-12-02: Applications table CPU usage column labeled `CPU`, Memory heading
   shortened from `Memory (4 s)` to `Memory` to match (keeping the 4 s PSS
   cadence and tooltip), ordered `Application | CPU | Memory | Share of RAM`,
   using 0–100% of total online CPU capacity so apps + System sum to total load (user).
7. 2026-12-02: the CPU column's resize cost (+4–8% per drag step, #31) is
   accepted; Codex's RAM-meter pixmap cache was reverted as not worth its
   complexity (user, like #20).
8. 2026-12-02: the CPU column's per-sample cost (+0.58 ms median worker
   time, #37) is accepted (user).
9. 2026-12-02: dynamic Share bar switches between `Share of RAM` (default) and
   `Share of CPU` (absolute 0–100% of total CPU capacity) via a single View menu
   toggle item (`Show Share of CPU` ↔ `Show Share of RAM`) (user). CPU
   mode's repaint cost (about 1.1 ms per sample, #38) is accepted (user).
10. 2026-12-02: the core/thread and favored-core lines under the processor
    name are hidden; that information goes on the planned CPU tab. Data
    collection, formatting and the Processor tooltip stay (user).
11. 2026-12-02: the table sorts by clicking its headings: Application A–Z,
    then Z–A, case-insensitive; CPU and Memory highest first, then lowest
    first; Application A–Z at launch. Clicking the Share heading switches
    RAM ↔ CPU instead of sorting (user). CPU sort's extra repainting while
    values change (about 0.84 ms per changing sample, #42) is accepted
    (user).
12. 2026-12-02: pages are chosen from a collapsible icon rail on the left
    (icons with names, a button folds it to icons only), not tabs across
    the top (user; `docs/plans/PLAN-CPU-TAB.md` 1.1). Nothing about it is
    remembered: every launch opens expanded on Applications, no state
    file (user). The rail folds on its own when the window gets too
    narrow for the expanded rail and unfolds when it's wide again; a
    manual fold or unfold wins until the next threshold crossing (user).
13. 2026-12-02: the CPU page is "graph first" (like Windows 11): a big
    total usage graph, a Total / Per core switch under it (Total at every
    launch, not remembered), then live values (usage, speed, temperature,
    power) and CPU facts in two columns (user; `docs/plans/PLAN-CPU-TAB.md`
    1.3).
14. 2026-12-02: Per core shows one vertical usage column per CPU (P and E
    groups side by side, favored dot) with two number rows under it,
    clock in GHz (one decimal) and temperature in °C; tooltips give full
    precision, e.g. "4,327 MHz", locale-formatted. Number rows hide on
    narrow windows instead of clipping (user; `docs/plans/PLAN-CPU-TAB.md` 1.4).
15. 2026-12-02: the Total graph covers 2 minutes and is stacked by core
    type: P-cores at the bottom, E-cores on top, a dashed line where the
    P-cores are full; plain total on CPUs that aren't hybrid (user;
    `docs/plans/PLAN-CPU-TAB.md` 1.3.1).
16. 2026-12-02: while the CPU page is shown, the Applications page's
    sampling pauses (process walk, PSS, meminfo, swaps). Switching back
    samples at once; the CPU column shows "—" until the second sample
    2 s later (user; `docs/plans/PLAN-CPU-TAB.md` 3).
17. 2026-12-02: the CPU page's Speed value is the usage-weighted average
    clock (each CPU's clock weighted by its busy time over the last
    interval); busiest, fastest and plain average in the tooltip. First
    chosen as the busiest CPU's clock, switched the same day (user;
    `docs/plans/PLAN-CPU-TAB.md` 1.3).
18. 2026-12-03: unfolding the rail by hand while the window is too
    narrow for it opens the rail as an overlay panel over the page (closed
    by choosing a page, clicking outside or Esc); the window doesn't
    resize (user, #45; `docs/plans/PLAN-CPU-TAB.md` 1.1).
19. 2026-12-03: the Per core number rows (%, GHz, °C) use the desktop's
    small font, and the opening width grows by what they need (user, #48;
    `docs/plans/PLAN-CPU-TAB.md` 1.4).
20. 2026-12-03: the rail's resize cost (#50: +14–17% per Wayland resize
    step expanded, +9% folded, idle unchanged) is accepted; most of it is
    the wider window, the rail's own painting is about 5% of a step (user).
21. 2026-12-03: the rail starts collapsed on every launch, as if folded by
    hand, and the window opens at its minimum width (the Applications
    table keeps the width it had before the rail); ≡ opens it docked when
    there's room, as the overlay otherwise. Replaces "opens expanded" from
    decision 12 / plan 5.1a (user; `docs/plans/PLAN-CPU-TAB.md` 1.1, 1.6).
22. 2026-12-03: the window's minimum width includes room for the Per core
    view's small-font number rows (about 50 px on this machine, measured in
    CPU step 2), so the window still opens at its minimum and the numbers
    fit there; number rows hide only as a fallback (many CPUs). Applications
    gets the same minimum (user; `docs/plans/PLAN-CPU-TAB.md` 1.4, 1.6).
23. 2026-12-03: Per core usage moves into the bars (mockup A, picked
    from A "inside the fill" and B "top of the track"): each CPU's usage
    number sits inside its fill at the fill's top edge, in a text color
    that contrasts with the fill; when the fill is too short to hold it,
    the number sits just above the fill in normal text color. The "%"
    row goes away and the bars get its height; GHz and °C rows stay
    (user; `docs/plans/PLAN-CPU-TAB.md` 1.4). Built in `ca59d5f`.
24. 2026-12-03: the menu bar goes away; a gear "Settings" row at the
    bottom of the rail opens the app menu (picked from a "More" row, a gear
    row and a small ⋮ button); Close Application and End Task move to a
    right-click menu on application rows, which on the System row opens
    with both items greyed out; F10 opens the gear menu; Delete runs End
    Task with its confirmation; "Close Application" replaces "Close
    Selected Application"; the Preferences placeholder is dropped; nothing
    is exported to a Global Menu applet (user; `docs/plans/PLAN-MENU.md`).
    Built in `5cf7363` and `98da1f0`.
25. 2026-12-04: the CPU page gets an Update Interval submenu in the
    Settings menu, shown only on the CPU page: 0.5 s, 1 s, 2 s (default),
    5 s and Paused, labelled as times; the graph keeps a 2-minute span at
    every speed. Originally reset to 2 s at launch. As of 2026-12-19
    it inherits the saved General default. Per core follows it.
    The Applications page stays at 2 s (user; `docs/plans/PLAN-UPDATE-INTERVAL.md`).
    See [saved default revision](docs/plans/PLAN-DEFAULT-UPDATE-INTERVAL.md).
26. 2026-12-05: a Memory page modeled on Windows 11's (look only): an In
    use graph over 2 minutes (Windows uses 60 s), a composition bar (In
    use, Modified, Standby, Free), Linux names where Windows' mean
    nothing here (Kernel reclaimable and unreclaimable for Paged and
    Non-paged pool), plus Swap with the zram ratio, memory Pressure, DIMM
    temperature and a per-slot tooltip; it gets the Update Interval
    submenu with its own preference, originally 2 s at every launch.
    As of 2026-12-19 it inherits the saved General default. The GPU page
    waits until after it (user; `docs/plans/PLAN-MEMORY-PAGE.md`). After
    Gemini's audit (#107–#114): sizes stay "GB"/"MB" app-wide with one
    decimal, and DIMM temperature is read every 10 s on the Memory page
    only (user). Built in `f9b2ba2`,
    `3d97b0f`, `9e1ea2b` and `0c4c9c3`.
27. 2026-12-07: Close Application and End Task work on every app row,
    with or without a window (tray-only and background apps included),
    and on the task manager's own row; only the System row stays greyed
    out. Close asks the app to quit (its windows first, then `SIGTERM`)
    and never escalates; End Task forces it (`SIGKILL`) after the
    confirmation (user; `docs/plans/PLAN-APP-CONTROL.md`). After Gemini's audit
    (#128–#134): apps started at login get their own rows when their
    desktop entry is shown in the app menu; hidden desktop parts stay in
    System (user). Built in `f8a7aab`, `b625e57` and `d3ca6bd`.
28. 2026-12-08: a Network page modeled on Windows 11's Ethernet and
    Wi-Fi pages (look only): one sidebar row with an adapter switcher,
    a receive/send graph over 2 minutes, link speed, totals, local IPv4
    and IPv6 addresses, and Wi-Fi network name and signal; the MAC
    address is never shown and the public IP never looked up or shown;
    only physical adapters are listed (no VPNs, container bridges or
    loopback); its own Update Interval preference; the GPU page comes
    after it; global and MAC-derived (EUI-64) IPv6 addresses are hidden
    as public or MAC-revealing (user; `docs/plans/PLAN-NETWORK-PAGE.md`).
    After Gemini's audit (#136–#142): network counters are read only on
    the Network page, so its graph doesn't fill on other pages (an
    Ethernet read costs about 93 µs on this machine's `igc` NIC) (user).
    Built in `de72b8a`, `660f986` and `dfa9bee`.
29. 2026-12-08: a Processes page directly under Applications, before
    the GPU page, modeled on Windows 11's Details tab (look only): only
    the user's own processes (no system, other users' or kernel
    threads); Memory is PSS like Applications, with RSS and a mark
    wherever Linux won't give PSS (any number of processes, not just
    this machine's four); ending a desktop-critical process is allowed
    with a strong warning; a flat sortable list with a filter box, no
    tree view; shortcuts follow the new rail order (Ctrl+1 Applications,
    Ctrl+2 Processes, Ctrl+3 CPU, Ctrl+4 Memory, Ctrl+5 Network) (user;
    `docs/plans/PLAN-PROCESSES-PAGE.md`). After Gemini's audit (#148–#154):
    command lines are shown only on request, through right-click > Show
    Command Line (bounded and sanitized); hovering a name shows only the
    program's file path (user). PSS is read in two staggered halves,
    one per 2 s update, so each process stays fresh every 4 s without a
    single burst (user, from Gemini's htop and KDE System Monitor
    notes). Built in `9c3e7f2`, `c67e406` and `b7ea5a0`.
30. 2026-12-09: Take Screenshot includes the window's title bar, border
    and shadow through KWin's `org.kde.KWin.ScreenShot2` service when
    allowed (desktop-file permission key), and falls back to today's
    contents-only grab on other desktops or on any failure; it runs
    only when the user takes a screenshot, and captures only this
    app's own window, verified before saving (user;
    `docs/plans/PLAN-SCREENSHOT-DECORATION.md`). After Gemini's audit
    (#161–#167): the window is verified through KWin's getWindowInfo
    (our PID, desktop file, not a dialog) before any pixels are read,
    failing closed to the contents-only grab; Plasma 6.8 no longer
    checks the desktop-file key, which stays for 6.7 and earlier.
    Built in `64211a9`. Close Settings and the
    floating rail before grabbing the fallback, as approved by the user.
    The Wayland frame fence uses the connection's display sync before
    sending the capture request.
31. 2026-12-09: AMD CPU temperatures, modelled on established monitors
    because there's no AMD hardware here (user;
    `docs/plans/PLAN-AMD-CPU-TEMPERATURE.md`, `AUDIT.md` #182). The plan is
    recommended and not yet confirmed: `k10temp` and `zenpower` beside
    `coretemp`; the package value is `Tdie` if present, else `Tctl`,
    matched by label (as KDE and btop do, and the kernel describes); no
    per-CCD values on AMD; several nodes shown as the hottest, with a
    "Node N" tooltip; neutral wording. User, same day: when a processor
    has no per-core temperature sensors (AMD, or any CPU without them),
    per-core temperature isn't shown at all. There's no °C row, no
    tooltip line and no core-temperature reads in Per core view. And
    with no CPU temperature sensor at all (VMs, Arm), the Details
    Temperature row is hidden, not "Unavailable"; a sensor that fails to
    read keeps the row. Revised after Gemini's audit (#183–#187):
    - driver priority `coretemp` > `k10temp` > `zenpower`;
    - zenpower's `cpu<N> Tdie` labels;
    - the pre-Zen guard;
    - PCI node numbering;
    - "Reading…" until discovery, then hidden only when there's no
      sensor, remembered across page switches;
    - Power moving into Temperature's cell;
    - gates on every core-read path.

    Accepted by the user, 2026-12-09.
32. 2026-12-09: CPU temperature colours, in steps, not a gradient (user;
    `docs/plans/PLAN-TEMPERATURE-COLOURS.md`). Normal text below the high
    limit, the colour scheme's orange (NeutralText) at or above it, and
    its red (NegativeText) at or above the critical limit. They apply to
    the Details Temperature value and each per-core °C number; the bars
    are unchanged.
    - Limits come from Intel `coretemp` (`tempN_max` and `tempN_crit`;
      85 and 105 °C here). AMD and anything without usable limits uses
      a fixed 80 and 95 °C.
    - Tooltips and accessibility add "high" or "critical" and the
      limits used.
    - A contrast guard raises colours to 4.5:1.
    - `KF6::ColorScheme` is a new dependency.

    Revised 2026-12-10 after Gemini's audit (#190–#194):
    - states come from the rounded displayed °C;
    - an Intel chip reporting only its critical limit keeps it, with
      high derived as critical − 15 °C;
    - Window colours for Details, View colours for the per-core view;
    - Active, Inactive and Disabled colours cached;
    - a bounded contrast guard against each widget's own background;
    - full tooltip, accessibility and reset rules.

    Accepted by the user, 2026-12-10. Built in `5a7b507`.
33. 2026-12-11: a GPU page with a switcher for the cards, built like the
    Network page (user; `docs/plans/PLAN-GPU-PAGE.md`):
    - three graphs over 2 minutes: usage and video engine in separate
      boxes side by side, memory below, with linked hover across them;
    - readings only while the page is shown, and only for the selected
      card;
    - last in the rail, with `Ctrl+6`;
    - AMD first, then Intel, NVIDIA last;
    - Intel usage on `i915` from KDE's `ksystemstats` helper when it's
      installed, else added up from the user's readable apps and captioned
      App usage; an Intel Usage submenu in the Settings menu switches
      between them.

    After Codex's audit (#198–#208): `xe` starts on App usage, and KDE's
    helper can be chosen there, marked as keeping that GPU awake (user);
    App usage scans every app each time,
    at most every 2 s; the video engine is the average over the card's
    video engines. Built for AMD and Intel (steps 1 to 4).
    NVIDIA is postponed (user, 2026-12-14).
34. 2026-12-12: all rail icons are plain (user). GPU uses the plain monitor
    (`monitor`, then `video-display`). CPU uses the plain chip, which Breeze
    calls `show-gpu-effects`, then `cpu-symbolic`, `cpu` and `computer`.

35. 2026-12-14: the GPU graphs keep recording on other pages once the GPU page
    was opened (user; `docs/plans/PLAN-GPU-PAGE.md` section 11). Only the selected
    card, and only where it doesn't keep a card awake or need the search
    through all apps. Replaces "only while the page is shown" in 33.
36. 2026-12-14: Paused only freezes the page it was set on (user, #273;
    `docs/handoffs/HANDOFF-PAUSE.md`). CPU and Memory keep recording every 2 s behind any
    paused page, also their own, and so does the GPU unless its page is Paused.
    The user accepted that Paused no longer brings the app to almost no CPU
    use. Hiding the window still stops everything.
37. 2026-12-14: CPU clocks (user; `docs/plans/PLAN-CPU-CLOCKS.md`). An optional
    precise mode reads APERF/MPERF through the `msr` perf PMU and falls back
    to the sysfs clocks on its own when access is refused or anything fails.
    The Speed weighting formula stays. Hybrid systems show P and E speeds
    alongside the combined Speed. #278–#281 get fixed. 2026-12-15 (user):
    precise mode waits; the fixes and P/E speeds go ahead; too-idle per-core
    cells show their latest sysfs reading. 2026-12-15 (user, from Codex's
    mockups): layout B, with P speed and E speed side by side on their own
    row between Usage/Speed and Temperature/Power (§4.2). Status of the plan: see its header and `AUDIT.md`.
    2026-12-17 (user): step 3, precise clocks, starts now, together with
    the hardware-counters switch, which lasts until restart (no sysctl.d
    file); plans revised (clocks third, Preferences tenth revision).
38. 2026-12-14: a Preferences window (user; `docs/plans/PLAN-PREFERENCES.md`). Its
    first two options are the only exceptions to "no root, no setuid
    helpers, no polkit" and "commands that need root go to the user":
    `perf_event_paranoid` 0 and back, and read access to the RAPL energy
    counters, each only on the user's click, through `pkexec` with whatever
    authorization the system's polkit policy requires, reversible, with the
    security warning shown (AGENTS.md, Performance rules). Answered
    2026-12-14 and 2026-12-15 (user): menu item "Preferences…"; Precise
    clocks a remembered checkbox there; CPU power only through powercap and
    the udev rule (no perf `power` PMU); short, plain warnings; Power hidden
    on the CPU page when **no power source** can be read (with AMD sources
    from decision 39, a machine without RAPL access can still show it); the
    first version has only the CPU power row, and the hardware-counters
    row, config file and Precise clocks checkbox come later with precise
    clocks; the real power-switch test with the user's MangoHud rule moved
    aside and back. 2026-12-16 (user): CPU power's Turn Off removes the
    app's rule and takes effect after the next restart; it never changes
    live permissions back (fifth revision of the plan). The root step is
    a small compiled helper installed root-owned by the user with one root
    command, never setuid, checked by the app before every pkexec call
    (user, 2026-12-16; seventh revision). The whole app is installed
    system-wide, `/usr/local` for local builds and `/usr` for packages,
    with the helper as part of the normal install; the `~/.local` install
    is retired (user, 2026-12-16; eighth revision; six-step migration from
    `~/.local` to `/usr/local` in `docs/plans/PLAN-PREFERENCES.md` §4.0 and
    `README.md`). Status of the plan:
    see its header and `AUDIT.md`.
39. 2026-12-14: AMD CPU power beyond RAPL (user; `docs/plans/PLAN-AMD-CPU-POWER.md`).
    RAPL stays first; when it can't be read, zenergy socket energy, then the
    AMD APU's `gpu_metrics` (CPU only: direct fields, then MangoHud's "chip
    minus graphics" as a labeled estimate). zenpower and `fam15h_power` are
    left out (user). The Power tooltip names the source and field. Every
    AMD source stays labeled untested in the README until an AMD owner
    confirms it (plan section 12). Nothing tested yet; fixtures only, once
    built. Status of the plan: see its header and `AUDIT.md`.
40. 2026-12-18: Preferences gets a new look (user; `docs/plans/PLAN-PREFERENCES.md`
    §3b): cards with icons, status pills, switches and soft warning notes
    (sketch B, Breeze mockups in `build/prefs-mockups/`). Hardware counters
    moves to the CPU section with Precise clocks nested under it. Precise
    clocks is greyed, disabled and does nothing unless hardware counters
    are actually available; its saved position takes effect when it
    un-greys (user's rule). Own switch and note widgets, no new library.
41. 2026-12-18: For the source layout move alone, the user accepts
    byte equality of all four staged Release files in place of runtime
    performance measurements (#366). Compare the actual move with its
    immediate baseline using identical settings. If the comparison is
    incomplete or differs, investigate and measure as usual. Full tests
    and sanitizer checks still apply. See `docs/plans/PLAN-SOURCE-LAYOUT.md`.
42. 2026-12-20 (user, `docs/plans/PLAN-BACKGROUND-GRAPHS.md`). Record CPU,
    Memory, connected awake network adapters and every eligible GPU from
    launch, across page switches and while hidden or minimized. This
    supersedes the Network page restriction in decision 28 and the first
    visit and selected card limits in decision 35. It replaces the
    stop-on-hide rule in decision 36. Only graph readings continue while
    hidden. Never keep a device awake to fill a graph. Pausing
    GPU stops its helpers. Pausing Network stops the watcher. CPU and Memory
    Pause freeze their views and leave shared histories running. Part 1 adds
    no settings. User controls are separate work for part 2.
43. 2026-12-20, built 2026-12-21 (user, `docs/plans/PLAN-BACKGROUND-GRAPHS.md`
    section 2). Preferences > General has five switches, all on by default and
    saved: CPU, Memory, Network, GPU, and When minimized or hidden. The first
    four decide whether a graph records away from its own page, the last
    whether any graph records while the window is hidden, minimized or covered.
    What is switched off isn't read. Until the settings are loaded no graph
    counts as switched on, so nothing is read that the user turned off. A
    page's own Paused keeps its meaning.
44. 2026-12-22 (user): feature freeze. The Disk page is the last major
    feature set before it. AMD CPU power (39) and live NVIDIA readings,
    neither built, therefore wait until after the freeze unless the user
    says otherwise. Proposed for the freeze, not decided yet: settle every
    open finding from one list, measure the whole app, correct the records
    that say #439 wasn't checked by another agent (Codex verified it on
    2026-12-21), add the missing screenshots, and tag a first release.
45. 2026-12-22 (user, `docs/plans/PLAN-DISK-PAGE.md`): one Disk page after Memory
    (`Ctrl+5`; Network becomes `Ctrl+6`, GPU `Ctrl+7`), with an active time
    graph and a transfer rate graph. The switcher says "Disk 1", "Disk 2",
    with the model above the graph. Every filesystem on the disk is listed
    with its mount point and a usage bar. From drivehealth, the user's own tool:
    an "All disks" view first in the switcher, its main mount point rule,
    temperature colours from each drive's own limits, its 70, 85 and 95%
    usage colours, and short model names. Codex audited the plan and Claude
    Code builds it. All five steps are done.
46. 2026-12-25 (user): the changelog is organized like the audit and
    performance logs. `CHANGELOG.md` is a short page that is kept up to date,
    the entries are in append-only daily files in `docs/changelog/`.
