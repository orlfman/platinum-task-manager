# Plan: Processes page

Started 2026-12-08 by Claude Code (Claude Opus 5.5) at the user's
request: a Processes page directly under Applications, modeled on
Windows 11 Task Manager's Details tab (look only, `AGENTS.md` Legal).
It's the next big item, before the GPU page. Decision 29. Revised the
same day after Gemini's audit (`AUDIT.md` #148–#154), with the user's
call on command lines (choice 6). Build and review status is in `PLAN.md`.

## 1. What it's for

The Applications page groups processes by app. The Processes page lists
the **individual processes** behind them, one row each, so the user
can:
- see what's really running;
- sort by CPU or memory;
- find a process by name;
- end one process without ending a whole app.

**Live facts** (2026-12-08, read-only, as the user; counts drift):
- About 540–570 processes in all, about 390–400 of them kernel threads.
- About 150–170 user-space processes, of which 120–140 are the user's
  by `st_uid`.
- PSS is readable for all but four of the user's processes: `systemd`,
  `(sd-pam)`, `kwin_wayland` and `polkit-kde-auth`.
- Yama `ptrace_scope` is 1, `fs.suid_dumpable` is 2, and `/proc` has no
  `hidepid`.

**Why those four are locked** (Gemini, #150, from the kernel source):
- `systemd`: its permitted capabilities (`CAP_WAKE_ALARM`) aren't a
  subset of ours (`cap_ptrace_access_check()`).
- `(sd-pam)`: not dumpable after dropping from root.
- `kwin_wayland`: both, through its file capability `cap_sys_nice`.
- `polkit-kde-auth`: `PR_SET_DUMPABLE` set to 0.

Yama `ptrace_scope` only gates attaching, never reading, so it doesn't
lock anything here.

## 2. The user's choices (2026-12-08, decision 29)

1. **Only the user's own processes** are listed. System and other
   users' processes, and kernel threads, are left out.
2. **Memory is PSS,** the same as the Applications page. Where Linux
   won't give PSS for a process, that row shows **RSS with a mark**, and
   a tooltip saying it's an approximate, larger figure that counts
   shared memory in full.
   - **The rule is general.** Any number of processes, from none to all,
     can fall back, depending on the system: non-dumpable processes,
     capability-raised programs, setgid programs, or SELinux/AppArmor
     `ptrace` read rules.
   - Under `hidepid`, a locked process's whole `/proc/<pid>` is blocked
     or hidden. It doesn't show with RSS; it isn't listed at all
     (section 9).
3. **Ending a desktop-critical process is allowed with a strong
   warning** (section 5).
4. **A flat, sortable list with a filter box.** No tree view.
5. **Shortcuts follow the new rail order:** `Ctrl+1` Applications,
   `Ctrl+2` Processes, `Ctrl+3` CPU, `Ctrl+4` Memory, `Ctrl+5` Network. (Since the Disk page, decision
   45: `Ctrl+5` Disk, `Ctrl+6` Network, `Ctrl+7` GPU.)
6. **Command lines are shown only on request** (after #153).
   - Hovering a process name shows only its program's file path.
   - Right-click → **Show Command Line** opens it in a small dialog:
     - read with a bounded read (at most 4 KiB);
     - shown in full, with "…" where the read limit was reached (since 2026-12-28, #683,
       before that up to 512 characters);
     - invalid UTF-8 replaced, and control and bidirectional characters
       stripped;
     - selectable, so it can be copied;
     - read fresh when asked, and not kept after the dialog closes.
7. **Staggered PSS reads:** half the processes' memory is measured on
   each 2 s update, so each one stays fresh every 4 s without one big
   burst (section 4).

## 3. Layout

- **Sidebar:** a **Processes** row directly under Applications.
  - Icon: `view-process-all` (in Breeze and Breeze Dark), through
    `RailIconEngine` (#119), with `system-run` as the fallback.
  - **Shortcuts follow the rail order** (choice 5). Update every place
    pages are indexed or shortcuts wired (section 7).
- **Filter box** above the list, with "Filter processes" as its
  placeholder.
  - It matches the name or, since 2026-12-28 (#684), the application name,
    both case-insensitively, or an exact PID.
  - Filtering never re-reads anything.
  - **`Ctrl+F`** focuses it, only on the Processes page.
  - **Esc** clears it only while it has focus, and never takes Esc from
    the floating rail overlay or a popup (#45, #53).
  - **Delete** in the box edits text. It opens End Process only when the
    table has focus (`hasFocus()`, as Applications does).
- **Columns**, all sortable:
  - **Name**, with the owning app's icon when the attribution puts it in
    an app row;
  - **PID**;
  - **Status**;
  - **CPU**;
  - **Memory**;
  - **Threads**;
  - **Application**: the owning app's name, or empty.
- **Fitting `W_page`** (584 px Platinum, 548 px floor):
  - Name stretches and elides in the middle.
  - PID, CPU, Memory and Threads size to their content, with minimums.
  - Status and Application elide on the right.
  - No horizontal scroll bar. The columns must never raise the window's
    minimum width (#48, #78).
  - Check it with long German and Russian strings and the sort
    indicator (#43).
  - **Headings (#563):** fonts up to 16 pt have to work well, larger ones have to stay usable
    (user, 2026-12-24). With enough room every heading fits in bold and with the
    sort arrow, and columns stay in place. In a tight window only the sorted
    column gets room for the arrow. If that isn't enough, headings are shortened
    with an ellipsis and a tooltip. Numbers are never cut off, and names keep
    room for ten letters.
  - The smallest page grows with the font: 516 px at 10 pt, 541 at 12, 598 at 14
    and 639 at 16, on a PC with few cores and without the window's margins. A
    scroll bar takes about 21 px more, and names have an icon beside them.
  - Don't use `averageCharWidth()`. SF Pro gives about twice the width of its
    letters (#564).
- **Default sort:** Name, ascending. The tie-breaker is always PID.
  - In Memory sorting, PSS and marked RSS sort together by value, and
    hidden values sort last.
  - Empty Application cells sort last.
  - The sort lasts for the window's life and isn't saved.
- **Memory text:**
  - the app's units, "MB"/"GB" (decision 26);
  - below 0.1 MB, "< 0.1 MB";
  - marked RSS shows as "≈ 123.4 MB", with an accessible text that says
    "approximate";
  - a hidden value shows as "—".
- **Name tooltip:** the program's file path only. "Unavailable" where
  `exe` can't be read.
- **Selection** is kept by PID and start time across updates, sorting
  and filtering.
- **Right-click and Delete** follow section 5. The menu sets
  `setToolTipsVisible(true)`, so disabled items can explain themselves.

## 4. Values and sampling

**Which processes:**
- `/proc/<pid>` whose `st_uid` (effective uid) is the user's, checked
  before opening anything inside it.
- Kernel threads (`PF_KTHREAD`, `0x00200000`, parsed unsigned) are
  skipped.
- Setuid-root programs fail the owner check and aren't listed, which is
  correct for "only mine". Setgid and capability-raised programs are
  listed, and may need the RSS fallback.

**Per process:**
- **`stat`, one read, parsed once:**
  - the state;
  - the parent;
  - threads (field 20);
  - `utime + stime` (never the children's time);
  - start time;
  - RSS from field 24 × the page size.

  There's no `statm` read. Step 1's `processStatSample()` drops zombies,
  so the page needs its own parser or an option.
- **Status,** from the full kernel table (`fs/proc/array.c`):

  | State | Label |
  | --- | --- |
  | `R` | Running |
  | `S` | Sleeping |
  | `D` | Waiting (disk) |
  | `T` | Stopped |
  | `t` | Tracing stop |
  | `Z` | Zombie |
  | `X`, `x` | Dead |
  | `I` | Idle |
  | `P` | Parked |
  | `W`, `K` (legacy) | The letter |
  | unknown | The letter |

- **CPU:** the Applications method (`AGENTS.md` Accuracy rules):
  - per `(pid, start time)`;
  - `100 × delta ÷ the interval's total CPU`, clamped to 0–100, with a
    rollback guard;
  - a process born within the interval counts its lifetime ticks;
  - "—" until the first regular tick after a seed (#118);
  - kept across an immediate refresh after an action (#74).
- **Memory, from `smaps_rollup`:**
  - `EACCES` or `EPERM` means locked, so it shows marked RSS;
  - `ESRCH` (a zombie or exiting process with no memory) hides the
    value, and is never shown as locked;
  - `ENOENT` means the process exited.
- **The PSS cache:**
  - per `(pid, start time)`, refreshed every 4 s;
  - each cached tick still re-checks access with an open, and re-checks
    the start time after the read (#5, #6).
- **Staggered PSS reads** (the user's choice 7, from htop's and KDE
  System Monitor's approach, #152 reference notes):
  - Instead of reading every process's `smaps_rollup` in one burst
    every 4 s, split the processes into two halves by PID parity
    (`pid & 1`, as htop does), and read one half on each 2 s tick.
  - Each process still gets fresh PSS every 4 s, so what the user sees
    doesn't change.
  - The total work is the same. The largest burst roughly halves, from
    about 98 ms to about 49 ms on this machine, so ticks land on time.
  - **A new process** gets its first PSS read on the tick it appears,
    whichever half it's in, so it never shows a blank. After that it
    follows its half.
  - **Page entry and resume** do one full sweep, so every row has a
    value at once. Staggering starts from the next tick.
  - If the halves are badly uneven (for example, many processes with
    even PIDs), that's acceptable. Measure the per-tick spread, and
    report it.
  - The Applications page keeps its single 4 s sweep. Staggering it
    too would be separate work with its own measurements.
- **Name** (#151):
  - Zombies, and processes with an empty command line, use `comm`.
  - Otherwise, use `cmdline[0]`'s base name when it starts with `comm`
    and extends it, as ksysguard does.
  - Or use the executable's base name with any " (deleted)" stripped.
    When `exe` is unreadable, as on locked processes, `cmdline[0]` is
    the source.
  - Handle a leading `-` (login shells), `/proc/self/exe` as
    `cmdline[0]`, and space-flattened command lines.
  - Keep a `comm` the program set itself (`PR_SET_NAME`), such as
    `(sd-pam)`.
  - No `argv[1]` guessing for interpreters. A `#!` script already puts
    its name in `comm`.
- **The name and executable cache** is keyed by `(pid, start time,
  comm hash)`, like step 1's identity cache. An `exec` changes `comm`,
  which refreshes the entry. Steady ticks read no executables or
  command lines.
- **Never read `environ`.**
- **The Application column:** from an **attribution-only** entry on
  `MemoryCollector`.
  - It uses the cgroup inventory, the desktop entries, the launcher
    index and the shared identity cache.
  - It does no `smaps_rollup`, `/proc/swaps` or `cpu.stat` work.
  - Never call `MemoryCollector::read()` for this. That would double the
    PSS work (#152).

**Sampling:**
- **Only while the Processes page is shown,** with nothing at startup.
  The same rule as Network (choice 7 of decision 28).
- **Fixed 2 s,** with PSS every 4 s like Applications. No Update
  Interval submenu: `SettingsMenu::popupAbove()` becomes an explicit
  allow-list of CPU, Memory and Network.
- **Capture order in `collect()`:**
  1. `/proc/stat` (`captureStat`);
  2. `/proc/meminfo`;
  3. every process's `stat`;
  4. then, on PSS ticks, the `smaps_rollup` sweep.

  Then finish the captured usage, and commit baselines only if not
  stopped.
- **The CPU and Memory graphs** keep filling from those reads.
  Applications stays paused and Network stays off.
- **Stops (#113, #118):** hide, minimize and suspend break the histories
  as usual. Page entry seeds without a point. Leaving the page stops its
  reads.

## 5. Actions

The right-click menu offers **Ask to Quit** (`SIGTERM`), **End Process**
(`SIGKILL`) and **Show Command Line**. Delete opens End Process's
confirmation, with Cancel as the default.
- **#82 pinning:**
  - the menu and any confirmation stay attached to the process they
    were opened for, by `(pid, start time)`;
  - they're dismissed if that process exits, is filtered out, or the
    selection changes;
  - only one preparation or confirmation runs at a time.

**Identity** (#149), checked at preparation and again right before the
signal:
- **Pinned** with `pidfd_open(pid, 0)`, never `PIDFD_THREAD`, so a
  thread ID is rejected. The tests check `Tgid == Pid`.
- `pid ≤ 1` is refused. In a container, PID 1 can belong to the user.
- **Alive:** the pidfd isn't readable.
- **The start time** is unchanged.
- **The `Uid:` line in `/proc/<pid>/status`:** real, effective and saved
  uid all equal the user's. That's what signalling checks
  (`kill_ok_by_cred`), and it catches a setuid `exec` after preparation.
- **The executable:**
  - If it was readable at preparation, its path, device and inode must
    still match.
  - If it was unreadable (`EACCES`/`EPERM`), the fingerprint is `comm`
    plus a bounded command line (4 KiB), with the executable still
    unreadable. That's what lets the user end KWin or the polkit agent
    as decided (choice 3).
- **On failure:**
  - a process that exited (`ESRCH`) refreshes quietly;
  - any other verification failure, or `EPERM` on the signal, shows a
    short message.

**Desktop-critical processes** (#148) get a stronger confirmation for
**both** Ask to Quit and End Process. It says plainly that the desktop
session will end or break, and that unsaved work in every app may be
lost. Critical means any of:
- **On systemd:**
  - the user manager's `init.scope` (the manager and `(sd-pam)`);
  - everything in `user@<uid>.service/session.slice`;
  - the user's graphical `session-<id>.scope` from logind
    (`/run/systemd/sessions/<id>` with `TYPE=wayland` or `x11`, which
    holds `startplasma-wayland` here);
  - `background.slice` services that keep the session working, starting
    with the polkit agent's service (`plasma-polkit-agent.service`),
    and the other `plasma-*` background services;
  - the session bus daemon.
- **Without systemd, or with no `session.slice`,** detect structurally:
  - the processes holding the server end of `$WAYLAND_DISPLAY`, the X11
    display socket and the session bus socket (`SO_PEERCRED` peers);
  - the session leader and its windowing ancestors.

  Never by name alone. Where nothing can be detected, the plan states
  that.
- Ordinary apps (`app.slice`) are never critical.

**Other rules:**
- **The task manager's own process** (`pid == getpid()`):
  - Ask to Quit closes it normally.
  - End Process confirms, then ends it.
  - Inject the quit and the self-kill for tests (`PLAN-APP-CONTROL.md`
    section 7).
- **Zombies and dead processes** (`Z`, `X`, `x`): Ask to Quit, End
  Process and Delete are disabled, with a tooltip explaining that only
  the parent can clear them.
- **Show Command Line** is enabled for any listed process whose command
  line is readable (choice 6).

## 5a. Privacy

- Command lines are read only for the name rule and the identity
  fingerprint, both bounded and cached in memory, and for the dialog on
  request.
- They're never logged, printed by tools, or put in fixtures or
  screenshots.
- `environ` is never read.
- Agent screenshots come from a `ptm-processes-mockup` with made-up
  process names, paths and command lines.
- Live checks report counts only.

## 6. Cost

Gemini's read-only Python probe on this machine:
- a full `/proc` walk with `stat` for about 140 user processes:
  0.9 ms;
- a fresh `smaps_rollup` sweep: about 98 ms for all user processes,
  against about 94 ms for the Applications page's app processes.

The Processes page reads a few more processes' PSS, and updates a table
of about 140 rows instead of about 15. So **its idle is expected to be
slightly above the Applications page's** (Gemini estimates +5–10%). That
gets measured and needs the user's OK.

Paired Release runs against the base commit, recorded in
`docs/PERFORMANCE.md`:
- **Processes page idle at 2 s:** process, GUI and worker CPU, switches,
  RSS and PSS.
- **Worker time per tick, with staggering:** the largest and median
  per-tick PSS work, against a single 4 s sweep, and the per-tick spread
  between the two halves. Steady ticks read no executables or command
  lines.
- **Model updates:** zero steady-state allocations in the model diffing
  where practical.
- **Sorting and filtering** with 140 and with 1,000 synthetic rows.
- **First open, and cold and warm page switches.**
- **`ptm-resize-bench`** with a Processes preset.
- **Other pages unchanged,** with zero Processes reads off its page.

## 7. Code touchpoints (#152)

Inserting Processes at rail index 1 shifts CPU to 2, Memory to 3 and
Network to 4. Every one of these changes:
- **`AboutWindow::Page`**, and every `static_cast<Page>(row)`.
- **`NavigationRail`:** its rows, `reloadIcons()`'s hard-coded items,
  and the accessible names.
- **The shortcut constants,** `SettingsMenu::keyPressEvent()` and
  `createWindowActions()`.
- **`SettingsMenu::popupAbove()`:** an explicit allow-list for the
  submenu. Take Screenshot shows everywhere (#145). Share of RAM/CPU
  stays Applications-only.
- **`collect()`:** an explicit Processes branch (section 4).
- **`selectPage()`:** lazy creation.
- **`updateDisplay()`:** Processes seeds and stops.
- **`tests/aboutwindow-test.cpp`:** every `selectPage(n)`, rail count,
  `item(n)` and `Key_n`.
- **`tests/cpupage-test.cpp`:** `Key_2`.
- **`tools/resize-bench.cpp:235`:** `Ctrl+2` for CPU.

## 8. Steps

1. **Data layer:**
   - the process collector: owner filter, kernel-thread skip, `stat`
     parsing including zombies, names, the cache, PSS with its error
     map and RSS fallback, and CPU;
   - the attribution-only entry on `MemoryCollector`;
   - the command-line reader for the dialog (bounded and sanitized).

   Fixture tests (the `/proc` root seam), covering:
   - every state;
   - zombies and dead processes;
   - `EACCES`/`EPERM` against `ESRCH`/`ENOENT`;
   - one, several and all processes locked;
   - `hidepid` hiding processes;
   - setuid-root excluded and setgid included;
   - `exec` with the same PID and start time;
   - " (deleted)", `/proc/self/exe`, space-flattened command lines and
     login shells;
   - long names;
   - PID reuse.

   Plus a bench tool.
2. **The page:**
   - the rail row, icon and the shortcut shift (section 7);
   - the table, filter box, columns, widths, sorting, selection and
     tooltips;
   - sampling only on the page, with the capture order;
   - language, locale, font and palette changes (#100, #105);
   - the mockup and screenshots at 100% and 150% in three themes.
3. **Actions:**
   - Ask to Quit, End Process and Show Command Line;
   - the #149 identity rules;
   - the critical detection on systemd and without it;
   - #82 pinning;
   - focus-scoped keys;
   - the own-process and zombie rules.

   Tests only on test-owned processes, including a test-owned process
   made non-dumpable so its executable can't be read.

Each step gets its own audit.

## 9. Systems beyond this machine

Standard `/proc` interfaces only. The tests cover:
- systems without systemd (structural critical detection);
- `hidepid=1`, `2` and `4`: locked processes unreadable or invisible,
  not shown with RSS;
- SELinux/AppArmor `ptrace` read denials (as `EACCES`/`EPERM`);
- setgid binaries;
- containers with their own PID namespace, including PID 1 owned by the
  user;
- kernels before 4.14 without `smaps_rollup` (show marked RSS, and say
  why);
- a 1,000-process system.

The non-systemd fallback uses local socket peer credentials and process
ancestry. When those sources and the systemd/logind records are
unavailable, there is no desktop-critical classification for that
process. This can occur with remote X11, an inherited Wayland
connection with no usable socket path, or inaccessible procfs ancestry.
The ordinary action rules apply in that case.

Signals require pidfds. The kernel pins delivery to the same process
even if its numeric PID is reused. Procfs checks and delivery are
separate kernel operations, so an exec after the final check remains a
race. For an unreadable executable, a same-`comm` exec with identical
first 4 KiB of command line has the same fingerprint.

Reference projects (`AGENTS.md`), as pinned by Gemini:
- htop 3.5.3 (`342dcaf9`);
- Mission Center v1.2.0 with magpie `a5272b3c`;
- libksysguard v6.8.4;
- procps-ng v4.0.7.

Cite them next to the rules they support.

## 10. Known limits

- **Only the user's processes** (choice 1). System processes appear in
  total only, on the Applications page's System row.
- **Marked RSS is approximate** and larger than PSS.
- **Under `hidepid`,** locked processes don't appear at all.
- **No tree view** (choice 4).
- **No per-process disk or network columns.**
- **Command lines only on request** (choice 6).
