# Hand-off: screenshots with the window decoration

Written 2026-12-09 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request. Build `docs/PLAN-SCREENSHOT-DECORATION.md` (decision 30)
in one step, then stop and hand back to the user. If something can't
work as written, stop and ask.

Take Screenshot today saves `grab()` of the window contents. This step
adds the title bar, border and shadow through KWin's
`org.kde.KWin.ScreenShot2` service, falling back to today's grab on
other desktops or on any failure.

**Privacy is the first requirement.** Only this app's own window may
ever be saved. Pixels from another window must never be read into this
process. **No test, check or tool may call the real KWin `Capture*`
methods**, because that would capture the user's live desktop.

## Read first

1. `AGENTS.md`:
   - **Performance rules** (no idle work, the Startup rule);
   - **Reference projects** and licensing (KWin and Spectacle are fine
     to study; adapt nothing GPL-2.0-only);
   - **Layout**, **Checks**, **Legal**.
2. `docs/PLAN-SCREENSHOT-DECORATION.md`, all of it. It's short and
   every section is this step.
3. `AUDIT.md` #161–#167 with Gemini's KWin 6.8.4 and Spectacle 6.8.4
   citations, my review and the revision entry, plus #145.
4. Code at `9ea62f4`:
   - `aboutwindow.cpp`:
     - `takeScreenshot()` (about `:1712`);
     - the Settings menu's Take Screenshot action, which calls
       `closeOverlay()` then `QTimer::singleShot(0, …)` (about
       `:1614–1622`);
     - `~AboutWindow()`.
   - `tests/aboutwindow-test.cpp`: `screenshotSaves()` (about `:5261`),
     with its temporary Pictures folder and disk-error cases.
   - `io.github.orlfman.PlatinumTaskManager.desktop.in` and
     `CMakeLists.txt`, for how `Exec=` gets its absolute path and which
     targets compile `aboutwindow.cpp` and link `Qt6::DBus`.

## What to build

Follow plan sections 3 to 8. In short:
- **A capture unit** (`screenshot.{h,cpp}`), linked with `Qt6::DBus`
  into every target that compiles it.
  - Its test seam covers the bus connection, the service and object
    names, the clock, and the expected PID and desktop ID.
  - Update `AGENTS.md`'s Layout.
- **Trigger order:**
  1. Ignore the request if a capture is already in flight
     (single-flight).
  2. Close the Settings menu and floating rail synchronously, then take
     the fallback `grab()` in the same action so it shows the uncovered
     page.
  3. Wait for the post-close frame to be committed, with a bounded
     wait (#165).
  4. Check `isActiveWindow()`, then call `CaptureActiveWindow`
     asynchronously with `include-decoration`, `include-shadow`,
     `native-resolution` true and `include-cursor` false. Use
     `QDBusMessage` and `asyncCall` only: no `QDBusInterface`, and
     nothing synchronous on the GUI thread.
- **Identity before pixels (#161):**
  - On the reply, call `getWindowInfo(windowId)` off the GUI thread,
    bounded.
  - Require our PID, our desktop file (`io.github.orlfman.PlatinumTaskManager`),
    `hasTransientParent` present and false, a normal type, our caption,
    and plausible pixel sizes at the reply's scale.
  - On anything else, **close the pipe without reading** and save the
    fallback image.
- **Safe reading (#162):**
  - `pipe2(O_CLOEXEC)` with RAII on both ends, and the write end closed
    right after the call is queued;
  - a non-blocking `poll()` read with a total deadline in short slices,
    cancelled by `~AboutWindow()`;
  - validate type, size, overflow cap, format allow-list, stride, scale
    and the exact byte count before saving;
  - free rejected images at once, and never log peer metadata.
- **Fallback (plan section 6):**
  - silent, with the same saved-file message;
  - disk-save failures keep today's warning;
  - Take Screenshot works on every page (#145).
- **The desktop file:** add
  `X-KDE-DBUS-Restricted-Interfaces=org.kde.KWin.ScreenShot2`, for
  Plasma 6.7 and earlier. It must still pass `desktop-file-validate`.
- **No idle work:** no D-Bus at startup, on a timer, or before a
  screenshot.

## Traps

- **Never call the real KWin `Capture*` methods,** in tests, checks or
  by hand.
  - KWin capture is off under `offscreen` unless the test seam is set.
  - Every screenshot test, including the existing `screenshotSaves()`,
    runs with an isolated `DBUS_SESSION_BUS_ADDRESS`.
  - Verify this before running CTest in the user's session.
- **Don't copy Spectacle's blocking reads** (no timeout, no short-read
  check) or its synchronous GUI-thread D-Bus calls.
- **Don't leak file descriptors or hang shutdown.** Test window
  destruction mid-capture under leak-checked ASan/UBSan.
- **Don't change** the saved file's location, name or message, or the
  disk-error warnings.
- **Tests change on purpose, never loosened.**

## Tests

Plan section 8, at least:
- **A fake service** on a private `dbus-daemon`, torn down by RAII,
  serving both `org.kde.KWin.ScreenShot2` and `org.kde.KWin /KWin
  getWindowInfo`.
- **Success:** decoration and shadow, the right size and scale, saved.
- **No KDE:** zero D-Bus calls.
- **No service.**
- **Each error:** `NoAuthorized`, `NoActiveWindow`, `Cancelled`,
  `FileDescriptor`, `AccessDenied`, `ServiceUnknown`.
- **Timeouts:** the reply, and a stalled pipe.
- **Malformed replies:** type, size, stride, scale and format, and a
  short read.
- **The identity rejection matrix:** another PID, our PID as a
  transient dialog, a non-normal type, the wrong desktop file or
  caption, an empty or partial reply. Each saves **zero** bytes from the
  fake service and closes the pipe unread.
- **Re-entry:** a second trigger while one is in flight.
- **Lifetime:** the window destroyed mid-capture, under leak-checked
  ASan/UBSan.
- **File descriptors:** no leaks in `/proc/self/fd` across success,
  failure and rejection.
- **Idle:** zero D-Bus calls at startup and idle.
- **Existing cases:** `screenshotSaves()`'s disk-error and every-page
  cases unchanged and passing.
- **The desktop file** contains the key and validates.

**Mutation:** show these failing, then restore and byte-compare:
- remove the `getWindowInfo` check, and the other-PID case fails;
- read the pipe before verifying, and the rejection case reads bytes;
- remove the read deadline, and the stalled-pipe case hits the test
  timeout.

## Measure (plan section 9)

Paired Release runs against `9ea62f4`, recorded in `docs/PERFORMANCE.md`:
- startup (first paint, launch CPU), with zero ScreenShot2 calls;
- idle CPU, RSS and PSS, unchanged;
- time from Take Screenshot to the saved file, its GUI-thread CPU, and
  peak and after-save RSS, with the fake KWin path and with the
  fallback.

Real KWin timing is the user's job (below).

## Check

- Release `-Wall -Wextra` with no warnings, and
  `ctest --test-dir build/release` passes.
- `ctest --test-dir build/asan` passes with leak checking on.
- The no-libudev build and its tests.
- `desktop-file-validate` on the generated desktop file.
- **No live capture.** Write the exact steps for the user to try it on
  their own desktop after install:
  1. Take Screenshot on two pages, one with the rail floating.
  2. Open the saved files, and check the decoration and shadow are
     there and the content is right.

## Claims

Take `ui` (`aboutwindow.*`), the new `screenshot.*`, `tests` and
`shared` (`CMakeLists.txt`, the desktop file, `AGENTS.md` Layout).
Clear the claims when you hand back.

## Your sandbox

- Open the Codex chat on the project folder. **Never enable network
  access in the sandbox.**
- **Never call any `Capture*` method on the user's real KWin,** and
  never screenshot the user's desktop. Read-only introspection of the
  service is fine.
- Never signal or kill the user's real processes.
- Nested KWin needs commands the user approves. Even there, use the
  fake service, not the nested KWin's real one, unless the user
  approves a capture of the test window only.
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
  - `AUDIT.md`, with #161–#167 marked built in the working tree.
- Give the user's try-it steps.
- Don't commit, push or install unless the user asks.
