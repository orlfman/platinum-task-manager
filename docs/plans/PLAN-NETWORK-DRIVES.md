# Drives that don't answer (#654)

2026-12-28, Claude Code (Claude Opus 5.6). First version, over `6a27b68`. **Not to be built as it is:** [Codex's audit](../audits/2026/12/28.md#2026-12-28-codex-gpt-6--independent-drive-plan-audit-654) found that 4.4 can assign the wrong app and that section 2 is incomplete.

## 1. The problem

Platinum reads menu entries, and looks for the programs they start, while it holds the lock that every reading of
Applications and Processes needs. If one of these files is on a drive that no longer answers, for example NFS or sshfs whose
server is gone, the read waits as long as the drive does, possibly forever. Both pages stop updating. The window can't end either,
because `~AboutWindow()` waits for the reading (by reading the code, not tried).

Tried with the real collector and a FUSE drive that stops answering (`build/hang-654/run.sh`):

| Case | After the drive is gone |
| --- | --- |
| A known entry whose program is there, nothing changes | works |
| A new entry whose program is there | stuck |
| A folder of `PATH` there, and a new entry without a full path | stuck |
| An entry that is a link to a file there | stuck at the next update |
| A folder with applications there (`XDG_DATA_DIRS`) | stuck at the next update |

The stop request doesn't help, because the thread waits in the kernel. In the real app, offscreen, a thread waits for the drive too
(`close.sh`). So this isn't only "once per new or changed entry", as the finding said: links and folders are checked in every update.

## 2. Where it can wait

All in `src/data/systemdata.cpp`, unless another file is named.

1. `desktopFilesChanged()`: `stat()` of the folders and of the targets of links, in every update.
2. `refreshDesktopFiles()`: lists the folders.
3. `refreshDesktopEntry()`: reads the entry, searches `PATH`, follows links and reads start scripts (`desktopExecutable()`,
   `startScriptTarget()`, `wrapperDirectory()`), and `loginShells()`.
4. `commandStart()` and `commandNamesOtherApp()`: look at the path in a process's command line. For actions, and in updates for some
   Chromium helpers. By reading.
5. `loadIcon()` (`src/app/aboutwindow.cpp`): an icon with a full path is read on the GUI thread, so the whole window would freeze.
   By reading.

`ProgramWatch` (`src/data/programwatch.cpp`, since the fix of #651) looks at the same files as 3 and has to move with them.

New command lookups on LXQt (`CommandApps`) already avoid such drives and stay as they are.

## 3. What doesn't work

- **Skipping network drives.** Without the program and the start script of an entry, nothing shows that a process in the app's unit was
  started by it. It then goes to another app with the same program, and End Task there would end it. That was #653 (P1).
- **A time limit on the read.** A thread that waits in the kernel can't be called back.
- **Letting go of the lock during the read.** The reading that needs the answer still waits.

## 4. Proposal

**A thread of its own reads the menu entries**, as `DiskScanner` does for disks. It never holds the collector's lock, and nothing ever
waits for its end.

1. **It does everything in 1 to 3 above** and hands over a finished, unchangeable list. The collector only uses finished lists.
2. **An update asks it to look and waits a short time**, 250 ms at most. Normally the answer takes well under a millisecond, so
   everything is as today, also that a new entry counts at once. If it's late, the update goes on with the last list, and later
   updates don't wait again until it answers.
3. **At the start** there is no last list. The thread reads the texts of all entries first and then their programs, those on local
   drives before the others. What is missing after the wait is marked as *not known yet*.
4. **Not known yet is not the same as no.** Processes in the unit of such an app stay with it, and no other app gets them. This is the
   part that #653 is about, and it needs its own tests with that report's four cases.
5. **Actions fail safely.** Close, Ask to Quit and End Task need an up-to-date list. If there is none, they don't start and say that the app's files
   can't be checked because a drive doesn't answer. End Process checks the process itself and stays available, unless
   the check of its steps shows that it needs the list, too.
6. **Paths of processes (4 above)** are looked at by the same thread with the same wait. No answer counts as not known.
7. **Icons with a full path** are read on a worker. The general icon shows until then.
8. **When the drive answers again**, the next update has the new list. No restart needed.

What the user sees with a dead drive: both pages keep updating, apps keep their last name and icon, and an app that was never read
shows with what is known from its unit.

## 5. Not part of this

- The home folder itself on a dead drive. Then the whole desktop waits, and settings and fonts, too.
- Reading of Disk, which has its own thread.
- Drives that are only slow. They get the same treatment, without a rule of their own.

## 6. Tests

- The five cases above, with a hook in the reader that waits instead of a real drive, so they run in the normal suites. Plus the real FUSE
  drive by hand.
- The window closes while the thread waits.
- The four cases of #653, each with the entry known, unknown and out of date. The same rows and targets on both pages.
- Actions with an outdated list: nothing is signalled.
- The drive comes back. An entry changes while the thread waits.
- Everything in `about-system-data`, `process-data` and `about-window` stays as it is, with ASan, and one run with TSan for the thread.

## 7. Cost

Measure before and after: time per update on both pages with nothing changed, start until the first list, and memory. The
thread sleeps between updates. Expected: two thread switches per update and one more stack. If it's more than
a few tens of µs per update, only entries on other than local drives go to the thread.

## 8. Steps

Each with its own check by another agent before the next one.

1. The reader thread and the finished list, with unchanged results (4.1 to 4.3, 4.8).
2. *Not known yet* and the actions (4.4 to 4.6). Not to be installed without this step.
3. Icons (4.7).

## 9. For the user to decide

- **Actions while a drive doesn't answer** (4.5): refuse them, as proposed, or allow them with the last known list? Refusing is
  safer: with an old list the wrong process could be ended.
- **Now or after the first release?** It's a bug and fits the feature freeze, but it changes the core of both pages.
