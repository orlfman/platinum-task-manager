# Changelog

## 2026-12-02, Claude Code (Claude Opus 5.5) — leftover test instance blocked launches

- User report: the app didn't open. Cause: my first idle-measurement run
  failed partway and left an offscreen `platinum-task-manager` (scratch
  build) running for about 6 minutes under the session's real D-Bus name, so
  every launch handed off to that invisible window and exited. Killed it;
  the name is free. Not an app bug.
- `docs/PERFORMANCE.md`: cleanup rule for test instances.

## 2026-12-02, Claude Code (Claude Opus 5.5) — resize cost measured and cut (#2)

- Added `tools/resize-bench.cpp` (CMake option `PTM_BENCHMARKS`, off by
  default): GUI-thread CPU per resize step, paint events per widget, one case
  at a time for perf.
- Measured `a5ff2fa`, `cc976bf` and the fix offscreen and on nested-KWin
  Wayland (table in `docs/PERFORMANCE.md`). `cc976bf` doubled the cost of a
  width change: 1283 µs vs 679 µs per step on Wayland.
- `aboutwindow.cpp`/`.h`: Application column sized in the viewport's Resize
  event (`fitColumns()`), header signals blocked for that call, so the table
  and header paint once per step; the window-handle event filter no longer
  reacts to Resize, removing a redundant `updateLayout()` per step. Result on
  Wayland: horizontal 671 µs, vertical 633 µs per step.
- Idle CPU and memory measured for all three builds: unchanged (about 3% CPU,
  10,964 KiB private). The 3% is now next work.
- Checks: Release `-Wall -Wextra` no warnings; ctest 2/2 Release and
  ASan/UBSan (with Codex's new assertions). Reinstalled to `~/.local`.
- `docs/PERFORMANCE.md` gains a "How to measure" section (perf needs
  `--user-callchains` here; unique `WAYLAND_DISPLAY` per instance for side by
  side runs; nested KWin command).
- Not verified: dragging on the user's desktop.
- Uncommitted, together with Codex's audit tests and notes.

## 2026-12-02, Claude Code (Claude Opus 5.5) — performance as the primary goal

- User request: a high-performance, well-optimized task manager is the
  primary goal; state it in `AGENTS.md`.
- `AGENTS.md`: intro and Goals lead with the primary goal (stability,
  correctness, accuracy, performance, latency, CPU and memory); never trade
  correctness for speed, performance beats features and polish, idle cost
  counts. Performance rules: every code change gets before/after numbers
  (layout and event handling included), "unmeasured is not done",
  regressions need the user's OK, cheap per-event work. Audits must check
  performance; a change without numbers is a P2. Checks list gains the
  performance item.
- `AUDIT.md` #2 (P2, open): my resize fix `cc976bf` shipped without
  numbers. `PLAN.md` next work updated.
- Edited `shared` files without a separate claim row (no other agent active,
  user asked directly). No code changed. Codex's uncommitted test and audit
  changes from its resize audit are still in the working tree, untouched.

## 2026-12-02, Codex (GPT-6) — window resize audit

- Audited `cc976bf`. Expanded `tests/aboutwindow-test.cpp` to check that the
  Memory and Share of RAM columns hold their widths, the system label reflows
  as the window widens and narrows, and reducing the font frees the old width
  floor while preserving the current window width.
- Native Wayland border and grip drags passed in nested KWin at 100% and
  150% scale. Release and ASan/UBSan passed 2/2 each. The sanitizer launch and
  desktop entry validation passed.
- Test and audit changes are uncommitted. On-screen review by the user is pending.

## 2026-12-02, Claude Code (Claude Opus 5.5) — window resizes sideways

- User report (screen recording `~/Videos/Screencasts/Screencast_20261202_115713.webm`):
  the window only grew vertically.
- Cause: `AboutWindow::updateLayout()` called `setFixedWidth()`. Now
  `setMinimumWidth()`: the computed width is a floor, the window can be made
  wider, and the stretching Application column takes the extra room (Memory
  and Share of RAM stay fixed). Elided banner, system and swap text re-layout
  on resize as before. The window still opens at its natural width
  (`resize(minimumWidth(), 330)`); without that it opened at Qt's default
  640 px.
- New test `resizesHorizontally`: max width unlimited, opens at the floor,
  +300 px goes to the Application column, can't shrink below the floor.
- Checks: Release `-Wall -Wextra` no warnings; ctest 2/2 Release and
  ASan/UBSan. Reinstalled to `~/.local`.
- Not verified: resizing on the real desktop.

## 2026-12-02, Claude Code (Claude Opus 5.5) — install step and user install

- Why: launching gave "Could not register app ID: App info not found" from the
  desktop portal, because no launcher with the new app ID was installed.
- `CMakeLists.txt`: GNUInstallDirs install rules for the executable
  (`bin`), task plugin (`lib/platinum-task-manager`) and launcher
  (`share/applications/io.github.orlfman.PlatinumTaskManager.desktop`,
  generated with `Exec=` = installed path, spec-quoted when needed);
  `uninstall` target via new `cmake/uninstall.cmake` (removes manifest files
  and our empty plugin folder only).
- `aboutwindow.cpp`: plugin is loaded from `<bindir>/<PTM_PLUGIN_RELDIR>` when
  present, else next to the executable (build tree, tests).
- Launcher category `System;Monitor;`.
- Checks: Release build with `-Wall -Wextra` no warnings; ctest 2/2 in Release
  and ASan/UBSan; DESTDIR install + uninstall left only empty generic folders
  and kept an unrelated file; second uninstall harmless; odd prefix
  (`/tmp/My Apps/$x%y`) gives a valid quoted `Exec=`; `desktop-file-validate`
  clean. Installed with `cmake --install build/release` (prefix `~/.local`,
  user OK'd); launching it then printed no portal warning.
- Found and fixed during testing: uninstall reported removing the empty
  plugin folder but `file(REMOVE)` doesn't delete folders; now
  `REMOVE_RECURSE` after the emptiness check.
- Not verified: End Task from the installed copy (the plugin path from the
  install layout was checked by file layout and the embedded relative path,
  not by selecting an app); the menu entry seen in Kicker.

## 2026-12-02, Claude Code (Claude Opus 5.5) — move out of the theme, rename, first commit

- Copied from macos9-theme `apps/about-this-computer/` (by the user), then
  moved to `~/Files/Archive/projects/platinum-task-manager/platinum-tm`.
- Renamed every outside name so it can coexist with the theme's copy: app ID,
  desktop file and Wayland app_id `io.github.orlfman.PlatinumTaskManager`, the
  same D-Bus service and interface with object path
  `/io/github/orlfman/PlatinumTaskManager`, executable `platinum-task-manager`,
  plugin `libplatinum-task-manager-tasks.so` with interface ID
  `io.github.orlfman.PlatinumTaskManager.WindowTasks/1`, window title and
  screenshot prefix "Platinum Task Manager". The app skips its own new ID in
  End Task. Help → GitHub Repository now opens this repo.
- Rewrote `AGENTS.md` for this project (goals, performance and accuracy
  rules); added `README.md`, `PLAN.md`, `AUDIT.md`, `.gitignore`.
- Checks: Release build with `-Wall -Wextra`, no warnings; ctest 2/2 passed;
  `desktop-file-validate` clean; this app and the installed theme
  `platinum-about` ran at the same time (offscreen) and each held its own
  D-Bus name. ASan/UBSan Debug build: ctest 2/2 passed, a 6 s offscreen
  launch reported no errors.
- Not verified: the renamed window on screen.
- Internal C++ names (`About`, `AboutWindow`, `about-system-data`) left as
  they are.
