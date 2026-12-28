# Handoff: missing apps on LXQt, and Close on labwc (#640, #641)

From Claude Code (Claude Opus 5.6) to Codex, 2026-12-26. The user approved
[the plan](../plans/PLAN-LXQT-GAPS.md) (fifth version) and wants Codex to build it. The sixth version corrects 3.3 after Codex's stop (#653). Codex audited it itself,
#642 to #651 are verified in plan.

**Build sections 3 and 4 with the tests of section 6, in the order of section 8.** The points under "Settle while
building" and "While building" in Codex's last two rechecks belong to it
([fourth](../audits/2026/12/26.md#2026-12-26-codex-gpt-6--lxqt-gaps-plan-recheck-fourth-version),
[fifth](../audits/2026/12/26.md#2026-12-26-codex-gpt-6--lxqt-gaps-plan-recheck-fifth-version)). This page only adds what
they don't say. If something in the plan turns out wrong, stop and tell the user.

This decides which processes may be ended and which windows closed. In doubt, neither.

## State

- Base: `bf558aa`. The working tree has the uncommitted plan and records of 2026-12-26. Keep them. No app code is
  changed.
- **First confirm #652:** `overlay` is gone from the allowed file systems in 3.3. If that is right, set it to Verified
  in plan.
- Claims are free. Take `data`, `ui`, `control`, `tests` and `shared`, and `audit` when you publish.
- Don't commit, push or install. The user decides. Keep part A and part B apart, so that they can be committed one by
  one. Each has to work without the other.
- **Never log in to the account `lxqttest`, and never run `startlxqtwayland`.** The user does the real login at the end.

## Where things are

| What | Where |
| --- | --- |
| Entries, start scripts, stamps | `refreshDesktopEntry()`, `startScriptTarget()`, `desktopFilesChanged()`, `desktopFileStamp()` (`src/data/systemdata.cpp`) |
| Which program is an app's own | `desktopExecutable()` (`identifies`), `runtimeProgram()` |
| Who a process belongs to | `processIdentity()`, `identityLauncher()`, `resolveAppAttribution()` |
| Reading a command | `commandStart()`, `chromiumHelperCommand()`, `commandNamesOtherApp()` |
| The check before an action | `scopedControlPids()`, `prepareEndTask()`, `signalTargets()` (`src/processes/appcontrol.cpp`) |
| What the Processes page passes on | `readName()`, `OwnerProcess` (`src/processes/procdata.cpp`) |
| Kind of file system without touching it | `parseMountInfo()` (`src/disk/diskmounts.cpp`) |
| KWin's window list | `src/processes/windowtasks.{h,cpp}` |
| Close | `closeSelectedApplication()`, `createCloseWindowModel()`, `closeWindowsChanged()`, `startClosingWindows()`, `advanceClose()`, `windowListLost()` (`src/app/aboutwindow.cpp`) |

## Easy to get wrong

- **The old reads of start scripts and links stay exactly as they are** (3.3, #653). Only new looks ask the mounts first.
- `bitwarden.desktop` runs a script that ends in `exec electron39 …/app.asar`, and `electron39` is a script with a
  variable in its last line. So the entry's target is `/usr/bin/electron39` and never the real program. Rule 2 must
  not compare them.
- Bitwarden's main process is in a unit of its own in `app.slice`, its helpers are in the login scope. Its
  `chrome-sandbox` stands between some of them and belongs to the user, so it needs no special rule.
- A hidden process has no readable mount namespace. Today that clears its app in `resolveAppAttribution()`.
- `scopedControlPids()` can reuse a remembered launcher for a process with a readable program. For an action the
  command has to be read anew there too.
- The session has to be known before the entries are read the first time, also when an action comes first.
- Names on XWayland are the program's: `kcalc`, `assistant6`. That is why both names of the program count, before and
  after following links.
- Closing "Save?" cancels it. So never ask a window that wasn't in the list the user saw.
- Cancel in the picker ends everything. Only None of These leads on to the question about quitting.
- KDE's own message window drops the default button (#624, #625). The questions here need `DontUseNativeDialog`, too.
- The interface's name with `/1` is also in the table in `AGENTS.md`.

## The protocol's file

Take `wlr-foreign-toplevel-management-unstable-v1.xml` from the wlr-protocols project or from LXQt's panel, with its license
text, note where it came from, and check that the license fits GPL-3.0-or-later. **Not** `toplevel.xml` in
`build/lxqt-trial/`: that was typed for the trial and is incomplete.

## Trying it

In `build/lxqt-trial/` (ignored by Git):

- `ptm-lxqt-LXQt-*.txt`: the user's saved sessions with the three apps. **Private:** the fixtures in `tests/` only get
  shortened, made-up copies.
- `rule/replay.cpp`, `rule/run.sh`: the rows for a saved session, with the commands of plan section 2 put in.
  `rule/trial.diff` is only a trial and wider than the plan allows. Don't build from it.
- `apps.sh`, `apps2.sh`, `bg.sh`, `hidden.sh`: the three apps, X11 names, PCManFM-Qt's background, and a window
  that labwc leaves out of its list.
- `closerate.py`: 56 apps, each in a labwc of its own. `--warm`, `--x11`, `--choose`, `--half=0` to `2` in parallel.
  It needs `closetest`: `gcc closetest.c toplevel.c -o closetest -lwayland-client`. **Keep its list `SKIP`.** It has
  entries that log out, shut down or change the system.

They all use a private bus, home and runtime folder. Never try anything on the user's own apps.

## Done when

1. Sections 3 and 4 are built, Release without warnings, with all 16 groups of tests. For each rule a test was seen
   failing without it.
2. All tests pass in `build/release`, and in `build/asan` with leak checking.
3. The saved KWin session has KeePassXC (1 process), Bitwarden (8) and Lutris (1) as new rows, the labwc one Lutris (1).
   The saved Plasma session has the same rows as before, process by process.
4. On a normal Plasma nothing more is read, shown by a test, and Close works as today.
5. Test 16 is done with the real program: at least 53 of 56 on the second start with unknown windows ticked.
6. Section 7 is measured, with the size of the program **and** the plugin. If something grew that could be avoided,
   avoid it first. The user decides about the rest.
7. The picker and both questions were looked at in the isolated labwc, and in Breeze Light and Dark, with one window,
   with many, with long titles and with unknown ones.
8. The records of section 8, step 3, are updated, also `docs/README.md`, the README if it says something about Close,
   and Next work in `PLAN.md` with the user's trial. #640 and #641 are set to Code recheck.
9. `build/system` is ready. The user has the `sudo cmake --install` command with its full path, and a short list for the
   trial. On LXQt with KWin and with labwc: the three apps in the list, Close and End Task on KeePassXC and Lutris. On labwc
   also Close on KCalc, on an app in the tray, on one with an unsaved document, and on PCManFM-Qt. On Plasma a short look
   that nothing changed.

Then Gemini and Claude Code audit it.
