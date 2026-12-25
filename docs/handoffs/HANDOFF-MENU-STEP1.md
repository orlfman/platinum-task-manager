# Hand-off: menu plan step 1, the right-click menu

Written 2026-12-03 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request. Build **step 1 only** of `docs/PLAN-MENU.md`, then stop
and hand back to the user. Step 2 (gear row, menu bar removal) comes
later.

The plan is decided (PLAN decision 24) and audited (`AUDIT.md` #80–#89,
written into the plan at `1064f6d`). This step adds the right-click menu
**while the menu bar stays**, so nothing is lost on the way. Don't change
anything else about how the app looks or behaves; if something can't work
as written, stop and ask.

## Read first

1. `AGENTS.md`: **Accuracy rules** (process controls: signalling the
   wrong process is a P1), **Performance rules**, **Checks**.
2. `docs/PLAN-MENU.md` sections **2** (the right-click menu, all of it),
   **5.3** (System row, Delete, wording), **6** (step 1) and **7** (cost).
3. `AUDIT.md` #80, #81, #82, #86 (the parts of #86 about Close and End
   Task), #89.
4. `aboutwindow.cpp`: `m_apps` setup (`:1004`), `createMenus()`
   (`:1171`), `selectedApplication()` (`:1299`),
   `updateApplicationActions()` (`:1331`), `closeSelectedApplication()`
   (`:1380`), `endSelectedApplication()` (`:1391`), `confirmEndTask()`
   (`:1426`); `appcontrol.cpp`; `tests/aboutwindow-test.cpp`
   `menuActions` (`:625`), `endTaskRefreshKeepsCpuValues` (`:559`),
   `endTaskKeepsVerifiedProcessIdentity` (`:1025`).

## What to build

- **Window-owned actions (#86):** Close Application and End Task become
  `QAction`s owned by the window, not by the Edit menu. The Edit menu and
  the new right-click menu both show the same two actions. Rename the
  close action to **"Close Application"** everywhere (decision 24).
  Their enable rules, End Task's worker preparation, `confirmEndTask()`
  (Cancel default, destructive confirmation) and `appcontrol.cpp`'s
  re-checks are unchanged.
- **Right-click menu on the table (#80):** a `QMenu` with Close
  Application and End Task, created on first use.
  - **Mouse:** hit-test the viewport; a row hit makes that row current and
    selected before the menu shows; empty space opens nothing.
  - **Keyboard:** handle the Menu key and Shift+F10 in the table
    yourself (Qt doesn't generate the event, at least offscreen): open on
    the selected row, scrolled into view, anchored at its `visualRect()`;
    nothing when no row is selected. Native keyboard context events take
    the same path. One popup per request.
  - **System row:** the menu opens with both items greyed out (decision 24).
- **Pinned to its row (#82):** keep a persistent index of the row the menu
  opened for. If sampling removes it, or the selection moves to another
  row, close the menu (or disable its actions) before anything can run;
  the guard holds through action dispatch. A click must never act on a
  different application than the one right-clicked.
- **Readiness (#81):** keep loading the task plugin and model on
  selection, as today. The actions may be greyed out when the menu
  appears and enable while it's open; that's expected. Don't block the
  menu on enumeration.
- **Delete:** while the table has focus, Delete runs End Task through the
  same enabled action and confirmation; ignore auto-repeat; nothing with
  no selection or on the System row.
- **README:** it says to use the Edit menu; add the right-click menu and
  Delete (plain words, AGENTS.md README rules). The Edit menu still
  exists in this step.

## Traps

- **Process safety first.** Nothing in this step may change which
  processes End Task or Close Application target or how they're checked.
  `appcontrol.cpp` doesn't change. If you find a gap, stop and log it.
- **Stale rows (#82)** are the dangerous case: test reorder, removal with
  a neighbor still present, and late task-model signals while the menu is
  open.
- **Delete must not leak:** it acts only with the table focused, not in
  dialogs, the rail, the overlay or a popup.
- **No new work while idle:** the menu is created on first use; nothing
  per sample or per paint.
- **Tests change on purpose, never loosened:** `menuActions` and anything
  that looks up "Close Selected Application" by text.

## Tests

- Mouse right-click on a row: that row selected, menu with both actions;
  on empty space: no menu; on System: both greyed out.
- Menu key and Shift+F10: menu at the selected row (scrolled into view);
  none without a selection.
- Stale row: the row is reordered, removed, or selection moves while the
  menu is open → it closes or disables, and no action reaches the wrong
  app.
- Delete with table focus runs the End Task confirmation; not from other
  widgets, not with no selection, not on System, not on auto-repeat.
- Enabled dispatch end to end needs a fake task source or a test-owned
  child (the ordinary fixtures reject process-control targets): use the
  same approach as `endTaskKeepsVerifiedProcessIdentity`.
- Edit menu and right-click menu share the same actions; the old label is
  gone.

## Measure

Release, against `1064f6d`, paired, in `docs/PERFORMANCE.md` with machine
state and commands (plan section 7):

- Startup to first paint, idle CPU and RSS/PSS with the menu never opened
  (unchanged within noise).
- Right-click to visible menu (mouse and keyboard), and to each action
  becoming enabled: first plugin load, plugin loaded with a new model,
  warm model, and a no-match case; synchronous part and asynchronous
  enumeration timed separately. Readiness needs nested KWin Wayland with
  a real test-owned window.
- RSS/PSS after first use and after closing the menu and clearing the
  selection.

## Check

- Release `-Wall -Wextra`, no warnings, `ctest --test-dir build/release`
  passes; `ctest --test-dir build/asan` with leak checking on.
- Screenshots at 100% and 150%, light, dark and `--theme current`: the
  right-click menu on an application, on System (greyed), and opened with
  the keyboard.

## Claims

Take `ui` (`aboutwindow.*`, tests) in `PLAN.md`'s Claims table; `control`
only if you must touch `appcontrol.*` (stop and ask first); `shared` for
`README.md` is not needed (any agent may edit it with the change it
documents, but keep it short). Clear your claims when you hand back.

## Your sandbox

- Open the Codex chat on the project folder. **Never enable network
  access in the sandbox.** Nested KWin needs commands the user approves.
- **Never signal or kill the user's real processes.** End Task tests act
  only on processes the test started.
- If a measurement or screenshot can't run, write "not measured: sandbox"
  with the exact commands for the user. Never present unmeasured work as
  done.
- Check `pgrep -af "platinum-task-manager|ptm-"` before you finish.

## Hand back

- `CHANGELOG.md` entry, `PLAN.md` status, Claims cleared,
  `docs/PERFORMANCE.md` and `AUDIT.md` (#80–#82 and the Close/End part of
  #86) updated, screenshot paths listed.
- Any regression with numbers and a reason; it needs the user's OK.
- Don't commit, push or install unless the user asks. Stop after step 1.
