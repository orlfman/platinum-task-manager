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
| [2026-12-25 · Applications tab review audited (#603 to #609)](docs/changelog/2026/12/25.md#2026-12-25-antigravity-gemini-neon--applications-tab-review-audited-603-to-609) | Opened #603–#609 covering Applications reliability, idle PSS cost, and non-KDE/LXQt compatibility. |
| [2026-12-25 · PLAN.md cleanup rechecked (#600 to #602 verified)](docs/changelog/2026/12/25.md#2026-12-25-antigravity-gemini-neon--planmd-cleanup-rechecked-600-to-602-verified) | #600 to #602 verified, full audit clean, ready to commit. |
| [2026-12-25 · PLAN.md cleanup, #600 to #602 corrected](docs/changelog/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--planmd-cleanup-600-to-602-corrected) | The user's tries of Preferences and Take Screenshot recorded, an idea added to Next work, the status check made stricter. |
| [2026-12-25 · PLAN.md cleanup audited (#600 to #602)](docs/changelog/2026/12/25.md#2026-12-25-antigravity-gemini-neon--planmd-cleanup-audited-600-to-602) | Archive and timings hold up; #600 to #602 opened. |
| [2026-12-25 · PLAN.md shortened, old status notes archived](docs/changelog/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--planmd-shortened-old-status-notes-archived) | `PLAN.md` holds only what is current, about 450 lines instead of 4,188. |
| [2026-12-25 · Changelog split audited and #596 to #599 verified](docs/changelog/2026/12/25.md#2026-12-25-antigravity-gemini-neon--changelog-split-audited-and-596-to-599-verified) | Split holds up; #596 to #599 verified, no new findings. |
| [2026-12-25 · Changelog split audited and corrected](docs/changelog/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--changelog-split-audited-and-corrected) | Four small findings, all corrected. |
| [2026-12-25 · Changelog in daily files](docs/changelog/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--changelog-in-daily-files) | 560 entries moved to daily files, this page and the checker follow them. |
| [2026-12-24 · Current baselines table rechecked](docs/changelog/2026/12/24.md#2026-12-24-claude-code-claude-opus-56--current-baselines-table-rechecked) | #594 and #595 verified, performance layout finished. |
| [2026-12-24 · Current baselines table, #594 and #595 corrected](docs/changelog/2026/12/24.md#2026-12-24-antigravity-gemini-neon--current-baselines-table-594-and-595-corrected) | Both findings corrected in the baselines table. |

## Days

| Day | Entries | What happened |
| --- | ---: | --- |
| [2026-12-25](docs/changelog/2026/12/25.md) | 8 | Changelog split into daily files. `PLAN.md` shortened to what is current, audited and rechecked. Applications tab reviewed (#603 to #609). |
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
