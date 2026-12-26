# Handoff: apps on LXQt, and systemd only (#606, #630)

From Claude Code (Claude Opus 5.6) to Codex, 2026-12-25. The user approved
[the plan](../plans/PLAN-LXQT-APPS.md) (fourth version) and wants Codex to build it. Gemini audited it
twice, #631 to #636 are verified in plan.

**Build section 4 with the tests of section 6, in the order of section 9.** This page only adds what the
plan doesn't say. If something in the plan turns out wrong, stop and tell the user.

This decides which processes may be ended. In doubt, a process isn't touched.

## State

- Base: `6ca53ce`. The working tree has the uncommitted plan and audit records. Keep them. No app code
  is changed.
- Claims are free. Take `data`, `ui`, `control`, `tests` and `shared`, and `audit` when you publish.
- Don't commit, push or install. The user decides. Keep the four steps of section 9 apart, so that
  they can be committed one by one.
- **Never log in to the account `lxqttest`, and never run `startlxqtwayland`.** The user does the real
  login at the end.

## Where things are

| What | Where |
| --- | --- |
| Units to rows | `cgroupApps()`, `unitApp()`, `MemoryCollector::readAppInventory()` |
| Who a process belongs to | `resolveAppAttribution()`, `attributeProcesses()` |
| The check before an action | `MemoryCollector::scopedControlPids()` |
| A number at the end of a unit's name | `scopeNamedAfter()`, `scopeProcess()` |
| Who owns the display | `unixSocketPeer()`, `currentDesktopPeers()` (`src/processes/appcontrol.cpp`) |
| Parts of the desktop | `desktopCritical()`, `windowingProcess()` |
| Close without a signal | `advanceClose()`, `startClosingWindows()` (`src/app/aboutwindow.cpp`) |
| Watching units for the Processes page | `Ownership::watchCgroups()` (`src/processes/procdata.cpp`), `appSlice` in `aboutwindow.cpp` |

`unixSocketPeer()` is in `processes/appcontrol.cpp`, but 4.1 needs it for the collector. Move it, don't
copy it.

## Easy to get wrong

From Gemini's recheck:

- `scopedControlPids()` skips the owner check for a unit that names an app, because the target is checked
  again later. A process outside the session (4.3) is no target, so **its owner has to be checked there**.
- Konsole's processes are in `app-org.kde.konsole-N.scope/main.scope`. The unit is the first one below
  `app.slice` that isn't a slice, not the last folder.
- In `advanceClose()` the check for windows that can't be verified stays before the new message. The message
  only comes if no window was asked. After closing real file windows, Close ends without a word.
- With KWin the display's owner is `kwin_wayland_wrapper`, the parent of `kwin_wayland`. The latter
  gets its warning because it belongs to no app. Test both.

Also:

- A process in two units goes into `excluded` (#637). `duplicate.cpp` in `build/lxqt-606/` shows today's
  behavior. After the change it prepares no target.
- The rows are broader than what may be ended. They are never proof for 4.3.
- `trial.diff` and `systemdata-trial.cpp` are only the trial. They do what #631 and #632 forbid.
- The display's owner is asked on the worker, once. No answer, a timeout or another user: no session.
  Never block the window on it.
- In tests the session comes from `SystemPaths`. No test may look at the real display.
- On Plasma no file of a session may be opened. A test has to show that.

## Trying it

In `build/lxqt-606/` (ignored by Git):

- `ptm-lxqt-LXQt-*.txt`, `ptm-lxqt-KDE-*.txt`: the user's saved sessions. **Private:** the fixtures in `tests/`
  only get shortened, made-up copies.
- `replay.cpp`, `replay.sh`: put a saved session into a made-up `/proc` and `/sys` and list the rows and
  what may be ended. It passes the session in a variable for the trial. Change it to `SystemPaths`, add
  `/usr/local/share`, and give Firefox's `bwrap` a mount namespace of its own.
- `cost.cpp`, `cost.sh`: attribution on the running system.
- `nested.sh`, `nested-kwin.sh`: an isolated LXQt without a screen. Its programs aren't in a login session.
- `before`: the Release program of `6ca53ce`.

## Done when

1. Section 4 is built, Release without warnings, with all 13 groups of tests. For each rule of section 4 a test
   was seen failing without it.
2. All tests pass in `build/release`, and in `build/asan` with leak checking.
3. The saved sessions give the rows of plan section 3, plus Platinum itself. The saved Plasma session gives
   the same rows as `before`, process by process.
4. Section 8 is measured. Per sample there is no difference on Plasma, or there is a reason for the user.
5. The new message (4.5) was looked at in the isolated LXQt.
6. The records of section 9, step 6, are updated, also `docs/README.md`, and Next work in `PLAN.md` with the
   user's trial.
7. #606 and #630 are set to Code recheck.
8. `build/system` is ready. The user has the `sudo cmake --install` command with its full path and a short
   list for the trial: on LXQt with labwc and with KWin the list, Close and End Task on KCalc, Konsole
   and Kwi, Close on PCManFM-Qt, and End Process on KCalc and on `lxqt-panel`, **where they cancel**. On Plasma
   a short look that nothing changed.
