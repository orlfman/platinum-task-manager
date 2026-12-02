# Changelog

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
