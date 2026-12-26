# Audit register

[Find any finding by number and current status](docs/audits/INDEX.md)

Last updated 2026-12-25

Next finding number #617

## Current counts

| Priority | Open | Plan recheck | Code recheck | User decision | Needs reconciliation |
| --- | ---: | ---: | ---: | ---: | ---: |
| P1 | 0 | 0 | 0 | 0 | 0 |
| P2 | 3 | 0 | 0 | 0 | 0 |
| P3 | 2 | 0 | 0 | 0 | 0 |

## Active findings

| ID | Priority | State | Area | Remaining work or decision | Latest report |
| --- | --- | --- | --- | --- | --- |
| [#603](docs/audits/INDEX.md#finding-603) | P2 | Open | App control | Show a message that doesn't block when the `LibTaskManager` plugin can't be loaded, instead of silently cancelling Close | [12/25 L124](docs/audits/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--review-of-603-to-609-with-the-supported-desktops) |
| [#604](docs/audits/INDEX.md#finding-604) | P3 | Open | App control | Replace the static `QMessageBox` calls after End Task and in `openSettingsMenu()` with `open()` | [12/25 L126](docs/audits/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--review-of-603-to-609-with-the-supported-desktops) |
| [#606](docs/audits/INDEX.md#finding-606) | P2 | Open | Apps | Plan first: also take apps from the login session's scope, and remove the code for systems without systemd with it | [12/25 L130](docs/audits/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--review-of-603-to-609-with-the-supported-desktops) |
| [#607](docs/audits/INDEX.md#finding-607) | P2 | Open | App control | Send nothing and say so when no window list is available. No X11 backend (decision 48) | [12/25 L132](docs/audits/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--review-of-603-to-609-with-the-supported-desktops) |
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
| [2026-12-25 · Deterministic session checks rechecked (#616 verified)](docs/audits/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--deterministic-session-checks-rechecked-616-verified) | The new test catches every fault tried. Nothing left open for `libsystemd`. |
| [2026-12-25 · Deterministic session checks (#616)](docs/audits/2026/12/25.md#2026-12-25-codex-gpt-6--deterministic-session-checks-616) | Both new checks caught all three faulty readers. Independent recheck pending. |
| [2026-12-25 · Final self-audit of libsystemd session checks (#616)](docs/audits/2026/12/25.md#2026-12-25-codex-gpt-6--final-self-audit-of-libsystemd-session-checks-616) | #616 opened after three broken readers passed the focused tests. |
| [2026-12-25 · #609, #614 and #615 verified, End Task tried by the user](docs/audits/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--609-614-and-615-verified-end-task-tried-by-the-user) | The switch to `libsystemd` is finished. |
| [2026-12-25 · Real login session coverage (#614 and #615)](docs/audits/2026/12/25.md#2026-12-25-codex-gpt-6--real-login-session-coverage-614-and-615) | Both deliberate failures caught. #614 and #615 await independent recheck. |
