# Changelog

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
