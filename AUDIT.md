# Audit register

[Find any finding by number and current status](docs/audits/INDEX.md)

Last updated 2026-12-25

Next finding number #627

## Current counts

| Priority | Open | Plan recheck | Code recheck | User decision | Needs reconciliation |
| --- | ---: | ---: | ---: | ---: | ---: |
| P1 | 0 | 0 | 0 | 0 | 0 |
| P2 | 1 | 0 | 0 | 0 | 0 |
| P3 | 2 | 0 | 0 | 0 | 0 |

## Active findings

| ID | Priority | State | Area | Remaining work or decision | Latest report |
| --- | --- | --- | --- | --- | --- |
| [#604](docs/audits/INDEX.md#finding-604) | P3 | Open | App control | Replace the static `QMessageBox` calls after End Task and in `openSettingsMenu()` with `open()` | [12/25 L126](docs/audits/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--review-of-603-to-609-with-the-supported-desktops) |
| [#606](docs/audits/INDEX.md#finding-606) | P2 | Open | Apps | Plan first: also take apps from the login session's scope, and remove the code for systems without systemd with it | [12/25 L130](docs/audits/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--review-of-603-to-609-with-the-supported-desktops) |
| [#608](docs/audits/INDEX.md#finding-608) | P3 | Open | System | Show a Plasma version only when `XDG_CURRENT_DESKTOP` has `KDE` | [12/25 L134](docs/audits/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--review-of-603-to-609-with-the-supported-desktops) |

## Reservations

| ID | Author | Date | Subject |
| --- | --- | --- | --- |

## Abandoned reservations

| ID | Author | Date | Reason |
| --- | --- | --- | --- |

## Recent audits

| Report | Outcome |
| --- | --- |
| [2026-12-25 · Close and the Processes question tried by the user](docs/audits/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--close-and-the-processes-question-tried-by-the-user-603-607-and-625-verified) | #603, #607 and #625 are verified. |
| [2026-12-25 · Final recheck of Processes and Close (#625 and #626)](docs/audits/2026/12/25.md#2026-12-25-codex-gpt-6--final-recheck-of-processes-and-close-625-and-626) | No new findings. #625 awaits the user trial and #626 stays verified. |
| [2026-12-25 · Cancel by default on the Processes page, smaller program (#625 and #626)](docs/audits/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--cancel-by-default-on-the-processes-page-smaller-program-625-and-626) | Both fixed and reviewed by Codex, waiting for the user's trial. |
| [2026-12-25 · Independent review of the Processes default and Close connections (#625 and #626)](docs/audits/2026/12/25.md#2026-12-25-codex-gpt-6--independent-review-of-the-processes-default-and-close-connections-625-and-626) | #626 verified. #625 passed the code checks, author follow-up pending. |
| [2026-12-25 · Third check of Close without a window list](docs/audits/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--third-check-of-close-without-a-window-list-622-and-624-verified-625-and-626) | Close holds up. #625: Return ends the process on the Processes page. #626: avoidable program size. |
