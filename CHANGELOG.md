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
| [2026-12-25 · Apps on LXQt and duplicate PIDs](docs/changelog/2026/12/25.md#2026-12-25-codex-gpt-6--apps-on-lxqt-and-duplicate-pids) | Committed as `6d266b3` and installed. The user's trial on LXQt and Plasma is pending. |

## Recent sessions

| Entry | Outcome |
| --- | --- |
| [2026-12-25 · Apps on LXQt installed and committed](docs/changelog/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--apps-on-lxqt-installed-and-committed) | `6d266b3`, the trial is still to come. |
| [2026-12-25 · Cost of apps on LXQt accepted (#606 and #630)](docs/changelog/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--cost-of-apps-on-lxqt-accepted-606-and-630) | The user accepts 13,512 bytes and the small added work on LXQt. |
| [2026-12-25 · Independent audit of #638 and #639](docs/changelog/2026/12/25.md#2026-12-25-antigravity-gemini-neon--independent-audit-of-638-and-639) | Both verified in code with no new findings; 9,080 bytes saved confirmed, #606 and #630 await cost review and desktop trial. |
| [2026-12-25 · Independent check of #638 and #639](docs/changelog/2026/12/25.md#2026-12-25-codex-gpt-6--independent-check-of-638-and-639) | Both verified in code, same eligible processes and 9,080 bytes saved. |
| [2026-12-25 · Two missing tests and the smaller container (#638, #639)](docs/changelog/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--two-missing-tests-and-the-smaller-container-638-639) | Both rules tested, 9,080 bytes saved. Codex audits. |
| [2026-12-25 · Full audit of apps on LXQt (#606, #630, #637)](docs/changelog/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--full-audit-of-apps-on-lxqt-606-630-637) | Safe as far as tests can show. Two tests missing and 9,080 avoidable bytes. |
| [2026-12-25 · Independent audit of LXQt apps and duplicate PIDs (#606, #630, #637)](docs/changelog/2026/12/25.md#2026-12-25-antigravity-gemini-neon--independent-audit-of-lxqt-apps-and-duplicate-pids-606-630-637) | #637 verified in code, no new findings; #606 and #630 await user cost review and LXQt/Plasma trial. |
| [2026-12-25 · Apps on LXQt and duplicate PIDs](docs/changelog/2026/12/25.md#2026-12-25-codex-gpt-6--apps-on-lxqt-and-duplicate-pids) | #606, #630 and #637 built, both suites passed, desktop trial pending. |
| [2026-12-25 · PLAN-LXQT-APPS.md corrected after Codex's stop (#637)](docs/changelog/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--plan-lxqt-appsmd-corrected-after-codexs-stop-637) | A process in two units belongs to no app for that moment. Codex can go on. |
| [2026-12-25 · LXQt build stopped on duplicate PIDs](docs/changelog/2026/12/25.md#2026-12-25-codex-gpt-6--lxqt-build-stopped-on-duplicate-pids) | A duplicate PID can still become an End Task target. Implementation paused before step 1. |

## Days

| Day | Entries | What happened |
| --- | ---: | --- |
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
