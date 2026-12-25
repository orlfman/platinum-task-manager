# Audit register

[Find any finding by number and current status](docs/audits/INDEX.md)

Last updated 2026-12-25

Next finding number #610

## Current counts

| Priority | Open | Plan recheck | Code recheck | User decision | Needs reconciliation |
| --- | ---: | ---: | ---: | ---: | ---: |
| P1 | 0 | 0 | 0 | 0 | 0 |
| P2 | 5 | 0 | 0 | 0 | 0 |
| P3 | 2 | 0 | 0 | 0 | 0 |

## Active findings

| ID | Priority | State | Area | Remaining work or decision | Latest report |
| --- | --- | --- | --- | --- | --- |
| [#603](docs/audits/INDEX.md#finding-603) | P2 | Open | App control | Show a non-blocking message when `LibTaskManager` plugin loading fails instead of silently cancelling Close Application | [12/25 L100](docs/audits/2026/12/25.md#2026-12-25-antigravity-gemini-neon--applications-tab-production-readiness-and-non-kde-review-603-to-609) |
| [#604](docs/audits/INDEX.md#finding-604) | P2 | Open | App control | Replace blocking static `QMessageBox` calls in `confirmEndTask()` (and `openSettingsMenu()`) with async `open()` dialogs | [12/25 L102](docs/audits/2026/12/25.md#2026-12-25-antigravity-gemini-neon--applications-tab-production-readiness-and-non-kde-review-603-to-609) |
| [#605](docs/audits/INDEX.md#finding-605) | P2 | Open | Apps | Cache PSS per PID and stagger Applications `smaps_rollup` reads to cut 68.6 ms bursts and ~2.3% idle CPU | [12/25 L104](docs/audits/2026/12/25.md#2026-12-25-antigravity-gemini-neon--applications-tab-production-readiness-and-non-kde-review-603-to-609) |
| [#606](docs/audits/INDEX.md#finding-606) | P2 | Open | Apps | Enable `/proc` fallback when `app.slice` is unused (LXQt, XFCE, WMs) and decide on unregistered GUI apps | [12/25 L106](docs/audits/2026/12/25.md#2026-12-25-antigravity-gemini-neon--applications-tab-production-readiness-and-non-kde-review-603-to-609) |
| [#607](docs/audits/INDEX.md#finding-607) | P2 | Open | App control | Make `LibTaskManager` optional, support non-KWin window closing (LXQt/X11/wlroots), and guard `Close` when no window backend is active | [12/25 L108](docs/audits/2026/12/25.md#2026-12-25-antigravity-gemini-neon--applications-tab-production-readiness-and-non-kde-review-603-to-609) |
| [#608](docs/audits/INDEX.md#finding-608) | P3 | Open | System | Gate `plasmaVersion()` on `KDE` in `XDG_CURRENT_DESKTOP` so non-KDE sessions (e.g. LXQt) do not display a Plasma version | [12/25 L110](docs/audits/2026/12/25.md#2026-12-25-antigravity-gemini-neon--applications-tab-production-readiness-and-non-kde-review-603-to-609) |
| [#609](docs/audits/INDEX.md#finding-609) | P3 | Open | App control | Prefer optional `libsystemd` for logind session counting instead of parsing private `/run/systemd` files | [12/25 L112](docs/audits/2026/12/25.md#2026-12-25-antigravity-gemini-neon--applications-tab-production-readiness-and-non-kde-review-603-to-609) |

## Reservations

| ID | Author | Date | Subject |
| --- | --- | --- | --- |

## Abandoned reservations

| ID | Author | Date | Reason |
| --- | --- | --- | --- |

## Recent audits

| Report | Outcome |
| --- | --- |
| [2026-12-25 · Applications tab production-readiness and non-KDE review (#603 to #609)](docs/audits/2026/12/25.md#2026-12-25-antigravity-gemini-neon--applications-tab-production-readiness-and-non-kde-review-603-to-609) | Five P2 (#603–#607) and two P3 (#608–#609) findings opened. |
| [2026-12-25 · PLAN.md cleanup recheck (#600 to #602) and full audit](docs/audits/2026/12/25.md#2026-12-25-antigravity-gemini-neon--planmd-cleanup-recheck-600-to-602-and-full-audit) | #600–#602 verified, full audit clean, ready to commit. |
| [2026-12-25 · PLAN.md cleanup, #600 to #602 corrected](docs/audits/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--planmd-cleanup-600-to-602-corrected) | All three hold up and wait for a recheck. |
| [2026-12-25 · PLAN.md cleanup audit](docs/audits/2026/12/25.md#2026-12-25-antigravity-gemini-neon--planmd-cleanup-audit) | Archive and timings hold up; #600 to #602 open. |
| [2026-12-25 · Independent audit of changelog split and #596 to #599](docs/audits/2026/12/25.md#2026-12-25-antigravity-gemini-neon--independent-audit-of-changelog-split-and-596-to-599) | Split holds up; #596–#599 verified, no new findings. |
