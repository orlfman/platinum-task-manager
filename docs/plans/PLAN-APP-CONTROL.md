# Plan: Close Application and End Task for every app

Started 2026-12-07 by Claude Code (Claude Opus 5.5) at the user's
request. Decision 27. Revised the same day after Gemini's audit
(`AUDIT.md` #128–#134), with the user's call on autostarted apps.
Built in `f8a7aab`, `b625e57` and `d3ca6bd`.

## 1. Today

- Close Application and End Task both start from the app's **open
  windows**. `applicationWindows()` (`aboutwindow.cpp:1705`) keeps only
  task-model windows whose PID is in the row and whose app ID equals
  the row's ID. With no window both items are greyed out, and
  `prepareEndTask()` (`appcontrol.cpp`) has no anchor anyway. The rule
  came over from the theme's About This Computer window, and no audit
  finding depends on it.
- `selectedApplication()` (`aboutwindow.cpp:1690`) returns no app for:
  - the System row (empty ID);
  - the task manager's own row (`io.github.orlfman.PlatinumTaskManager`);
  - any fixture root other than `/`.

  `applicationWindows()` and `prepareEndTask()` also skip `getpid()`
  (#134).
- The System row (the distro name, "CachyOS" here) is the only row with
  an empty app ID (`systemdata.cpp:2358`). It holds everything not
  attributed to an app. Decision 24 greys both items out on it.
- **Session-critical processes are never app rows.** On this desktop,
  KWin, plasmashell, D-Bus, kded, ksmserver, PipeWire and the portals run
  in `session.slice`, which the sampler never walks. `systemd --user`
  runs in `init.scope`. Units in `app.slice` that aren't `app-*` go to
  System (verified by Gemini, 2026-12-07).
- **Autostart:** `excludedUnit()` (`systemdata.cpp:1348`) sends every
  `app-*@autostart.service` unit to System. That's how Plasma runs XDG
  autostart entries: the system's own entries (`/etc/xdg/autostart`)
  and apps the user sets to start at login (`~/.config/autostart`), like
  Steam's or Discord's start-at-login option.
- **Electron apps wipe their environment block.** Read-only, 2026-12-07:
  ChatGPT's and Antigravity's processes have 0–13 readable bytes out of
  about 2 KB, so neither has `WAYLAND_DISPLAY` or `DISPLAY`. Steam and
  Firefox keep theirs. Today's display check excuses an empty display
  only for window anchors, so End Task on an Electron app skips its
  helpers (#129).

What the user hit. Steam, Antigravity and ChatGPT were minimized to the
system tray, so both items were greyed out. A read-only probe of
Plasma's `WindowTasksModel` listed no window for any of them. Their
processes, read live:

| App | Units | Notes |
| --- | --- | --- |
| Steam | one `app-steam@….service` | A bash wrapper, two `steam` clients, the runtime helpers (`srt-*`, `pv-adverb`) and nine `steamwebhelper`s. |
| Antigravity | `app-antigravity-<pid>.scope` + `app-antigravity@….service` | Main process and language server in the scope, zygote and helpers in the service. |
| ChatGPT | `app-org.chromium.Chromium-<pid>.scope` + `app-chatgpt@….service` | The scope, **named for Chromium**, holds the main `/usr/lib/chatgpt/ChatGPT` ×3, its bundled `codex` ×2, `plasma-browser-integration-host` and a `node` under `~/.config/chromium/`. The helpers sit in the ChatGPT service. No Chromium desktop entry is installed, so today the scope is unmatched and attributed to ChatGPT by ancestry. |

## 2. The user's decisions (2026-12-07, decision 27)

1. **Every app row** in the list supports both Close Application (ask the
   app to quit) and End Task (force it to quit), with or without a
   window. "Full support."
2. **The only exception is the System row** (the distro name). Both items
   stay greyed out there.
3. **The task manager's own row** supports both too.
4. **Close Application asks; End Task forces.** Close never escalates to
   a force quit on its own.
5. **Apps started at login get their own rows** when they're normal apps:
   their desktop entry is visible in the app menu. Hidden desktop parts
   stay in System (after #132). On this desktop every system autostart
   entry is hidden (`NoDisplay=true`), the Cachy-Update tray included, so
   nothing changes here until the user sets an app like Steam or Discord
   to start at login.

The goal is no confusion: if an app shows in the list, the right-click
menu and Delete work on it.

## 3. Which processes belong to which row

A row sets the upper limit for an action. Memory and CPU can include
processes whose identity cannot be proved well enough to signal them.

### 3.1 Another app's processes inside a unit

A unit can hold processes of more than one app:
- ChatGPT's main process sits in a scope named for Chromium.
- An app started from a terminal can land in the terminal's scope.

Rule: a process belongs to the **nearest** app, starting with itself and
going up through its ancestors in the same unit (#541). An app is
recognised by an executable that **uniquely** belongs to a **listed** app.
"Uniquely belongs" uses the same lookup as `attributeProcesses()`: exact
launcher, then wrapper directory, with a unique ID each time. The directory
only counts for a program that has no entry at all. A launcher that
isn't found in `PATH` identifies nothing, because its bare name would match
a program in any folder (#553). An entry whose `Exec` has an argument that isn't an option or a field code
(`sh -c …`, `python3 script`, `flatpak run …`, `wine …`, `steam steam://…`) only
runs something else, so its program identifies nothing. The same goes for web
apps (`--app=`, `--app-id=`), an option with a path or an address in it
(`-e/usr/bin/htop`, `--profile=/srv/mail`), the login shells in `/etc/shells`,
`/usr/bin/snap`, which all snaps share, and a list of runtimes and openers such
as Python, Java, Node, Electron, Wine and `xdg-open` (`runtimeProgram()`),
whatever their arguments, because an option or a file can name what runs
(#553). The list can't be complete. A runtime that isn't on it and gets no such
argument still counts.

If several entries start one program and exactly one of them is plain (no
arguments except field codes), that one identifies it. The others are variants,
like a browser's profile. With no plain entry, or with two, none does.

A variant, or an entry that identifies nothing, still counts in its own unit. In
the unit of a browser's profile, or with proof of it as below, the browser's
program belongs to the profile's app (#553). This only holds where the program
would name another app, so a runtime that a browser starts stays with the
browser. The entry's own programs are the one in `Exec`, the one that its start
script runs, and those next to that script that have no entry. A start script
is a shell script. Its last `exec` line that leads to a file counts, also through
another script. A path below a variable is looked for next to the script
(`"$HERE/chrome"`). Nothing is run, and what is found never identifies an
app elsewhere. With proof, only the unit that holds the proven process counts. The
same program in a unit of its own is another instance and belongs to the plain
entry.

**Units of terminals (#559).** Terminals built on VTE can give every tab a
`vte-spawn-<uuid>.scope`, and tmux every pane a `tmux-spawn-<uuid>.scope`.
- In a slice with an app's name, like `app-org.gnome.Terminal.slice`, units without
  an `app-` name belong to that app, for rows and for actions.
- Otherwise a tab's unit names nobody. The nearest app above counts for the rows,
  but gets no right to end what is in the tab. An app started there has its own
  row and can be ended.
- A tmux session can move to another terminal while its server stays in the old
  one. So nothing above a pane counts. An app in it has its own row, the rest stays
  with System.
- D-Bus services (`dbus-*`, `app-dbus*`), unknown autostarted apps and all other
  units stay with System.

Whatever a D-Bus service started stays with System, unless it's in a unit that
names an app, or has proof of such a unit as below.

- **Children with no app entry of their own stay with the unit's app.**
  A game started through Steam (`steam://`) has no launcher entry of its
  own, so it stays in Steam's row and End Task on Steam ends it too. The
  confirmation already warns about unsaved work.
- **Flatpak and Snap units are exempt.** Their executables are paths
  inside the sandbox, so they're never compared with host entries.
  Exempt `app-flatpak-*` and `snap.*` units. A process whose mount
  namespace differs from the task manager's has no launcher anywhere, with or
  without units (#543). On a kernel without mount namespaces all paths count.
  In a unit that names an app it stays with that app, but an action leaves
  it alone below a hidden process that names another app (#544). Its program is
  also found in a command line that is one string with spaces, with or without
  zeros at the end. The shortest beginning that is a file counts, or the first
  word if there is none (#555, #558).
- **A hidden process has no path to compare,** so it goes to the nearest app
  above it, or to the unit's (#547).
- **A main process that moved out (#534, 2026-12-23).** Chromium and Electron
  move their first process to a scope with its own PID in the name, often
  `app-org.chromium.Chromium-<pid>.scope`. On a shared Electron it has no
  launcher of its own either, as with Bitwarden from the Arch package. A child
  inherits its parent's unit, so its children's unit shows where it was
  started. It belongs to that unit's app if:
  - the scope names no installed app and carries the process's own PID;
  - it has a direct child in a unit that names an app and isn't sandboxed, and
    that child is **one of Chromium's helpers** (#555):
    - the first option on its command line is `--type=` with `zygote`,
      `utility`, `gpu-process` or `renderer`. The command line stays readable,
      as separate words or as one string with spaces. No app's first process has
      that. A later option, another kind or a file name doesn't count;
    - it runs the same program in the same mount namespace. If the main process
      hides its program, their names in `comm` have to match. A helper that hides
      while its main process doesn't proves nothing;
    - the unit isn't named after the helper itself.

    The main process belongs to the app of that helper. That's the unit's app,
    or the helper's own if it has a launcher, as with an app started from a
    terminal. Any other child proves nothing, not even on the same Electron,
    because its unit can have been made for it. Helpers of two apps prove
    nothing either. Until a helper runs its own command it looks like its main
    process, so its command line is read for every sample, until one helper has
    proven it (#557).

  This is as good as still being in that unit, so whatever is above it
  doesn't matter, not even a D-Bus service. That holds for a process with a
  launcher of its own too: it keeps its own app, as it would inside the unit,
  and the proof only ends the search above it (#552). Without the child it's
  under the D-Bus service again. With one moved process inside another, the
  nearest proof counts (#540). Proof doesn't need any launchers (#550).

  `app-org.chromium.Chromium-<pid>.scope` never names an app, because Electron
  uses that name by default. It doesn't matter if Chromium is installed,
  hidden or running, or if the first process is still there (#536, #542, #546).

  Other processes in that scope follow the nearest app, so a browser started
  from an editor's terminal keeps its own row (#535).

  Before every action, a process in a unit that names no app has to be in the
  row that is built again from nothing remembered: units, programs, mount
  namespaces, ancestors and desktop entries (#537). Units that name an app
  answer by themselves. The processes of the row are only the upper limit on what
  can get a signal. This happens once per batch of signals. Between two signals
  it would be wrong, because ending the first process removes the proof for
  the others (#545). So a menu entry, a start script or a link in a
  command that changes after the check isn't noticed, and the remaining signals
  can reach a process that now belongs to another app (#694, #707). Medians from
  the first to the last signal were 0.1–0.25 ms for 18 to 24 processes and
  0.4–0.5 ms for 100. That is no limit: the worker can be delayed at any point
  ([measurements](../performance/2026/12/28.md#2026-12-28-codex-gpt-6--signal-rollback-recheck), #710). A look
  for changed entries in between missed some changes and skipped helpers, and
  was taken back. The user [accepted this](../audits/2026/12/28.md#2026-12-28-user-with-claude-code-claude-opus-56--changes-during-a-signal-batch-accepted-694-707):
  the targets are bound before the check, so a changed file doesn't change what
  they are. Only one that starts itself again in place could have become another
  app's.
- **ChatGPT, with or without Chromium installed:** every process in the
  table lands in ChatGPT's row, main process, `codex` and `node`
  included. Chromium's row, if there is one, holds only Chromium's own
  processes.

**Cost (#131).** The idle path must not grow:
- Check executables in every matched, non-sandboxed unit, single-process
  and single-executable units included (#135). An earlier version
  limited the check to units holding more than one executable, which let
  a mislabelled unit holding only one app's processes stay in the wrong
  row.
- Cache each process's executable and owner by PID, start time, name and
  the stack address in `/proc/<pid>/stat` (field 28, `startstack`), alongside
  the existing CPU cache, so a steady tick reads nothing new. The address moves
  with every `exec` and is 0 once a process hides (#551).
- Build the launcher index when desktop files change, through the
  existing `desktopFilesChanged()` watch, not on every tick.
- Measure Applications idle, wakeups and worker time per tick against
  the base commit.

### 3.2 Autostarted apps (decision 27.5)

An `app-<id>@autostart.service` unit counts as an app row when `<id>`
resolves to a desktop entry that passes `visibleApp()`: application
type, a name, not `Hidden`, not `NoDisplay`, and the right
`OnlyShowIn`/`NotShowIn`. Resolve it through the same `m_entries` used
for the other units. Everything else under `@autostart.service` stays
excluded (System), as today. `app-dbus*` units stay excluded.

### 3.3 The display's login scope (#606, #637)

With a systemd user manager, also consider the login scope of the Wayland
socket's owner when its UID and cgroup path match the current user. Resolve
it once on the worker. A wrapper under the manager on standard Plasma
selects no login scope. Ignore other logins and the session number in the
environment. Without a manager only the system row remains.

Treat the scope and its subgroups as one unnamed unit. Its number never
identifies an app process. Kwi and Konsole can each span that scope and an
app unit. Both pages group by app ID and Processes watches both trees.
A PID seen in two units goes into `excluded` for that inventory, even when
the units name the same app. The next inventory starts afresh.

## 4. Which processes an action may touch

Signalling the wrong process is still a P1 (`AGENTS.md`, Accuracy
rules). The window anchor is gone. The targets are the row's own
verified processes, after section 3. A process is a target only if all
of these hold. They're checked on the worker when the action is
prepared, and again through its pidfd right before **every** signal,
`SIGTERM` and `SIGKILL` alike:

- It's in the selected row's `pids`, and isn't PID 1 or a kernel thread.
  The task manager's own process is a target only from its own row
  (section 7).
- It's owned by the current user.
- Its unit still contains it. For a login scope, rebuild attribution and
  verify the nearest app again. Where the first outside parent supplies
  the answer, check its owner, executable, namespace, hidden-app and
  terminal rules in its own unit, the first non-slice below `app.slice`.
  Reject the dependent process if any check fails. The parent needs its
  own selection to become a target. Discard any PID excluded in the fresh
  inventory, including targets checked before that inventory was needed.
- Real app rows now supply a unit for every PID. The executable-only
  path (`controlExecutables`, empty scope, `matchesIdentity()`) remains
  for constructed rows in tests. It can go after those tests are adapted.
- **Session (#129):**
  - Read **both** `WAYLAND_DISPLAY` (resolved against `XDG_RUNTIME_DIR`
    as today) and `DISPLAY` from its environment. If either is present
    and differs from this session's value, it's not a target.
  - If neither is present (Electron's wiped block, or a windowless
    background process), it's a target only if the user has **exactly
    one graphical session**. Read that from logind (`sd_uid_get_sessions`
    plus each session's type, or `/run/systemd/users/<uid>`) on demand,
    during preparation only. With more than one, skip it and report it.
    This applies to scoped and executable-verified processes alike.
  - This also fixes today's skip of Electron helpers.

- **Processes that hide themselves (#530, 2026-12-23).** Password managers
  such as KeePassXC and Bitwarden set `PR_SET_DUMPABLE` to 0, so `exe`,
  `environ` and `ns/mnt` can't be read. Only a refusal (`EACCES` or `EPERM`)
  gets these rules. Any other error still fails the check.
  - **Identity:** `comm` and a hash of the first 4 KiB of the command line, as on
    the Processes page, plus the real, effective and saved uid. The pidfd
    keeps the PID. Hiding or showing the executable after preparation
    counts as a change.
  - **Session:** treated like an empty environment, so it needs exactly
    one graphical session.
  - **Membership:** its unit, as for other processes. `argv[0]` and `comm`
    can be made up, so they never add a process to a row. If either names
    only other apps' launchers than the row's, that process and its children
    are left alone, also when it names the app of the unit (#539). A full path
    that is a launcher decides over an equal file name (#538).
    An app started from a terminal is the example: ending the terminal
    must not end the password manager. This holds in units that name no
    installed app too (#533). A path in `/proc`, such as Chromium's
    `/proc/self/exe`, says nothing and is ignored (#532).
  - Without a unit it's never a target, because only the executable could
    prove membership.

**LXQt file manager.** Close on `pcmanfm-qt` asks file windows to close
and never signals the row. Preserve the unverified-window refusal. With a
usable list and no window to ask, explain immediately why the process
stays. Without a list, offer End Task as usual. End Task still requires its
own confirmation and checks. See [the LXQt plan](PLAN-LXQT-APPS.md).

**Processes warning (#630).** In graphical login scopes keep the desktop
warning for display servers and their ancestry, PCManFM-Qt on LXQt, and
any uncertain result. Only a fresh attribution to an ordinary app removes
it. This check grants no permission to signal an app row.

Preparation runs on the worker when the user acts, never on the idle
path. Any lookup it needs beyond `AppMemory` is built there or taken
from section 3.1's cache. Processes that fail a check are skipped,
never signalled, and the result messages report them.

Tray icons aren't needed. The unit, owner, session, executable and
pidfd checks prove more than a tray icon would. Don't add a
StatusNotifier dependency.

## 5. Close Application (ask to quit)

One pending Close per app. It runs as a small state machine with
single-shot timers. There's no polling: pidfds are checked at each
deadline, and a `QSocketNotifier` per pidfd is allowed if measured.

1. **Prepare.** Prepare the targets on the worker (section 4), keeping
   their pidfds. If none verify, show the same message End Task gives,
   "No running processes for %1 could be verified in this session.", and
   stop (#132).
2. **Settle the window list.** Load the plugin on demand and create
   `m_tasks` if needed. Wait for our own PID and 100 ms of quiet after
   creation, a row count change or the first sight of our PID, up to 1 s
   in total. A missing plugin or a list still missing our PID stops Close
   ([window list plan](PLAN-CLOSE-WINDOW-LIST.md), #603 and #607).
3. **App with windows.** Check our own PID again before starting and
   before each `requestClose`. Ask each verified, closable window to close
   and wait up to about 3 s for the windows to go.
   - **A window of the app that can't be verified:** it can't be asked, so
     nothing gets a signal while it's open. If no other window was asked to
     close, a message says why. A new one that opens while Close waits
     cancels it, even if it closes again. One that was already open can still
     go along with the others until the deadline (#554). A window counts if its
     process was in the row when Close started, is in the row now (checked again
     with every sample), or if its
     app ID is the row's. The ID only holds a signal back. It never makes
     Close ask a window.
   - **A window is still open at the deadline** (the app is asking about
     unsaved work, for example): stop. Release the pidfds. Nothing more
     happens, and the user can answer the app or act again.
   - **All windows are gone:** go to step 5.
4. **App with no windows** (tray-only or background) goes to step 5
   only with a working list.
5. **Grace, then the polite quit.** Wait up to about 2 s for the
   targets to exit on their own. Check our PID before advancing at either
   deadline, even without a model change. Send `SIGTERM` to those still alive,
   re-checking each one. Signal parents before children so Electron's
   main and Steam's client hear first. Then the Close is done.
6. **Never escalate.** No automatic `SIGKILL`. If the app ignores it, it
   stays listed and End Task is there.

A pending Close is **cancelled** without sending a signal when:
- a window of the app appears during step 3's or step 5's wait;
- End Task starts on the same app;
- Close is pressed again on the same app (it restarts from step 1);
- the window is torn down (`~AboutWindow()`, #57).

Selection changes, page switches and minimizing keep Close running.
Hiding our window on Wayland removes its row and stops a pending Close.
Quitting cancels the requests first, without a message.

After settling, check our own row first on every change. A single loss
stops all requests using the list, including any signals the worker can
still cancel. Release the list and timer immediately. Requests still in
preparation get a fresh list and wait. Otherwise the last request
releases the list.

One message covers the stopped requests. It distinguishes a failure
before asking any windows, a stop after asking windows, and a stop where
a signal may already have been sent. The last case takes precedence.
Only a single app with no End Task underway gets End Task and Cancel
(default and Escape). Otherwise show OK. End Task looks up the original
ID on the current list of apps, even on another page, and verifies the
current processes before asking its usual question. If that app is gone
the button does nothing.

## 6. End Task (force)

- Enabled on every app row except the System row, and except while an
  End Task is already running (`m_endingTask`). Enabling the items no
  longer needs the window model. Moving off it must make the menu
  cheaper, so measure that.
- Delete opens the same confirmation, with Cancel as the default (#82).
- After confirmation it sends `SIGKILL` through the prepared pidfds,
  re-checking each process. It cancels a pending Close on the same app.
- Same messages as today, including "No running processes for %1 could
  be verified in this session." On the user's desktop, report which
  rows, if any, hit it.

## 7. The task manager's own row

- **Which row** is decided by the task manager's app ID and the presence
  of `getpid()` in its `pids` (#134). Other instances in the same row
  are signalled first by End Task. Rows with an empty ID stay excluded.
- **Close Application:** quit normally, like Settings → Quit. The
  normal `close()` teardown runs (#57). With one process, quit immediately.
  With several, ask the other verified windows first if the list works.
  If it fails, quit silently. Close never signals these other processes.
- **End Task:** the same confirmation. After the dialog closes, end any
  other verified instances in the row, then `SIGKILL` its own PID. This
  skips `~AboutWindow()` and any in-flight worker task, such as a
  screenshot being saved. That's what End Task means. Say so in the
  code comment.
- Tests must not kill the test runner. Inject the self-kill and quit
  calls.

## 8. Performance

The primary goal still applies (`AGENTS.md`, Performance rules).
Measure each of these with paired Release runs against the base commit,
and record them in `docs/PERFORMANCE.md`:

- Applications idle: process, GUI and worker CPU, wakeups and RSS,
  after section 3's cache. Expected unchanged.
- Worker time per Applications tick, on this desktop and on a fixture
  with a multi-app unit.
- Right-click menu open and Delete-to-confirmation latency, without the
  window model. Expected cheaper.
- Preparation wall and CPU time for a Steam-sized row (about 30
  processes), a split app, and the logind lookup.
- A full Close sequence: the settle, timers and window model lifetime.

Report any regression with numbers and a reason. It needs the user's OK.

## 9. Tests and checks

**Test seams (#133):**
- `appcontrol` gets an injectable process source and signal sender:
  - the `/proc` root;
  - the uid;
  - logind sessions;
  - pidfd open and send.
- `selectedApplication()` gets a test seam for fixture roots, so
  offscreen tests can enable actions and drive Delete.
- **Real signals only on test-owned processes:** spawn `QProcess`
  children, as `endTaskKeepsVerifiedProcessIdentity` does. Use the
  test's own cgroup from `/proc/self/cgroup` as the children's scope,
  with a sibling child on a non-matching scope that must keep running.
- **Never** use `systemd-run` or anything else that talks to the user's
  systemd manager, and **never** signal the user's real processes.

**Cases:**
- Attribution (3.1):
  - The ChatGPT-shaped scope with and without a Chromium entry: every
    ChatGPT process, `codex` and `node` included, is in ChatGPT's row
    and never in Chromium's.
  - A terminal scope holding another listed app and its children.
  - A Steam-shaped service with a game child that has no entry of its
    own: the game stays with Steam.
  - A Flatpak unit beside a host entry with a matching path: the Flatpak
    keeps all its processes.
  - The idle cache: a steady tick reads no executables.
- Autostart (3.2): a visible entry becomes a row. Hidden ones
  (`NoDisplay`, `Hidden`, wrong `OnlyShowIn`) stay in System.
  `app-dbus*` units stay excluded.
- Targets (4):
  - The System row has both items disabled. Every other row has both
    enabled, with and without windows.
  - Another user's process in the unit is skipped.
  - A process naming another display, or `DISPLAY` against a Wayland
    session and the reverse, is skipped.
  - A process with no display variable passes with one graphical
    session and is skipped with two.
  - An executable or PID swap between preparation and signal is skipped
    by the pidfd re-check, for `SIGTERM` and `SIGKILL`.
  - A split app (Antigravity-shaped) loses every process.
- Close (5):
  - Windows close, then the polite quit.
  - Windows close and the app exits in the grace, so no signal.
  - A window stays open, so it stops and releases the pidfds.
  - No windows gives the polite quit after the settle.
  - The window model is empty at first and fills within the settle, so
    the windows are asked first.
  - A window reappears in the grace, which cancels it.
  - End Task during a pending Close, a second Close, and teardown during
    a pending Close: no signal after teardown.
  - A selection change, page switch or minimize leaves Close running.
    Hiding the window on Wayland removes our row and stops it.
  - [Window list tests](PLAN-CLOSE-WINDOW-LIST.md#4-tests) cover missing
    and lost lists, concurrent requests and the End Task button.
  - Zero verified targets shows the message.
- Own row (7):
  - Close quits.
  - End Task ends the other instances first, then reaches the injected
    self-kill.
  - No other row ever includes the task manager.
- **Existing tests change on purpose.** These assert today's
  window-anchored rules:
  - the disabled fixture rows at `tests/aboutwindow-test.cpp:1719`,
    `:2535` and `:2980`;
  - the `unassociated` exclusion in `endTaskKeepsVerifiedProcessIdentity`
    (`:4014–4042`).

  Update each to the new rule, with the reason in the commit. Never
  loosen them.

**Checks:**
- Release with zero warnings and `ctest --test-dir build/release`.
- `ctest --test-dir build/asan` with leak checking.
- Native KWin with test-owned apps: one in the tray only, one with a
  window that closes to the tray, and one that asks before closing.

**The user's desktop check** after install, with the real apps:
- Steam, Antigravity and ChatGPT from the tray: Close, then End Task.
- Firefox with a window.
- The System row and the task manager's own row.
- Optionally, Steam set to start at login.

## 10. Steps

1. **Attribution.** Sections 3.1 and 3.2 in the data layer, with the
   Applications and Memory figures re-checked and the idle cost
   measured.
2. **Targets and End Task for every row.** Sections 4 and 6, and the End
   Task half of section 7. Update `AGENTS.md`'s Accuracy rules to the
   new target rule.
3. **Close Application for every row.** Section 5 and the Close half of
   section 7.

Each step gets its own audit, as usual.
