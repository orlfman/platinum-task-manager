# Audit register

[Find any finding by number and current status](docs/audits/INDEX.md)

Last updated 2026-12-31

Next finding number #778

## Current counts

| Priority | Open | Plan recheck | Code recheck | User decision | Needs reconciliation |
| --- | ---: | ---: | ---: | ---: | ---: |
| P1 | 0 | 0 | 0 | 1 | 0 |
| P2 | 0 | 0 | 0 | 0 | 0 |
| P3 | 0 | 0 | 0 | 0 | 0 |

## Active findings

| ID | Priority | State | Area | Remaining work or decision | Latest report |
| --- | --- | --- | --- | --- | --- |
| [#654](docs/audits/INDEX.md#finding-654) | P1 | User decision | Apps | Installation of the committed fixes of #775 through #777, and a short look by the user | [12/31 L455](docs/audits/2026/12/31.md#2026-12-31-codex-gpt-6--independent-recheck-of-drive-errors-during-cancellation-777) |

## Reservations

| ID | Author | Date | Subject |
| --- | --- | --- | --- |

## Abandoned reservations

| ID | Author | Date | Reason |
| --- | --- | --- | --- |

## Recent audits

| Report | Outcome |
| --- | --- |
| [2026-12-31 · Independent recheck of drive errors during cancellation (#777)](docs/audits/2026/12/31.md#2026-12-31-codex-gpt-6--independent-recheck-of-drive-errors-during-cancellation-777) | Verified #777 at all three calls and rechecked #775 and #776 together. No new findings. |
| [2026-12-31 · An error that is met counts, also when the action is over by then (#777)](docs/audits/2026/12/31.md#2026-12-31-claude-code-claude-opus-56--an-error-that-is-met-counts-also-when-the-action-is-over-by-then-777) | Right and fixed, with two more places and a test for every call. Awaits a recheck. |
| [2026-12-31 · Independent recheck of the #775 and #776 fixes](docs/audits/2026/12/31.md#2026-12-31-antigravity-gemini-neon--independent-recheck-of-the-775-and-776-fixes) | Verified #775 and #776; reopened #654 for #777 (real `SYS_openat2` error in `CommandApps::resolve()` mistaken for a given-up action). |
| [2026-12-31 · Errors in a warning count, and given up actions read nothing more (#775, #776)](docs/audits/2026/12/31.md#2026-12-31-claude-code-claude-opus-56--errors-in-a-warning-count-and-given-up-actions-read-nothing-more-775-776) | Both right and fixed, with tests. Await a recheck. |
| [2026-12-31 · Review of all three drive steps (#654)](docs/audits/2026/12/31.md#2026-12-31-codex-gpt-6--review-of-all-three-drive-steps-654) | Reopened #654 for two P2 findings on overlapping and cancelled actions (#775 and #776). |
