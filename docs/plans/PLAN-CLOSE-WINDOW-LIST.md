# Plan: Close when it can't see windows

**Fifth version, 2026-12-25**, by Claude Code (Claude Opus 5.6), over `3f5e502`, for
[#603](../audits/INDEX.md#finding-603) and [#607](../audits/INDEX.md#finding-607), after
[Gemini's audit](../audits/2026/12/25.md#2026-12-25-antigravity-gemini-neon--audit-of-plan-close-window-listmd-617-to-621) (#617 to #621).
Sections 9 to 12 say what changed. #617 to #621 are
[verified](../audits/2026/12/25.md#2026-12-25-antigravity-gemini-neon--recheck-of-plan-close-window-listmd-617-to-621-verified-622-and-623). **Approved, built by Codex and tried by the
user on 2026-12-25. Finished** ([handoff](../handoffs/HANDOFF-CLOSE-WINDOW-LIST.md)).

## 1. Why

Close Application asks an app's windows to close, waits, and then asks the processes
to quit (`SIGTERM`). An app without windows, such as one in the tray, gets the
`SIGTERM` after about 2 s. That is right only if Close can see windows at all:

| | Why it can't | What happens now |
| --- | --- | --- |
| **#603** | The plugin with Plasma's library doesn't load, for example after a Plasma update | Nothing, and only the log says so |
| **#607** | The desktop offers no window list, such as LXQt without KWin | Every app looks like one without windows and gets `SIGTERM`. Unsaved work can be lost without a question. |

One answer for both: **send nothing by itself, say so, and offer End Task**, for example for
an app that no longer responds.

## 2. How to tell "no windows" from "can't see windows"

**A window list that works has our own window in it.** The user has just clicked in it, so
it's open. If it isn't in the list, the list is missing or not filled yet, and what it says
about other apps means nothing.

Tried on 2026-12-25 with the installed plugin and a small program
(`build/close-607/probe.cpp`), Plasma 6.8.4, eight windows open, five lists per run:

| Where | Rows | Own window seen after |
| --- | ---: | ---: |
| Plasma | 8 | 1.7 to 6.4 ms |
| Plasma, own window minimized (3 lists shown) | 8 | 1.7 to 2.9 ms |
| Plasma, all 24 CPUs busy | 8 | 0.3 to 2.0 ms |
| Wayland without Plasma's window list | 0 | never |
| Our app through XWayland (`QT_QPA_PLATFORM=xcb`) | 0 | never |
| Offscreen | 0 | never |
| Plasma, own window hidden with `hide()` | 8 others | never |

The fourth row is Plasma with the list hidden from the program by `build/close-607/hide.c`.
Plasma's library doesn't crash without it, the list just stays empty. With the same shim and
nothing hidden, all eight rows came.

Why not something else:

- **An empty list** isn't proof. Neither is a list with rows that hasn't got ours yet.
- **The desktop's name** is wrong both ways: LXQt can run on KWin.
- **Asking Wayland for the interface** needs a second connection to the protocol and only
  says that the list exists, not that it has arrived.

It needs no new library and no new assumption about Plasma: Close already relies on the
process number of windows ([record](../WORKAROUNDS.md#which-app-a-window-belongs-to--a-silent)).

**When a working list lacks our window:** if it's hidden with `hide()`, not minimized, or if the
app ran where it has other process numbers than KWin sees, such as in a container. Close then
refuses, which is the safe side. The app never hides its window while a Close is pending: the only
place that hides it cancels all of them first.

## 3. The change

All in `src/app/aboutwindow.{h,cpp}`. The plugin and its interface stay as they are.

### 3.1 The rule

**Without our own window in the list, nothing goes on.** `ownWindowListed()` says whether a row of
`m_tasks` has our process number.

**One way out: `windowListLost()`.** Everything that finds the list missing or untrustworthy calls
it, and nothing else handles that case. It

1. cancels every request that waits for the list or already uses it (Settling, Windows, Grace and
   Signalling). Cancelling in Signalling stops the signals that the worker hasn't sent yet, as it
   does now when a window appears.
2. deletes `m_tasks` and its timer **at once**, also if other requests are still being prepared.
   Those make a new list when they're ready. Today the old one stays until the last request
   is gone, and a request that comes later would use it without any wait (#617).
3. shows one message for all of them (3.2).

**While the list fills.** The timer and its limits stay: 100 ms without a change in the number of
windows, at most 1 s.

- When the timer fires and our window is there, Close goes on.
- When it isn't there, the timer runs again for what is left of the second. After that:
  `windowListLost()`.
- **The first time our window is seen, the 100 ms start again**, within the same second. So windows
  that come right after ours are still waited for. This happens once per list. It doesn't matter
  which event it's noticed in: a new row, a reset, a process number that comes late, or
  `applyResult()`. If it's there as soon as the list is made, that was the first time. Later changes
  of data don't make the wait longer (#619).

**After that**, `closeWindowsChanged()` looks for our window **first**, on every change of the list and
for every stage, before it asks whether an app's windows are gone. Missing even once means
`windowListLost()`. That covers a list that loses the app's rows first and ours a moment later, and
one that is back before the 2 s are over (#618).

**Also at the start** of `startClosingWindows()` and `advanceClose()`, in case no signal came. In
`startClosingWindows()` it's checked again before each window is asked, since the list can change in
between.

The worker sends the signals. It never reads the list, but it stops when the GUI thread cancels, as
now. A signal that is already sent can't be taken back.

### 3.2 What the user sees

One message box that doesn't block, like `showCloseRefused()`. Text and buttons are the user's
(2026-12-25):

> **Close Application**
> Close Application can't see which windows are open, so nothing was closed.
> Save your work in the app and close it there, or use End Task.
>
> [End Task] [**Cancel**]

Cancel is the default and what Escape does. End Task is a destructive button, as in End Task's own
question. If the plugin didn't load, one more line (proposed):

> A part of Platinum Task Manager couldn't be loaded. After a Plasma update it may have to be
> built again.

- The reason from the loader stays in the log.
- One message for all requests that are stopped together, not one for each.
- If windows may already have been asked to close, "no process was ended" replaces "nothing was
  closed".
- If **any** of them was in Signalling, neither is certain. The message then only says that Close
  stopped because it can no longer see which windows are open.
- No message for our own row (3.3) or when the app is quitting.
- With several apps stopped together there is only OK. One button would end all of them.
- Also only OK while an End Task is already running or asking (`m_endingTask`). Two at once would
  let the first one's end unlock the menu for the second.

### 3.3 What stays

- Tray and background apps: with a working list Close still ends them politely.
- **Our own row** always quits our app. With one process it does so at once and never makes a list.
  With several, it asks the windows of the others first. Without a list, or if it's lost, it quits
  without asking them and **without a message**, which would vanish with our window anyway. The
  others never get a signal, as now (#620).
- End Task itself, which doesn't use the window list.
- Close stays in the menu everywhere. Greying it out would mean loading the plugin before it's
  needed.
- `LibTaskManager` stays required to build. Making it optional is a separate wish.

### 3.4 The End Task button

It starts the End Task that is already there, nothing of its own:

- **With its question:** "End <app>? All verified instances will be forced to quit. Unsaved work may be
  lost." The message above doesn't say that work can be lost, so this question has to stay.
- **For the app of the message**, not for the row that is selected by then. The selection can change
  while the message is open, when an app exits. So `endSelectedApplication()` is split: it finds the
  selected app and hands its ID to a new function, which the button calls too. The new function
  - looks the app up by its ID, never by a row number, since rows move with every sample;
  - keeps the guards for `m_endingTask`, an empty ID and test folders (`m_paths.root`);
  - doesn't ask which page is shown. A Close goes on when the user changes the page, so the message
    can come up on another one.
- **With the row as it is after the click.** End Task looks up and checks the processes anew, as always.
  If the row is gone by then, nothing happens. If nothing can be verified, its own message says so.

## 4. Tests

`TestWindowTasks` gets our own window as a row by default. Several tests use fixed row numbers or
counts and would hit it: `closeSettleCap`, `closeSequence`, `closeUnverifiedWindow` and
`closeWindowOfNewProcess`. Give them a helper that finds and removes rows by process, rather than
new numbers. `closeOwnRow` and `closeRechecksIdentity` already add our process.
`closeCancellation` hides our window and only passes because the made-up row stays. On Plasma the
row goes, so that part has to expect a stop.

New, with children of the test or made-up processes. Unless it says otherwise, **no signal may be
sent and no window asked**, and the model and timers are gone afterwards:

1. An empty list: message after 1 s.
2. A list with other windows but not ours: the same.
3. Our row comes after 150 ms and the app's window 50 ms after ours: the window is asked. Once
   with a new row, once with a process number that comes late.
4. Sampling results that arrive while the list fills don't make the wait longer.
5. The app's row goes, then ours, then ours comes back within the 2 s: stopped.
6. Our row goes during Windows, during Grace, and while the worker checks before the signals.
7. App A is still being prepared when the list fails for app B: A makes a new list and
   gets the full wait. Once where the new list works and A closes as usual, once where it doesn't.
8. Several apps stopped together: one message.
9. A tray app with a working list still gets its `SIGTERM`.
10. The plugin doesn't load: message with the extra line, and a second try works once it loads.
    This needs a way to give the test another plugin path.
11. Our own row without a list, with one process and with several: quits, no message.
12. The End Task button: End Task's question comes up for the right app. Only after that is confirmed
    does it get `SIGKILL`.
13. Cancel, Escape and closing the message, and Cancel in End Task's question: nothing sent.
14. While the message is open the app exits and another row gets selected: the button does nothing, and
    the other app isn't asked about or touched.
15. Several apps stopped together: only OK. The same while an End Task for another app is running or
    asking.
16. The app still runs, but another row is selected or another page is shown: End Task asks about the
    app of the message.
17. One request in Signalling and one in Windows stopped together: the message claims neither that nothing
    was closed nor that no process was ended.

Tests 1, 2, 5, 6, 7 and 14 each have to fail when the part they are for is removed.

Live, with the real plugin and only children of the test: Plasma, and Plasma with `hide.c`.

## 5. To find out while building

- **KWin restarting:** does the list really become empty, and does our own window go with it?
  Only in a nested KWin, never the user's. If our row stays while the others go, 3.1 doesn't
  cover it, and the plan has to be changed first.
- **Quitting while Close runs:** our window goes away then too. `cancelAllCloses()` runs first,
  so no message may appear.

## 6. Cost

Only when the user clicks Close. With a list, one more look through a few rows at each step
and no longer wait, since our window comes long before the 100 ms are over. Without a list,
the message comes after 1 s. Measure one Close from click to request before and after.
Nothing runs while sampling, at the start or in the background.

## 7. Steps

1. Build section 3 with the tests of section 4, and settle section 5.
2. The usual checks: Release without warnings, all tests, ASan and UBSan with leak checking,
   the measurement.
3. Records in `docs/WORKAROUNDS.md`: "Nothing says that the window list is complete" (the wait no
   longer looks only at the number), "Which app a window belongs to", LibTaskManager, and
   the new assumption that a working list has our own window with the process number we see.
   In `PLAN-APP-CONTROL.md`: steps 2 to 5 of Close, and that hiding our window does stop
   a pending Close on Wayland, while minimizing doesn't. The README if it says anything about Close.
4. An independent check of the code, then the user tries Close with a normal app, one with
   unsaved text, and one in the tray. To see the message on Plasma, start the app once with
   `QT_QPA_PLATFORM=xcb` and try both buttons on a throwaway app.

No commit without the user's word. #604, #606 and #608 aren't part of this.

## 8. For the user

Decided on 2026-12-25:

1. The text of the message.
2. The message offers a way to get rid of the app, because its window may not respond: "they might try
   close first before end". The buttons are End Task and Cancel. Claude Code had proposed no button
   at first, then one that only asks the app to quit.

3. The OK to build, by Codex.

## 9. Changes in the second version

- **#617, #618:** one way out for every failure, which also deletes the list at once. Our own window
  is looked for first on every change and in every stage (3.1).
- **#619:** what the timer does when our window isn't there yet (3.1). Simpler than suggested: only the
  first sight of our window starts the 100 ms again, not every change of data. So
  `applyResult()` needs no special case.
- **#620:** our own row with several processes (3.3).
- **#621:** a hidden window (2), and the missing records (7).
- The tests follow all of that, with the row numbers that the audit pointed out (4).

## 10. Changes in the third version

- A button Quit Anyway in the message. Replaced in the fourth version.

## 11. Changes in the fourth version

- The user chose End Task and Cancel as the buttons. That replaces Quit Anyway of the third version and
  its rules (3.2, 3.4, 4). It needs no new way to signal processes.

## 12. Changes in the fifth version

- **#622:** what the shared part of End Task checks and doesn't (3.4), no button while another End
  Task runs (3.2), tests 15 and 16.
- **#623:** one request in Signalling is enough for the careful wording (3.2), test 17.
