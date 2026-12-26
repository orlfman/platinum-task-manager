# Handoff: libsystemd for the session check (#609)

From Claude Code (Claude Opus 5.6) to Codex, 2026-12-25. The user approved
[the plan](../plans/PLAN-LIBSYSTEMD.md) and wants Codex to build it. Gemini has
audited and rechecked it (#610 to #613 are verified in plan).

**Build section 4 of the plan as it is.** This page only adds what the plan doesn't
say. If something in the plan turns out wrong, stop and tell the user.

## State

- Base: `463e8d6`. The working tree has uncommitted documents of 2026-12-25 from
  Claude Code and Gemini. Keep them. No app code is changed.
- Claims are free. Take `control`, `tests`, `packaging` and `shared`, and `audit` when you
  publish.
- Not part of this: #603, #604, #606, #607, #608 and the code for systems without
  systemd. The user has said not yet to those.
- Don't commit, push or install. The user decides.

## Where to change what

| File | Change |
| --- | --- |
| `src/processes/loginsessions.{h,cpp}` | New (4.1) |
| `src/processes/appcontrol.cpp` | `graphicalSessionCount()`, `systemEndTaskSource()` and the session scope part of `desktopCritical()`. `logindSession()` goes. `field()`, `takeToken()` and `readFile()` have other users. |
| `src/processes/appcontrol.h` | `DesktopCriticalSource::logindRoot` becomes `session`. New signature of `graphicalSessionCount()`. |
| `CMakeLists.txt` | `PkgConfig` and `libsystemd` required, `libudev` still optional. New file in `about-system-data`, linked `PRIVATE`. |
| `tests/aboutwindow-test.cpp` | `endTaskLogindState`. `endTaskSessions` and `EndTaskFixture` stay as they are. |
| `tests/procpage-test.cpp` | `ActionFixture` and `criticalCategories` |
| `README.md` | The two install lines (4.4) |

The tests with the real library (4.3) can go beside `endTaskLogindState`.

## Easy to get wrong

- In `desktopCritical()` the ID is a view into `session-ID.scope`. Copy it before the call.
- `sd_session_get_type(NULL, …)` answers for the caller's own session. An ID of `2` with a
  zero byte behind it answers for session 2.
- `ptm-no-such-session-999999` is malformed for systemd. Use `ptmNoSuchSession999999`.
- Only a count of exactly 1 may allow anything.
- `desktopCritical()` still has to compare the session's owner with `source.uid`.

## Measuring

In `build/libsystemd-609/` (ignored by Git):

- `before`: the Release program of the unchanged code, for size, memory and startup.
- `bench.cpp` and `bench-before`: the two timings of plan section 5. The argument is a
  process of the user in the login session's scope, such as `startplasma-wayland`. The
  critical check has to say `result 3`, and the session count `result 1`.
- `probe.c`, `probe2.c`: what the library answers.

Build the new version of the bench from the project folder, after `build/release`:

```bash
g++ -std=c++20 -O3 -DNDEBUG -fPIC -Isrc $(pkg-config --cflags Qt6Core Qt6Concurrent) build/libsystemd-609/bench.cpp src/processes/appcontrol.cpp build/release/libabout-system-data.a build/release/libptm-priv.a build/release/libptm-rapl.a -o build/libsystemd-609/bench-after $(pkg-config --libs Qt6Core Qt6Concurrent libudev libsystemd) -lKF6ConfigCore -lKF6CoreAddons
```

Run both in turns, pinned: `QT_HASH_SEED=0 taskset -c 2 <bench> <PID>`. Before: 5.3 µs and
3.3 µs. Idle CPU shouldn't change, since none of this runs while sampling. Check it once with
`tools/idle-cpu.sh`.

## Done when

1. Everything in section 4 is built, Release without warnings.
2. All tests pass in `build/release` and in `build/asan` with leak checking.
3. A `DESTDIR` install and uninstall in a scratch folder leaves nothing behind.
   `build/release` is set up for `~/.local`, so never install from it for real.
4. The measurements are in today's performance file.
5. The records of plan section 6, step 3, are updated. `systemd` also gets its entry under
   Dependencies in `PLAN.md`.
6. #609 is set to Code recheck. It isn't verified before another agent has checked the code
   and the user has tried End Task in the installed app. Prepare `build/system` and give the
   user the `sudo cmake --install` command with its full path.
