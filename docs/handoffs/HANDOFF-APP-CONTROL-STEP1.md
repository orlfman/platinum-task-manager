# Hand-off: app control step 1, attribution

Written 2026-12-07 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request. Build **step 1 only** of `docs/PLAN-APP-CONTROL.md`
(sections 3.1 and 3.2), then stop and hand back to the user. If
something can't work as written, stop and ask.

The plan (`1ab9b11`, decision 27) gives every app row Close
Application and End Task. Step 1 doesn't touch either action. It makes
each row count exactly the processes that belong to it, because steps 2
and 3 will act on exactly what a row counts. It also lists apps started
at login. The memory and CPU figures get more accurate as a side
effect.

## Read first

1. `AGENTS.md`: **Performance rules**, **Accuracy rules**, **Checks**,
   **Legal**.
2. `docs/PLAN-APP-CONTROL.md`, all of it. Sections **1**, **3**, **8**,
   **9** (the attribution and autostart cases) and **10** are this
   step.
3. `AUDIT.md` #128, #131 and #132, plus my review entry and the
   revision entry after them.
4. Code at `1ab9b11`, all in `systemdata.cpp`:
   - `visibleApp()` (`:1334`) and `excludedUnit()` (`:1348`).
   - `appId()` (about `:1375`).
   - `cgroupApps()` (about `:1421`).
   - `wrapperDirectory()` (`:1575`) and `uniqueId()`.
   - `attributeProcesses()` (`:1596`): its exe → launcher, file name,
     wrapper directory lookup is the "uniquely belongs" test the plan
     reuses.
   - `MemoryCollector::read()` (`:2104–2360`): `needsProcessIndex`
     (`:2136`), the CPU cache keyed by PID and start time, row building
     (`:2226–2262`), and the System row (`:2358`).
   - `desktopFilesChanged()` and the launcher and wrapper-directory
     indexes.
5. `tests/systemdata-test.cpp`: `systemdApps`, `processFallback`,
   `systemdAppInventory`, `launcherPrefixes`, `splitApplication`,
   `appCpuScopeAccounting`. Match their fixture style.

## What to build

**Another app's processes inside a unit (plan 3.1):**
- Inside a unit, a process whose executable **uniquely** belongs to a
  different **listed** app moves to that app's row, with its
  descendants in the same unit. Use the same lookup as
  `attributeProcesses()`: exact launcher, then launcher file name, then
  wrapper directory, each needing a unique ID.
- This covers counting (PSS, CPU, `pids`), `scopes` and
  `controlExecutables`, so a moved process carries the identity it would
  have in its own row.
- Children with no app entry of their own stay with the unit's app. For
  example, a game started through Steam stays with Steam.
- Exempt `app-flatpak-*` and `snap.*` units, and any process whose mount
  namespace (`/proc/<pid>/ns/mnt`) differs from the task manager's.
- Unmatched units (no desktop entry, like today's ChatGPT scope named
  for Chromium) keep going through `attributeProcesses()`. Check that
  every process in that scope, including `codex`, `node` and
  `plasma-browser-integration-host`, ends up in ChatGPT's row. Their
  ancestor is ChatGPT's main process.
- With a Chromium entry installed, the same scope must give the same
  result. Chromium's row gets none of those processes.
- Any per-process CPU and PSS accounting keyed by unit, such as
  `appCpuScopeAccounting`'s `cpu.stat` path, must stay correct when a
  unit's processes are split between rows. Don't credit a whole unit's
  `cpu.stat` to one row if some of its processes moved. Say how you
  handled it.

**Autostarted apps (plan 3.2):**
- An `app-<id>@autostart.service` unit becomes an app row when `<id>`
  resolves through `m_entries` to an entry that passes `visibleApp()`.
- Everything else under `@autostart.service` stays excluded (System), as
  do `app-dbus*` units.
- On this desktop every system autostart entry is `NoDisplay=true`,
  including `arch-update-tray`, so the live list must not change.
  Confirm that.

**Cost (plan 3.1, #131):**
- Executable and mount-namespace checks run only in units that hold
  more than one distinct executable.
- Cache each process's executable, mount namespace and owner by PID and
  start time, next to the CPU cache, so a steady tick reads nothing new.
- Build the launcher index only when desktop files change (the existing
  `desktopFilesChanged()` path), never on every tick.

**Not in this step:** `appcontrol.*`, the menu and enabling logic,
`selectedApplication()`, Close or End Task behaviour. End Task still
anchors on windows. It will simply see better `pids`.

## Traps

- **Don't break existing attribution:**
  - `splitApplication`, launcher prefixes, wrapper directories,
    fallback without a user manager, desktop link targets.
  - The PSS cadence and the `#72` seeds.
  - The System row's total. Moved processes move between app rows, not
    into or out of System, except for autostart rows.
- **No double counting:**
  - A process is in exactly one row.
  - The sum of app rows plus System still equals what it did for the
    same processes.
- **Unit cgroup accounting** versus split units, as above.
- **Tests change on purpose, never loosened.** If an existing assertion
  encodes the old attribution, change it with the reason in the
  CHANGELOG and AUDIT.

## Tests (plan 9, attribution and autostart)

- **ChatGPT-shaped scope:** the main process, `codex`, `node` and the
  browser-integration host, in a scope named for Chromium, plus a
  ChatGPT service. Run it with and without a Chromium entry: everything
  goes to ChatGPT, and Chromium's row never holds them.
- **A terminal scope** holding another listed app and its children:
  they move. The terminal keeps its own processes.
- **A Steam-shaped service** with a bash wrapper, clients, runtime
  helpers and a game child that has no entry of its own: the game
  stays with Steam.
- **A Flatpak unit** next to a host entry with a matching path, and a
  process in another mount namespace: nothing moves.
- **Autostart:**
  - A visible entry becomes a row.
  - `NoDisplay`, `Hidden` and wrong `OnlyShowIn` entries stay in System.
  - `app-dbus*` stays excluded.
- **Totals:** the app rows plus System are unchanged for the same
  process set, with no process counted twice.
- **The idle cache:** count `readlink`/`stat` calls (or use the
  existing allocation and syscall helpers) to show that a steady tick
  over an unchanged process set reads no executables or namespaces.
  Show that a new process costs one read.
- **Mutation:** with the move rule removed, the ChatGPT and terminal
  cases fail. With the cache removed, the idle-cache test fails.

## Measure (plan 8)

Paired Release runs against `1ab9b11`, with host load, affinity, theme
and scale matched. Log the commands and numbers in
`docs/PERFORMANCE.md`:
- Applications idle on this desktop with `tools/idle-cpu.sh`: process,
  GUI and worker CPU, wakeups and RSS. Expected unchanged.
- Worker time per Applications tick on this desktop, and on a fixture
  with a multi-app unit and a cold cache.
- The launcher index rebuild after a desktop file change.

Report any regression with numbers and a reason. It needs the user's OK.

## Check

- Release `-Wall -Wextra` with no warnings, and
  `ctest --test-dir build/release` passes.
- `ctest --test-dir build/asan` passes with leak checking on.
- **The live app list** on this desktop, read-only, before and after:
  - Which rows exist.
  - Where ChatGPT's scope processes land.
  - That `arch-update-tray` is still in System.
  - That no session process (KWin, plasmashell and the like) became an
    app row.

  Print process names and counts only. Never print environment blocks.

## Claims

Take `data` (`systemdata.*`) and `tests`, plus `shared` (`tools/`,
`CMakeLists.txt`) if needed. Don't take `ui`. Clear the claims when you
hand back.

## Your sandbox

- Open the Codex chat on the project folder. **Never enable network
  access in the sandbox.**
- **Never signal or kill the user's real processes.** This step sends no
  signals at all.
- GUI test instances run with a private D-Bus session and throwaway
  config.
- If a measurement can't run, write "not measured: sandbox" with the
  exact commands for the user. Never present unmeasured work as done.
- Check `pgrep -af "platinum-task-manager|ptm-"` before you finish.

## Hand back

- Update:
  - `CHANGELOG.md`, with an entry.
  - `PLAN.md` status, with the Claims cleared.
  - `docs/PERFORMANCE.md`.
  - `AUDIT.md`, with #128's attribution part and #132's autostart part
    marked built in the working tree, plus #131's attribution cost with
    its numbers.
- Don't commit, push or install unless the user asks. Stop after
  step 1.
