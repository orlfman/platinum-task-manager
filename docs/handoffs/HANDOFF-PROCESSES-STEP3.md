# Hand-off: Processes page step 3, the actions

Written 2026-12-09 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request. Build **step 3 only** of `docs/PLAN-PROCESSES-PAGE.md`,
the last step of the Processes page, then stop and hand back to the
user. If something can't work as written, stop and ask.

Steps 1 and 2 (`9c3e7f2`, `c67e406`) are committed and installed. The
Processes page lists the user's own processes, but right-click and
Delete do nothing yet. Step 3 adds:
- **Ask to Quit** (`SIGTERM`);
- **End Process** (`SIGKILL`);
- **Show Command Line**;
- the **stronger warning for desktop-critical processes**;
- the per-process identity rules that make all of it safe.

Signalling the wrong process is a P1. Ending the desktop session
without the strong warning is a P1 (#148). Read section 5 of the plan
twice.

## Read first

1. `AGENTS.md`:
   - **Accuracy rules** (the process-control rule);
   - **Performance rules**;
   - **Checks**, **Legal**.
2. `docs/PLAN-PROCESSES-PAGE.md`, all of it. Sections **2** (choices 3
   and 6), **3** (the right-click and key rules), **5** (actions), **5a**
   (privacy) and **9** are this step.
3. `AUDIT.md`:
   - #148 (critical detection) and #149 (identity), word for word;
   - #82 (popup row pinning) and #134 (own-process rules);
   - #128–#135 (app control) and the step 1 and 2 entries;
   - #159 (open, not this step).
4. Code at `c67e406`:
   - `appcontrol.{h,cpp}`:
     - `EndTaskSource` (the `/proc` root, uid, logind session count,
       pidfd open and send seams);
     - `EndTargets`, `signalTargets()` and `SignalGuard`;
     - `graphicalSessionCount()` and its logind runtime-file reading.

     Reuse these seams and the signal path rather than writing new
     ones.
   - `aboutwindow.cpp`:
     - `ApplicationsMenu` (`:924`) and `openApplicationMenu()`, with
       `m_applicationMenuRow` (#82 pinning);
     - `confirmEndTask()` and `m_endingTask`;
     - the Applications table's Delete handling and focus checks.
   - `procdata.{h,cpp}`: `ProcessRow`, `ProcessIdentity`, and
     `readCommandLine()` (`procdata.cpp:716`), which is bounded and
     sanitized, and verifies owner and start time.
   - `procpage.{h,cpp}`: the table, filter, selection by `(pid, start
     time)`, and the current Delete behaviour (edits the filter, nothing
     on the table).

## What to build

**The right-click menu** on a Processes row: **Ask to Quit**, **End
Process**, **Show Command Line**.
- `setToolTipsVisible(true)`, so disabled items can explain themselves.
- **#82 pinning:** the menu and any confirmation stay attached to their
  process by `(pid, start time)`. They're dismissed if that process
  exits, is filtered out, or the selection changes. One preparation or
  confirmation at a time, like `m_endingTask`.
- **Keys:**
  - **Delete on the table** (focus-checked) opens End Process's
    confirmation, with Cancel as the default.
  - Delete in the filter box still edits text.
  - Shift+F10 and the Menu key open the menu on the selected row, as on
    Applications.

**Identity (#149),** checked at preparation and again right before the
signal:
- **Pinning:** `pidfd_open(pid, 0)`, never `PIDFD_THREAD`, so a thread
  ID is rejected. Check `Tgid == Pid`, and refuse `pid ≤ 1`.
- **Alive:** the pidfd isn't readable.
- **Start time** unchanged.
- **`/proc/<pid>/status` `Uid:`:** real, effective and saved uid all
  equal the user's. Also `st_uid` of `/proc/<pid>`.
- **The executable:**
  - If it was readable at preparation, its path, device and inode must
    still match.
  - If it was unreadable (`EACCES`/`EPERM`), the fingerprint is `comm`
    plus a bounded command line (4 KiB), with the executable still
    unreadable.
  - The fingerprint stays in memory only, and is never logged.
- **On failure:**
  - a process that exited (`ESRCH`) refreshes quietly;
  - any other verification failure, or `EPERM` on the signal, shows a
    short message.
- Reuse `appcontrol`'s pidfd and seam plumbing, so fixture tests never
  reach real signals.

**Ask to Quit:**
- `SIGTERM` through the verified pidfd.
- **No confirmation for ordinary processes.** It never escalates, like
  Close Application.
- **The strong confirmation for critical ones** (below).

**End Process:**
- A confirmation naming the process and PID, with Cancel as the
  default.
- `SIGKILL` through the verified pidfd.
- **The strong confirmation for critical ones.**

**Desktop-critical detection (#148)** is a property of the prepared
target. Detect by structure, **never by name alone**.
- **On systemd**, critical means any of:
  - the user manager's `init.scope` (the manager and `(sd-pam)`);
  - `user@<uid>.service/session.slice/*`;
  - the user's graphical `session-<id>.scope`, from logind
    (`/run/systemd/sessions/<id>` with `TYPE=wayland` or `x11`; this
    holds `startplasma-wayland`);
  - in `background.slice`, the polkit agent's service
    (`plasma-polkit-agent.service`) and the other `plasma-*` services;
  - the session bus daemon.
- **Without systemd,** or with no `session.slice`:
  - the processes holding the server end of `$WAYLAND_DISPLAY`, the X11
    display socket and the session bus socket (`SO_PEERCRED`);
  - the session leader and its windowing ancestors.

  Where nothing can be detected, say so in the plan's section 9 and in
  `AUDIT.md`.
- **Ordinary apps** (`app.slice`) are never critical.
- **The strong confirmation** says plainly that the desktop session
  will end or break, and that unsaved work in every app may be lost.
  Cancel is the default, and the destructive button names the action
  ("End Process" or "Ask to Quit").

**Show Command Line (choice 6):**
- A small dialog with the text from `readCommandLine()`: bounded,
  sanitized, elided past 512 characters, selectable.
- Read fresh when asked, and gone when the dialog closes. Never cached,
  logged or put in a tooltip.
- Disabled, with a tooltip, when the command line can't be read or the
  process is a zombie.

**Other rules:**
- **The task manager's own process** (`pid == getpid()`):
  - Ask to Quit closes it normally.
  - End Process confirms, then ends it.
  - Inject the quit and the self-kill for tests.
- **Zombies and dead processes** (`Z`, `X`, `x`): Ask to Quit, End
  Process and Delete are disabled, with a tooltip saying only the parent
  can clear them.
- **After an action,** refresh with `CpuUpdate::Keep`, so the CPU column
  doesn't reset (#74).

## Traps

- **Wrong process = P1:**
  - PID reuse;
  - an `exec` after preparation, including into a setuid program;
  - a thread ID;
  - an owner or uid change;
  - a process that left the list;
  - the task manager in the wrong place.

  Each must be skipped, and covered by a test.
- **Critical detection must not miss the session leader or the polkit
  agent** (#148), and must never flag an ordinary `app.slice` app.
- **Privacy:**
  - Command lines are never logged, printed, stored after the dialog,
    or put in fixtures except made-up ones.
  - `environ` is never read.
  - Screenshots come only from the mockup.
- **No idle work.** Nothing new runs until the user opens the menu,
  presses Delete or confirms.
- **Don't change** the Applications page's actions, End Task or Close
  Application, or any other page.
- **Tests change on purpose, never loosened.**

## Tests

**Fixtures, through `EndTaskSource` and the `/proc` root seam:**
- **Identity:**
  - PID reuse;
  - an `exec` with the same PID and start time (executable change, and
    `comm` change for unreadable executables);
  - a setuid `exec` (saved uid change);
  - a thread ID;
  - `pid ≤ 1`;
  - an owner change;
  - a vanished process (quiet);
  - `EPERM` on the signal (message).
- **Locked processes:** an unreadable executable with a matching `comm`
  and command-line fingerprint passes. A changed fingerprint fails.
- **Critical detection:**
  - each systemd case (`init.scope`, `session.slice`, the graphical
    `session-<id>.scope` from a logind file, `plasma-polkit-agent.service`
    and another `plasma-*` background service, the session bus);
  - an `app.slice` app is not critical;
  - without systemd, a fixture socket-peer source and the session
    leader;
  - nothing detectable.
- **Confirmations:**
  - ordinary Ask to Quit has none;
  - critical Ask to Quit and End Process get the strong text;
  - Cancel is the default.
- **#82:**
  - the menu or confirmation pinned through sorting, filtering,
    updates, process exit and selection change;
  - one action at a time.
- **Keys:**
  - Delete on the table opens the confirmation;
  - Delete in the filter edits text;
  - Shift+F10 and the Menu key.
- **Zombies and dead:** actions and Delete disabled, with the tooltips.
- **Own process:** Ask to Quit reaches the injected quit, and End
  Process reaches the injected self-kill.
- **Show Command Line:**
  - the dialog shows sanitized, elided text;
  - it's disabled when unreadable;
  - nothing is cached after closing (counted reads).

**Real signals, only on test-owned processes:**
- **`QProcess` children of the test:**
  - `SIGTERM` reaches one that handles it and exits;
  - `SIGKILL` reaches another;
  - a sibling keeps running.
- **A test-owned child made non-dumpable** (`prctl(PR_SET_DUMPABLE,
  0)`), so its executable can't be read: it's ended through the
  fingerprint path.
- **PID reuse in a test-owned PID namespace,** if feasible, as app
  control step 2 did.
- **Never** `systemd-run`, never the user's systemd manager, and never a
  real process.

**Mutation:** show these failing, then restore and byte-compare:
- drop the saved-uid check, and the setuid `exec` case fails;
- drop `background.slice` from critical detection, and the polkit-agent
  case fails;
- remove the fingerprint check for unreadable executables, and the
  changed-fingerprint case fails.

## Measure

Paired Release runs against `c67e406`, recorded in `docs/PERFORMANCE.md`:
- right-click menu open, and Delete to the confirmation;
- preparation time for an ordinary, a locked and a critical process;
- Show Command Line open;
- Processes idle unchanged, with nothing running until the user acts.

## Check

- Release `-Wall -Wextra` with no warnings, and
  `ctest --test-dir build/release` passes.
- `ctest --test-dir build/asan` passes with leak checking on.
- The no-libudev build and its tests.
- **Screenshots** from `ptm-processes-mockup` only, with made-up
  processes and command lines:
  - the right-click menu;
  - an ordinary End Process confirmation;
  - the strong critical confirmation;
  - the Show Command Line dialog.

  Breeze Light, Breeze Dark and `--theme current`, at 100% and 150%.
- **Native KWin**, if the user approves the commands, with test-owned
  processes only: right-click, Ask to Quit and End Process on a
  test-owned child.
- **Live, read-only:**
  - report which of the user's processes the critical detection marks,
    **by count and category only** (for example "session.slice: 9,
    session scope: 2, background services: 6, manager: 2, session bus:
    1");
  - check that an ordinary app isn't marked;
  - **send nothing, and print no names or command lines.**

## Claims

Take `ui` (`aboutwindow.*`, `procpage.*`), `control` (`appcontrol.*`),
`data` (`procdata.*`, only what the identity and critical detection
need), `tests` and `shared` (`tools/`). Ask before touching
`systemdata.*`. Clear the claims when you hand back.

## Your sandbox

- Open the Codex chat on the project folder. **Never enable network
  access in the sandbox.**
- **Never signal or kill the user's real processes.** Signalling
  processes your tests started is fine. Never use `pkill`, `killall` or
  name matching. Never run Ask to Quit or End Process against a real
  process.
- **Never print, log or store command lines or environments** of real
  processes.
- Nested KWin needs commands the user approves.
- GUI test instances run with a private D-Bus session and throwaway
  config.
- If something can't run, write "not measured: sandbox" with the exact
  commands for the user. Never present unmeasured work as done.
- Check `pgrep -af "platinum-task-manager|ptm-"` before you finish.

## Hand back

- Update:
  - `CHANGELOG.md`, with an entry.
  - `PLAN.md` status, with the Claims cleared.
  - `docs/PERFORMANCE.md`.
  - `AUDIT.md`, with the action parts of #148, #149, #153 and #154
    marked built, so #148–#156 can close once this step is verified.
- List the screenshot paths.
- Don't commit, push or install unless the user asks. Stop after
  step 3.
