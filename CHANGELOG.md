# Changelog

What each session did is in one file per day in
[docs/changelog/](docs/changelog/) (`YYYY/MM/DD.md`, America/Phoenix dates,
oldest first, append-only once committed). This page is kept up to date and
shows what is unfinished, the newest sessions and what happened on each day.

- **List all entries in date order (bash and fish):**
  `grep -n '^## 20' docs/changelog/*/*/*.md`
- **A finding, file or commit:** search for it, e.g.
  `grep -rnw '#530' docs/changelog/`. This misses entries that only name a
  range, such as "#530 to #534". The [index](docs/audits/INDEX.md) has the state
  of every finding and the days of its first and latest report.
- **Older notes** that name an entry or a line of `CHANGELOG.md` mean the
  single file from before 2026-12-25, newest first. The entry's date names the
  daily file. For line numbers use the revision of the note, or
  `git show ae3e583:CHANGELOG.md`, the last one before the split.

Last updated 2026-12-28

## Unfinished work

Work that a session left uncommitted or half done. The row goes away when the
work is finished or dropped. What is planned for later is in
[Next work](PLAN.md#next-work).

| Entry | What's left |
| --- | --- |

## Recent sessions

| Entry | Outcome |
| --- | --- |
| [2026-12-28 · Changes during a signal batch accepted (#694, #707)](docs/changelog/2026/12/28.md#2026-12-28-user-with-claude-code-claude-opus-56--changes-during-a-signal-batch-accepted-694-707) | #694 and #707 accepted, #706 committed. Not installed. |
| [2026-12-28 · Batch timing plan recheck](docs/changelog/2026/12/28.md#2026-12-28-codex-gpt-6--batch-timing-plan-recheck) | #710 verified in plan. #694 and #707 remain reproducible. No new findings. |
| [2026-12-28 · No time limit for the signals of a batch (#710)](docs/changelog/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--no-time-limit-for-the-signals-of-a-batch-710) | The app control plan no longer promises a time. |
| [2026-12-28 · Signal rollback recheck](docs/changelog/2026/12/28.md#2026-12-28-codex-gpt-6--signal-rollback-recheck) | #706, #708 and #709 verified. #694 and #707 remain reproducible. No 0.25 ms bound (#710). |
| [2026-12-28 · The look between signals is taken back (#694, #707)](docs/changelog/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--the-look-between-signals-is-taken-back-694-707) | #694 can only be accepted, #706 fixed. |
| [2026-12-28 · Independent signal batch review](docs/changelog/2026/12/28.md#2026-12-28-codex-gpt-6--independent-signal-batch-review) | #706 verified. Missed owner changes and skipped helpers remain (#694, #707–#709). |
| [2026-12-28 · Entry changes between two signals (#694)](docs/changelog/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--entry-changes-between-two-signals-694) | #694 and #706 fixed. A look before each signal, a full check only after a change. |
| [2026-12-28 · The user tries the installed version (#651, #699)](docs/changelog/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--the-user-tries-the-installed-version-651-699) | Both pages, Close, Ask to Quit and End Task work on the real desktop. |
| [2026-12-28 · Independent recheck of #705, #651 and #699 (44777d4)](docs/changelog/2026/12/28.md#2026-12-28-antigravity-gemini-neon--independent-recheck-of-705-651-and-699-44777d4) | #705, #651 and #699 verified in code. No new findings. |
| [2026-12-28 · Start script fixes installed (#651, #695, #697 to #705)](docs/changelog/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--start-script-fixes-installed-651-695-697-to-705) | The user installed `4560e3f`, the files match the build. |

## Days

| Day | Entries | What happened |
| --- | ---: | --- |
| [2026-12-28](docs/changelog/2026/12/28.md) | 48 | Processes order fixed, verified and seen on screen (#682, #685). Repeated rounding fixed, remaining cost traced and accepted (#686). Installed. Full command line and filter by application built, audited, seen on screen and accepted (#683, #684, #687). Installed. #654 reproduced, its plan audited and to be rewritten. Changed start scripts noticed and entries read fresh before actions (#651, #695, #697 to #705), all verified in code. Installed and tried by the user. A script that changes while an action reads is noticed (#706), not installed. A look between two signals built and taken back (#708, #709), the remaining gap accepted (#694, #707, #710). |
| [2026-12-27](docs/changelog/2026/12/27.md) | 31 | LXQt fixes through #667 rechecked. Built the starts plan and Steam game rows (#668–#675) and fixed six self-audit findings. Gemini's independent audit verified #671–#678, moved #679 to User decision, opened #680–#681 and reopened #668. Both new issues fixed and rechecked. Cost accepted, installed and tried on Plasma and LXQt. |
| [2026-12-26](docs/changelog/2026/12/26.md) | 14 | LXQt trial, gaps plan and approval. Part A stopped on #653. Part B pending. |
| [2026-12-25](docs/changelog/2026/12/25.md) | 58 | Changelog split into daily files, `PLAN.md` shortened. Supported desktops decided: Plasma, then LXQt, Wayland and systemd only. Login sessions through `libsystemd`. Close says so when it can't see windows. Cancel is the real default on Plasma in every question that ends something. Desktop header and nonblocking messages built; #627–#629 fixed and verified. LXQt apps planned (#606, #630), audited (#631–#636), rechecked, built with #637, and independently audited (#637 verified). #638 and #639 verified twice. |
| [2026-12-24](docs/changelog/2026/12/24.md) | 53 | Memory figure for apps that hide themselves, Processes headings with large fonts, app control for start scripts and terminal units. Record of workarounds, first live run on Intel's xe driver, `docs/` and the performance log organized. |
| [2026-12-23](docs/changelog/2026/12/23.md) | 57 | Close and end apps that hide themselves, one set of ownership rules for rows and actions. Space on NTFS disks and FAT sticks. Audit log split into daily reports with a register. |
| [2026-12-22](docs/changelog/2026/12/22.md) | 48 | Disk page, planned and built, with ZFS and bcachefs. Feature freeze decided. |
| [2026-12-21](docs/changelog/2026/12/21.md) | 27 | Background graphs finished, with switches in Preferences. CPU power tied to the RAPL zone instead of its name. |
| [2026-12-20](docs/changelog/2026/12/20.md) | 13 | Background graphs planned, part 1 built through step 3. |
| [2026-12-19](docs/changelog/2026/12/19.md) | 44 | New look for Preferences, with tabs and a saved default update interval. |
| [2026-12-18](docs/changelog/2026/12/18.md) | 10 | Precise clocks accepted. Sources grouped under `src/`. New look for Preferences planned. |
| [2026-12-17](docs/changelog/2026/12/17.md) | 31 | Precise clocks planned and built. Tooltips for labels and the load average. |
| [2026-12-16](docs/changelog/2026/12/16.md) | 49 | Preferences window with the CPU power switch and its root helper. App moved to the system-wide install. Network graph fills and legend marks. |
| [2026-12-15](docs/changelog/2026/12/15.md) | 29 | P-core and E-core speeds, Power hidden when it can't be read. Plans for clocks, Preferences and AMD power audited. |
| [2026-12-14](docs/changelog/2026/12/14.md) | 24 | GPU history on other pages, GPU graph fills, Paused only for its own page. NVIDIA postponed. Clocks, Preferences and AMD power planned. |
| [2026-12-13](docs/changelog/2026/12/13.md) | 12 | GPU step 4: Intel app usage, clock and usage sources. |
| [2026-12-12](docs/changelog/2026/12/12.md) | 21 | GPU steps 1 to 3: AMD data, the page and its update interval. |
| [2026-12-11](docs/changelog/2026/12/11.md) | 6 | GPU page planned. |
| [2026-12-10](docs/changelog/2026/12/10.md) | 2 | CPU temperature colours and collector fixes. |
| [2026-12-09](docs/changelog/2026/12/09.md) | 6 | Processes page finished, screenshots with the window decoration, AMD CPU temperatures. |
| [2026-12-08](docs/changelog/2026/12/08.md) | 6 | Close Application, Network page, Processes page steps 1 and 2. |
| [2026-12-07](docs/changelog/2026/12/07.md) | 2 | App control steps 1 and 2: which process belongs to which app, End Task. |
| [2026-12-06](docs/changelog/2026/12/06.md) | 3 | Fixes for the Memory page and the Settings submenu. |
| [2026-12-05](docs/changelog/2026/12/05.md) | 11 | Memory page planned and built. License GPL-3.0-or-later. |
| [2026-12-04](docs/changelog/2026/12/04.md) | 8 | Update interval for the CPU page. |
| [2026-12-03](docs/changelog/2026/12/03.md) | 40 | CPU page planned and built, with the Per core view. Menu bar replaced by the sidebar's Settings row and a right-click menu. |
| [2026-12-02](docs/changelog/2026/12/02.md) | 58 | Project moved out of the theme and renamed. Cheaper resizing and idle sampling, System Information, CPU usage column, Share bar, sorting. |
