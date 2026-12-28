# Audit register

[Find any finding by number and current status](docs/audits/INDEX.md)

Last updated 2026-12-28

Next finding number #706

## Current counts

| Priority | Open | Plan recheck | Code recheck | User decision | Needs reconciliation |
| --- | ---: | ---: | ---: | ---: | ---: |
| P1 | 8 | 0 | 3 | 0 | 0 |
| P2 | 1 | 0 | 0 | 0 | 0 |
| P3 | 0 | 0 | 0 | 0 | 0 |

## Active findings

| ID | Priority | State | Area | Remaining work or decision | Latest report |
| --- | --- | --- | --- | --- | --- |
| [#651](docs/audits/INDEX.md#finding-651) | P1 | Code recheck | Apps | Independent check of #705 | [12/28 L590](docs/audits/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--old-claims-no-longer-hand-a-process-to-its-parent-705) |
| [#654](docs/audits/INDEX.md#finding-654) | P1 | Open | Apps | Rewrite the [plan](docs/plans/PLAN-NETWORK-DRIVES.md) after its audit | [12/28 L215](docs/audits/2026/12/28.md#2026-12-28-codex-gpt-6--independent-drive-plan-audit-654) |
| [#688](docs/audits/INDEX.md#finding-688) | P1 | Open | Startup | Part of the new plan | [12/28 L219](docs/audits/2026/12/28.md#2026-12-28-codex-gpt-6--independent-drive-plan-audit-654) |
| [#689](docs/audits/INDEX.md#finding-689) | P1 | Open | UI | Part of the new plan | [12/28 L221](docs/audits/2026/12/28.md#2026-12-28-codex-gpt-6--independent-drive-plan-audit-654) |
| [#690](docs/audits/INDEX.md#finding-690) | P1 | Open | App control | Part of the new plan | [12/28 L223](docs/audits/2026/12/28.md#2026-12-28-codex-gpt-6--independent-drive-plan-audit-654) |
| [#691](docs/audits/INDEX.md#finding-691) | P1 | Open | Apps | Part of the new plan | [12/28 L227](docs/audits/2026/12/28.md#2026-12-28-codex-gpt-6--independent-drive-plan-audit-654) |
| [#692](docs/audits/INDEX.md#finding-692) | P2 | Open | Apps | Part of the new plan | [12/28 L231](docs/audits/2026/12/28.md#2026-12-28-codex-gpt-6--independent-drive-plan-audit-654) |
| [#693](docs/audits/INDEX.md#finding-693) | P1 | Open | Apps | Part of the new plan | [12/28 L233](docs/audits/2026/12/28.md#2026-12-28-codex-gpt-6--independent-drive-plan-audit-654) |
| [#694](docs/audits/INDEX.md#finding-694) | P1 | Open | App control | Check before each signal, or accept the short gap | [12/28 L248](docs/audits/2026/12/28.md#2026-12-28-codex-gpt-6--independent-drive-plan-audit-654) |
| [#696](docs/audits/INDEX.md#finding-696) | P1 | Open | Apps | Part of the new plan | [12/28 L267](docs/audits/2026/12/28.md#2026-12-28-codex-gpt-6--independent-drive-plan-audit-654) |
| [#699](docs/audits/INDEX.md#finding-699) | P1 | Code recheck | App control | Independent check of #705. The user accepted the cost | [12/28 L592](docs/audits/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--old-claims-no-longer-hand-a-process-to-its-parent-705) |
| [#705](docs/audits/INDEX.md#finding-705) | P1 | Code recheck | App control | Independent check of #705 | [12/28 L586](docs/audits/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--old-claims-no-longer-hand-a-process-to-its-parent-705) |

## Reservations

| ID | Author | Date | Subject |
| --- | --- | --- | --- |

## Abandoned reservations

| ID | Author | Date | Reason |
| --- | --- | --- | --- |

## Recent audits

| Report | Outcome |
| --- | --- |
| [2026-12-28 · Old claims no longer hand a process to its parent (#705)](docs/audits/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--old-claims-no-longer-hand-a-process-to-its-parent-705) | Fixed. It was also in the installed version. Awaits an independent check. |
| [2026-12-28 · Login rivals and parent ownership](docs/audits/2026/12/28.md#2026-12-28-codex-gpt-6--login-rivals-and-parent-ownership) | #704 verified. A retained rival lets a parent claim a login child (#705). |
| [2026-12-28 · Independent recheck of #704, #651 and #699](docs/audits/2026/12/28.md#2026-12-28-antigravity-gemini-neon--independent-recheck-of-704-651-and-699) | #704 and #651 verified in code; #699 awaits only the user's OK on ~5–6 ms per action check. |
| [2026-12-28 · Command lines are read fresh before actions, too (#704)](docs/audits/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--command-lines-are-read-fresh-before-actions-too-704) | Fixed. An action trusts nothing from before but vetoes. Awaits an independent check. |
| [2026-12-28 · Login command paths after the reset fixes](docs/audits/2026/12/28.md#2026-12-28-codex-gpt-6--login-command-paths-after-the-reset-fixes) | Verified #702 and #703. A broken command path can still authorize a login PID (#704). |
