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

Last updated 2026-12-25

## Unfinished work

Work that a session left uncommitted or half done. The row goes away when the
work is finished or dropped. What is planned for later is in
[Next work](PLAN.md#next-work).

| Entry | What's left |
| --- | --- |

## Recent sessions

| Entry | Outcome |
| --- | --- |
| [2026-12-25 · Close and the Processes question tried by the user (#603, #607 and #625 verified)](docs/changelog/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--close-and-the-processes-question-tried-by-the-user-603-607-and-625-verified) | The user tried both in the installed app, all good. |
| [2026-12-25 · Final recheck of Processes and Close (#625 and #626)](docs/changelog/2026/12/25.md#2026-12-25-codex-gpt-6--final-recheck-of-processes-and-close-625-and-626) | No new findings after Claude finished the records. |
| [2026-12-25 · Cancel by default on the Processes page, smaller program (#625 and #626)](docs/changelog/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--cancel-by-default-on-the-processes-page-smaller-program-625-and-626) | Return no longer ends a process on Plasma, and the program is 26 kB smaller. |
| [2026-12-25 · Independent review of the Processes default and Close connections (#625 and #626)](docs/changelog/2026/12/25.md#2026-12-25-codex-gpt-6--independent-review-of-the-processes-default-and-close-connections-625-and-626) | #626 verified. Return cancelled all three Processes questions in virtual KWin. |
| [2026-12-25 · Third check of Close without a window list (#622 and #624 verified, #625 and #626)](docs/changelog/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--third-check-of-close-without-a-window-list-622-and-624-verified-625-and-626) | Close holds up, #625 (Processes page) and #626 (program size) opened. |
| [2026-12-25 · Cancel by default on Plasma (#624)](docs/changelog/2026/12/25.md#2026-12-25-codex-gpt-6--cancel-by-default-on-plasma-624) | Return cancels both the missing-list dialog and End Task confirmation on Plasma. |
| [2026-12-25 · Independent audit of Close without a window list (#623 verified, #624 opened)](docs/changelog/2026/12/25.md#2026-12-25-antigravity-gemini-neon--independent-audit-of-close-without-a-window-list-623-verified-624-opened) | Core state machine, 76/76 Release + ASan tests, 10 fault mutations and #623 verified; opened P2 #624 (native KDE dialog defaults `End Task` instead of `Cancel`). |
| [2026-12-25 · Gemini handoff for the Close Application audit](docs/changelog/2026/12/25.md#2026-12-25-codex-gpt-6--gemini-handoff-for-the-close-application-audit) | Independent review of #603, #607, #622 and #623 is ready for Gemini. |
| [2026-12-25 · Close without a usable window list](docs/changelog/2026/12/25.md#2026-12-25-codex-gpt-6--close-without-a-usable-window-list) | Close stops if it cannot see its own window, with End Task available after confirmation. |
| [2026-12-25 · Plan for Close without a window list approved, handoff to Codex](docs/changelog/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--plan-for-close-without-a-window-list-approved-handoff-to-codex) | The user approved the plan for #603 and #607, Codex builds it. |

## Days

| Day | Entries | What happened |
| --- | ---: | --- |
| [2026-12-25](docs/changelog/2026/12/25.md) | 38 | Changelog split into daily files, `PLAN.md` shortened. Supported desktops decided: Plasma, then LXQt, Wayland and systemd only. Login sessions through `libsystemd`. Close says so when it can't see windows. Cancel is the real default on Plasma in every question that ends something. |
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
