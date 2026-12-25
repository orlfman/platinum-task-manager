# Hand-off: app control step 3, Close Application for every app

Written 2026-12-08 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request. Build **step 3 only** of `docs/PLAN-APP-CONTROL.md`
(section 5 and the Close half of section 7), the last step of the plan,
then stop and hand back to the user. If something can't work as
written, stop and ask.

Steps 1 and 2 (`f8a7aab`, `b625e57`) are committed and installed. Each
row counts exactly its own processes, and End Task works on every app
row except System. **Close Application** still needs an open window, so
it's greyed out for tray-only apps (Steam, Antigravity, ChatGPT on the
user's desktop). Step 3 makes it work on every app row: it asks the
app to quit, and it never forces.

Sending `SIGTERM` to the wrong process is still a P1. Sending it to the
right app before its windows were asked to close risks the user's
unsaved work (#130). Both matter here.

## Read first

1. `AGENTS.md`: **Accuracy rules** (the process-control rule from step
   2), **Performance rules**, **Checks**.
2. `docs/PLAN-APP-CONTROL.md`, all of it. Sections **5**, **7**, **8**
   and **9** are this step.
3. `AUDIT.md`:
   - #130, Gemini's Close-race finding, with my review and the
     revision entry;
   - #82, the popup row tracking;
   - the step 2 entries.
4. Code at `b625e57`:
   - `appcontrol.{h,cpp}`:
     - `EndTaskSource`;
     - `prepareEndTask()`;
     - `endTask()` (`SIGKILL` at about `:325`);
     - `EndSkips` and `EndResult`.
   - `aboutwindow.cpp`:
     - `updateApplicationActions()` (`:1723`), which still creates
       `m_tasks` on selection for Close only;
     - `applicationWindows()` (`:1706`);
     - `closeSelectedApplication()` (`:1774`);
     - `endSelectedApplication()` and `confirmEndTask()`
       (`:1785–1858`);
     - `~AboutWindow()` (`:1859`);
     - Quit (`:1525`).
   - `windowtasks.{h,cpp}`: `create()`, `closeWindow()`, and the
     `appId`, `pid` and `closable` roles.
   - `tests/aboutwindow-test.cpp`: `TestWindowTasks` (`:158`), a fake
     window model you can drive, and the existing Close tests that
     use it.

## What to build

**Enabling.**
- Close Application is enabled on every app row except the System row,
  like End Task.
- Enabling no longer needs the window model, so **stop creating
  `m_tasks` on selection**.
- Create it when a Close request starts. Tear it down when no Close is
  pending. The right-click menu and Delete must not create it.

**Targets.**
- Close uses the same preparation as End Task: the same verified
  targets, session rule, pidfds and own-PID guard. Generalize the
  signal step to take the signal (`SIGTERM` for Close, `SIGKILL` for End
  Task) instead of duplicating it. Keep End Task's behaviour exactly as
  it is.
- For `SIGTERM`, signal parents before children within the target set,
  so Electron's main process and Steam's client hear first.
- Every signal re-checks the target as End Task does now.

**The app's windows.**
- A window belongs to the app if its PID is one of the **prepared
  targets**. Don't require the window's app ID to equal the row's ID.
- The PID is the stronger proof after steps 1 and 2. ChatGPT's main
  process, for example, sits in a scope named for Chromium, and its
  window's app ID may not be `chatgpt`. Check what it actually is on
  the live desktop, read-only.

**The Close sequence (plan 5).** One pending Close per app ID. It runs
as a small state machine with single-shot timers and task-model
signals, and no polling:
1. **Prepare** the targets on the worker. If none verify, show "No
   running processes for %1 could be verified in this session." (with
   the skips line End Task uses), under a "Close Application" title, and
   stop.
2. **Settle the window list.** If `m_tasks` doesn't exist yet, create it
   and wait for Plasma's model to fill:
   - Treat it as settled when its row count hasn't changed for a short
     quiet period, or at a cap of about 1 s. Measure both, and choose the
     values from the measurements.
   - If `m_tasks` already exists for another pending Close, it's already
     settled.
   - Never decide "no windows" before the model has settled.
3. **App with windows.** `requestClose` each closable window, then wait
   for them to go, up to about 3 s.
   - **A window is still open at the deadline** (the app is asking about
     unsaved work, say): stop, release the pidfds, and send nothing.
   - **All gone:** go to step 5.
4. **App with no windows:** go to step 5.
5. **Grace.** Wait up to about 2 s for the targets to exit on their own,
   checking the pidfds at the deadline (a `QSocketNotifier` per pidfd is
   fine if measured). Then send `SIGTERM` to those still alive, parents
   first, re-checking each. Done.
6. **Never escalate.** There's no automatic `SIGKILL` and no prompt.
   End Task is there if the app ignores the request.

**Cancel** a pending Close, sending nothing and releasing its pidfds,
when:
- a window of the app appears during step 3's or step 5's wait;
- End Task starts on the same app;
- Close is pressed again on the same app (restart it from step 1);
- the window is torn down. `~AboutWindow()` must stop every pending
  Close, and no signal may leave after teardown begins (#57).

Selection changes, page switches, hiding and minimizing **don't
cancel**.

No confirmation dialog for Close. It's the polite path.

**The task manager's own row (plan 7, Close half).**
- Ask any other instances in the row to close their windows
  (`requestClose`), then close this one normally, like Settings → Quit
  (`close()`, with the normal teardown).
- Don't run the state machine for this instance, and don't wait.

## Traps

- **Data loss:** never send `SIGTERM` before the settled window list
  was checked. Never send it while one of the app's windows is open.
- **Wrong process:** the same P1 cases as End Task, now with `SIGTERM`.
  The re-check covers PID reuse, an executable swap, a moved row and
  another session.
- **Don't change** End Task's behaviour, step 1's attribution, the
  System row (both items greyed out, decision 24) or #82's popup row
  tracking.
- **No idle work:** no `m_tasks`, timers or notifiers unless a Close is
  pending. Measure that the menu and selection got cheaper now that
  they don't create `m_tasks`.
- **Tests change on purpose, never loosened.** Existing tests expect
  Close disabled on windowless rows and `m_tasks` created on selection.
  Change each to the new rule, with the reason in the CHANGELOG and
  AUDIT.

## Tests (plan 9, Close and own row)

**With `TestWindowTasks` and the injected `EndTaskSource`:**
- **Enabling:** Close is enabled on every app row except System, with
  and without windows. Selecting rows or opening the menu creates no
  `m_tasks`.
- **Sequences:**
  - Windows close, then `SIGTERM` after the grace.
  - Windows close and the targets exit in the grace, so no signal.
  - A window stays open past the deadline, so no signal and the pidfds
    are released.
  - No windows, so `SIGTERM` after the settle and grace.
  - The model is empty at first and fills within the settle window, so
    the windows are asked first and no early `SIGTERM` is sent (#130).
- **Window matching:** a window whose PID is a target but whose app ID
  differs from the row counts as the app's window, for the ChatGPT
  shape. A window of a non-target PID with the row's app ID doesn't.
- **Cancel:**
  - A window reappears in the grace.
  - End Task during a pending Close.
  - A second Close on the same app, which restarts it.
  - Teardown during each stage, with no signal after teardown.
- **No cancel:** a selection change, page switch, hide or minimize
  during a pending Close.
- **Signals:**
  - Parents before children in the `SIGTERM` order.
  - The re-check skips a swapped or reused PID.
  - No `SIGKILL` from Close in any path.
- **Zero verified targets:** the message shows and nothing is sent.
- **Own row:** other instances get `requestClose`, and this one closes
  through the injected quit. Other rows never include the task manager.
- **Lifetime:** `m_tasks` exists only while a Close is pending and is
  torn down after the last one.

**Real signals, only on test-owned processes:**
- Show that `SIGTERM` reaches verified `QProcess` children in the test's
  own cgroup.
- Show that a child that handles `SIGTERM` and exits isn't signalled
  again.
- Siblings on another scope or display keep running.
- Never use `systemd-run`. Never signal the user's real processes.

**Mutation:** show these failing, then restore and byte-compare:
- without the settle, the empty-then-filling model case fails;
- without the window-still-open stop, that case fails;
- with Close sending `SIGKILL`, the signal case fails.

## Measure (plan 8)

Paired Release runs against `b625e57`, with host load, affinity, theme
and scale matched. Log the commands and numbers in
`docs/PERFORMANCE.md`:
- **Applications idle** (process, GUI and worker CPU, switches, RSS,
  PSS) with a row selected. This should drop, now that selection no
  longer creates `m_tasks`.
- **Selection and right-click menu open,** with and without windows.
- **A full Close sequence:**
  - the settle time on the live desktop;
  - the window-model lifetime;
  - preparation;
  - the timers.
- Confirm nothing remains after the last Close: no `m_tasks`, timers or
  notifiers.

Report any regression with numbers and a reason. It needs the user's OK.

## Check

- Release `-Wall -Wextra` with no warnings, and
  `ctest --test-dir build/release` passes.
- `ctest --test-dir build/asan` passes with leak checking on.
- **Native KWin**, if the user approves the commands, with test-owned
  apps only:
  - one with no window;
  - one with a window that closes to the tray;
  - one that asks before closing and stays open.

  Close each. The first two quit after `SIGTERM`, and the third is left
  alone.
- **Live, read-only on this desktop:**
  - For Steam, Antigravity, ChatGPT and Firefox, print the window count
    and how each window matched (target PID, and its app ID), and how
    many targets Close would signal.
  - Run preparation and window matching only, and **send nothing**.
  - Print names and counts only, never environment blocks.

## Claims

Take `ui` (`aboutwindow.*`), `control` (`appcontrol.*`, `windowtasks.*`)
and `tests`, plus `shared` (`CMakeLists.txt`) if needed. Leave `data`
alone. If a field is missing, ask first. Clear the claims when you hand
back.

## Your sandbox

- Open the Codex chat on the project folder. **Never enable network
  access in the sandbox.**
- **Never signal or kill the user's real processes**, and never request
  that the user's real windows close. Signalling processes that the
  tests or `tools/idle-cpu.sh` started themselves is fine. Never use
  `pkill`, `killall` or name matching.
- Codex runs inside the ChatGPT app. Inspect it read-only, like every
  other live app.
- GUI test instances run with a private D-Bus session and throwaway
  config.
- If a measurement can't run, write "not measured: sandbox" with the
  exact commands for the user. Never present unmeasured work as done.
- Check `pgrep -af "platinum-task-manager|ptm-"` before you finish.

## Hand back

- Update:
  - `CHANGELOG.md`, with an entry.
  - `PLAN.md` status, with the Claims cleared.
  - `docs/PERFORMANCE.md`.
  - `AUDIT.md`, with the Close parts of #130, #132 (the zero-verified
    message) and #134 marked built, so that #128–#134 can close once
    this step is verified.
- Don't commit, push or install unless the user asks. Stop after
  step 3.
