# Plan: Paint.NET and Steam on LXQt, Steam games, and the question for tray apps on labwc

**Fourth version, 2026-12-27**, by Claude Code (Claude Opus 5.6), over the uncommitted build on `bf558aa`, for
[#668](../audits/INDEX.md#finding-668), [#669](../audits/INDEX.md#finding-669) and [#670](../audits/INDEX.md#finding-670). It adds to
[PLAN-LXQT-GAPS.md](PLAN-LXQT-GAPS.md), whose rules all stay. **The user asked for this plan on 2026-12-27.** The first version let
End Task on Steam end games too, and the user turned that down. The second waited for a look at a running game, which is
now section 3.1. The fourth takes in Gemini's audit (#671 to #675). **Approved by the user and built in the working tree by Codex (GPT-6), 2026-12-27.** See [implementation checks](#implementation-checks-2026-12-27). Reviewed by Gemini and Claude, and tried by the user on 2026-12-27. This document authorizes no commit, push or installation.

Parts 1 and 3 stand alone, and part 3 changes only text. Parts 2 and 4 belong together: on LXQt, Steam gets no row without the protection of its games.
Part 4 is for every desktop.

## 1. What the user's trial showed

Two shell launchers and one text, from real LXQt logins on 2026-12-27 (captures private):

| App | Processes in the login scope |
| --- | --- |
| Paint.NET | `bash` with the kernel's name `paintdotnet-win`, below it `Main/UI` on `wine-preloader`. `wineserver`, `services.exe`, `explorer.exe`, `svchost.exe` and the like have detached and are children of the session. |
| Steam | `bash` (`steam.sh`), below it `~/.local/share/Steam/steamrt64/steam`, below that its container with a second `steam` and every `steamwebhelper`. `srt-logger` has detached. |

- The captures hold no commands. That Paint.NET's `bash` runs `/usr/bin/paintdotnet-wine-experimental` follows from the script,
  which ends in `wine …` without `exec`, and from the kernel's name.
- ChatGPT, Claude, Discord, and Audacious with its tray icon close their window and stay in the tray. Platinum then asks, and
  "Ask to Quit" ends the app (the user: "ask to quit did work"). The question reads as if Close had failed.

## 2. Part 1: a shell script names the app (#668)

Rule 1 of [3.1](PLAN-LXQT-GAPS.md#31-the-rule), for shells as well as Python:

- The process runs a shell: `sh`, `bash`, `dash`, `ash`, `zsh`, `ksh`, `mksh` or `fish`, by the program that the kernel names.
  Not `busybox` or `toybox`, whose first word means something else.
- The word right after the program is an absolute path, without an option between them. `bash -c …`, `sh -e /path` and a login shell
  don't count.
- That file is the program of exactly one visible entry that names its app by itself (`identifies`), and its first line names a shell
  from the same list, directly or through `env`. Which of them doesn't matter, since `/bin/sh` is a link to different ones.
- The kernel names the shell. A process that hides its program doesn't count, whatever its command says (#674).
- The first word doesn't begin with `-`. That is a login shell, also when it runs a script (#674).
- Only for a process whose own unit is the login scope, not one in Chromium's own unit (#674). The exclusions of 3.1 stay: a terminal's tab, another login, `excluded`,
  another mount namespace, files on network drives and the like.
- A Python file run by a shell doesn't count, nor a shell script run by Python.

**What follows from it.** What the script started and hasn't detached is in the row, as below every recognized process. A program
in there that is another app's own keeps its own row, by the rules there are.

**Wine's detached helpers stay in the session's row**, as today. They serve every program that uses the same prefix, and nothing
ties them to Paint.NET. They normally end by themselves after the last program.

**Who else gets a row.** Any app whose start script stays, for example Winetricks and possibly Faugus Launcher. Scripts that end in
`exec` leave no shell behind, so nothing changes for them.

**For an action** nothing new is needed. `commandRuntime()` already knows shells, so the command is part of the fingerprint
and compared again before each signal and before KWin is asked. A test has to show it for a shell.

## 3. Part 2: Steam (#668)

No command leads from Steam's menu entry to its program: `/usr/bin/steam` replaces itself with `/usr/lib/steam/steam`, and that one
with `steam.sh` in the user's folder. So Steam gets a rule of its own, with the program's path as the kernel gives it, not a command:

- The path ends in `/steamrt64/steam` or `/ubuntu12_32/steam`. Whole parts are compared, with regard to case. The first is
  the client today, the second the one that `steam.sh` names before it updates.
- There is a visible entry with the ID `steam`, and it names its app by itself. That's the ID in Valve's own package and in those of the distributions.
  Without it, no row, as today.
- Only in the login scope and in our own mount namespace, and only if no program names the process already. Steam as
  a Flatpak has its own unit and doesn't need this.

This rule is about a path that the kernel gives. So it doesn't belong into `CommandApps` and doesn't read a command, and it works where `/` is
an overlay (#674). After an update of Steam the kernel adds ` (deleted)` to the path. That still counts, for `reaper` below as well.

The home folder isn't read for it, so there is no question about `~/.steam`, other install folders or a home on the network.

`steam.sh` above it and `srt-logger` stay in the session's row. `steam.sh` waits for the client and then ends by itself. It only starts it
again when Steam asks for that with its own exit code, never after a signal.

### 3.1 A game survives Steam

**Exclude recognized games from Steam's action targets on every desktop.** See the limits in section 5. The user, 2026-12-27: "i would think people would
find it quite annoying to lose their game, especially game progress, because they had to kill steam as steam was the one to have an issue,
not their perfectly fine running game".

Seen on the user's Plasma with a Proton game (Dune: Awakening), first read only, then with their own End Task on Steam:

- Steam puts the game into a unit of its own, `app-app1172710.slice/app-steam-app1172710-284149.scope`: its game number, then the PID
  of `reaper`, Steam's wrapper, with everything of the game below it (20 processes).
- `reaper` was a child of Steam's `steam-runtime-supervisor`, so the row of Steam had the game's memory too. But no action reached it:
  the unit names no entry, and nothing inside it is Steam's program.
- End Task ended Steam's 19 processes. "20 skipped for identity, 0 for session", said the message. All 20 went on, now below systemd.
- After that the game was in no app's row (#670).
- **It ran on for two minutes and crashed when the user clicked back into it.** The last lines of its own log ask Steam for the user's purchases
  at that moment. So it probably failed without Steam. Its unit got no signal from Platinum. One try with one game.

So Platinum can spare a game, but not promise that it survives. It must not say so anywhere.

So nothing has to be changed on Plasma to spare a game with such a unit. **A safeguard for a game without one**, as an older Steam or
LXQt might have it (#671): a process whose program ends in `/steamrt64/reaper` or `/ubuntu12_32/reaper`, and everything below it, never counts as
Steam's.

- That holds in Steam's own unit and in the login scope, on the way up from any process towards Steam.
- **It holds in every mount namespace.** Proton games run in a container, and today's code doesn't look at the ancestors of such a process
  inside a unit with a name (`unitOnly`). `reaper` itself may be in one, too. This rule only takes something away, so a wrong match can't
  end anything.
- `reaper` doesn't have to be below Steam. When Steam goes first, it is below systemd and may still be in Steam's unit.
- It is a barrier, not an exclusion: a listed app that was started from below `reaper` keeps its own row.
- If the way up from a process can't be read completely, it gets nothing, as today.
- The rows and the check before an action use the same rule. When something is taken out of a unit, its CPU time can't come from the unit's
  total anymore (`reassigned`).
- The game's own unit (4.1) isn't touched by it. A game without one gets no row and stays with the system or the session.

Steam as a Flatpak keeps its games in its own container, which ends with it. Nothing can be spared there.

**Other launchers with their program in the home folder** aren't covered. A general rule for them would have to guess
from folder names. If more turn up, each needs its own evidence.

## 4. Part 3: the question for apps in the tray (#669)

Only the text of `offerQuit()`. It needs the number of windows that were really asked, not just whether there was one (#675). The steps, buttons, default, focus and checks stay as in [4.3](PLAN-LXQT-GAPS.md#43-the-rule-the-user-picks-the-windows).

After Close Selected, when the chosen windows are gone:

> The window closed, but Discord is still running, perhaps in the system tray.
> Ask it to quit? Unsaved work may be lost.
> [Ask to Quit] [Cancel]

With several asked windows: "The windows closed, but …". It says "the window", not "Discord's window", since the user may have
ticked another app's.

Without a window that was asked, that is with none to show, after None of These, or if the chosen ones were gone before they could be asked:

> Discord is still running, perhaps in the system tray. Platinum Task Manager can't see whether it has another window open.
> Ask it to quit? Unsaved work may be lost.

The text for processes that can't be verified (End Task) stays.

**Not without the question.** On KWin, Platinum knows the process of every window and can tell that none is left. On labwc
a hidden window with unsaved work can't be ruled out (#642). A tray icon wouldn't rule it out either.

## 4.1 Part 4: a row for a Steam game (#670)

A running game gets a row of its own, on every desktop, while Steam runs and after it.

- **Which.** A unit named `app-steam-app<number>-<PID>.scope`, only digits in both places, below `app.slice`. All its processes are the game's, also
  those in its container, as with any unit that names an app. The unit is the evidence, so nothing is guessed from names of programs or windows.
- **Its name and icon**, the first of these:
  1. A visible entry whose whole command is `steam steam://rungameid/<number>`. Steam makes one when the user wants a shortcut.
     If several fit, the first by ID, since they all mean the same game.
  2. The name of the game's folder, for example "DuneAwakening", with Steam's icon. It comes from the command of `reaper`: the last word that
     begins with `/` and has `/steamapps/common/<folder>/` in it. An earlier one can be Steam's own runtime. Only if the PID in the
     unit's name is a process of that unit, belongs to the user, and is `reaper` by the path in 3.1. Control characters and the ones that
     turn the direction of text are left out, and a folder that is empty or longer than 100 characters doesn't count.
  3. "Steam game <number>", with Steam's icon.

  **No file of Steam's is read.** The third version took the name from `appmanifest_<number>.acf`. That needs a guard against slow drives, a parser and
  a memory for failures (#673), only for a nicer name when there is no shortcut. The folder is enough. The command is read once
  for each game, and kept, also when there was nothing to find. For an action only the unit's number counts, never the name.
- **Its ID** is `steam/<number>`. No menu entry can have a `/` in its ID, so it can't be mistaken for one (#672). The unit's name is compared before
  the search for an entry. Every place that asks for an entry's name today, to show or to act, has to know these rows as well.
- **Its memory and CPU** go to its own row, no longer to Steam's.
- **End Task** works on it as on any app with a unit of its own, with the same checks. The game's number comes from the unit
  again for each action. Ending the game leaves Steam alone, and the other way round.
- **Close** on a Steam game's row only asks its windows to close and **never sends `SIGTERM`** afterwards — not after the 2-second
  wait on KWin and not through "Ask to Quit" on labwc (user, 2026-12-27), because a game may still be saving after its window is gone.
  On KWin, once its windows are asked and gone (or after the window wait), Close stops without entering the 2-second grace wait or
  calling `signalClose()`. On labwc, the picker hides **None of These**, and Close stops after asking the chosen windows without
  calling `offerQuit()`. If the game has no open window to close (no windows and no unverified window on KWin, or no windows to show
  on labwc), Close stops without signalling and shows a plain OK message saying the game has no open windows and End Task is there if
  it stays running. Keep this check separate from `drawsDesktop()` so a Steam game never inherits PCManFM-Qt's desktop-component
  warning or message, and guard `offerQuit()` and `signalClose()` as well. If the game keeps running after its window closes, its row
  stays and End Task is there for it.
- **On labwc** the window of a Proton game is called `steam_app_<number>`. It means that game's row, also when an entry has this as its
  `StartupWMClass`. For Steam and every other app it is clearly another app's window, so it isn't in their list (#672). A native game's
  window is "unknown app", and the user picks it.
- **Shortcuts to games no longer make Steam's name ambiguous** (#672). Their command is `steam` too, so today one shortcut is enough that Steam's
  window counts as "several possible apps", in the question for every app. Then Close stops without a word when only that window is
  left. An entry whose whole command is `steam steam://rungameid/<number>` gives no window name from its program. It keeps its ID
  and `StartupWMClass`. **Only these entries.** For others, such as a browser's web apps, the name stays ambiguous, as tested today.
- **The Processes page** shows the same owner.
- **The question before End Task on Steam** says so if a Steam game has a row at that moment:
  "Dune: Awakening won't be ended, but it may stop working without Steam. Save your progress first if you can." With several games: "Running
  games won't be ended, but they may stop working without Steam. …". Buttons and default stay. It goes by the ID `steam`, not the name.
  "Ask to Quit" on labwc ends Steam as well, so its question says the same (#675).
- "20 skipped for identity" doesn't come up for Steam anymore, since the game isn't in its row.

The feature freeze (decision 44) stays. The user approved game rows during the freeze (decision 49).

## 5. What stays wrong

- Wine's helpers count as the session for a few seconds after Paint.NET ends.
- A shell launcher whose first line has an option (`#!/bin/sh -e`), or that is started by a relative path, isn't recognized.
- A program elsewhere whose path ends in `/steamrt64/steam` would count as Steam. It would have to be put there on purpose, and only
  adds itself and what it starts.
- A game that Steam starts without a unit of its own has no row. If its `reaper` is gone but the game isn't, it counts as Steam's again.
- Without a shortcut a game has its folder's name, which can differ from the title.
- After Close Selected, Platinum still ends without a word if another listed window stays open (4.3). The user didn't see it.

## 6. Tests

Each on both pages, and with the check before Close and End Task. For each rule, a test has to be seen failing without it.

1. Paint.NET as in section 1: `bash` and `Main/UI` in the row, the detached helpers not.
2. Not recognized: a login shell with a script, a hidden shell, a shell in Chromium's unit, a script over 16 kB, `bash -c`, an option before the path, a relative path, a path as the second argument, `busybox sh /path`, two entries with
   the same script, a script of an entry that only uses a shared program, a Python file under `bash`, a shell script under Python, a terminal's
   tab, another mount namespace, and a script on a blocked mount.
3. `#!/bin/sh`, `#!/bin/bash` and `#!/usr/bin/env bash`, each with `bash` as the program.
4. A shell that changes its command after preparation gets no signal, and its windows aren't asked on KWin.
5. A recognized script that starts another listed app: that app keeps its row, and End Task on the first leaves it alone.
6. Steam as in section 1, with both paths. Not: `…/mysteamrt64/steam`, `…/steamrt64/steam2`, no entry `steam`, a hidden entry, another
   mount namespace, another unit.
7. Steam and a game as in 3.1, on Plasma and in the login scope: two rows, and no action on one reaches the other. The same after Steam is gone.
   The game in Steam's own unit, below `reaper`: no action on Steam reaches it. The same with the game in a container, with `reaper` in one,
   with `reaper` below systemd, and with ` (deleted)`. A listed app below `reaper` keeps its row. Steam's CPU time is without the game's.
   A tree that changes between preparation and signal: nothing is sent to the game.
8. The game's name from an entry, from the folder, and from the number. The folder with Steam's runtime before it, in an option
   (`--x=/…`), and with control characters. A PID that isn't in the unit, or isn't `reaper`. Not a game: letters in the number, no PID, another
   slice. An entry with the ID `steam_app_<number>` stays its own. The command is read once, also after a failure, and never for an action. An entry with more words than the address doesn't name the game.
   The question before End Task on Steam with no game, one and several, and on another app with a game open.
9. The texts of section 4: one window, several, two ticked with only one or none really asked, None of These, no window. On labwc with a shortcut to a game: Steam's
   window is ticked for Steam, and listed neither for the game nor for others. The game's window is ticked for the game and not listed for Steam. Cancel stays the default.
10. The saved sessions: the ones of 2026-12-26 and of Plasma keep every row, process by process. The captures of 2026-12-27 gain only Steam and
   Paint.NET. They have no command, so Paint.NET's is made up from the script. Fixtures in the repository are made up and
   short, never copies.
11. Without a Steam game, Plasma without a login scope reads nothing more, shown by the test that is there.
12. Close on a Steam game's row never sends `SIGTERM`, with a recording sender: on KWin after its verified window closes (stops without
    the 2-second grace wait or a signal) and with no open window (plain OK message, no signal); on labwc after the chosen window closes
    (no "Ask to Quit", no signal), with no windows to show (plain OK message, no "Ask to Quit", no signal), and with only an unrelated
    unknown window (no **None of These** button, no signal). End Task on the game still signals its verified processes, and Processes
    gives it no desktop-component warning.

A live try only in an isolated labwc with its own bus, home and unit. Steam isn't started for it, since it would download itself and want a
login: a small program at `…/steamrt64/steam` in a private home stands in. The same goes for Paint.NET, with a script that starts `sleep`. Never the user's own apps.

## 7. Cost

Expected: one more short read for each shell in the login scope when it is new, and a comparison of names. For part 4 a comparison per unit, and one read of `reaper`'s command per new game without a shortcut. Measure what AGENTS.md
asks for, with the saved sessions before and after, and the size. Expected growth is below 16 kB. If it is more, find out
why before the user is asked. This comes on top of the cost of #640, #641 and #657, which the user hadn't decided on then. All of it was accepted on 2026-12-27.

## 8. Agreed order

1. Codex checks this plan against the code, above all parts 1, 2 and 4: can a process be ended that isn't the app's? A correction that
   makes a rule narrower goes into the plan and is built. **If a rule would have to become wider, or an action would reach other
   processes than described here, stop and ask the user.**
2. Build, tests in `build/release` and in `build/asan` with leak checking, measurements, `build/system`.
3. Records: this plan, `docs/README.md`, [WORKAROUNDS.md](../WORKAROUNDS.md) for the Steam rule, the daily files, the register, the index, `PLAN.md`.
   #668 to #675 go to Code recheck.
4. Gemini audits. Then the user installs it and tries it on LXQt: Paint.NET and Steam listed with KWin and with labwc, Close and
   End Task on both, the new text with Audacious in the tray, a game in its own row that End Task on Steam doesn't end (also on Plasma; it may stop by itself later), and KeePassXC, Meld and Heroic listed.

## Implementation checks, 2026-12-27

The user approved all four parts during the freeze, including window-only Close on games.
The check against the working tree narrows the following cases.

- Shell evidence requires an exact supported interpreter line without options, a complete script of at most 16 KiB, a readable kernel program and a verified host mount. A cached login match cannot follow the process into Chromium's scope.
- Check Steam ancestry even beyond the nearest launcher. Neither an unreadable link in the chain, a cycle, a hidden executable nor a process crossing a game unit gives positive proof for Steam. Drop uncertain Steam members from both pages and repeat the check with fresh evidence for the action, including on KWin with a named Steam unit. Check Steam again before individual signals. The checks are snapshots, not atomic with a window request or signal.
- Only membership in the exact game unit supplies a game ID. A named launcher inside cannot divert its processes, and children in another unit cannot inherit that ID. Never use the game's name, command or menu entry for action proof. Keep the existing owner, display, pidfd and executable checks.
- On labwc keep identified game windows out of other pickers even if their parent has a conflicting name. A user can still select a native game's unidentified window. Section 5's limit for a game without either form of evidence still applies.
- The Steam walk ends at the verified Wayland socket owner in a login scope. This is above the app. It cannot be a Steam target. The December 27 replay shows labwc itself hides its executable.
- KWin can veto a Steam or game Close when its window ID identifies the other party even if the reported PID matches. The name cannot add a target. A final guard in the signal worker also refuses SIGTERM for a game.
- A parent missing from the inventory cannot establish a unit boundary on its own. Before a Steam action, require a readable outside cgroup for a non-init parent at that boundary and reject a visible reaper there. The same-unit omission fixture otherwise admits a game process that looks like a Steam launcher (#671).

## Narrower checks after the Steam action audit, 2026-12-27

[Self-audit](../audits/2026/12/27.md#2026-12-27-codex-gpt-6--steam-action-audit). These checks supersede the earlier stopping rule at the first outside cgroup.

- **#671 and #679.** Walk beyond the inventory, across readable outside parents, up to PID 1 or the verified compositor. Reject a missing link, an unlisted member of a monitored unit, a cycle, a game unit or a reaper. A private executable normally stops proof. The user manager can adopt launchers. For an outside parent whose executable access is denied, require the user's exact manager init.scope, the user's UID, comm systemd and parent PID 1. It cannot become an action target through this check. Keep successful and failed ancestor results within one snapshot only. Every Steam signal still checks a new tree.
- **#676.** The client safeguards also restrict existing rows with the IDs steam, com.valvesoftware.Steam and steam_steam, ignoring case. They do not introduce any new way to identify a process as Steam. The login launcher rule still needs the original exact entry. Shared container teardown, unknown packaging IDs and games without either marker remain limits.
- **#677.** A KWin client window must also match its row ID, ignoring case and a trailing .desktop. A native game can use another ID. Reject conflicting client or numeric game evidence. Before asking the first window, save the handles, PIDs and names. Check the process again on the worker before every request and compare the live model with the saved evidence. Cancel if verification fails. A new or unfamiliar client ID may prevent Close. The last check and window delivery cannot be atomic.
- **#674 and #678.** No hidden direct-program match through a shell script. For visible shell evidence, require the same root device and inode as Platinum as well as the same mount namespace. An unreadable or different root gives no proof. Repeat for actions.

## KWin wrapper exception and game labels, 2026-12-27

- **#680 and #668.** The user approved this exception to the hidden ancestor rule. Pass through an access-denied `kwin_wayland` only when its direct parent is the Wayland socket peer running `/usr/bin/kwin_wayland_wrapper`. Check the UID and login scope of both processes. Keep both out of Steam targets. All other evidence, including game exclusions and fresh action checks, still applies.
- **#681.** Invalidate cached game names and icons with the desktop index. With incomplete watches and a cached game, check stamps before reusing Processes labels. A changed shortcut can affect display only.
