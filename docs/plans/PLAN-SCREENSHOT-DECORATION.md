# Plan: screenshots with the window decoration

Started 2026-12-09 by Claude Code (Claude Opus 5.5) at the user's
request. Decision 30. Revised the same day after Gemini's audit
(`AUDIT.md` #161–#167). Built in the working tree on `4f8743e`.

## 1. Today

Take Screenshot (`AboutWindow::takeScreenshot()`, `aboutwindow.cpp:1712`)
calls `grab()` on the window. It saves the result to the Pictures folder
from a one-shot `QtConcurrent::run()` task. That captures only the app's
own contents. On Wayland, KWin draws the title bar, border and shadow,
so the app can't capture them itself.

## 2. The user's choices (2026-12-09, decision 30)

1. **Include the title bar and border** when KWin allows it, as
   Spectacle does.
2. **Include the window shadow.**
3. **Fallback:** on other desktops, or if anything goes wrong with the
   KWin capture, use today's method, the window contents only. A
   screenshot never just fails.
4. **No idle cost:** it only runs when the user takes a screenshot.
5. **Privacy:** it captures only this app's window, never the rest of
   the screen or another app's window. **Unverified pixels never enter
   this process.**

## 3. KWin's service (checked against KWin 6.8.4, #161–#164)

- **The service:** `org.kde.KWin.ScreenShot2` at `/org/kde/KWin/ScreenShot2`.
  Version 5 on the user's Plasma.
- **The call:** `CaptureActiveWindow(options, pipe)` returns
  `type="raw"`, `format` (a `QImage::Format` value), `width`, `height`,
  `stride`, `scale` and `windowId` (KWin's internal UUID).
- **KWin sends the reply before it writes the pixels.** It writes them
  asynchronously, with its own 60 s timeout.
- **The options** we send:
  - `include-decoration` true;
  - `include-shadow` true (only drawn with the decoration);
  - `include-cursor` false;
  - `native-resolution` true. It's ignored for window captures on 6.8.4,
    which always use the window's own scale, but harmless and right for
    older KWin.
- **Errors:** `org.kde.KWin.ScreenShot2.Error.{Cancelled, InvalidWindow,
  NoActiveWindow, FileDescriptor}`. On Plasma 6.7 and earlier, also
  `NoAuthorized`. There are no prompts and no rate limits for this call.
- **Permission (#164):**
  - **Plasma 6.8 and later:** KWin no longer checks the caller at all.
    The desktop-file key and its `NoAuthorized` error are gone from the
    installed binaries, so a run from `build/` also works.
  - **Plasma 6.7 and earlier:** KWin required
    `X-KDE-DBUS-Restricted-Interfaces=org.kde.KWin.ScreenShot2`. It
    matched `/proc/<pid>/exe` against the absolute `Exec=` of a desktop
    file, and only the first match counted. Our CMake install writes an
    absolute `Exec=`, so user and `/usr` installs qualify.

  **Keep the key** in `io.github.orlfman.PlatinumTaskManager.desktop.in`.
  Packagers must not shorten `Exec=` to a bare name. On those older
  versions the key allows the whole ScreenShot2 interface. We only use
  `CaptureActiveWindow`.

## 4. Proving it's our window, before reading any pixels (#161)

- **One capture at a time.** A second Take Screenshot while one is in
  flight is ignored.
- **Close the Settings menu and floating rail synchronously.** Take
  today's contents-only `grab()` in the same action, after closing
  both, so the fallback shows the uncovered page.
- **A clean frame (#165).** Request a repaint and wait for the
  post-close frame to be committed (a bounded frame wait, or a Wayland
  round trip after the paint) before calling KWin. Check
  `isActiveWindow()` right before the call.
- **After the reply, before touching the pipe:** call
  `org.kde.KWin /KWin getWindowInfo(windowId)` with a bounded timeout,
  and require **all** of:
  - `pid` equals `getpid()` (kernel-authenticated by KWin);
  - `desktopFile` is `io.github.orlfman.PlatinumTaskManager`;
  - `hasTransientParent` is present and false, so not one of our own
    dialogs or popups;
  - `type` is normal (`NET::Normal`);
  - `caption` equals our window title;
  - the reply's pixel width and height are at least our client size at
    the reply's scale (allowing 1–2 px rounding), and below a sane
    upper bound.
- **Fail closed:** if `windowId` is empty, `getWindowInfo` fails, times
  out or returns nothing, any field is missing (older Plasma) or
  disagrees:
  - close the read end of the pipe **without reading a byte**;
  - save the post-close `grab()` image.
- **No size-only fallback.** Qt can't know KWin's decoration and shadow
  sizes, so a size tolerance could accept another app's window.
- **Considered and rejected for now:** `CaptureWindow` with our own
  window UUID. Learning that UUID on Wayland needs Plasma's window
  management protocol (the window tasks plugin), at a load cost, and
  it's blocked for sandboxed clients.
- **Honest limit:** if focus changes mid-call, KWin itself briefly
  renders the other window before our check rejects it. None of those
  pixels reach this process, its memory or disk.

## 5. Reading the pixels safely (#162)

- **The pipe:**
  - `pipe2(O_CLOEXEC)`, with both ends owned by an RAII wrapper;
  - the write end is passed as `QDBusUnixFileDescriptor` and closed by
    us right after the call is queued;
  - the read end moves to the worker, and is closed on every path.
- **Every step is bounded:**
  - the capture call (about 3 s);
  - `getWindowInfo` (about 1 s);
  - the pipe read: non-blocking with `poll()`, a total deadline of about
    3 s, in short slices that check a stop token, cancelled in
    `~AboutWindow()`.

  Nothing can hang a worker or delay quitting by more than a slice.
- **The metadata is validated before allocating:**
  - `type` is `raw`;
  - width and height are non-zero and within a maximum, with an
    overflow-safe cap on the total bytes (for example 256 MiB);
  - the format is on an allow-list (`RGBA8888_Premultiplied`,
    `RGBA8888`, `RGBX8888`, `ARGB32_Premultiplied`, `ARGB32`, `RGB32`);
  - `stride` is at least the minimum row size, read row by row if it's
    padded;
  - `scale` is finite and positive;
  - the image isn't null.
- **The read** requires exactly the expected byte count.
- **A rejected image** is freed at once and never written. Its peer
  metadata is never logged.
- **No GUI-thread blocking (#166):**
  - use `QDBusMessage::createMethodCall` with `asyncCall`, and no
    `QDBusInterface`;
  - no synchronous introspection or version probes on the GUI thread;
  - `getWindowInfo` and the pipe read run off the GUI thread.

  Spectacle does some of these synchronously, so don't copy it there.

## 6. Fallback and messages

- **Silent fallback to the post-close `grab()` image** on:
  - not KDE, or no service;
  - any D-Bus error, including `NoAuthorized`, `AccessDenied` and
    `ServiceUnknown`;
  - any timeout;
  - a bad type, format, size, stride or scale;
  - a short read;
  - any identity check failing.
- **The saved-file message** is the same either way.
- **Disk-save failures** (no Pictures folder, a write error) keep their
  existing warning dialog, as `screenshotSaves()` tests today (#167).
- **Take Screenshot works on every page,** Network included (#145).

## 7. Code layout and build (#166)

- Put the KWin capture in its own unit (`screenshot.{h,cpp}`), with an
  injectable seam for tests: the bus connection, the service names, the
  clock, and the pid and desktop ID to expect.
- Link `Qt6::DBus` to every target that compiles it.
- Update `AGENTS.md`'s Layout.
- No D-Bus calls at startup, on a timer, or until the user takes a
  screenshot.

## 8. Tests (#163)

- **Never reach the real KWin:**
  - KWin capture is off when `QGuiApplication::platformName()` is
    `offscreen`, unless the test seam is set;
  - `screenshotSaves()` and every screenshot test run with an isolated
    `DBUS_SESSION_BUS_ADDRESS`;
  - **no test may call the real service.**
- **A fake service** on a private `dbus-daemon`, torn down by RAII,
  serving both `org.kde.KWin.ScreenShot2` and `org.kde.KWin /KWin
  getWindowInfo`.
- **Cases:**
  - success: decoration and shadow saved, at the right size and scale;
  - not KDE (no D-Bus calls at all);
  - no service;
  - each error name;
  - a reply timeout and a stalled pipe;
  - malformed `type`, size, stride, scale and format;
  - a short read.
  - **The identity rejection matrix:**
    - another PID;
    - our PID but a transient dialog;
    - a non-normal type;
    - the wrong desktop file or caption;
    - an empty or partial reply.

    Each must save **zero** bytes from the fake service and close the
    pipe unread.
  - **Single-flight re-entry.**
  - **Window destruction mid-capture,** under leak-checked ASan/UBSan.
  - **No leaked file descriptors** (`/proc/self/fd`) across success,
    failure and rejection.
  - **Zero D-Bus calls at startup and idle.**
  - **The existing `screenshotSaves()` paths** (disk errors, every page)
    unchanged.
- **Mutation:** these must fail, then be restored and byte-compared:
  - remove the `getWindowInfo` check, and the other-PID case fails;
  - read the pipe before verifying, and the rejection case reads bytes;
  - remove the read deadline, and the stalled-pipe case hangs (caught
    by a test timeout).

## 9. Cost (AGENTS.md Performance rules)

Paired Release runs against the base commit, recorded in
`docs/PERFORMANCE.md`:
- startup (first paint, launch CPU) with zero ScreenShot2 calls;
- idle CPU, RSS and PSS, with no timers or watchers added;
- time from Take Screenshot to the saved file, its GUI-thread CPU, and
  peak and after-save RSS, with KWin and with the fallback. Don't hold
  two full images past the save: drop the unused one at once.

## 10. Steps

One step: the capture unit, the permission key, the identity check,
safe reading, the fallbacks, the tests and the measurements. Audited as
usual.

## 11. Known limits

- **KDE Plasma only.** Other desktops get today's contents-only
  screenshot.
- **Plasma 6.7 and earlier** need the installed desktop file with an
  absolute `Exec=`, or they fall back. Plasma 6.8 and later don't check
  the caller.
- **A focus change mid-call** makes KWin briefly render the other window
  before our check rejects it. Nothing of it reaches this app.
- **Sandboxed builds** (Flatpak) may be blocked by their D-Bus proxy,
  and fall back.
