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
| [2026-12-25 · Deterministic session checks rechecked (#616 verified)](docs/changelog/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--deterministic-session-checks-rechecked-616-verified) | Codex's last test gap is closed, nothing is left open for `libsystemd`. |
| [2026-12-25 · Deterministic session checks (#616)](docs/changelog/2026/12/25.md#2026-12-25-codex-gpt-6--deterministic-session-checks-616) | All three broken readers failed the new test and both suites passed 26/26. |
| [2026-12-25 · Final self-audit of libsystemd session checks (#616)](docs/changelog/2026/12/25.md#2026-12-25-codex-gpt-6--final-self-audit-of-libsystemd-session-checks-616) | Correct production count, missing regression coverage for closing sessions. |
| [2026-12-25 · #609, #614 and #615 verified, End Task tried by the user](docs/changelog/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--609-614-and-615-verified-end-task-tried-by-the-user) | Close and End Task work with `libsystemd` in the installed app. |
| [2026-12-25 · Real login session coverage (#614 and #615)](docs/changelog/2026/12/25.md#2026-12-25-codex-gpt-6--real-login-session-coverage-614-and-615) | Both deliberate failures caught and the installed End Task trial added to Next work. |
| [2026-12-25 · Second audit of libsystemd session checks (#614 and #615)](docs/changelog/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--second-audit-of-libsystemd-session-checks-614-and-615) | App code holds up, #614 (tests) and #615 (records) opened. |
| [2026-12-25 · Independent audit of #609 passed (awaiting user trial)](docs/changelog/2026/12/25.md#2026-12-25-antigravity-gemini-neon--independent-audit-of-609-passed-awaiting-user-trial) | Code, 25/25 Release + ASan tests, probes, staging, and paired timings pass; awaits user's installed End Task trial. |
| [2026-12-25 · Gemini handoff for the independent audit of #609](docs/changelog/2026/12/25.md#2026-12-25-codex-gpt-6--gemini-handoff-for-the-independent-audit-of-609) | Prepared the independent review with the accepted timings and remaining checks. |
| [2026-12-25 · libsystemd session checks built (#609)](docs/changelog/2026/12/25.md#2026-12-25-codex-gpt-6--libsystemd-session-checks-built-609) | Both suites passed 25/25 and the user accepted the session check cost. |
| [2026-12-25 · Session checks with libsystemd paused (#609)](docs/changelog/2026/12/25.md#2026-12-25-codex-gpt-6--session-checks-with-libsystemd-paused-609) | Builds compiled, stopped when the planned removal broke an audit link. |

## Days

| Day | Entries | What happened |
| --- | ---: | --- |
| [2026-12-25](docs/changelog/2026/12/25.md) | 23 | Changelog split into daily files. `PLAN.md` shortened to what is current, audited and rechecked. Applications tab reviewed (#603 to #609). Supported desktops decided; `PLAN-LIBSYSTEMD.md` drafted, audited, rechecked (#610 to #613 verified), built (#609), and independently audited. User trial passed. #614 and #615 verified. Self-audit found #616, now fixed for recheck. |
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
