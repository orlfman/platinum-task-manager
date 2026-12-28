# Plan: missing apps on LXQt, and Close on labwc

**Sixth version, 2026-12-26**, by Claude Code (Claude Opus 5.6), over `bf558aa`, for
[#640](../audits/INDEX.md#finding-640) and [#641](../audits/INDEX.md#finding-641). It continues
[PLAN-LXQT-APPS.md](PLAN-LXQT-APPS.md). Sections 11 to 15 say what changed. **Approved by the user on
2026-12-26. Codex builds it** ([handoff](../handoffs/HANDOFF-LXQT-GAPS.md)). This document authorizes no commit.

The two parts don't depend on each other. Each can be built, or dropped, alone. The user asked for
both in one plan (2026-12-26). Part B is new code during the feature freeze (decision 44), so the user's
OK for this plan is also the OK for that.

## 1. Why

The user tried `6d266b3` on real LXQt logins on 2026-12-26:

- KeePassXC, Bitwarden and Lutris aren't in the list, with KWin and with labwc.
- With labwc no app can be closed, only ended with End Task.

## 2. What the apps show

Seen in an isolated labwc with its own bus and home (`build/lxqt-trial/apps.sh`), and it fits the
user's saved sessions:

| App | Program | Command | Kernel's name |
| --- | --- | --- | --- |
| KeePassXC | hidden | `keepassxc` | `keepassxc` |
| Bitwarden | hidden | `/usr/lib/electron39/electron` `/usr/lib/bitwarden/app.asar` | `electron` |
| Lutris | `/usr/bin/python3.14` | `python3` `/usr/bin/lutris` | `python3` |

- The command stays readable when a process hides its program.
- Bitwarden's main process moves itself into a unit named after Chromium, which names no app. Its
  helpers stay in the login scope, with the main process above them.
- `bitwarden.desktop` starts a script that ends in `exec electron39 /usr/lib/bitwarden/app.asar`.
  `electron39` is a script too, and its last line has a variable in the path. So today's
  `startScriptTarget()` stops there and doesn't find the real program.
- Heroic and Mullvad start in the same way. Meld and Protontricks start like Lutris.

## 3. Part A: the command names the app (#640)

### 3.1 The rule

**Where.** Only for a process whose own unit is the login scope that we read (`sessionScope`), or the unit that
Chromium makes for itself while there is such a scope. The unit of that one process counts, not a general
switch (#648). Never in a unit that names an app, in a terminal's tab (VTE, tmux), in another login, or for a PID in
`excluded`. A normal Plasma has no such scope, so nothing changes there and nothing more is read. Plasma with
its systemd start switched off has one and gets the rule too, since its apps lack names in the same way.

**Which.** Only a process that no program names today. It has to be started in one of these known ways (#644):

For 1 and 3, the entry must be one whose program names the app by itself (`identifies`). An entry such as
`/opt/browser --app-id=mail` only uses the browser for something, and doesn't make every browser Mail.

1. **A script.** The word right after the program is an absolute path, with no option between them. The file is
   the program of exactly one visible entry. Its first line names the same kind of runtime as the process runs,
   such as Python for `python3.14`.
2. **Electron with the app's own file.** The program is an `electron`, with or without a number. The first
   word that isn't an option is the absolute path of a file. Before it, only `--name=value` and switches that
   start with `--enable-`, `--disable-`, `--no-` or `--ozone-` are allowed, as people put them into
   `electron39-flags.conf`. Anything else before it means no app. So does `--type=` in any place: that's a
   helper. Newer Electron versions (such as Heroic's Electron 43) rewrite the first process's command into
   one space-separated string, sometimes padded with trailing zeros (#666). For this form alone (#667),
   the kernel must name a visible `electron` program. Its exact path, including any spaces in that path,
   must be followed by one space and a single absolute bundle path without spaces. No options or trailing
   arguments are allowed in this form because the original argument boundaries are lost. Exactly one visible entry has a start script whose **last** `exec` is a full, literal
   `exec electron… /that/file`, with nothing but its arguments after it. If the last `exec` has a variable before
   the file, the entry has no such file. An earlier line never counts.
3. **A hidden process.** Hidden means that reading its program is *refused* (`EACCES`, `EPERM`), not that it's
   gone. Its first word is a full path, or a name found in our own `PATH`, and the first 15 **bytes** of the file's name
   are the kernel's name for the process. `/proc/…` never counts. If that file is the program of exactly one
   visible entry, it's that app, never by its folder alone. If it's a runtime, rules 1 and 2 decide.

Files are compared after following links. No app, as today, for anything else: two entries, a relative path, a
command with several words in one string outside the Electron exception above, or one that doesn't fit into the 4096 bytes we read before the deciding word ends.

A single word with its closing zero, like KeePassXC's, is complete. The Processes page has to pass on *why* a program
couldn't be read, which it loses today (`readName()`, `OwnerProcess`).

Other runtimes with a file, such as Node, Java and Wine, are left out. None of the missing apps needs them, and each
has its own options.

What starts below such a process belongs to it, by the rules there are already.

Rule 2 doesn't compare the program with the entry's target. The first trial did, and missed Bitwarden for the
reason in section 2.

### 3.2 Is a command enough to end a process?

A process can write anything into its own command. A program's path can't be faked like that, so
today's code uses commands only as a reason *against* an action. **It's accepted for the row and for Close
and End Task** (user, 2026-12-26: "yes"), because:

- A false claim only puts the process itself, and what is below it, into the wrong row. It can't pull in
  a process beside or above it. For windows on labwc that isn't enough, see 4.3.
- It's read anew for every action, like everything else in `scopedControlPids()`. All other checks stay:
  owner, unit, display, pidfd, and the program or, if hidden, the fingerprint that contains the command.
- `commandNamesOtherApp()` can still refuse.

The alternative is to show the three apps but refuse to end them. That would look broken.

### 3.3 The command can change (#645)

A process can start something else, or write into its command, and keep its PID, start time and program.

- **For an action** the command is read again, never taken from what the pages remember. That includes the walk
  up from the process, also for processes with a readable program.
- **When the target is prepared**, it keeps a fingerprint of its command if the program is hidden or a runtime. The
  hidden ones have that today. It's a hash, so that no private arguments are kept.
- **Right before each signal** the fingerprint is compared again, after the check of all targets together. Changed: no
  signal.
- **Before a window is asked on KWin**, the check of all targets runs once more on the worker, with the processes above
  them, if a command *could* decide about any target: when it, or one above it that lends it the app, is in a unit where
  3.1 applies. It doesn't matter whether a command said something before. A job that had no name can have started
  an app of its own since. A target that now belongs to another app is dropped, and only then the windows are asked.
  Without a login scope, so on a normal Plasma, Close goes the way it does today.
- **A process below** that lends its app from one above depends on that one. The check of all targets
  reads both, once, before the first signal, as today. So a parent that ends first doesn't cost its child the proof.
- **What counts is the app, not the bytes.** If the process belongs to another app or to none when it's prepared, it's
  no target. A process that became something else but is still below the same app stays that app's. That is today's rule for
  everything an app starts, and on Plasma its unit says the same.

**For the rows** the command is read once per process and again when its start time, name or start of the
stack changes, which every new program does. A process that only rewrites its command keeps its row until then.
It's worked out again when the entries change.

**A start script can change alone (#651)**, for example with an update that leaves the entry as it is. So each file that
decides something, the scripts and where their links lead, gets its stamp remembered (`desktopFileStamp()`), next to
the links to entries that are watched in this way today. If one is different, gone or can't be read, the entries that use it are read
again, and what the pages remember is dropped. While there is a login scope this is looked at with every update, and always
before an action, for all entries, since another one can claim the same file. Without a login scope: never.

**What is read today stays as it is (#653).** Platinum already reads start scripts and follows links when it reads an entry, to know
which programs belong to an app in a named unit. These reads keep their time, their number and their meaning, on every
desktop and every file system. Leaving one out would move a process into another app's row. So the new
code never replaces or skips one, and only adds: the app's own file, the kind of runtime, the stamps, and the paths from commands.
If a stamp changes, only the entries that use this file are read again, never all of them.

**None of these new looks goes to a file that could hang (#652).** The readings and actions wait for these looks, and a network drive that doesn't
answer could stop them, and closing the window, for minutes. So before each look, `/proc/self/mountinfo` says which
file system the path is on, which the kernel answers from memory, and every link on the way is followed one step at a time in the same way.
Allowed are ext2 to ext4, XFS, Btrfs, F2FS, bcachefs, ZFS, EROFS, squashfs and tmpfs. For anything
else, such as NFS, SMB, FUSE, automount or an overlay, which can have a network drive below it without showing it, the entry has no file for 3.1, and no app is named by it through a command. What
was read earlier doesn't name an app either. It only still counts as a rival: if such an entry named the same file as
another one, neither gets it. The Disk page reads the
same list already (`parseMountInfo()`).

Places: `DesktopEntry` gets the file from the start script, read only when there is a login scope.
`processIdentity()` keeps the deciding words and `identityLauncher()` turns them into an app. A hidden process has no
readable mount namespace, so that check must not drop rule 3. `scopedControlPids()` does the same for a
hidden process, which has no launcher there today. Nothing of this runs on the thread of the window.

The warning on the Processes page (#630) follows by itself: these three become ordinary apps.

### 3.4 Tried

`build/lxqt-trial/rule/trial.diff`, about 70 lines, with the saved sessions and the commands from
section 2. It's a trial, not a draft. It is wider than 3.1 in several ways: units, options, runtimes and
start scripts. Don't build from it.

| Session | Added | Everything else |
| --- | --- | --- |
| LXQt, KWin | KeePassXC (1 process), Bitwarden (8), Lutris (1) | the same |
| LXQt, labwc | Lutris (1). The other two weren't running. | the same |
| Plasma | nothing | the same |

Each added process passes `scopedControlPids()`. Attribution in the last run: 336 → 340 µs (KWin) and 125 → 126 µs
(labwc), one run each. That is a hint, not a measurement.

## 4. Part B: Close on labwc (#641)

### 4.1 What labwc offers

`zwlr_foreign_toplevel_manager_v1`, version 3: every window with its title and the app's name, and a
request to close it. LXQt's own panel uses it
([source](https://github.com/lxqt/lxqt-panel/tree/8d8241c67cc7b76460ac1fa6b67eb6ce2989ae34/panel/backends/wayland/wlroots)).
**It has no process number.** Seen in the isolated labwc:

- KCalc and Konsole closed when asked.
- Names: `org.kde.kcalc`, `net.lutris.Lutris`, `org.keepassxc.KeePassXC`, `Bitwarden`, `gimp`,
  `pcmanfm-qt`. Apps on XWayland have a shorter one: `kcalc`, `Gimp`.
- PCManFM-Qt's background isn't in the list, only its file windows. After closing the file window the
  background was still there.
- Our own window is in the list.

### 4.2 How often asking works

The user's condition (2026-12-26): asking is enough if it works 90% of the time. Counted with 56 launchers, each
alone in an isolated labwc with an empty home and a dead proxy, on their second start
(`build/lxqt-trial/closerate.py`):

| Who picks the windows | Closed and ended |
| --- | ---: |
| Platinum, by name (`warm-all.log`) | 50 of 56 (89%) |
| **The user, from a list (`choose.log`)** | **53 of 56 (95%)** |
| The user, and Close is used a second time (`twice.log`) | 56 of 56 |

- The last two rows are the first with the six that stayed open tried again. For the other 50, the list would
  have ticked the same windows.
- The three more are windows without a name: Discord's updater and two vkcube demos.
- Mission Center, ProtonPlus and LibreOffice Impress need the second time. The first two also still ran 4 s after KWin was
  asked to close them (`kwinclose.sh`). Impress opened a tip while it was asked.
- **It isn't a rate for daily use.** 56 launchers are 49 programs, seven of them parts of LibreOffice. There was no tray,
  no unsaved document, and no second app next to it.

### 4.3 The rule: the user picks the windows

**No window is asked, and no signal sent, that the user didn't choose.** labwc's list can't prove whose a window is
(#643), when it opened (#649), or that there isn't another one (#642). So on labwc, Close always shows what it would do.
That's one click more than on KWin.

**1. Prepare.** As today: the row needs a checked process that lives, and the list has to be complete and have our own
window.

**2. The question.** A window of our own with the open windows, each with its title and a box:

> **Close which windows of KCalc?**
> ☑ KCalc
> The desktop doesn't say which app a window belongs to. Apps can still ask to save.
> [Close Selected] [Cancel]

- **Ticked:** windows whose name means this row.
- **Listed but not ticked:** windows that nobody recognizes, with "unknown app". And those whose name could
  also mean another app, or whose parent window belongs to another one, with that said.
- **Not listed:** windows that clearly belong to another app, and our own.
- Close Selected is the default, since the apps can still ask to save. It's off while nothing is ticked.

**3. The names.** They only decide what is ticked. The window's name, without regard to case, is compared for every visible entry with its ID,
the last part of the ID, its `StartupWMClass`, and the file name of its program before and after following links. It means this
row if all entries that fit are this row's: one entry, or several with the same program that is neither a runtime nor
a runner such as Flatpak. A window without a name, or with one that fits nothing, takes the app of its parent.

**4. Ask.** Only the windows that were ticked when the button was pressed, by their handle in labwc's list, never by name.
Dialogs first, since they can block their window, and 0.6 s later the others. A window that is gone, or whose name
or parent changed since the question, isn't asked. One that opened later, or was opened again, isn't either: closing "Save?"
would cancel it. If the list is lost or starts anew, nothing more is asked.

**5. What follows.** Two separate steps. In each one, the first line that fits counts. The second never goes back to the first.

*Before the question.* "Windows to show" are all of part 2, ticked or not:

| When | What |
| --- | --- |
| Our own row | It quits, as today |
| No checked process, or no usable list | Today's messages |
| There are windows to show | The question in 2 |
| PCManFM-Qt | Its own message (PLAN-LXQT-APPS.md, 4.5) |
| Else | The question in 6 |

If none of the windows is ticked, the question says "Platinum Task Manager doesn't know any of these windows as KCalc's."
and has a third button, **None of These**. It leads to the question in 6, for an app in the tray next to somebody else's
unknown window. Not for PCManFM-Qt. Cancel always just ends it.

*After Close Selected*, up to 4 s later:

| When | What |
| --- | --- |
| The list was lost or started anew, or Close was cancelled | Nothing more |
| A chosen window is still open | Nothing, as on KWin. The app may be asking something |
| Any other window that was shown is still open, ticked or not | Nothing. The user left it out, and it could be the app's |
| A window came up since that isn't clearly another app's | Nothing. It could be "Save?" |
| PCManFM-Qt, or no checked process runs anymore | Done |
| Else | The question in 6 |

**6. Still running**, as with an app in the tray:

> KCalc is still running, and Platinum Task Manager can't see whether it has another window open.
> Ask it to quit? Unsaved work may be lost.

- The buttons are Ask to Quit and Cancel. Cancel is the default and has the focus (#624), and Escape means Cancel.
- Ask to Quit is the polite `SIGTERM` that the Processes page has under this name. It only goes to the processes that were
  checked when Close was clicked and still run, with all checks done again. Never to a new start of the app.
- If a process of the row was skipped by the check and may still run, the message says that it couldn't be verified, and offers End
  Task and Cancel instead. Not being able to find out counts as running.

Only one of these windows is open at a time. A second Close, End Task, or a row that is gone closes it.

### 4.4 Where it goes

- In the plugin that is only loaded for Close (`windowtasks.cpp`), as a second list next to KWin's.
  What the compositor offers decides, not a variable. If KWin's list is offered, only that is used, also after it
  failed or took too long. The plugin says which one it is, so its interface goes from `/1` to `/2`, and an old
  plugin gives today's message.
- `aboutwindow.cpp` gets a short path of its own for the list without process numbers. The way for KWin gets
  only the check of 3.3, for the rows it names. Only the targets that pass it are asked.
- The protocol's file is added to the source with its license, as LXQt does, and `Qt6::WaylandClient` to
  the plugin. The main program doesn't link it.
- The list counts as working when it has our own window, by name. A window counts once the compositor said that its
  details are complete.

## 5. What stays wrong

- **Apps whose start script doesn't end in `exec`** with a plain path, such as Faugus Launcher, and
  `python3 -m name`.
- **Hidden apps with two graphical logins.** Their display can't be read, so they can't be ended if the
  same user has a second desktop open. The same as on Plasma.
- **On labwc, Close takes a click more**, and another one for an app in the tray.
- **On labwc, the user can tick a wrong window.** The title is all there is to tell them apart.
- **Some apps need Close twice** (Mission Center, ProtonPlus). They also still ran after KWin's request.
- **Where `/usr` is an overlay**, as on live systems and some immutable ones, apps that only their command names stay
  in the system's row on LXQt. Nothing changes there otherwise.
- **A rewritten command** shows in the list only when the process starts another program (3.3). For Electron's
  space-joined command (#666), options, arguments after the bundle and spaces within its path prevent a
  match (#667). Otherwise part of a longer path or an option value could name another app.

## 6. Tests

Part A, each on both pages and with the check before Close and End Task:

1. The three apps as in section 2, with Bitwarden's helpers in the login scope and its main process in
   Chromium's unit. All processes in one row, and each one may be ended.
2. Not recognized: `python3 other.py /usr/bin/lutris`, `python3 -m x /usr/bin/lutris`, `node --require` with an app's
   file and a job after it, also what that job starts, Electron with `-r` or `--require`, a relative path, a script for another
   runtime, two entries for one file, the only entry for a program with
   `--app-id=`, visible and hidden, Electron with `--type=utility` before the file, an entry with `NoDisplay`, one long string, an empty command, a deciding word cut off at 4096 bytes.
3. Start scripts: a dynamic last `exec` after a literal one, a comment, an option before the file.
4. Hidden: a kernel name that disagrees, one longer than 15 bytes with a letter outside ASCII, `/proc/self/exe`, a
   process that is gone instead of hidden, a file next to a start script without an entry of its own.
5. The command changes with the same PID, name and program. Before the preparation: no target if it now belongs to
   another app or none, still one if it's below the same app. While a question is open, and between the check of all targets
   and the signal: not touched, hidden or visible. On KWin, after the preparation: its parent becomes another app, or a job
   without a name below a terminal becomes an app of its own. Its window isn't asked. A child whose parent ends first is still ended.
6. An entry is added, changed or removed while the app runs: the row follows. The same for a start script alone: changed,
   gone, unreadable, its link leads elsewhere, or another entry's script now starts the same file, also while a question is open. A script on NFS, behind a link to it, and on
   an automount, or below an overlay, with a reader that
   never answers after the entries were read: no new look at it, readings and the end of the window go on, and no command names an app by it. As many
   reads of it as in `bf558aa`, at the same time. Codex's fixture of #653 (`build/gaps640/overlay.cpp`): all four cases as in `bf558aa`, on both pages
   and for the actions, also while a question is open.
7. Where: a normal Plasma from its start on reads no command and no script for this and has the same rows. Plasma
   without systemd start gets the apps. Not in named units, VTE and tmux tabs, another login, or two units at once.
   A process that moves between units.
8. The desktop warning: none for the three apps, still there for a hidden program without an entry.

Part B, with a made-up list and a made-up sender:

9. What is ticked: each kind of name, upper and lower case, a name that fits two rows, two entries with one program, two
   Flatpak apps with one, a dialog with a parent, one that names another app than its parent, and no name. Only the first and
   those that clearly mean the row are ticked.
10. **Nothing without a click**, in every case: the document of #642, seen before and never seen, a window of another
    app with this app's name next to an app in the tray, a second copy outside the row, and a dialog that opens between the click and the
    list. Cancel, Escape and closing the question ask nothing.
11. Only chosen handles are asked, dialogs first. A window that opens later or comes back with the same name and title isn't. During
    the question and the 0.6 s a name or parent changes, a window goes, or the list is lost or starts anew: not asked.
12. Every line of both tables in 4.3, 5. Above all: only a window whose name fits two rows, an app in the tray next to an unknown
    window with Cancel and with None of These, one window closed and an unknown one left out, all closed and all processes ended, PCManFM-Qt's
    last window closed, and a "Save?" without a name that comes up late. A process that ends while a question is open.
13. Ask to Quit: Cancel is the default and has the focus, Return and Escape. Only the processes of the click get it, not a new
    start of the app, and a changed one gets nothing. A skipped process: End Task instead. PCManFM-Qt never. Our own row quits.
14. The list ends, never has our own window, has incomplete windows, or the protocol is too old. Two requests at once.
15. KWin: all of today's Close tests, unchanged, also with the real plugin. With both lists offered only KWin's is used.
    An old plugin.
16. In the isolated labwc: `closerate.py` with the real program for one full set with one rule, in three rounds: first
    start, second start, X11. With the ticks as they come up, and with unknown windows ticked. Reported apart: asked, windows gone, still running, skipped. An app in the tray, an
    unsaved document, and two apps next to each other. At least 53 of 56 on the second start with unknown windows ticked.

Each rule gets at least one test that fails without it.

## 7. Cost

To measure, before and after, with Release and the setup named:

- **Part A on LXQt**, with the saved sessions: attribution, both pages, first read of the entries and scripts, many
  new processes, the warning, and the check before an action.
- **Part A on Plasma**: the same, and it has to show no added reads.
- **Part A on LXQt also**: the stamps of the start scripts with every update.
- **Part B**: from the click to the request on KWin, with and without a command in the row, and to the question on labwc, the message when no list
  comes, and what stays in memory after Close.
- **Both**: idle at the default rate, wakeups, memory, start, from sample to screen, size of the program and the plugin.

Paths from a command are looked up on the worker, under the same rule as the start scripts (3.3): the list of mounts
first, and only file systems that don't depend on a network or another program.

## 8. Order

1. Part A with tests, then measure.
2. Part B with tests, then measure.
3. `docs/WORKAROUNDS.md`: what the commands and window names rely on. `AGENTS.md`: Close on labwc.
4. An independent audit, then the user tries both on LXQt and looks at Plasma.

Never use `startlxqtwayland` for tests, and never the user's own apps or test account.

## 9. To find out while building

- Whether `Qt6::WaylandClient` is enough or its private part is needed, and which packages other
  distributions need for it.
- Whether the plugin can tell early that neither list is offered, instead of waiting.

## 10. Decided by the user

1. The command is enough to end one of these apps: yes (2026-12-26).
2. Close on labwc: only asking is enough at 90%, otherwise it has to do more (2026-12-26). With the windows
   picked by the user it's 95%.
3. On labwc, Close always shows the windows first: yes (2026-12-26). The user passed on an answer that agrees, with
   Close Selected as the button.
4. The plan as a whole: approved (2026-12-26), with part B as an exception from the feature freeze.

## 11. What changed in the second version

- 3.2 is decided.
- 4.2 has the numbers that the user asked for.
- 4.3: entries with the same program count as one, dialogs follow their parent and are asked first, and Close
  finishes with `SIGTERM` when every window is recognized. The first version never sent a signal.
- Limits and tests follow from that.

## 12. What changed in the third version

After [Codex's audit](../audits/2026/12/26.md#2026-12-26-codex-gpt-6--lxqt-gaps-plan-audit-second-version). All seven findings hold up.

- #642: no signal because of labwc's list. The user is asked instead (4.3).
- #643: a name that fits two rows counts for neither, and a skipped process stops the asking.
- #644: known ways to start instead of "the first word that isn't an option".
- #645: section 3.3. One part is answered differently: a process that changed but is still below the same app stays
  that app's.
- #646: one full count with one rule replaces the mixed one.
- #647: the times are those of the kept run, and section 7 names what to measure.
- #648: the unit of each process decides. Not LXQt alone, for the reason in 3.1.

## 13. What changed in the fourth version

After [Codex's recheck](../audits/2026/12/26.md#2026-12-26-codex-gpt-6--lxqt-gaps-plan-recheck-third-version). All of its points hold up.

- #643, #649: on labwc the user picks the windows. Names only decide what is ticked, and only the chosen handles are asked.
- #650: one table says what follows, and only one line can fit.
- #644: the entry has to name the app by itself, and Electron's helpers and unknown options are out.
- #645: before KWin is asked, a row with a command is checked again with the processes above. Test 5 says what counts.
- #651: start scripts are watched on their own.
- 4.2 has the numbers with the user's choice.

## 14. What changed in the fifth version

After [Codex's recheck](../audits/2026/12/26.md#2026-12-26-codex-gpt-6--lxqt-gaps-plan-recheck-fourth-version). All three points hold up.

- #645: before KWin is asked, every row where a command could decide is checked again, also if none did before.
- #650: two tables, before and after the choice. Every window that was shown and is still open stops the question about quitting. New:
  None of These, for an app in the tray next to an unknown window.
- #652: start scripts on network and FUSE file systems are never looked at and name no app.

Its points for building are in that report, under "Settle while building". They count as part of this plan.

After [the next recheck](../audits/2026/12/26.md#2026-12-26-codex-gpt-6--lxqt-gaps-plan-recheck-fifth-version), which verified #645 and #650:
overlay isn't allowed anymore (#652), as Codex proposed. Its points under "While building" are part of this plan too.

## 15. What changed in the sixth version

[Codex stopped](../audits/2026/12/26.md#2026-12-26-codex-gpt-6--lxqt-part-a-stopped-on-script-ownership) while building part A, rightly:
the fifth version could be read as if the old reads were to be skipped, too, and that puts Mail into Browser's row (#653). Now the old reads stay, and
only new looks are guarded. That is simpler than a state for "unknown", and no app loses processes that it has today. That an old read
can hang on a network drive is true for every desktop since long. It's #654 and not part of this plan.
