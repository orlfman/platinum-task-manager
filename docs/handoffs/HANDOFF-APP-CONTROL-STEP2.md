# Hand-off: app control step 2, End Task for every app

Written 2026-12-07 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request. Build **step 2 only** of `docs/PLAN-APP-CONTROL.md`
(sections 4 and 6, and the End Task half of section 7), then stop and
hand back to the user. If something can't work as written, stop and
ask.

Step 1 (`f8a7aab`) made each Applications row count exactly its own
processes, and it's installed. Step 2 makes **End Task** work on every
app row, with or without a window, using those processes as the
targets. **Close Application doesn't change in this step.** It stays
window-based until step 3.

Signalling the wrong process is a P1. This step is mostly about
identity, so read section 4 of the plan twice.

## Read first

1. `AGENTS.md`: **Accuracy rules** (you'll update the process-control
   rule), **Performance rules**, **Checks**.
2. `docs/PLAN-APP-CONTROL.md`, all of it. Sections **4**, **6**, **7**
   and **9** are this step.
3. `AUDIT.md`:
   - #128–#134, with the review and revision entries after them;
   - #135 and the step 1 entries;
   - #82 (the popup row tracking and the End Task confirmation).
4. Code at `f8a7aab`:
   - `appcontrol.{h,cpp}`:
     - `Target`, `Target::matches()` (`:45–77`);
     - `graphicalDisplay()` (`:80`);
     - `prepareEndTask()` (`:97`), with its window-PID anchor and the
       confirmed-scope expansion;
     - `endTask()` (`:152`).
   - `aboutwindow.cpp`:
     - `selectedApplication()` (`:1690`): the empty-ID, own-ID and
       fixture-root exclusions;
     - `applicationWindows()` (`:1705`);
     - `updateApplicationActions()` (`:1722`), which enables both items
       from the window model;
     - `endSelectedApplication()` (`:1782`), which builds the session's
       display key;
     - `confirmEndTask()` (`:1817`);
     - the Delete handler (`:973`).
   - `systemdata.cpp`: how rows fill `pids`, `scopes` and
     `controlExecutables` after step 1.
   - `tests/aboutwindow-test.cpp`:
     - `endTaskKeepsVerifiedProcessIdentity` (`:3996`);
     - the disabled-item assertions at `:1719`, `:2534–2535`,
       `:2979–2980` and `:3105–3113`.

## What to build

**Targets (plan 4).**

Replace the window anchor. The targets are the selected row's own
verified processes. A process is a target only if all of these hold,
checked on the worker at preparation and again through its pidfd right
before the signal:
- **Row:** it's in the row's `pids`, and it isn't PID 1 or a kernel
  thread.
- **Owner:** it's owned by the current user.
- **Membership:** it's backed by its unit (`scopes`, re-checked against
  `/proc/<pid>/cgroup`) or, for unscoped processes, by
  `controlExecutables`. The executable read at preparation must still
  match at signal time.
- **The task manager's own process** is a target only from its own row
  (below).

The old "confirmed scopes" expansion, which accepted only executables
seen on a window anchor, goes away. Step 1 now moves another app's
processes out of the unit, so every process the row counts in its own
unit belongs to it.

**Session (plan 4, #129).**
- Read **both** `WAYLAND_DISPLAY` (resolved against `XDG_RUNTIME_DIR` as
  `graphicalDisplay()` does now) and `DISPLAY`. If either is present
  and differs from this session's value, the process is not a target.
  Pass both of this session's values into preparation. The current code
  passes only one key.
- If neither is present (Electron wipes its environment block; some
  background processes have none), the process is a target only when
  the user has **exactly one graphical session**:
  - Ask logind on demand, during preparation only. Use `sd-login`
    (`sd_uid_get_sessions` plus `sd_session_get_type`) if you add
    `libsystemd` as an **optional** dependency, the way `libudev` is.
    Otherwise parse `/run/systemd/users/<uid>` and
    `/run/systemd/sessions/<id>`.
  - Count `wayland` and `x11` sessions. Treat "can't tell" (no logind,
    a non-systemd system, a read failure) as more than one: fail closed.
  - With more than one, skip the process and report it.
- This also fixes the existing skip of Electron helpers. Today only
  window anchors are excused an empty display.

**End Task (plan 6).**
- **Enabled** on every app row except the System row (empty ID), and
  except while an End Task is running (`m_endingTask`). Enabling must
  not need the window model. Close Application still does, so
  `m_tasks` stays for Close in this step. Don't create it just to
  enable End Task.
- **Delete** and the right-click menu open the same confirmation, with
  Cancel as the default (#82). The right-click menu on the System row
  still shows both items greyed out (decision 24).
- **After confirmation:** `SIGKILL` through the prepared pidfds,
  re-checking each process.
- **Messages:** keep today's ("No running processes for %1 could be
  verified in this session.", and the partial-failure counts). Report
  skipped processes in the result if any were skipped for session or
  identity. Keep the wording plain and short.

**The task manager's own row (plan 7, End Task half).**
- **Which row:** the row whose `pids` contain `getpid()`. Drop the own-ID
  exclusion from `selectedApplication()` and keep the empty-ID one. No
  other row may ever include the task manager's PID. Assert it in
  preparation.
- **End Task on it:** the same confirmation. After the dialog closes,
  end any other verified instances in the row first, then `SIGKILL` its
  own PID. That skips `~AboutWindow()` and in-flight worker tasks, which
  is what End Task means. Say so in a comment.
- Make the self-kill injectable, so tests never kill the runner.
- **Close Application on the own row** is step 3. Leave it as it is now.

**Test seams (plan 9, #133).**
- `appcontrol` gets an injectable source for:
  - the `/proc` root;
  - the uid;
  - logind's graphical session count;
  - pidfd open and send-signal.

  Production uses the real ones.
- `selectedApplication()` gets a test seam for fixture roots, so
  offscreen fixture tests can enable End Task and drive Delete through
  the injected source. The seam must never let a fixture test reach the
  real signal path.

**`AGENTS.md`.** Update the Accuracy rules' process-control bullet to
the new rule:
- targets are the row's own verified processes, by unit or executable;
- the session rule;
- the own-row rule;
- the pidfd re-check.

## Traps

- **Wrong process = P1:**
  - another user's process in the unit;
  - a process from another graphical session;
  - PID reuse or an executable swap between preparation and signal;
  - a process that moved rows between sampling and preparation;
  - the task manager in a row that isn't its own.

  Each must be skipped, and covered by a test.
- **Don't change Close Application** behaviour, the window model's role
  in it, step 1's attribution, or the menu's row tracking (#82).
- **No idle work.** Nothing new runs until the user opens the menu,
  presses Delete or confirms. The logind lookup happens only during
  preparation.
- **Tests change on purpose, never loosened.** The disabled-item
  assertions listed above, and the `unassociated` process in
  `endTaskKeepsVerifiedProcessIdentity`, encode the old window rule.
  Change each to the new rule, with the reason in the CHANGELOG and
  AUDIT. For example, a verified row process with no window is now a
  target, while the other-session one still isn't.

## Tests (plan 9, targets and own row)

**Fixture, through the injected source:**
- **Enabling:** the System row has End Task disabled. Every other row
  has it enabled, with and without windows, including the own row.
- **Targets:**
  - A scoped app, an unscoped `controlExecutables` app, a Steam-shaped
    service row and a split app (Antigravity-shaped, scope plus
    service): every row process is a target.
  - Another user's process in the unit is skipped.
  - A process naming another display is skipped: `WAYLAND_DISPLAY` that
    differs, `DISPLAY` that differs, and `DISPLAY` set while this
    session is Wayland-only (and the reverse).
  - A process with no display variable passes with one graphical
    session. It's skipped with two, and with "can't tell".
  - A process whose cgroup no longer matches its row's scope, and an
    executable swap after preparation, are skipped at signal time.
- **Own row:** the own PID is targeted only from the own row. End Task
  signals the other instances first, then reaches the injected
  self-kill. No other row's targets include it.
- **Delete** on a windowless row opens the confirmation. Cancel sends
  nothing.

**Real signals, only on test-owned processes:**
- Spawn `QProcess` children, as `endTaskKeepsVerifiedProcessIdentity`
  does. Give scoped children the test's own cgroup from
  `/proc/self/cgroup`.
- Keep a sibling child on a non-matching scope, and one with another
  display, that must keep running.
- Prove that `SIGKILL` reaches the verified children, and that PID reuse
  after preparation isn't signalled.
- Never use `systemd-run` or anything else that talks to the user's
  systemd manager. Never signal the user's real processes.

**Mutation:** show these failing, then restore and byte-compare:
- with the session rule loosened (empty display always accepted), the
  two-session case fails;
- with the own-PID guard removed, the "no other row includes the task
  manager" case fails;
- with the pidfd re-check removed, the swap case fails.

## Measure (plan 8)

Paired Release runs against `f8a7aab`, with host load, affinity, theme
and scale matched. Log the commands and numbers in
`docs/PERFORMANCE.md`:
- Applications idle: process, GUI and worker CPU, switches, RSS and PSS.
  Expected unchanged.
- Right-click menu open and Delete-to-confirmation latency.
- Preparation wall and CPU for a Steam-sized row (about 17–30
  processes), a split app, and the logind lookup on its own.

Report any regression with numbers and a reason. It needs the user's OK.

## Check

- Release `-Wall -Wextra` with no warnings, and
  `ctest --test-dir build/release` passes.
- `ctest --test-dir build/asan` passes with leak checking on.
- Also build without `libsystemd` if you make it optional, and run the
  tests. The fallback must fail closed.
- Native KWin, if the user approves the commands: a test-owned
  windowless app in the nested session, then right-click, End Task,
  confirm, and it's gone. Its sibling stays.
- **Live, read-only on this desktop:** for Steam, Antigravity, ChatGPT,
  Firefox and the own row, print how many processes would be targets
  and how many would be skipped, and why. Run preparation only and
  **send nothing**. Print names and counts only, never environment
  blocks.

## Claims

Take `ui` (`aboutwindow.*`), `control` (`appcontrol.*`) and `tests`,
plus `shared` (`CMakeLists.txt`, `AGENTS.md`) as needed. Leave `data`
(`systemdata.*`) alone unless a target needs a field the row doesn't
carry. If so, ask first. Clear the claims when you hand back.

## Your sandbox

- Open the Codex chat on the project folder. **Never enable network
  access in the sandbox.**
- **Never signal or kill the user's real processes.** Signalling
  processes that the tests or `tools/idle-cpu.sh` started themselves is
  fine. Never use `pkill`, `killall` or name matching.
- Codex runs inside the ChatGPT app. Its processes are among the live
  rows you'll inspect. Inspect them read-only, like everything else.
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
  - `AUDIT.md`, with the process-control parts of #128, #129, #133 and
    #134 marked built in the working tree.
  - `AGENTS.md`, with the new Accuracy rule.
- Don't commit, push or install unless the user asks. Stop after
  step 2.
