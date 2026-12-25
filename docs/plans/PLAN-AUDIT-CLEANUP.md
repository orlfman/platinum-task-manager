# Plan to organize the Platinum audit history

**Migration reviewed, 2026-12-23.** Claude Code (Claude Opus 5.6)
independently reproduced the baseline `6946097` and reviewed the
[trace](../FINDING-RECONCILIATION-2026-12-23.md) and migration. Codex applied the
corrections and user decisions. See the [register](../../AUDIT.md),
[index](../audits/INDEX.md), [manifest](../audits/MANIFEST.tsv) and
[review and fix](../audits/2026/12/23.md#2026-12-23-codex-gpt-6--migration-review-and-evidence-check).
The user approved a local migration commit after the checker tests passed.
A push requires a separate decision.

## Migration review checklist

1. Verify the 23 file prefixes against Git without using the checker.
   From the project root in Bash or zsh, run the following. The comparison should
   exit successfully and the hash should match the manifest header.

   ```bash
   set -o pipefail
   original_audit() {
       tail -n +3 docs/audits/MANIFEST.tsv |
       while IFS=$'\t' read -r part_file offset bytes rest; do
           head -c "$bytes" "docs/audits/$part_file" || return 1
       done
   }
   original_audit | cmp - <(git show 6946097:AUDIT.md)
   original_audit | sha256sum
   ```

2. Expect 2,394,069 bytes, 541 original reports and 22 dates. December 23
   starts with 67,871 imported bytes followed by the reconciliation,
   validation and review reports. The original opening and 21 earlier days end with
   the exact blank separators that preceded the next heading. Git's
   whitespace check flags those 22 endings. Keep them intact.
3. From the top of the register follow #4, #296, #529 and #188 to their
   first and latest reports. Try the intermediate links in the trace and
   the no-new-findings recheck under the calendar. Compare the corrected
   dispositions and December 23 decisions with the dated reconciliation.
4. Run `python3 tools/check-audits.py` for the working tree and Git
   index, and `python3 tools/test-check-audits.py` for the scratch cases.
   Run `python3 tools/check-audits.py --commit HEAD` to compare the latest
   commit with its first parent. At migration the trace supplies all 529
   dispositions. Later changes to priority or state must cite an appended
   report line naming that ID. Human review still determines whether the
   evidence supports the decision.

## Original proposal and pre-baseline measurements

**Third revision, 2026-12-23.** Codex (GPT-6), working tree over `9185030`,
after three reviews by Claude Code (Claude Opus 5.6). Step 5 now allows
reports to be committed after the day they were written.
No records have moved. The current `AGENTS.md` rules remain in effect.
This document authorizes no commits.

Keep the entire review history in a fresh checkout. Make it easy to find what
needs work today, what happened to any finding and who verified or accepted
it. **All three reviews are recorded in the unsplit log. The documentation
baseline awaits user approval. After that commit, complete the ID review in step 4
before replacing the log.** An independent reviewer should check the
reconciliation and the proposed migration separately.

## What the reviews established

The first detailed report starts on line 1,254. One line in the opening
section is 72,796 bytes. The volume already justifies daily archives.

| Working-tree `AUDIT.md` on 2026-12-23 | Value |
| --- | ---: |
| Size | 2,388,395 bytes |
| Lines | 33,138 |
| Words (`wc -w`) | 322,237 |
| Opening section | 1,253 lines, 155,658 bytes |
| Dated reports | 537 |
| Dates in chronological order | 22 |
| Largest day | 245,057 bytes on December 9 |
| Highest recorded Platinum ID | #529 |

SHA-256 of the reviewed file, including the uncommitted cleanup audit, is
`ea87c41b60fa475fc11c362dd1f947ef3fe1a0ebe1459b230d7c614ea236de70`.

Both reviewers reproduced the original bytes by joining the opening section
and the 22 daily groups in order. Codex repeated the check in memory after
Claude's review. The counts and line references below apply to that exact
snapshot. Recording the reviews changed the log. Recompute
the counts, hashes, line locations and link exceptions from that commit.

### Findings to carry forward for reconciliation

The old headline says 0 P1, 11 P2 and 1 P3. It cannot identify the outstanding
work. **Keep all 13 candidates below visible until checked.** These are 11 P2
and two P3 candidates across several states. They are not the new open totals.
The full trace of all 529 IDs is pending. Only the user can accept or defer a finding.

| ID | Priority | Proposed handling and evidence in the reviewed snapshot |
| --- | --- | --- |
| #111 | P2 | Awaiting user review. Memory module parsing and optional libudev. See lines 5295, 5387 and 1243. |
| #112 | P2 | Awaiting user review. DIMM temperature reads and cost. See lines 5305, 5516, 5912 and 1243. |
| #114 | P3 | Awaiting user review. Memory measurements, layout and tests. See lines 5325, 5912 and 1243. |
| #188 | P3 | Awaiting user choice of AMD temperature wording. Lines 12606–12647 explain the NUMA ambiguity. `src/cpu/cpupage.cpp:1403` still uses `Node %1: %2 °C`. |
| #291 | P2 | Needs reconciliation. Likely resolved. Check the full original scope against the evidence below before recording closure. |
| #292 | P2 | Open AMD scope. Power and counters have separate fixes. Lines 24778 and 24898–24900 retain AMD access and state handling. |
| #297 | P2 | Open AMD plan candidate. zenergy socket and node coverage, line 19398. |
| #300 | P2 | Open AMD plan candidate. APU field meanings by producer, line 19409. |
| #301 | P2 | Open AMD plan candidate. Safe first read of APU metrics, line 19420. |
| #306 | P2 | Open AMD scope. Rechecking access when another session changes it. Lines 24898–24900 and 24929 distinguish the perf fix. |
| #308 | P2 | Open AMD plan candidate. Proving absence of another GPU or accelerator, line 19464. |
| #309 | P2 | Open AMD plan candidate. Power source, coverage and estimate labels, line 19471. |
| #312 | P2 | Open AMD scope. Suspend during an APU read can look like permission denial. See lines 19501 and 29256 and the AMD plan at line 180. |

The eight AMD candidates concern sources that
[the AMD power plan](PLAN-AMD-CPU-POWER.md) says are unbuilt. Trace the
original scope of each. A plan-only issue may already have a verified
documentation fix. Calling a project phase deferred does not record a user
decision on each finding. Count #292 and #306 once each across all tracks.

**Memory and the missing P3.** The December 6 status preserved at line 1243
says #111, #112 and #114 await final user review. Commit `0c4c9c3` contains
the step 4 work. On December 15, line 1182 contains both the earlier P3 count
of two after #317 was verified and the later count of one. The recorded CPU
acceptance names #278–#281, #307 and #313–#317. Neither #114 nor #188 is
named. Codex found no explicit closure for either. Check for later decisions
and bring any remaining choices to the user. Never drop one to match a total.

**#291 has evidence for closure.** Lines 22028–22035 retained status 5 in
the deferred counters plan after the power fix. The later
[Preferences plan](PLAN-PREFERENCES.md) specifies in §§4.1 and 4.3 helper results
0, 4 and 6. Codex checked the counters branches in
`src/helper/privhelper.cpp:552–591` and `parseOutcome` in
`src/helper/privprotocol.cpp:216–231`. A paired result of 5 falls through
to uncertain. The December 17 audit at lines 25110–25111 verified status 4
before any write and 6 after failed rollback. During step 4, compare the
original requirements at lines 18499–18518 with the app recheck starting
at 22791 and the later counters evidence. Include launcher outcomes, refresh
and operation lifetime. If all parts are covered, record **Verified in code**
with the evidence in the reconciliation report. Otherwise name the gap.
This revision leaves #291 unchanged.

## Proposed files and responsibilities

```text
AUDIT.md                         Current work and reservations
docs/audits/INDEX.md             Current disposition of every Platinum ID
docs/audits/legacy-status.md     Entire original opening section
docs/audits/MANIFEST.tsv         Ordered byte counts and hashes for the split
docs/audits/2026/12/02.md        All reports for December 2 in original order
…                                One file per reporting day
docs/audits/2026/12/23.md        December 23 reports, append only
tools/check-audits.py            Proposed consistency and preservation checks
```

Use America/Phoenix dates. Keep reports covering multiple areas together.
The index connects work across dates, such as #296 on December 15, 16 and 21.

### Register in AUDIT.md

Put the lookup link immediately below the title. Existing references such as
`AUDIT.md #4` in `tests/lsan.supp:6` should take a reader straight to the
lookup route. Aim for under 200 lines while keeping every active ID visible.

```markdown
# Audit register

[Find any finding by number and current status](docs/audits/INDEX.md)

Last updated YYYY-MM-DD
Next finding number #N

## Current counts

| Priority | Open | Plan recheck | Code recheck | User decision | Needs reconciliation |
| --- | ---: | ---: | ---: | ---: | ---: |

## Active findings

| ID | Priority | State | Area | Remaining work or decision | Latest report |
| --- | --- | --- | --- | --- | --- |

## Reservations

| ID | Author | Date | Subject |
| --- | --- | --- | --- |

## Recent audits

Five latest reports, each with a link and a one-line outcome.
```

### Counting rules

On December 17, plan fixes awaiting recheck stayed in the old totals
(lines 726–742). On December 23, #528 and #529 left the totals before their
independent recheck (lines 5–13). Use one active state per ID and compute
each priority's columns from the rows. Never combine pending checks with open.

| State | When it applies |
| --- | --- |
| Open | A known problem still requires investigation, a change or required implementation. Includes reopened and partially fixed work. |
| Plan recheck | Fixed in plan, awaiting independent verification of the text. |
| Code recheck | Fixed in code, awaiting independent verification of the implementation. |
| User decision | The remaining step belongs to the user, including desktop review, wording, acceptance or deferral. |
| Needs reconciliation | Conflicting or missing evidence prevents assigning a reliable state. Identify the missing evidence and next check. |

For a mixed case, keep any known outstanding work open. Otherwise track the
next required step and describe the other parts in the report. Preserve the
distinction between verified in plan and verified in code. A verified plan
fix closes only a plan-only issue. If implementation is part of the finding,
keep that work visible. Verification of one part never closes another.

The checker accepts exactly the five active states above and the five
closed states below. Only active IDs appear in the register's findings
table. Keep every finding in the index. Record the evidence, scope and
reviewer or user decision in a dated report. Reopen under the original ID.
Reservations have no severity or finding state and are excluded from totals.

| Closed state | Evidence required |
| --- | --- |
| Verified in code | Independent verification of the implementation for the full scope, including any required user review. |
| Verified in plan | Independent verification of a plan-only correction with no implementation owed for this ID. |
| Accepted | The user explicitly accepted the remaining behavior or cost. |
| Deferred | The user explicitly postponed this finding. Keep the reason and any revisit condition visible in the index. |
| Not an issue | A documented decision that the behavior is not a defect. For example, the user classified #159 this way on December 9 (lines 10299–10307). |

### Finding index and historical navigation

**The index holds current status.** The register mirrors its active rows.
Historical labels describe the day of the report. A text scan found about
370 severity phrases containing "open" in the reports. Never derive current
state by counting those phrases or taking the last mention of an ID.

Keep one short row per finding with ID, severity, area, description, status,
first report and latest substantive report. Use stable ID anchors in the
index. For legacy evidence, link to the dated level-two report heading and
show the finding's line number within the archived daily file next to it.
Fourteen of 22 days repeat subheadings such as "Findings". Codex found
no repeated level-two titles within a day in this snapshot. Validate the
rendered anchor, including any duplicate suffix, and check that the cited
line lies inside the intended report. Do not insert anchors into old text.
Link the full sequence of fixes, decisions and rechecks from the index or a separate
history section when two links are insufficient. Include a calendar of daily
files, reports without findings and a link to the old status history. If the
index eventually needs blocks of 100, preserve its original lookup links.

Label outside IDs explicitly, for example `macos9-theme #382–#414`. Those
numbers also occur in Platinum. Exclude references to other projects from
Platinum's allocation and status checks. Leave the original wording intact.

**Four legacy relative links.** Moving the bytes changes the base directory.
Keep the original links untouched. Add the following four working alternatives
to the index, relative to `docs/audits/INDEX.md`. Recheck positions and
destinations against the committed baseline. The leading source numbers are
original lines, followed by the location after the proposed split.

| Original line | Archived location | Destination from the index |
| ---: | --- | --- |
| 571 | `legacy-status.md:571` | `../../AGENTS.md#layout` |
| 10936 | `2026/12/09.md:980` | `../PERFORMANCE.md#2026-12-09-codex-gpt-6--processes-cgroup-ownership-watches-168172` |
| 13875 | `2026/12/11.md:8` | `../PERFORMANCE.md` |
| 14577 | `2026/12/11.md:710` | `../PERFORMANCE.md` |

Explain two more limitations in the index.

- Original `AUDIT.md:line` references drifted as statuses were prepended.
  Codex counted 15 literal occurrences on 12 lines, with 13 different first
  line numbers and a further 295 in `AUDIT.md:16, 295`. That gives 14 distinct
  starting numbers including the shorthand. Look up the cited revision and
  report heading before trusting a number. A baseline line map alone cannot
  recover the intended target of every older reference.
- The preamble contains 194 mentions of "final entry". The intended report
  was often the last one at the time. Use date, author, ID and Git history
  to identify it. Mark ambiguous references explicitly. New summaries must
  link to the specific report.

### Shared workflow to adopt at migration

Update `AGENTS.md` sections Read first, Layout, Claims, Audits and session
handoff together. Link future `PLAN.md` status updates to the register and
stop copying the totals. Preserve old status text.

Add `| audit | nobody |` to the `PLAN.md` Claims table at migration. Any
auditor may take this short claim independently of `shared`, including
while another agent works on CMake or tools. Keep the checker source under
`shared`. Hold `audit` only during register updates and the corresponding
index and report writes. Release it between reservation and publication.
No claim is needed to read the evidence, conduct a review or draft a report.

1. **Reserve the next ID before writing a new finding.** Take `audit`,
   re-read the register, add the reservation and advance the next number
   in the same edit. Release the claim. Never reuse an ID. Document
   abandoned reservations separately so unexplained gaps fail validation.
2. Draft the full audit outside the claim, even for no findings. Record
   date, auditor and model, revision, findings, checks, limits and performance
   evidence under the existing rules. Link the measured entry in
   `docs/PERFORMANCE.md`. Give new reports unique anchors.
3. Take `audit` for publication, re-read the files and append to the current
   Phoenix day's file. Corrections always go into today's file, even when
   they concern an older day. Link them to the original report and ID.
   Replace completed reservations with index entries and applicable active
   rows. Update existing IDs in place in the index and register. Refresh
   counts and the last five links, check consistency and release the claim.
   Stop accumulating earlier status paragraphs.

## Migration and independent verification

1. **Record the reviews and commit the intact documentation baseline with
   the user's OK.** Record all Claude reviews and Codex's independent
   checks in the existing `AUDIT.md` under the current rules. Distinguish
   the supplied reviews from checks run locally. Include dates, reviewers,
   revisions, results and limits. Coordinate a pause in writes and capture
   the resulting bytes. Commit the unsplit log with the related pending
   documentation, including `docs/plans/PLAN-BUILD-CLEANUP.md` cited by its latest
   cleanup audit, this plan, and the related `AGENTS.md`, `PLAN.md` and
   `CHANGELOG.md` changes and the review note in `docs/PERFORMANCE.md`.
   Verify the cited project documents exist in the
   commit. Keep unrelated changes, ignored build artifacts and all migration
   changes out. Compare `git show <baseline>:AUDIT.md` byte for byte with the
   captured input. Record the full commit ID, size and SHA-256. If the log
   changes before replacement, stop and establish a fresh approved baseline.
2. **Stage the split separately.** Split raw bytes at dated level-two report
   headings in original order. Preserve the opening section, every report,
   all whitespace, link text and line endings. Add no wrappers or anchors to
   migrated bytes. Verify that headings are real entries and dates never go
   backwards. Retain tests, measurements, paths, limits, disagreements,
   corrections and decisions exactly as written.
3. **Make the proof repeatable.** Track an ordered manifest with the baseline
   identity and one row per part giving path, source byte offset, original
   byte length, SHA-256, original line interval and report count. Include
   the preamble. Check contiguous coverage with no gaps or overlaps. For the
   final baseline day record the exact prefix length. For example,
   December 23 has 62,551 original bytes in the reviewed snapshot, before
   recording the reviews. Apply step 5 to any reports following the imported
   bytes, using the newest imported date as the initial lower bound. Concatenate
   the recorded portions and compare directly with the Git blob and its
   recorded SHA-256. The opening section is immutable. Protect later
   reports using the separate Git checks below.
4. **Reconcile every ID before replacing the live log.** Trace #1 through
   #529 and any subsequent allocations in the baseline. Expand ranges,
   distinguish external references, follow partial fixes and reopenings,
   and check explicit user decisions against the reports, plans, changelog
   and relevant commits. Record first and latest evidence, scope and status.
   Investigate missing or duplicate IDs. Resolve the candidate list above
   with evidence or flag remaining uncertainty by ID for the user. Do not
   force any list to match an inherited count.

   **Where results go.** After the intact baseline commit, write a dated
   "Finding reconciliation" report in the staged archive for the current
   Phoenix date (`docs/audits/YYYY/MM/DD.md`), outside the original bytes.
   Include the baseline commit ID, IDs reviewed, lists by state and priority,
   discrepancies, closure evidence and remaining user decisions. Link the
   report from the index. Have it reviewed before replacing the log. Include
   it in the migration commit without changing the baseline.
5. **Build the register, index and checker.** Add `tools/check-audits.py`
   as a separate migration deliverable. Check unique IDs, reservations,
   explained gaps, next number, active/index agreement, counts by state and
   priority, dates, five recent reports, paths and anchors. Reject unknown
   states and closed IDs in the active table. Check first and latest links
   and line numbers against the intended reports. Allow only the documented
   legacy exceptions at their recomputed positions in the preserved bytes.
   Check their replacements. Verify the manifest and baseline reconstruction.
   Test failures on scratch copies with a missing ID, duplicate reservation,
   stale total, wrong next ID, bad anchor, changed byte and truncated prefix.
   Test a valid same-day append too. Human review establishes dispositions.

   **Protect new reports after migration.** Compare every tracked daily file
   against its last committed bytes, including files created after the split.
   For local checks compare both the staged version and the working copy
   with `HEAD`. For a committed change compare the commit to its parent.
   Reject deletion, renaming, truncation or any change inside the committed
   prefix. A missing Git baseline makes the check incomplete.

   **Use the newest committed report date as the lower bound.** Read it
   from `HEAD` for local checks or the parent for a historical commit.
   Files for earlier dates must remain byte-identical. A file for that date
   or later may grow or be created. Check all additions, including new daily
   files, in chronological file order. Each complete report must match its
   file's date, stay in nondecreasing date order and fall no later than the
   check date. Use today's Phoenix date locally and the commit's committer
   date in America/Phoenix for a past commit. The manifest covers imported
   bytes in the migration itself. Authors still write reports and corrections
   in today's file.

   In 8 of 104 commits touching `AUDIT.md` through `9185030`, 27 reports
   predated the commit day. None predated the newest report already committed.
   For example, `b3b751a` committed six December 18 reports just after midnight
   on December 19. Test both an append and a new file committed the next day.
   Both must pass within the bounds. Reject a report older than the newest
   committed date, a future date, a date/path mismatch, reversed order, an
   edit inside a committed report and deletion of a daily file. Accept a
   correction appended today.
6. **Review before committing the migration.** Have another agent reproduce
   the proof from Git, check the ID reconciliation and try #4, #296, a recent
   fix, an unresolved case and a no-findings report. Confirm the index points
   to the right evidence and no record changed. Apply the shared instructions
   with the migration. Keep the migration in its own commit, separate from
   the intact baseline, only with the user's authorization. Push only when
   requested.

**Never squash or rewrite the audit history.** Comparing reports by heading
across 104 commits touching `AUDIT.md` confirmed that 21 reports changed
after their first committed version. Dozens of earlier status wordings are
recoverable from Git alone. Claude estimated about 44 sentences. The precise
number depends on sentence boundaries and treatment of repeated totals.
For example, `ca59d5f` records #79 as open before the later fix. Keep all
prior revisions reachable as well as every byte of the migration snapshot.

## Scope of this revision

This revision updates the plan and records the reviews. No split, checker
implementation, finding closures, commits or installation. Consider
older `PLAN.md` status history, `CHANGELOG.md` and `docs/PERFORMANCE.md`
separately in future work.
