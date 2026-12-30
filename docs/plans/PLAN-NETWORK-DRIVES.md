# Drives that don't answer (#654)

2026-12-28, Claude Code (Claude Opus 5.6). Second version, over `20d96d3`, corrected after [Codex's unfinished audit](../audits/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--codexs-unfinished-plan-audit-checked-711-to-714) (#711 to #714) and [Gemini's audit](../audits/2026/12/28.md#2026-12-28-antigravity-gemini-neon--independent-audit-of-the-second-drive-plan-654-688-to-693-696-711-to-718) ([checked](../audits/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--geminis-plan-audit-checked-and-the-plan-corrected-715-to-718), #715 to #718). Section 3.8 and step 1 rewritten after [Codex's review](../audits/2026/12/28.md#2026-12-28-codex-gpt-6--drive-errors-in-step-1) ([checked](../audits/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--codexs-review-of-step-1-checked-one-rule-for-errors-714-to-721), #719 to #721). **Step 1 is built and [corrected](../audits/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--codexs-findings-on-step-1-fixed-714-to-726) after Codex's review ([first version](../audits/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--drive-errors-never-count-as-missing-files-step-1)) and [again](../audits/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--menu-entries-are-read-once-and-failed-lookups-repeated-723-to-725-727), and [accepted](../audits/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--the-user-accepts-step-1-of-the-drive-plan-730).** **Step 2 is committed (`43b284e`), [verified](../audits/2026/12/29.md#2026-12-29-codex-gpt-6--verified-mixed-dpi-icon-file-order) last on 2026-12-29. It was [built](../audits/2026/12/29.md#2026-12-29-claude-code-claude-opus-56--closing-start-icons-and-screenshots-with-a-dead-drive-step-2-688-689-696-711-716) and [corrected](../audits/2026/12/29.md#2026-12-29-claude-code-claude-opus-56--codexs-two-unfinished-audits-of-step-2-checked-and-fixed-733-to-738)** after Codex, [audited](../audits/2026/12/29.md#2026-12-29-antigravity-gemini-neon--independent-audit-of-step-2-of-the-drive-plan-688-689-696-711-716-733-to-740) by Gemini and [Codex](../audits/2026/12/29.md#2026-12-29-codex-gpt-6--independent-review-of-network-drive-step-2), and corrected after both ([Gemini](../audits/2026/12/29.md#2026-12-29-claude-code-claude-opus-56--geminis-audit-of-step-2-checked-icon-files-fixed-739-to-741), [Codex](../audits/2026/12/29.md#2026-12-29-claude-code-claude-opus-56--findings-of-codexs-review-of-step-2-fixed-741-to-746)). Step 3 isn't. It replaces the first one, which
[Codex's audit](../audits/2026/12/28.md#2026-12-28-codex-gpt-6--independent-drive-plan-audit-654) rejected (#688 to #696). The first one is in Git at `4560e3f`.

## 1. The problem

Platinum reads menu entries and looks for the programs they start. If one of these files is on a drive that no longer answers,
for example NFS or sshfs whose server is gone, that read can wait forever, and the stop request doesn't reach it. Today:

- Applications and Processes stop updating, because `MemoryCollector` holds its lock meanwhile.
- Close and End Task wait forever, for every app, because they read all entries again (#699).
- The window hides on Close, but the process never ends.

Healthy drives and entries that are known and don't change aren't affected on the pages.

A drive can also give an error at once, for example an sshfs folder whose connection is gone. Then nothing waits, but a start
script that can't be read counts as missing today, so its app's processes can go to another app that shares the program, on the pages and for End Task (#714).
The same happens with folders that can't be listed and with the path in a process's own command line, even if every entry is local (#715).

## 2. The idea

**Nothing about who owns a process changes.** `MemoryCollector` does its work on a thread of its own, and nobody waits for it without
a limit. If it doesn't answer, there is *no* app information, not half of it. So no rule has to handle an unknown owner, which is
where the first plan went wrong (#693), and no list of file accesses has to be complete (#691): whatever the collector reads,
now or later, is on that thread.

| | While the drive doesn't answer |
| --- | --- |
| Processes | Keeps updating. The Application column is empty |
| Applications | Keeps its last rows and says that they aren't updating. Close and End Task are off, in the menu and with Delete. The system information above goes on |
| Close, Ask to Quit on an app, End Task | Refused |
| Ask to Quit and End Process on Processes | Work |
| All other pages and graphs | As always |
| Closing the window | The program ends |
| The drive answers again | Everything goes on by itself |

## 3. How it works

### 3.1 The thread

- A small class, `AppReader`, owns the `MemoryCollector`. Its public functions are the ones that others call today: `read()`,
  `readProcessOwners()`, `refreshProcessDesktopFiles()`, `windowNames()`, `scopedControlPids()`, `ordinarySessionApp()`,
  `sessionScope()` and `sessionDirectory()`. Nobody else gets the collector.
- One request at a time, in order, as with today's lock. The thread is detached and owns everything it uses, like `DiskScanner`.
- A request owns copies of its inputs and its result. If the caller has given up, the result is thrown away. It never counts later.
- `read()` gets a function from the window that reads `/proc/stat` with the CPU collector. It may only run while the caller still
  waits: giving up and running it exclude each other.
- The window's `memoryReaders()` for `/proc/meminfo` get an instance of their own, because they are used without the lock today.
- Processes asks for the session's folder once, when it starts. "Not available" isn't kept, so it asks again with the next update.
- Without a second thread to be had, the pages behave as during a stall and it is tried again with the next update.

### 3.2 When it counts as stalled

- The collector counts each entry and each process it has dealt with. **Two seconds without progress, or ten in all**, are a stall. Time in suspend doesn't count.
  A fixed limit would be simpler, but a computer that is out of memory can take long for an update without being stuck, and that is when End Task is needed.
- **The reader itself knows it,** from the time of the last progress of its current request, whenever somebody asks. It doesn't take a caller that waited
  long enough. Otherwise a page switch could stop the only one that waits, and the stall would go unnoticed (#712).
- The caller also stops waiting at once when it is told to stop. `AppReader::close()` wakes everyone who waits with "not available", also actions on Qt's shared
  threads, and is the first thing that `~AboutWindow()` does.
- From then on every request fails at once, without waiting, until the stall is over. The GUI thread never waits for it.
- **The graphs and the system information don't depend on it (#713, #718).** Today `/proc/stat` is only read inside `read()`, and processor, graphics card, memory
  and swap on Applications show only with its result. Without an answer the window's worker makes a result of its own: `/proc/stat`, and
  `readApplications()` from its own memory readers, marked as without apps. So the labels are there, also if the drive is dead from the start. If the function for
  `/proc/stat` has run before the stall, its reading is replaced. While it waits, once per stall and ten seconds at most, the graphs have a gap.

### 3.3 When it's over

- The waiting read itself comes back when the drive answers or gives an error. No polling, and never more than one thread is stuck.
- Then the thread checks all entries once on its own. Only if that is finished without a stall do requests go through again.
  Otherwise it tries again after 30 seconds, so a drive that is only slow doesn't make the pages stop again and again.
- The first update after that reads everything anew, with new baselines for CPU. Processes gets its names back in the same update.

### 3.4 Actions

- **One question for all of them:** `ticket()` gives a number, or nothing while app information isn't available. Each reading or check without a result (3.8)
  and each stall makes a new number. An action first reads everything anew, takes the number, and has to have the same one at every step. The number comes with the answer of the check, and the last question is right before the signal or the request to a window. Otherwise it ends at that step.
  An open question stays until it's answered, and then nothing happens but the message. It never goes on when the drive is back (#712, #720), but a new action can start then.
- The table is built in step 1, with the collector giving the number. Step 3 adds stalls and moves the question to `AppReader`.

| Route | Asked |
| --- | --- |
| Preparing (`prepareEndTask()`) | Before and after `sessionScope()` and `attributedPids()` |
| Close on KWin | After preparing, before each window, before the timers go on, with `recheckWindowPids()` |
| Close on labwc | After `windowNames()`, before the picker, before each window of both rounds in `askSelected()`, before and after the question in `offerQuit()` |
| End Task | After preparing, when the question is answered, with the check in `signalTargets()` |
| Ask to Quit on an app | The same, with the check in `signalTargets()` |

- `EndTargets` says that it isn't available, which is something else than "no verified processes". It counts also for Platinum's own row with
  a second process. Quitting Platinum itself always works.
- End Task gets a `SignalGuard` like Close in step 3. It has none today.
- The message says what is known: "The app's processes can't be verified right now, because information about installed apps isn't
  available. You can still end a single process on the Processes page." It doesn't blame a drive.
- No exception for apps that look local. A missing entry can be a rival for any of them (#692, #693).
- On Processes only the warning needs app information (`ordinarySessionApp()`). Not available, also through an error, means the stronger warning.
- `processFingerprint()` and `processExecutable()` look at the program through `/proc/PID/exe`. They only need its device and inode, so
  they use `statx()` with `AT_STATX_DONT_SYNC`, and check that the inode is among the answers. Tried with a drive that doesn't answer: 0.45 ms and the same numbers,
  while `stat()` waits. An error means unverified, as today.

### 3.5 Closing

- **One guard for all detached threads (#716).** It knows those that haven't ended: `AppReader`, the start (3.6), icons (3.7), screenshots, and the
  existing ones of Disk. A thread that only sleeps ends when it's told to.
- `main()` keeps the window in a block of its own. It gives up the D-Bus name when the event loop ends, and after the window is gone it waits up to 100 ms for the guard.
  Only a screenshot that is being saved gets up to two seconds, for a slow but healthy drive. It gets its name when it's complete, so nothing that looks finished is left (#735).
  Normally all are done, and everything is torn down as today, which the leak check needs. **If one is still busy, whether or not it counts as stalled yet, `main()`
  ends with `_exit()`**, so that nothing is torn down under it.
- In the kernel a remnant of the process can stay until the drive answers, if its request can't be interrupted. That can't be avoided. Platinum can be started again,
  because the name is free. Without giving it up it would stay taken (tried).
- Saving a screenshot moves from Qt's shared threads to a detached one that owns the picture and looks up the folder, because Qt reads a file for that (#742). Today
  quitting waits for it if the Pictures folder doesn't answer (#711). After ten seconds the user is told that it isn't saved yet. One at a time: until it's done, Take Screenshot
  says that the last one is still being saved. What finishes after closing shows nothing.

### 3.6 Start

- `systemPaths()` looks for `plasmashell` in `PATH` on the GUI thread, only for the version of Plasma. That and the rest of
  `desktopName()`'s files, with the call of `plasmashell`, move to a detached thread of their own. The name of the desktop shows at once, the version when it's
  known.
- If the drive is dead from the start, Applications has no apps and says why. Processes works without app names.

### 3.7 Icons

- An icon with a full path is read and decoded on one detached thread, one after another, and handed over as finished pictures. Only regular files up to
  4 MiB. Until then, and if it fails, the general icon shows, or the last picture if there was one. If it's missing, damaged or too small for a larger scale, a larger file like `icon@2x.png` beside it is used too: the one for this screen's scale, or else the one with the highest scale up to that of any screen. Qt works out the size from both, or from the larger one alone if there is no other (#745), and its switch `QT_HIGHDPI_DISABLE_2X_IMAGE_LOADING` counts. If only another screen changes, icons that are there already stay as they are. For both pages, also when the theme or the scale changes, which Processes has to notice first. Late pictures for something else are thrown away.
- Icons by name stay with Qt (see 4).

### 3.8 Errors instead of waiting (#714)

**One rule: app information is complete, or there is none.** An error is never carried along with a process or an entry, because it can spread in
ways that are easy to miss. A helper that can't be read can change the app of its parent, for example (#719).

**Reading**

- Everything that decides about ownership and can be on a drive goes through one small set of functions (#715): look at a path, follow it, list a folder to its end, read a whole
  file. Qt's functions, which hide errors, aren't used there any more. Each function says one of these:

| Answer | When | What follows |
| --- | --- | --- |
| there | It worked to the end | |
| not there | `ENOENT`, `ENOTDIR`, `ELOOP`, `ENAMETOOLONG`, `EACCES`, `EPERM`, or not a regular file where one is needed | As today. This happens on healthy computers and blocks nothing (#717) |
| not looked | `CommandApps` stops on purpose: a mount that it avoids, a path that isn't valid | As today: no later program is tried instead, and it's no error (#721) |
| not known | Every other error, also after a part has been read | The whole reading has no result |

- An interrupted call is repeated. A link that was replaced while it was read is looked at once more. An empty or missing watch isn't an error. When the fast look
  of `CommandApps` fails at a link or another mount, the slow one decides, as today. Denied stays distinct from missing where the code
  tells them apart today.
- Pipes and devices are never opened for reading. Limits on size stay as they are and aren't errors.
- KDE's parser reads files itself and hides errors. So it gets a private copy of the text that was read, never the file, and shows that it got to the end of it. An entry of more than 16 MiB isn't known. If the text is the same as the last time, it isn't parsed again.
- `/proc` and `/sys` come from the kernel, not from a drive, and keep their rules. Two links there lead to a drive: `/proc/PID/exe` (3.4) and
  `/proc/PID/root`, which `CommandApps` follows.

**Entries**

- The files, entries, programs, login shells, claims of command lines and watches together are one list. A change or an action builds a new one next
  to the old one. It replaces the old one only if everything in it is known. Going back also keeps which file an unreadable entry had before, because that is still a veto (#722). Today they are changed in place and partly cleared before the
  reading has worked.
- If not, the old complete list stays, and the pages go on with it. They say that the app list may be out of date and name the first file that couldn't be read,
  because the user can do something about that. **If there has never been a complete list, there is no app information**, as in a stall from the start.
- It is tried again after 30 seconds and with every action, also if no file seems to have changed (#717). A new list renews all answers about
  processes, and Processes notices it even if nothing else has changed.

**Processes**

- The path in a command line (`commandStart()`, `commandNamesOtherApp()`, `CommandApps::owner()`) and `/proc/PID/root` can be *not known*, too. Then the whole
  update or check has no result: the pages behave as in a stall, and an action is refused. This includes errors that are only met in a later part of a check (`rows()`),
  when some processes have already been approved.
- The error stays until the very same lookup works again or the process has ended. A lookup that can't read what it needs about the process hasn't worked. Each process with an error is remembered. Until then no action is possible, also if a check of something else worked (#723).
  The pages go on as soon as an update of their own has a result.
- That is strict: one such process is enough. These paths are only looked at for hidden processes, possible Chromium helpers and in login
  scopes, so it's rare, and it can't put anything under the wrong app.

**Actions**

- Refused for all apps while the last reading or check has no result. `scopedControlPids()`, `windowNames()` and `ordinarySessionApp()` say "not available",
  never an empty answer. Every action reads everything anew first, so it works again as soon as the file can be read.
- Steam's short check within a second isn't used after an error. It compares stamps only, so an error that begins within that second in the text of a file is met by the next full check.

## 4. Limits

- **System folders on the dead drive:** `XDG_DATA_DIRS`, icon themes, the home folder, configuration, Qt's plugins. Qt itself
  then waits, before Platinum has a window, or when it looks for an icon. Every program on that desktop has this. If only an
  `applications` folder there hangs while Platinum runs, 3.1 to 3.5 still help.
- **One dead drive stops all app information**, also of local apps. It's rare, and anything else means guessing.
- **One entry on a broken drive is enough to refuse app actions**, until the drive is back, or the entry is removed. Single processes can still be ended on Processes.
- **If it's already broken when Platinum starts, there are no apps on Applications**, and no app names on Processes. The message names the file. Showing the others would mean that
  a process of the missing app can appear under one that shares its program (#714).
- With the old list, a new or changed app shows only when the drive is back.
- `AT_STATX_DONT_SYNC` was tried with FUSE only. Linux may still ask the server if it knows nothing about the file, but a running program's file is known.
- "Not allowed" stays *not there*, also for a start script. Otherwise a `PATH` folder that the user can't read would block all actions.
- An error that begins after the check isn't noticed until the next one, as with other changes (decision 51). An ordinary Close on KWin can still ask the windows that were verified before.

## 5. Tests

All but the last with a hook that makes a read wait, in the normal suites with ASan. One focused run with TSan for `AppReader`. For 3, every row of the table in 3.4.

1. Results of every existing test unchanged through `AppReader`.
2. The five cases of the first report, a hanging script, `PATH` folder, command path and `/proc/PID/root`, each: Processes goes on, Applications keeps its rows,
   the lock isn't held against anyone, one stuck thread at most.
3. Every action, stalled before preparing, while preparing, while the question is open, before the first signal and before a window
   is closed, and a stall that has already ended when the question is answered: nothing is sent or closed, also after the drive is back. Direct process actions work, with the stronger warning.
4. Slow but moving (many entries at 100 ms each) isn't a stall until ten seconds. A slow drive doesn't switch back and forth.
5. Recovery: an entry that changed meanwhile, PID reuse, names back on Processes, no wrong CPU value.
6. A stall whose only waiter was stopped is noticed by an open Close. The `/proc/stat` function never runs after giving up. Repeated page switches during a stall don't pile up requests.
7. Closing at every point, with each of the detached threads busy, before and after two seconds, and with the drive coming back while the window is torn down. A
   healthy end still runs all destructors.
8. CPU and memory graphs and the system information go on during a stall on Applications, also from the start. A screenshot into a dead folder, a second one, and quitting then.
9. For step 1, each kind of access in 3.8 with an error at the start, in the middle and at the end of a reading, known before and from the start, with two apps that share a program:
   - no action, the old complete list stays, none from the start, and all is back within 30 seconds or with the next action, also if no stamp has changed;
   - a helper whose path isn't known, with its main process, two helpers that contradict each other, a folder that can't be listed and has priority;
   - an error in the second part of a check, one during an open question that is over before the answer, in the picker, between two windows and between two signals;
   - Gemini's and Codex's cases (`build/review-plan2-gemini`, `build/plan2-claude`);
   - all that is *not there* or *not looked* on a healthy computer behaves as today: a file in `PATH`, a folder or pipe as program, links and mounts on LXQt. The existing tests
     `hiddenPath`, `unreadableScript`, `changedLauncher` and `scriptOnOverlay` stay as they are, and `actionsMatchNew` gets errors as another random step.
10. Start with a dead `PATH` folder. Icons with a full path that hang, on both pages.
11. By hand in a namespace with the FUSE drive (`build/hang-654`, `build/drives-654`): the real app for 2, 7, 8 and 10, and a second start after closing.

## 6. Cost

[Measured](../performance/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--second-plan-for-drives-that-dont-answer-654) with a trial thread and the real entries (Release, medians): a call costs about 35 µs more CPU and up to 0.2 ms more until
the answer, once per update on Applications and one or two times on Processes. Ownership for all processes, about 3.4 ms, showed no clear
difference. One more thread, which sleeps between updates. To be measured again when built, with start, memory and actions. The
user decides on the result.

## 7. Steps

Each is useful on its own, with its own tests, measurements and check by another agent.

1. **Errors, all routes of actions, and the process check** (3.8 and 3.4, without stalls). First, because #714 and #715 can end the wrong process in the installed
   version. It is complete on its own: the collector gives the number and the three answers "not available".
2. **Closing, start, icons and screenshots** (3.5 to 3.7), with the guard for detached threads first.
3. **`AppReader`** and the stall (3.1 to 3.3), with the pages and the routes of 3.4 for it. Not split, because each part alone would hang or show something wrong.

Each one also updates `docs/WORKAROUNDS.md`.

#654 is closed after the third.

## 8. What became of the findings

| Finding | Here |
| --- | --- |
| #688 start | 3.6. Qt's own folders are a limit (4) |
| #689 icons | 3.7 for full paths. Theme folders are a limit (4) |
| #690 process actions | `statx()` and the stronger warning (3.4) |
| #691 command lookups | On the same thread, no exception for LXQt (3.1) |
| #692 no useful local list | Right. There is none any more (2) |
| #693 wrong app for unknown owners | There is no unknown owner any more, only no information (2) |
| #694, #707 | Accepted (decision 51) |
| #695 changes missed | Fixed since |
| #696 waiting and closing | One limit per request, none on the GUI thread (3.2), closing in 3.5 |
| #711 screenshot holds up quitting | A detached thread (3.5) |
| #712 pending actions survive a stall | Ended by the number of stalls (3.4) |
| #713 graphs wait with Applications | Read without the reader (3.2) |
| #714, #715 an error counts as missing | Complete information or none (3.8) |
| #716 closing with other busy threads | One guard for all, whether stalled or not (3.5) |
| #717 harmless errors, and coming back | A table of answers, and a new try every 30 seconds and with every action (3.8) |
| #718 system information without apps | A result of its own (3.2) |
| #719 a helper's error affects its parent | An error isn't tied to a process any more (3.8) |
| #720 step 1 doesn't stop open actions | All routes are in step 1, with one number (3.4) |
| #721 a search that stops on purpose | An answer of its own (3.8) |

## 9. Decided by the user

[Approved on 2026-12-28](../changelog/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--the-user-approves-the-drive-plan-654), with one more audit before step 1:

- Close and End Task are refused while app information isn't available.
- Applications keeps its last rows during a stall. Going on with the last known list, marked as old, would need a second collector and many more tests.
- A page notices a stall after two seconds.

Changed after that, and [confirmed by the user](../changelog/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--drive-errors-never-count-as-missing-files-step-1) on 2026-12-28 with "Yes, start step 1": if an entry can't be read from the start, Applications has no apps and
says which file it is. Before, the others were shown, at the risk of a process under the wrong app.
