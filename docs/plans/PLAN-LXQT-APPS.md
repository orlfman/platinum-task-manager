# Plan: apps on LXQt, and systemd only

**Fourth version, 2026-12-25**, by Claude Code (Claude Opus 5.6), over `6ca53ce`, for
[#606](../audits/INDEX.md#finding-606) and [#630](../audits/INDEX.md#finding-630), after
[Gemini's audit](../audits/2026/12/25.md#2026-12-25-antigravity-gemini-neon--audit-of-plan-lxqt-appsmd-631-to-636) (#631 to #636).
Sections 11 to 13 say what changed. **Approved by the user on
2026-12-25. Codex builds it** ([handoff](../handoffs/HANDOFF-LXQT-APPS.md)). This document authorizes no
commit.

## 1. Why

On LXQt the list of apps is nearly empty. The user saw it on 2026-12-25, with labwc and with
KWin: only Konsole and Kwi were there. Everything else counted as the system's row.

The app looks for apps in `app.slice`, where Plasma puts them. LXQt starts them as children of
`lxqt-session`, in the unit of the login session, `session-N.scope`. LXQt is the secondary target
(decision 48).

## 2. What LXQt really does

A script that only reads saved both sessions (`build/lxqt-606/ptm-lxqt-LXQt-*.txt`; LXQt 2.5, labwc
0.20.3, KWin 6.8.4):

- **KCalc, KWrite, Dolphin, Firefox and Ladybird** are in `session-N.scope`, all with
  `lxqt-session` as their parent, or below one that has it.
- **`app.slice` exists and isn't empty.** Konsole moves itself there, and services started by D-Bus
  are in it. So "use another way when `app.slice` is missing or empty", as #606 first said, doesn't
  help.
- **One app can be in both places.** Konsole is in `app.slice` and its shell in the session. With
  Kwi it's the other way round: only the shell is in `app.slice`, in a scope named after Kwi. The
  row "Kwi" stands for the shell alone today: too little memory, and Close leaves the window alone.
- **LXQt's own parts** are in the session too: `lxqt-session`, `lxqt-panel`, `lxqt-runner`, and
  labwc or KWin. None has an entry in the menu that is visible.
- **The desktop's background is the file manager:** `pcmanfm-qt --desktop` runs all the time, and
  its entry "PCManFM-Qt File Manager" is visible.
- No app had `GIO_LAUNCHED_DESKTOP_FILE`, so nothing says from which entry it was started.

On Plasma the same scope has three processes: the login helper, `ksecretd` and
`startplasma-wayland`.

## 3. What was tried

A scratch copy of `systemdata.cpp` with about 15 changed lines (`build/lxqt-606/trial.diff`), fed
with the saved sessions (`replay.cpp`, `replay.sh`):

| Saved session | Rows today | Rows with the trial |
| --- | --- | --- |
| LXQt, labwc | Konsole, Kwi | Dolphin, Firefox (10 processes), KCalc, Konsole, Kwi, KWrite, Ladybird (6), PCManFM-Qt |
| LXQt, KWin | Konsole, Kwi | Firefox (15), KCalc, Konsole, Kwi, KWrite, PCManFM-Qt |
| Plasma | 6 apps | the same, process by process |

"Today" is what the user saw. Konsole and Kwi each have their shell in the same row. LXQt's own parts
stay with the system. Every process in every row also passes `scopedControlPids()`, the check before
Close and End Task.

The trial is only that. It takes the session from a variable, and lets a process through that 4.3 no
longer allows. Don't build from it.

## 4. The change

### 4.1 The login session is one more unit

`readAppInventory()` also reads the `session-N.scope` that our own desktop runs in, next to
`app.slice`. It's a unit that names no app, like a terminal's tab has been since #559. For those the
code already has the rules, and they stay as they are: a process belongs to the nearest program at or
above it that a visible menu entry starts. If there is none, it belongs to the system's row.

**Which one is ours: the unit of the process that owns our display.** The socket in `WAYLAND_DISPLAY`
says which process that is (`SO_PEERCRED`, as `currentDesktopPeers()` already does). Its `0::` line in
`/proc/PID/cgroup` has to be `/user.slice/user-UID.slice/session-ID.scope`, or a group below it, with
our own user's number. Checked on 2026-12-25:

| Desktop | Who owns the display | Unit | Result |
| --- | --- | --- | --- |
| Plasma | `kwin_wayland_wrapper` | `session.slice` of the user manager | no session to read |
| LXQt, labwc | `labwc` | `session-8.scope` | that one |
| LXQt, KWin | `kwin_wayland_wrapper` | `session-10.scope` | that one |

- **Never from `XDG_SESSION_ID` or our own unit** (#631). The user manager has one such variable for
  all sessions, so it can name another desktop. And an app started by SSH or on a text console is in a
  session that isn't ours.
- So another login of the same user stays out, graphical or not, with everything in it.
- **On Plasma nothing is read and nothing changes**, unless its systemd start is switched off. Then
  KWin and the apps are in the session, and are found.
- Found once, on the worker, before the first inventory. It's kept in `SystemPaths`, so tests can set
  it and never look at the real display.
- **Only with a user manager.** If `user@UID.service` is missing, there is only the system's row, and
  the session isn't read either (#636).
- The scope is read with the groups below it.
- **A process that is found in two units counts for neither** (#637). It moved while the units were read, so
  nobody knows where it is. It goes into `excluded`: with the system for this one sample, in no
  app's row, and no target for an action. The next sample sees it in one place. The same for two
  units below `app.slice`, on every desktop. Today `cgroupApps()` only forgets the unit and leaves the
  process in the row, and an action then accepts it by its program alone
  ([Codex](../audits/2026/12/25.md#2026-12-25-codex-gpt-6--lxqt-build-stopped-on-duplicate-pids)).
- Its number is a session, not a process. `scopeNamedAfter()` and `scopeProcess()` only apply to units
  below `app.slice` (#632).

### 4.2 One app in two places

Rows are by app, so Kwi's window and shell meet by themselves. For Konsole's shell the way up leads out
of the session into Konsole's unit. The present code already follows it for the row.

### 4.3 Close and End Task

`scopedControlPids()` accepts exactly the scope of 4.1 besides `app.slice`, under the same rules: the
nearest program with an entry decides, and it's read anew for every action.

**When the way up leaves the session** without having found an app, as with Konsole's shell, the first
process outside decides, and only if it **passes this same check itself**: for the same app, in its own
unit, with its owner, program, mount namespace, a hidden process that names another app, and the rule for
tabs (#559). If it doesn't, or can't be read, the process isn't touched. The rows are never
proof (#632). They are meant to be broader than what may be ended.

Everything else stays as it is: owner, program, display, pidfd, and the second check before every
signal. Nothing in the session that belongs to no app can be reached, since the system's row has
neither Close nor End Task.

### 4.4 The warning on the Processes page (#630)

`desktopCritical()` calls every process in a graphical `session-N.scope` a part of the desktop. On
Plasma that's right. On LXQt every app is in there, so End Process on KCalc warns "This will end or
break your desktop session", and Ask to Quit asks each time. A warning that is always there is no
warning.

New rule for a process in a graphical `session-N.scope`, in this order:

1. It owns the display, or `windowingProcess()` says that it belongs to that: **warning**. Today this is
   only asked when there is no `session.slice`. For this scope it's always asked, since LXQt has
   one for other things.
2. It belongs to the row PCManFM-Qt in an LXQt session: **warning**, because it draws the desktop.
3. It belongs to an app: no warning.
4. Everything else, or if it can't be found out: **warning**. That covers `lxqt-session`, the panel,
   the runner and the login helper.

Whether it belongs to an app is found out anew, as `scopedControlPids()` does it, with nothing
remembered and without touching what the pages remember (#633). The other kinds of the desktop's
parts don't change.

A panel that someone starts again from a terminal belongs to that terminal and gets no warning.
That is accepted: ending it doesn't end the session.

### 4.5 Close must not take the desktop along

`pcmanfm-qt --desktop` draws the background and has the file windows, all in one process. Tried in
an isolated LXQt (`build/lxqt-606/nested.sh`, `nested-kwin.sh`):

| What reaches it | What happens |
| --- | --- |
| `SIGKILL`, as from End Task | `lxqt-session` starts it again, seen after 3 s |
| `SIGTERM`, as from Close | It ends cleanly and **isn't started again**. The desktop has no background until the next login. |

In KWin's window list the background is missing. Only file windows are there, with the number of that
process. So Close would shut them, wait 2 s, and then send `SIGTERM` to a process that has every
reason to stay. Without a file window it would do that right away.

**In an LXQt session, Close never sends a signal to anything in the row PCManFM-Qt.** It asks the
windows to close, as usual, and is done when they're gone (user, 2026-12-25: "Yes, only windows").

It goes by the row's ID, `pcmanfm-qt`, and the session's desktop, not by looking at the process. The
second version of this plan looked for `--desktop` in the command line. Gemini showed that this can be
wrong: the file manager can take over the desktop later without that option (#634). It isn't needed
either. When it doesn't draw the desktop, it ends by itself with its last window
([source](https://github.com/lxqt/pcmanfm-qt/blob/master/pcmanfm/application.cpp)).

If it has no window to close, a message with OK says so at once, without the 2 s:

> PCManFM-Qt has no open windows. It keeps running because it also draws the desktop.

End Task stays as it is: the background comes back by itself. On labwc there is no window list, so
Close offers End Task there, as for every app.

This relies on how LXQt uses its file manager, so it gets an entry in `docs/WORKAROUNDS.md`. On Plasma
the file manager is an ordinary app.

### 4.6 Without systemd (decision 48)

Goes in the same work, as a change of its own **before** the rest, since it's in the same functions:

- `AppAttribution::fallback`, and the parameters `fallback` and `scan` of `attributeProcesses()` with
  the rule that the highest app wins.
- Without a user manager there is only the system's row.
- The tests only for it: `processFallback`, `process-fallback`, `non-systemd`.
- `AGENTS.md` where it mentions such systems, and the entries in `docs/WORKAROUNDS.md`.

**Not** the way in which `desktopCritical()` finds the display's server without a `session.slice`.
That can also be missing with systemd.

### 4.7 The Processes page notices moves

It remembers which process belongs to which app, and looks again when processes come, go or change
their program, or when something changes below `app.slice`. A process that only moves into the
session wouldn't be noticed (#635). So the scope of 4.1 is watched too, when there is one:
`ProcessPaths` gets it next to `appSlice`. On Plasma there is nothing more to watch.

## 5. What stays wrong

- **Programs in Python and the like** without a unit of their own, such as CachyOS Hello
  (`python3 /usr/bin/cachyos-hello`). The program is `python3`, which says nothing about the app.
  They stay in the system's row on LXQt. On Plasma their unit names them. Possible later: look at the
  script in the command line.
- **Helpers that lose their parent.** Dolphin's `kioworker` and Firefox's `crashhelper` hang below
  `lxqt-session` and count as the system. On Plasma the unit keeps them together. Their memory is
  small.
- **Apps that hide themselves**, such as KeePassXC, and those that share one Electron, such as Bitwarden,
  when they are started in the session. Without a unit nothing says which app they are.
- **Memory of the file manager's row** has the desktop's background in it. They are one process.

## 6. Tests

From the saved sessions, shortened, as fixtures without anything private. With Platinum itself, and with
a mount namespace of its own for Firefox's `bwrap`, which the trial didn't have.

1. LXQt with labwc and with KWin: the rows of section 3, process by process, and what stays out.
2. Kwi and Konsole split over both places, each in one row. Close and End Task get both processes.
3. **Another login of the same user**, by SSH, on a text console and with a second desktop, each with
   a program that has an entry (`htop`): no row, and nothing in it can be ended. Also when
   `XDG_SESSION_ID` names it, and when our own app was started in it.
4. The unit of the display's owner: Plasma's, a session, a group below it, another user's number,
   no display, no answer, an unreadable file.
5. **Leaving the session** (4.3): the process outside is a hidden one of another app, one of another
   user, one in a terminal's tab, or gone. Nothing is ended. The right one: it is.
6. A session with the same number as a running process, with a Chromium helper that would prove
   something for that number: no effect.
7. An app's process moves out of the session between the row and the signal, or loses its parent: it
   isn't touched.
8. Plasma: the same rows as today, and no file of a session is opened. Plasma with its systemd start
   switched off: its apps are found.
9. The warning (4.4): KCalc none. Compositor, `lxqt-session`, panel, PCManFM-Qt and a program without
   an entry have it, also after a program was replaced in place. If it can't be found out, it's there.
   Ask to Quit on PCManFM-Qt asks first.
10. No user manager: only the system's row, also with a session's scope, and no crash.
11. The Processes page shows the same app as the Applications page, also right after an app started, and
    after a process moved from `app.slice` into the session and back.
12. Close on PCManFM-Qt in an LXQt session: file windows are asked, no signal follows. Without a window:
    no signal, and the message at once. Its program was replaced by an update, hides itself, or has any
    command line: the same. On Plasma: as any app. End Task: `SIGKILL` as usual.

13. A process in two units: two of `app.slice`, and `app.slice` with the session, in both orders, one or both
    naming an app. No app's row has it, on both pages, and an action on that app doesn't prepare it. Its
    unit in `/proc` is one of the two, or neither. Its children aren't lost for good: the next sample, with one
    unit, has all of them.

Each rule of section 4 gets at least one test that fails without it.

**An isolated LXQt can be started here** with `nested.sh` (labwc) and `nested-kwin.sh`: invisible, with
its own bus, home and settings. Good for looks, windows and LXQt's own behavior. It isn't a login, so
its programs are in the unit of whoever started it, not in a `session-N.scope`. For that there are
the saved sessions and, at the end, the user's real login. Never use `startlxqtwayland` for it:
it changes the environment of the user's systemd.

## 7. To find out while building

- **Too many restarts:** LXQt gives up on a part that ends several times within a minute. End Task
  several times in a row could reach that. Say so if it does, don't work around it.
- **Who owns the display** if the compositor was started by a wrapper or a socket of systemd. Known for
  KWin and labwc, see 4.1. If another one gives a unit outside the session, its apps stay missing,
  which is safe.
- **Two desktops of one user at once:** only by fixture here.
- **Is there still a process in a row without a unit?** Without the fallback (4.6) and with #637 there should be
  none. Then the way to accept a target by its program alone (`controlExecutables`, the empty unit in
  `scopedControlPids()` and `matchesIdentity()`) isn't reached any more. Leave it in this work, many
  tests use it. Write down whether it can go later.

## 8. Cost

**On Plasma nothing per sample**, since there is no session to read (4.1). Once at the start: one
connection to the display's socket and one small file. The trial read the session there and took 22 µs
more per sample (373 to 376 µs before, 395 to 397 µs after). That falls away.

On LXQt the app does more than today, because it finally reads the memory of the apps. Expect what
Plasma costs with the same apps open, plus the reading of the scope with its groups and one more
watch.

Measure before and after, on Plasma: attribution (`cost.sh`), a whole sample, idle with wakeups and
memory, the Processes page, the start, the check before an action, and the size of the program. On
LXQt attribution by the saved sessions. Any difference on Plasma beyond the start needs a reason.

## 9. Steps

1. Remove what is only for systems without systemd (4.6). The rows on Plasma stay the same.
2. The rows and the watch (4.1, 4.2, 4.7).
3. Close and End Task (4.3, 4.5). **Not without step 2, and never step 2 without it.**
4. The warning (4.4).
5. Release without warnings, all tests, ASan and UBSan with leak checking, the measurements.
6. Records: `docs/WORKAROUNDS.md` ("Names of app units", "Parts of the desktop", the entry about
   `cgroup.procs`, and new: how LXQt
   starts apps, and its desktop in the file manager), `PLAN-APP-CONTROL.md` sections 3 and 4, `AGENTS.md`, `docs/README.md`.
7. An independent check of the code. Then the user tries it on LXQt with labwc and KWin, and that
   nothing changed on Plasma. The test user `lxqttest` is still there.

No commit without the user's word.

## 10. For the user

Decided on 2026-12-25:

- **PCManFM-Qt is shown** on LXQt, although it's always there because it also draws the desktop.
  Hiding it would also hide the file manager's windows.
- **Close on PCManFM-Qt only closes its file windows** (4.5): "Yes, only windows". The user had the
  text of the message in front of them and didn't object to it.
- **The OK to build,** by Codex.

## 11. Changes in the second version

- What happens to LXQt's desktop is no longer open. It was tried, and Close gets a rule for it (4.5).
- How to run LXQt without a login (6).

## 12. Changes in the third version

- **#631:** our session is that of the display's owner, no longer from a variable or our own unit (4.1).
- **#632:** outside the session only a process that passes the check itself counts, and a session's number
  is never a process (4.1, 4.3).
- **#633:** the warning for the compositor and PCManFM-Qt, and nothing remembered (4.4).
- **#634:** no signal to PCManFM-Qt's row at all, instead of looking at its command line (4.5).
- **#635:** the watch for the Processes page (4.7).
- **#636:** nothing is read on Plasma, and nothing without a user manager (4.1, 8).
- Tests for all of it (6), and two kinds of apps that stay missing (5).

## 13. Changes in the fourth version

- **#637:** a process found in two units belongs to no app for that moment (4.1), with tests (6, group 13).
  Codex stopped for this before building. It corrects a wrong statement of this plan about
  `cgroupApps()`, and is stricter than before, never less.
