# Plan: libsystemd for the session check

**Second version, 2026-12-25**, by Claude Code (Claude Opus 5.6), over `463e8d6`, for
[#609](../audits/INDEX.md#finding-609), after
[Gemini's audit](../audits/2026/12/25.md#2026-12-25-antigravity-gemini-neon--audit-of-plan-libsystemdmd-610-to-613) (#610 to #613).
Section 9 says what changed. **Built by Codex. Two independent audits found no
defects in the app code. The user tried End Task in the
installed app on 2026-12-25. Finished.**
See the [build handoff](../handoffs/HANDOFF-LIBSYSTEMD.md) and
[second audit](../audits/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--second-audit-of-libsystemd-session-checks-614-and-615).
This document authorizes no commit.

## 1. Why

End Task and Close may only touch processes of this desktop session. A process that
names no display is only touched if this is the user's only graphical session. We
find that out from `/run/systemd/users/UID` and `/run/systemd/sessions/ID`, which are
systemd's private files. `libsystemd` is its supported way to ask.

The user's decision, 2026-12-25: switch, "especially if that's the systemd's
supported way to ask", because that is the correct and accurate way that
[`AGENTS.md`](../../AGENTS.md#goals) asks for. systemd is required since decision 48,
so the old reader doesn't have to stay as a fallback.

Nothing changes on screen. What gets better: if systemd changes the format, its
library changes with it, and we no longer read a wrong count without noticing.

## 2. What is there now

All in `src/processes/appcontrol.cpp`:

| Where | What it reads | For |
| --- | --- | --- |
| `graphicalSessionCount()` | the user's session list, then owner and type of each | whether this is the only graphical session |
| `desktopCritical()` through `logindSession()` | owner and type of one session | the stronger warning before ending a login session's own process |

Tests give both a folder with made-up files: `endTaskLogindState`
(`tests/aboutwindow-test.cpp`) and `criticalCategories` (`tests/procpage-test.cpp`).

## 3. What was checked

systemd 263 on this machine, 2026-12-25, with a small C program
(`build/libsystemd-609/probe.c` and `probe2.c`):

| Question | Answer |
| --- | --- |
| Sessions of this user | 2: one `wayland`, and systemd's own of type `unspecified` |
| Sessions of a user without any | 0, not an error, and the list is `NULL` |
| An invalid user ID, `0xFFFF` or `UINT_MAX` | error (`EINVAL`), the list isn't touched |
| A session that doesn't exist | error (`ENXIO`) |
| A bad or empty ID, `../2`, or one with a hyphen or a dot | error (`EINVAL`). Only letters and digits are valid. |
| `2` followed by a zero byte and more | **answers for session 2** |
| No ID at all (`NULL`) | asks about **the caller's own session** instead, so it must never be passed |
| The same without any systemd files | the same errors, and 0 sessions |
| What it opens | the same files as we do, no D-Bus |
| Is it a new library in the process? | No. Qt Core, libmount and libdbus load it already. |

The functions are older than anything we support (systemd 31 and 43).

## 4. The change

### 4.1 Reading

- New `src/processes/loginsessions.{h,cpp}`, the only place that includes
  `<systemd/sd-login.h>`. It's part of `about-system-data`, so the targets that compile
  `appcontrol.cpp` need no change of their own.
- It offers `LoginSessions`, a struct of two replaceable functions, and
  `systemLoginSessions()`, which fills it with the real ones:
  - `ids(uid)`: the IDs of a user's sessions, or nothing on an error. A result of 0 is
    an empty list, also when the library leaves its pointer `NULL`.
  - `session(id)`: owner and type of one session, or nothing if either call fails.
- Pointers for results start as `nullptr`. The strings and the list are freed with
  `std::free` on every path, by an owner object instead of by hand.
- The list is asked for with `require_active = -1`. That includes sessions that are
  closing, as the `SESSIONS=` line does today. Counting one too many only refuses.
- An empty ID, or one with a zero byte in it, is refused before the call. The library gets
  a copy that ends in a zero byte: the ID that `desktopCritical()` cuts out of
  `session-ID.scope` is only a view, with `.scope` right behind it.

**Where the functions are replaced.** `EndTaskSource::graphicalSessions` stays, with its
tests. `systemEndTaskSource()` sets it to `graphicalSessionCount(systemLoginSessions(), getuid())`.
`graphicalSessionCount()` takes the struct in place of the folder. `DesktopCriticalSource` gets
only `session` in place of `logindRoot`. There is no second way to ask for the count.

A function that isn't set never reaches the real library and never throws: the count is
"unknown" (-1), and `desktopCritical()` skips the check of the session's scope, as it does now
with an empty `logindRoot`.

### 4.2 The rules stay as they are

- Only `wayland` and `x11` count as graphical. X11 stays, although X11 sessions aren't
  supported: another session of the user still has to count.
- `tty`, `unspecified` and `web` don't count. Any other type, any error, or a session of
  another user gives "unknown", and unknown refuses.
- The list is read again at the end. If that fails or it differs from the first, also from
  empty to not empty, the answer is "unknown".
- One difference inside: without any record of the user the count is 0 instead of
  "unknown". Only exactly 1 allows anything, so both refuse.
- The count is still made once per action and used again when the signal is sent.

`logindRoot`, `logindSession()` and the parsing of both files are removed.

### 4.3 Tests

The policy tests replace the functions of 4.1. The window tests also exercise the
real library. A separate executable supplies known answers at the sd-login boundary.

- `endTaskLogindState` gets made-up answers for every case it has now, and new ones: no
  sessions, an error for the first or second list, a list that changes in between (also from
  empty), and functions that aren't set.
- `criticalCategories` keeps all its rows. Those that clear `logindRoot` clear `session`.
- `systemLoginSessions` uses the real library. It always checks that malformed,
  empty and valid but absent IDs (`ptmNoSuchSession999999`) are refused,
  that `0xFFFF` and `UINT_MAX` give an error, and that a UID chosen because it
  has no file in `/run/systemd/users` gives an empty list.
- `ids(getuid())` must succeed. For each returned ID, `session(id)` must give
  the current user's UID and a nonempty type. The same ID followed by a zero
  byte and `x` must be refused. An empty list in a build container skips only
  these per-session checks.
- `login-sessions-test` (#616) wraps the three sd-login calls at link time for
  this test alone. It supplies an active Wayland session (71) and a closing
  X11 session (85). Only a negative filter returns both. The test checks the
  exact IDs, owners and types, then requires the production End Task source
  to count two graphical sessions even on a host without logins.

What is lost is a test of the file format. That is systemd's job from then on.

### 4.4 Building

- `libsystemd` through pkg-config, **required**. An optional one would need the old
  reader as a second path, which is what this removes. `libudev` stays optional.
- pkg-config itself becomes required. `README.md` gets `pkgconf` in the install command,
  and the line for other distros gets `pkg-config` and the development package of systemd. On Arch
  the header is in `systemd-libs`, which is always installed.

## 5. Cost

It only runs when the user acts, never while sampling. Now, pinned to a P-core, 21
rounds of 500 calls:

| Work | Now |
| --- | ---: |
| Session count | 5.3 µs |
| Critical check of a login session's process | 3.3 µs |

The library opens a session's file once for the owner and once for the type, so a few µs
more are expected. That is inherent and can't be noticed in a click. Measured again
afterwards, together with the size of the program, its memory and startup.

**Accepted by the user on 2026-12-25:** 16 µs for the count and 8.6 µs for the check of a
login session's process. [Measured](../performance/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--what-libsystemd-itself-costs-in-the-session-check-609):
our code is about 1% of the count. The rest is the library, which reads the file once for
the owner and once for the type. Don't drop the owner check to save time.

## 6. Steps

1. Reading, rules, tests and build in one change.
2. Checks: Release without warnings, all tests, ASan and UBSan with leak checking,
   install and uninstall in a staging folder, the timings above.
3. Records: the entries in `docs/WORKAROUNDS.md` ("logind's own files" goes, "Which desktop
   an app is on" is corrected), Dependencies and Layout, the state in `docs/README.md`, the user's
   End Task trial in Next work in `PLAN.md`, the measurement, the changelog.
4. The user tries End Task in the installed app. An independent agent checks the code.

No commit without the user's word.

## 7. Limits

- Only one graphical session was ever tried live. Two at once is tested with made-up
  answers.
- LXQt isn't tried. It uses the same logind, so no difference is expected.
- Not part of this: #603, #604 and #606 to #608, and removing the code for systems
  without systemd.

## 8. For the user

Approved on 2026-12-25, with `libsystemd` as a required dependency. The user
tried End Task in the installed app the same day.

## 9. Changes in the second version

- **#610:** where the functions are replaced, and what happens if one isn't set (4.1).
- **#611:** zero bytes, the copy for the library, `NULL` lists, freeing, and the second
  read of the list (4.1, 4.2).
- **#612:** no fixed IDs that could exist, and the real errors (4.3). Not with the ID that the
  audit suggested: `ptm-no-such-session-999999` has hyphens, so systemd calls it malformed
  and the test would never ask for a session that doesn't exist.
- **#613:** `pkg-config` for other distros, and the two records (4.4, 6).
