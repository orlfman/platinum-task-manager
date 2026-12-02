# Platinum Task Manager: plan

## Status

**Window resizes sideways, 2026-12-02 (Claude Code, Claude Opus 5.5).**
Minimum width instead of a fixed width; new test passes. Installed copy
updated and committed. Waiting on the user: a look on screen.

**Install step added and installed for the user, 2026-12-02 (Claude Code, Claude Opus 5.5).**
`cmake --install` puts the app in `~/.local` with its menu entry; the
`uninstall` target removes it. The portal warning is gone. Waiting on the
user: nothing (committed and pushed).

**Moved out of the theme and renamed, 2026-12-02 (Claude Code, Claude Opus 5.5).**
The app builds and both test suites pass. It runs alongside the theme's About
This Computer without sharing any name. Nobody has looked at it on screen since
the rename. No performance baseline has been recorded in this project yet.

Waiting on the user: an on-screen look at the renamed app; a license before the
repo goes public; the order of the first features below.

Next work: record the baseline in `docs/PERFORMANCE.md`, then the CPU view.

Suites: `ctest --test-dir build/release` 2/2 passed, ASan/UBSan 2/2 (2026-12-02, after the install step).

### Claims

| Area | Claimed by |
| --- | --- |
| data | nobody |
| ui | nobody |
| control | nobody |
| packaging | nobody |
| shared | nobody |

## Goals

See `AGENTS.md` → Goals. In short: CPU and GPU first, then grow into a task
manager with bars and graphs, with speed and low resource use above all.

## Order of work (draft, the user decides)

1. Performance baseline of the current app (`docs/PERFORMANCE.md`).
2. CPU: model, topology (P and E cores), total and per-core usage, frequency,
   temperature, package power.
3. GPU: model, usage, VRAM, clock, temperature, power, for amdgpu, i915, and
   xe; idle devices are never woken.
4. History graphs for CPU, GPU, and memory.
5. Process view: per-process CPU and memory, sorting, process controls.
6. Packaging (install step done 2026-12-02).

## Decisions

1. 2026-12-02: separate project, no sync with the theme's copy; both must
   install and run side by side (user).
2. 2026-12-02: name "Platinum Task Manager", folder
   `~/Files/Archive/projects/platinum-task-manager/platinum-tm` (user). App ID
   `io.github.orlfman.PlatinumTaskManager`, executable `platinum-task-manager`
   (Claude Code, following the name).
3. 2026-12-02: private GitHub repo orlfman/platinum-task-manager (user).
4. 2026-12-02: CMake install step with an `uninstall` target, installed for
   the user under `~/.local` (user OK'd). Menu category System;Monitor.
