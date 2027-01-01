# Drives that don't answer (#654)

2026-12-28, Claude Code (Claude Opus 5.6). Second version, over `20d96d3`, corrected after [Codex's unfinished audit](../audits/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--codexs-unfinished-plan-audit-checked-711-to-714) (#711 to #714) and [Gemini's audit](../audits/2026/12/28.md#2026-12-28-antigravity-gemini-neon--independent-audit-of-the-second-drive-plan-654-688-to-693-696-711-to-718) ([checked](../audits/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--geminis-plan-audit-checked-and-the-plan-corrected-715-to-718), #715 to #718). Section 3.8 and step 1 rewritten after [Codex's review](../audits/2026/12/28.md#2026-12-28-codex-gpt-6--drive-errors-in-step-1) ([checked](../audits/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--codexs-review-of-step-1-checked-one-rule-for-errors-714-to-721), #719 to #721). **Step 1 is built and [corrected](../audits/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--codexs-findings-on-step-1-fixed-714-to-726) after Codex's review ([first version](../audits/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--drive-errors-never-count-as-missing-files-step-1)) and [again](../audits/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--menu-entries-are-read-once-and-failed-lookups-repeated-723-to-725-727), and [accepted](../audits/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--the-user-accepts-step-1-of-the-drive-plan-730).** **Step 2 is committed (`43b284e`), [verified](../audits/2026/12/29.md#2026-12-29-codex-gpt-6--verified-mixed-dpi-icon-file-order) last on 2026-12-29. It was [built](../audits/2026/12/29.md#2026-12-29-claude-code-claude-opus-56--closing-start-icons-and-screenshots-with-a-dead-drive-step-2-688-689-696-711-716) and [corrected](../audits/2026/12/29.md#2026-12-29-claude-code-claude-opus-56--codexs-two-unfinished-audits-of-step-2-checked-and-fixed-733-to-738)** after Codex, [audited](../audits/2026/12/29.md#2026-12-29-antigravity-gemini-neon--independent-audit-of-step-2-of-the-drive-plan-688-689-696-711-716-733-to-740) by Gemini and [Codex](../audits/2026/12/29.md#2026-12-29-codex-gpt-6--independent-review-of-network-drive-step-2), and corrected after both ([Gemini](../audits/2026/12/29.md#2026-12-29-claude-code-claude-opus-56--geminis-audit-of-step-2-checked-icon-files-fixed-739-to-741), [Codex](../audits/2026/12/29.md#2026-12-29-claude-code-claude-opus-56--findings-of-codexs-review-of-step-2-fixed-741-to-746)). Its part of the plan was corrected on 2026-12-29 after a [review](../audits/2026/12/29.md#2026-12-29-claude-code-claude-opus-56--review-of-step-3-of-the-drive-plan) (#747 to #752) and again after [Codex's audit](../audits/2026/12/29.md#2026-12-29-codex-gpt-6--independent-audit-of-the-step-3-drive-plan) of it (#690, #696, #747, #748, #751 to #755). After Codex's [second look](../audits/2026/12/29.md#2026-12-29-codex-gpt-6--independent-recheck-of-the-corrected-step-3-drive-plan) it was corrected once more (#690, #712, #747, #752, #754, #756 to #758), and its [third](../audits/2026/12/29.md#2026-12-29-codex-gpt-6--independent-recheck-of-the-latest-step-3-corrections) verified all but #754 and #756, which were corrected and [verified](../audits/2026/12/29.md#2026-12-29-codex-gpt-6--independent-recheck-of-754-and-756-in-the-step-3-plan) after that. **Step 3 is [built](../audits/2026/12/29.md#2026-12-29-claude-code-claude-opus-56--step-3-of-the-drive-plan-built-654)**, with three small differences that the report names. Two audits of its code found #759 to #769, which are [fixed](../audits/2026/12/31.md#2026-12-31-claude-code-claude-opus-56--the-last-four-findings-about-step-3-fixed-763-764-768-769), the last four awaiting a recheck. The user has agreed to 3.9. This version replaces the first one, which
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
| Processes | Keeps updating. The Application column is empty. Only if a process itself is stuck on the drive in a way that blocks reading it (3.9), the page keeps its last rows and says that they aren't updating |
| Applications | Keeps its last rows and says that they aren't updating. Close and End Task are off, in the menu and with Delete. The system information above goes on |
| Close, Ask to Quit on an app, End Task | Refused |
| Ask to Quit and End Process on Processes | Work, unless the drive is needed to check that very process. Then they are refused after ten seconds (3.4) |
| All other pages and graphs | As always |
| Closing the window | The program ends |
| The drive answers again | Everything goes on by itself |

## 3. How it works

### 3.1 The thread

- A small class, `AppReader`, owns the `MemoryCollector`. Its public functions are the ones that others call today: `read()`,
  `readProcessOwners()`, `refreshProcessDesktopFiles()`, `windowNames()`, `scopedControlPids()`, `ordinarySessionApp()`,
  `sessionScope()` and `sessionDirectory()`. `ticket()`, `appInfo()` and `unreadableFile()` are answered by `AppReader` itself and never wait. Nobody else gets the collector.
- One request at a time, in order, as with today's lock. The thread is detached and owns everything it uses, like `DiskScanner`.
- A request owns copies of its inputs and its result. If the caller has given up, the result is thrown away. It never counts later.
- **Nothing piles up (#696).** Every caller waits for its answer, so there is one request per caller at most: the window's worker, and each open action. If a caller gives up,
  its request is taken out of the queue, or told to stop if it runs already. `close()` empties the queue.
  The question of an action then ends before its next read (#776), because nobody else has any use for it. That isn't an error, so nothing half read is kept, no action ends because of it, and the next reading reads everything anew.
  An error that the last call still meets counts as always. So every call notes its own error and never leaves it to the next one (#777).
  An update of a page whose time is over goes on in the background, or one of a slow drive would never get done.
- **The collector doesn't remember what Processes has (#748)**, because it can't know whether an answer arrived. Each answer about owners carries the version of the app list and the number of 3.4,
  and the window's worker keeps both for the owners that Processes shows (3.9). It asks for them again if the check for changed entries names another version or number. The number is needed for a stall that began and ended
  between two updates, for example during an action: the list can be the same then, but not what the processes name. Names, whether they are available, and both values are stored together or not at all. "Not available", from either
  question, empties the column and leaves the owners marked as out of date, so every update asks again until there is an answer. An update that was stopped changes neither.
  `m_processVersion` and `m_ownersMissing` go away.
- `read()` gets a function from the window that reads `/proc/stat` with the CPU collector. It may only run while the caller still
  waits: giving up and running it exclude each other.
- The window's `memoryReaders()` for `/proc/meminfo` get an instance of their own, because they are used without the lock today.
- The state of the app information, its number and the file for the message are one answer, so a notice never gets the file of another state.
- Processes asks for the session's folder once, when it starts. "Not available" isn't kept, so it asks again with the next update.
  The folder can then be set later: the cgroup watches are made anew and the owners asked for, and the CPU baselines stay.
- Without a second thread to be had, the pages behave as during a stall and it is tried again with the next update.

### 3.2 When it counts as stalled

- **There are two limits, and they mean different things (#696).** The reader is *stalled* by what its current request does. A caller *gives up* by its own time.
- The request counts each entry, process, listed folder and repeated lookup that has been dealt with, also those of the second collector in `ordinarySessionApp()`. **Two seconds without progress, or ten in all**, are a stall. Time in suspend doesn't count.
  A fixed limit would be simpler, but a computer that is out of memory can take long for an update without being stuck, and that is when End Task is needed.
- **The reader itself knows it,** from the time of the last progress of its current request, whenever somebody asks. It doesn't take a caller that waited
  long enough. Otherwise a page switch could stop the only one that waits, and the stall would go unnoticed (#712).
  The reader also compares the time at every progress and at the end of a request, before it notes the new time. So a stall that is over before anybody asks counts like any other,
  with a new number, no result and the check in 3.3 (#749). Each stall counts once.
- **A caller has ten seconds in all**, from the start of a page's update or of one step of an action (preparing, each check after that), over all its questions and with the time in the queue. After that it gets "not available"
  for this and every other question of the same update or step. If the reader is only busy with others, that is no stall: no new number, and other open actions go on. The caller's own action ends at that step.
- The caller also stops waiting at once when it is told to stop. `~AboutWindow()` first cancels every action (3.4) and then calls `AppReader::close()`, which wakes everyone who waits with "not available". So no action can go on because it was woken.
- With a stall the request is told to stop, so when its read comes back it does nothing more.
- From then on every request fails at once, without waiting, until the stall is over. The GUI thread never waits for it.
- **The graphs and the system information don't depend on it (#713, #718).** Today `/proc/stat` is only read inside `read()`, and processor, graphics card, memory
  and swap on Applications show only with its result. Without an answer the window's worker makes a result of its own: `/proc/stat`, and
  `readApplications()` from its own memory readers, marked as without apps. So the labels are there, also if the drive is dead from the start. If the function for
  `/proc/stat` has run before the stall, its reading is replaced. While it waits, once per stall and ten seconds at most, the graphs have a gap.
  That limit is for the whole update, also on Processes, where names and processes share it (3.9).

### 3.3 When it's over

- The waiting read itself comes back when the drive answers or gives an error. No polling, and never more than one thread is stuck.
- **After that, the next update of a page starts a check**, and itself still gets "not available" at once. The thread has no timer and begins nothing on its own, not even the first check (#752). Neither `ticket()` nor an action
  starts one. Actions on Applications are off without a page that updates, and one on Processes only gets the stronger warning.
- **The check only goes on while somebody wants it (#752).** It belongs to the page: if that is hidden, left or closed, the check doesn't begin, or ends before its next read. Then there is no pause, and the next update of a page starts a new one.
- **It reads everything as it is now, and nothing of the old request (#747, #754).** First the collector forgets what it remembers about processes: programs, owners, commands and memory. So a result that came late can't make the check
  skip the read that waited, and nothing about an old process is mixed with a new one that has its number. Only the lookups that have failed (3.8) are kept, because they block actions until they work.
  1. *Preparing:* all entries are read anew, and the failed lookups repeated.
  2. *The trial:* a whole update as on a page, but with every process looked at by the collector itself (`readProcessOwners()` without the list from Processes). If it was `read()` that stalled, it's `read()` instead, with the memory of all apps
     (`PssMode::Uncached`) and without the function for `/proc/stat`.
  3. *Only if it was a question of an action that stalled:* that question for the same app. It gets only the numbers of the processes along and looks at them anew.

  Each of these has the limits of a request for itself, two seconds and ten, because outside of the check they are requests of their own, too. So none uses up the time of another that is healthy, and a trial that takes more than ten seconds fails, like the update after it would.
  The results are thrown away. Only after all of them do requests go through again.
- If the check ends with an error instead, the stall is over, and the rules for errors apply (3.8), with their message and file.
- **If the check stalls as well, there is a pause of 30 seconds**, and also if another stall begins within 30 seconds after requests went through again. It is counted from the time the stuck read comes back.
  So a drive that is only slow doesn't make the pages stop again and again, whatever it was that waited.
- The pause only sets the earliest time for the next check.
- What the trial doesn't meet, for example a process that has just started, can stall the next update. Then the pause applies.
- The first update after requests go through again reads everything anew, with new baselines for CPU. Processes gets its names back in the same update, because its owners are still marked as out of date (3.1).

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
- A stall is a state of its own in `AppInfo`, beside the three for errors, and has no file. The notices on both pages and the message then use texts without a file, and
  `unreadableFile()` is empty. A file is only named while the current state is about it, never one from an earlier error (#750).
- No exception for apps that look local. A missing entry can be a rival for any of them (#692, #693).
- On Processes only the warning needs app information (`ordinarySessionApp()`). Not available, also through an error, means the stronger warning.
  `ordinarySessionApp()` says "not available" apart from "no", and `desktopCritical()` passes that on as a value of its own. If a process was ordinary when the action was prepared and that can't be
  told any more right before the signal, nothing is sent and the question comes again with the stronger warning (#751). After a yes to that, only the process itself is checked again.
  If an ordinary process is known to be protected right before the signal, the action ends as unverified, as today.
  An error that this question meets makes a new number like any other, although it has a collector of its own (#775).
- **An answer that the user is about to give isn't taken away by a stall (#751).** With a filter that only matches the app's name, the empty column hides the row, and today that closes the menu or the question.
  An update therefore ends an action only if the process has ended or is another one now, not because its row is hidden. Menu and question keep the process they were opened for, and name it. If the user changes the filter so that
  the row goes away, the action ends as today.
- `processFingerprint()` and `processExecutable()` look at the program through `/proc/PID/exe`. They only need its device and inode, so
  they use `statx()` with `AT_STATX_DONT_SYNC`, and check that the inode is among the answers. Tried with a drive that doesn't answer: 0.45 ms and the same numbers,
  while `stat()` waits. An error means unverified, as today.
- **That isn't enough for every drive (#690).** SMB asks its server anyway if it has marked what it knows as out of date, and `cmdline` and `environ` of a process can wait like its memory (3.9). There is no way to
  identify a program that never asks. So *every* look at processes for an action runs on a detached thread instead of Qt's shared ones, which wait at the end: the check for the menu, preparing, verifying and sending, and the
  command line on Processes, and preparing, the checks before each window, End Task and Ask to Quit on Applications.
  - The checks stay the same. What changes is that a step has a time by which it must be done, ten seconds after its start.
  - **One gate decides about every signal (#690, #712).** `SignalGuard::deliver()` knows that time, the action and its number. Under its lock it asks, right before the signal: is the action cancelled, is the time over, is the number still
    the current one? The number is asked and the signal sent under the lock with which `AppReader` makes a new number, so none can come in between. Nothing in there can wait for a drive. A process action on its own has no number.
    So it doesn't matter whether the window has noticed yet that the time is over. The checks that can wait are all done before the gate.
  - The window looks at time, action and number, too, before it goes on with a result: to the picker, a question, or the request to a window. A result that is too late counts as none, even if the window itself was late.
    At the end of the time it cancels the action and says that the process couldn't be verified.
  - **The gate also counts what was sent and what failed (#758).** The window reads that after it has cancelled, which waits only for a signal that is just going out. So the message is right if End Task or Ask to Quit got stuck
    after some of the signals: it says how many were sent, and that the others couldn't be verified.
  - **There are eight such threads at most for each of the two pages (#757)**, with those whose time is over and that are still stuck. Healthy ones take milliseconds, so nobody meets that limit without a dead drive. While one is still busy with a
    process, or for Applications with an app, a new action on the same one is refused at once, and so is every action while all eight are busy, or if there is no thread to be had. The message is the one for "couldn't be verified".
    Eight stuck ones on Applications don't take anything from Processes.
  - A process action needs `AppReader` only for the warning. It waits five seconds at most for that, and then uses the stronger one, so there is time left to check the process.
  - Closing cancels all of them before anything else. They count in the guard of 3.5.

### 3.5 Closing

- **One guard for all detached threads (#716).** It knows those that haven't ended: `AppReader`, processes (3.9), actions (3.4), the start (3.6), icons (3.7), screenshots, and the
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

### 3.9 Reading processes (#753)

`smaps_rollup`, `cmdline` and `environ` come from the kernel, but they wait for a lock of the process they are about. A process that maps a file on NFS holds that lock while the kernel asks the server. So one process that is
stuck there can stop the reading of all, even if every entry is local, and nothing can find out beforehand. 3.8 is right that these files give no drive *errors*, but they can wait.

- `ProcessCollector` gets a thread like the one of `AppReader`, from the same class: one request at a time, the same two limits, the same way of closing. Progress is each process that has been read.
- **It only reads processes, and never waits for `AppReader` (#756).** Today `sample()` asks for the names itself. That moves to the window's worker, together with the owners that are shown and what tells that they are out of date:
  1. The worker asks for the processes. The answer has the finished rows.
  2. It asks `AppReader` for the version and number of the app list.
  3. Only if the names have to be read again, it asks for the list for the owners, which the process thread makes for the same rows with the checks of today, then `AppReader` for the owners, and puts the names into the rows.

  That is the order of today. The processes can take all of the ten seconds. The names get what is left of them, five at most. If they aren't there in time, the finished rows are shown without them. So app information that is slow, busy
  or stuck never costs rows, also on the first look at the page. The session's folder (3.1) is only needed for names, so it's asked for in step 2, never before the processes.
- The window's worker reads `/proc/stat` and gives it along. If the processes stall, it publishes the graphs and the labels without them, the page keeps its last rows, and a notice says that they aren't updating.
  An update that was given up is followed by a full one with new baselines, as after a page switch today, so no CPU value covers the wrong time.
- The rules of 3.3 apply here, too. The check forgets all processes and reads each one with its exact memory and its name, without app names. So it depends neither on `AppReader` nor on the update that stalled.
- Ask to Quit and End Process stay on for the rows that are shown, because every action checks the process itself (3.4). A process that has ended or been replaced meanwhile isn't touched. They also work on the stuck
  one, if its program can be identified.
- Applications reads the same files on the thread of `AppReader`. There it's a stall like any other.
- *Not chosen:* leaving out only the stuck process and going on with the others. It would need a new thread and a new collector for each one, with the CPU baselines moved over, for a case that is rare. *Also not chosen:* memory
  without exact numbers for all, which is what every healthy computer would pay.

## 4. Limits

- **System folders on the dead drive:** `XDG_DATA_DIRS`, icon themes, the home folder, configuration, Qt's plugins. Qt itself
  then waits, before Platinum has a window, or when it looks for an icon. Every program on that desktop has this. If only an
  `applications` folder there hangs while Platinum runs, 3.1 to 3.5 still help.
- **One dead drive stops all app information**, also of local apps. It's rare, and anything else means guessing.
- **A drive that always takes more than two seconds counts as dead**, also if only one process names a path there. There is no app information until it answers in time or that process has ended (3.3).
- **One entry on a broken drive is enough to refuse app actions**, until the drive is back, or the entry is removed. Single processes can still be ended on Processes.
- **If it's already broken when Platinum starts, there are no apps on Applications**, and no app names on Processes. After an error the message names the file, in a stall it can't. Showing the others would mean that
  a process of the missing app can appear under one that shares its program (#714).
- With the old list, a new or changed app shows only when the drive is back.
- `AT_STATX_DONT_SYNC` was tried with FUSE only. SMB can ask the server in spite of it. Then a program that runs from the dead drive can't be verified, and Platinum can't end it (3.4).
- **One process that is stuck while it maps a file on the dead drive stops the list of processes** (3.9), and app information if Applications reads it. It goes on when that process does, or has been ended.
- After a stall the pages come back one update later than they could, because the first one only starts the check (3.3).
- A stall is noticed by the time of its last progress. If a drive stops answering within the two seconds before a signal, and all checks were done, the signal is still sent. The checks were right then.
- "Not allowed" stays *not there*, also for a start script. Otherwise a `PATH` folder that the user can't read would block all actions.
- An error that begins after the check isn't noticed until the next one, as with other changes (decision 51). An ordinary Close on KWin can still ask the windows that were verified before.

## 5. Tests

All but the last with a hook that makes a read wait, in the normal suites with ASan. One focused run with TSan for the class of `AppReader`. For 3, every row of the table in 3.4.

**The hook (#755).** `tests/hang.h` only knows `open()`, `statx()` and `mkdir()` with a path. It isn't enough for a file that is open already, a folder being listed, a link or a path below `/proc/PID/root`. So it also gets
`read()`, `readlinkat()` and the listing of folders, and the small functions of 3.8 and the readers of `/proc` name what they are about to do to a hook that only tests set. Each test

- first waits until the worker is *in* the operation it's about, and only then goes on to time out, cancel, answer or close. It fails if that never happens,
- fails if the GUI thread gets to the hook at all,
- uses a clock that it moves itself for two, ten and thirty seconds,
- goes through the real `AppReader` and the real ticket, not a replacement for them. Only the signal itself is replaced.

1. Results of every existing test unchanged through `AppReader`.
2. The five cases of the first report, a hanging script, `PATH` folder, command path and `/proc/PID/root`, each: Processes goes on, Applications keeps its rows,
   the lock isn't held against anyone, one stuck thread at most.
3. Every action, stalled before preparing, while preparing, while the question is open, before the first signal and before a window
   is closed, and a stall that has already ended when the question is answered: nothing is sent or closed, also after the drive is back. Direct process actions work, with the stronger warning.
   On LXQt also a stall that begins after an ordinary process was prepared, for both actions: no signal before the second question, one after a yes, none after Cancel.
   The same with a filter by the app's name: menu and question stay when the names go away, and end when the process is another one.
   A check of the process that waits, in preparing and right before the signal, for each action: refused after ten seconds, no signal when it comes back, a second try refused at once, and closing meanwhile.
   The same while the window is kept from noticing that the time is over: the check comes back, and still no signal and no next step.
   A stall that is recorded between the last check and the gate: no signal, also after the drive is back. The same with closing.
   A signal to one process of an app, then a check of the next that waits: the message has the right number, and nothing is sent afterwards.
   Actions on nine different apps, and on nine processes, on the same dead drive: eight threads at most for each page, the ninth refused at once, the other page still works, and all is free when the drive is back.
   On Applications with rows that stay: Close, End Task and Delete are off, also if the plugin for windows was never loaded.
4. Slow but moving (many entries at 100 ms each) isn't a stall until ten seconds. A slow drive doesn't switch back and forth: with all entries local, a path that only a
   process names and that takes three seconds each time stops the pages once. They stay so, with a check every 30 seconds at most, and go on when it answers in time or the process has ended.
   The same with many waits of one second that take more than ten together, with memory on Applications that waits, and with a lookup in the second collector of `ordinarySessionApp()` that is late but works.
   A preparation of three seconds and a trial of eight with regular progress pass. A trial that takes eleven doesn't, however often.
   After a stalled question of an action, a trial of six seconds and a question of six, both with regular progress, pass.
   Several callers at once: each has its answer or "not available" within ten seconds, one that only waited for the others makes no new number, and nobody who gave up is still in the queue.
5. Recovery: an entry that changed meanwhile, PID reuse, names back on Processes, no wrong CPU value. The names also come back if
   `readProcessOwners()` was given up and finished later, with no process or entry changed, and a changed entry isn't lost if the update that saw it was stopped.
   Also if a stall begins and ends between two updates, with the same list, processes and cgroups. A stall that turns into an error shows the message for errors, with its file.
   The read that waited is met again by the check, also if its late result was good: `cmdline`, memory on both pages, a command path. A process whose number belongs to another one by then leaves no error behind.
   Hidden or left between the update that starts the check and its first read, and in the middle of it: no further read, and a new check when somebody asks again.
   Hidden, nothing is read when the waiting read comes back, nor after the pause, until somebody asks, with graphs in the background on and off.
6. A stall whose only waiter was stopped is noticed by an open Close, also if it's over before Close asks. No message names a file from an earlier error. The `/proc/stat` function never runs after giving up. Repeated page switches during a stall don't pile up requests.
7. Closing at every point, with each of the detached threads busy, before and after two seconds, and with the drive coming back while the window is torn down. A
   healthy end still runs all destructors. The real program with a private D-Bus: closed while a read waits, started again and has the name, and only then is the read let go.
8. CPU and memory graphs and the system information go on during a stall on Applications, also from the start. A screenshot into a dead folder, a second one, and quitting then.
9. For step 1, each kind of access in 3.8 with an error at the start, in the middle and at the end of a reading, known before and from the start, with two apps that share a program:
   - no action, the old complete list stays, none from the start, and all is back within 30 seconds or with the next action, also if no stamp has changed;
   - a helper whose path isn't known, with its main process, two helpers that contradict each other, a folder that can't be listed and has priority;
   - an error in the second part of a check, one during an open question that is over before the answer, in the picker, between two windows and between two signals;
   - Gemini's and Codex's cases (`build/review-plan2-gemini`, `build/plan2-claude`);
   - all that is *not there* or *not looked* on a healthy computer behaves as today: a file in `PATH`, a folder or pipe as program, links and mounts on LXQt. The existing tests
     `hiddenPath`, `unreadableScript`, `changedLauncher` and `scriptOnOverlay` stay as they are, and `actionsMatchNew` gets errors as another random step.
10. Start with a dead `PATH` folder. Icons with a full path that hang, on both pages.
11. Reading processes that waits in `smaps_rollup` and in `cmdline`, with all entries local: graphs go on, rows stay, End Process works on another row, closing ends the program, and afterwards no wrong CPU value.
    `AppReader` that is only busy, or stuck, with healthy processes: rows without names within the time, on the first look and later, and names again after it. The same with processes that take seven seconds with regular progress.
12. By hand in a namespace with the FUSE drive (`build/hang-654`, `build/drives-654`): the real app for 2, 7, 8 and 10, and a second start after closing.

## 6. Cost

[Measured](../performance/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--second-plan-for-drives-that-dont-answer-654) with a trial thread and the real entries (Release, medians): a call costs about 35 µs more CPU and up to 0.2 ms more until
the answer, once per update on Applications and one or two times on Processes, and one call for the processes, or two if the names are read again (3.9). Ownership for all processes, about 3.4 ms, showed no clear
difference. Two more threads, which sleep between updates. To be measured again when built, in pairs against the version before step 3 (Release): the time and CPU of an update and an action, start until the first picture and the first data, CPU and
wakeups when idle, memory, the slowest cases with several callers, and in a stall the limits of 3.2. The
user decides on the result.

## 7. Steps

Each is useful on its own, with its own tests, measurements and check by another agent.

1. **Errors, all routes of actions, and the process check** (3.8 and 3.4, without stalls). First, because #714 and #715 can end the wrong process in the installed
   version. It is complete on its own: the collector gives the number and the three answers "not available".
2. **Closing, start, icons and screenshots** (3.5 to 3.7), with the guard for detached threads first.
3. **`AppReader`** and the stall (3.1 to 3.3), with the pages and the routes of 3.4 for it, and the processes (3.9). Not split, because each part alone would hang or show something wrong.

For the third, Codex's [details for implementation](../audits/2026/12/29.md#2026-12-29-codex-gpt-6--independent-recheck-of-the-latest-step-3-corrections) apply: the order of the two locks at the gate, when a thread's place is free again, how a check ends with its page, and what has to stay the same when names and processes are read apart.

Each one also updates `docs/WORKAROUNDS.md`.

#654 is closed after the third.

## 8. What became of the findings

| Finding | Here |
| --- | --- |
| #688 start | 3.6. Qt's own folders are a limit (4) |
| #689 icons | 3.7 for full paths. Theme folders are a limit (4) |
| #690 process actions | `statx()`, the stronger warning, every check on a detached thread, and a gate for signals that knows the time (3.4) |
| #691 command lookups | On the same thread, no exception for LXQt (3.1) |
| #692 no useful local list | Right. There is none any more (2) |
| #693 wrong app for unknown owners | There is no unknown owner any more, only no information (2) |
| #694, #707 | Accepted (decision 51) |
| #695 changes missed | Fixed since |
| #696 waiting and closing | A limit for the reader and one for the caller, over a whole update or step (3.2), a queue that can't pile up (3.1), closing in 3.5 |
| #711 screenshot holds up quitting | A detached thread (3.5) |
| #712 pending actions survive a stall | Ended by the number of stalls, which the gate asks under the same lock (3.4) |
| #713 graphs wait with Applications | Read without the reader (3.2) |
| #714, #715 an error counts as missing | Complete information or none (3.8) |
| #716 closing with other busy threads | One guard for all, whether stalled or not (3.5) |
| #717 harmless errors, and coming back | A table of answers, and a new try every 30 seconds and with every action (3.8) |
| #718 system information without apps | A result of its own (3.2) |
| #719 a helper's error affects its parent | An error isn't tied to a process any more (3.8) |
| #720 step 1 doesn't stop open actions | All routes are in step 1, with one number (3.4) |
| #721 a search that stops on purpose | An answer of its own (3.8) |
| #747 stalls that repeat without a pause | The check reads everything as it is now, and a stall soon after another starts the pause (3.3) |
| #748 names that stay away | Processes keeps the version and the number of what it shows (3.1) |
| #749 a stall that nobody asked about | The reader compares the time itself (3.2) |
| #750 the wrong file in a message | A state for stalls, without a file (3.4) |
| #751 End Process refused on LXQt | The question comes again with the stronger warning, and a hidden row doesn't end it (3.4) |
| #752 reading for nobody | Only an update of a page starts a check, and it ends with the page (3.3) |
| #753 a process that blocks reading | Processes are read on a thread of their own, too (3.9) |
| #754 a check that proves too little | It forgets what is remembered and does a whole update of the kind that stalled, with limits of its own (3.3) |
| #755 tests that don't meet the wait | A hook at each operation, and tests that wait until it's reached (5) |
| #756 names that cost rows | Reading processes never waits for app information (3.9) |
| #757 threads without a limit | Eight for each page, with those that are stuck (3.4) |
| #758 a number that nobody knows | The gate counts (3.4) |

## 9. Decided by the user

[Approved on 2026-12-28](../changelog/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--the-user-approves-the-drive-plan-654), with one more audit before step 1:

- Close and End Task are refused while app information isn't available.
- Applications keeps its last rows during a stall. Going on with the last known list, marked as old, would need a second collector and many more tests.
- A page notices a stall after two seconds.

Changed after that, and [confirmed by the user](../changelog/2026/12/28.md#2026-12-28-claude-code-claude-opus-56--drive-errors-never-count-as-missing-files-step-1) on 2026-12-28 with "Yes, start step 1": if an entry can't be read from the start, Applications has no apps and
says which file it is. Before, the others were shown, at the risk of a process under the wrong app.

[Confirmed by the user](../changelog/2026/12/29.md#2026-12-29-claude-code-claude-opus-56--the-user-accepts-that-processes-can-pause-753) on 2026-12-29 with "Yes, that's fine" (decision 53): if a process is stuck on the dead drive so that reading it waits, Processes keeps its last rows and says so,
while graphs, actions and closing go on (3.9).

[Accepted by the user](../changelog/2026/12/31.md#2026-12-31-claude-code-claude-opus-56--the-user-accepts-the-cost-of-step-3-654) on 2026-12-31 with "i accept the cost" (decision 54): the measured cost of step 3.
