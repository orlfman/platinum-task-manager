# Hand-off: Network page step 3, the update interval on Network

Written 2026-12-08 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request. Build **step 3 only** of `docs/PLAN-NETWORK-PAGE.md`,
the last step of the Network page, then stop and hand back to the user.
If something can't work as written, stop and ask.

Steps 1 and 2 (`de72b8a`, `660f986`) are committed and installed. The
Network page samples at a fixed 2 s, and the Update Interval submenu is
hidden there. Step 3 gives Network **its own** preference and shows the
submenu on it, exactly as Memory step 4 did for Memory (`bdf9a65`,
`0c4c9c3`).

## Read first

1. `AGENTS.md`: **Performance rules**, **Checks**, **Legal**.
2. `docs/PLAN-NETWORK-PAGE.md` sections **2** (Settings), **5** (the
   Paused and three-page parts) and **7**.
3. `docs/PLAN-UPDATE-INTERVAL.md` **2**, **3**, **5** (including
   "Settings submenu details (#99)") and **7**, and
   `docs/HANDOFF-MEMORY-STEP4.md`. Everything said there about the CPU
   and Memory intervals now applies to Network too.
4. `AUDIT.md`:
   - #93–#99 (the interval rules and the menu);
   - #113 and #118 (shared stops, page-switch seeds);
   - #121–#127 (Memory step 4's findings: the DIMM re-arm, pause
     breaks, measurement gaps and the submenu dismissal bugs);
   - #140 (the three-page generalization this step must do);
   - the Network step 1 and 2 entries.
5. Code at `660f986`:
   - `aboutwindow.h`: `PageInterval` (`:72`), `m_cpuResumeBreak` and
     `m_memoryPauseBreak` (`:205–206`), `m_cpuInterval` and
     `m_memoryInterval` (`:208–209`).
   - `aboutwindow.cpp`:
     - `SettingsMenu`: the interval actions and the late-choice guard
       (`:799–800`), `popupAbove()` (`:814`) with its CPU/Memory-only
       `hasInterval`, and `m_intervalPage`;
     - `selectPage()` (`:1422`), with the Paused branches for CPU and
       Memory and Network's case (`:1463`);
     - `pageInterval()` (`:2211`), where Network returns a fixed 2 s;
     - `setPageInterval()` (`:2222`), with its binary CPU/Memory choice
       and pause flags;
     - `updateSampling()` (`:2242`), with the network watcher and the
       stop branch;
     - the Network branches in `collect()` (`:2674`, `:2751`);
     - `updateDisplay()` (`:2939`), with the cross-page pause-break
       propagation.
   - `netpage.{h,cpp}`: `stop()`, the history and cached text, and how
     the page shows history without a new point.

## What to build

**Three pausable pages, one rule:**
- Add `m_networkInterval` (2 s at every launch, not saved) and
  `m_networkPauseBreak`.
- `pageInterval()` and `setPageInterval()` handle CPU, Memory and
  Network with explicit `switch`es. Never let a Network change touch
  the Memory or CPU preference, which is what the current binary choice
  would do.
- Applications still samples at 2 s.
- The three preferences never affect each other.
- Rename only what has to change. Keep CPU and Memory behaviour and
  their tests exactly as at `660f986`.

**Changing the Network interval while running:**
- Follows interval plan 2: restart the timer and run a seed.
- The seed adds no point and no break.
- It re-baselines the network counters and the CPU usage it captures.
- The next regular point has the new cadence.

**Network Paused:**
- **Cancel** outstanding Network work.
- **Freeze** the page's values, tooltips, graph and graph end time.
  Hover, and language, locale, font and palette changes, still work from
  the cached readings (#100, #105).
- **Switching adapters while Paused** shows the cached details for that
  adapter, its history as it stands, and reads nothing.
- **No reads at all:** no counters, no Wi-Fi details, no inventory, and
  **the change watcher closed** (plan section 5). Today it stays open
  whenever Network is shown and the window is visible.
- **Breaks:** Paused means no timer, so the CPU and Memory histories
  stop filling too. Arm the CPU usage and power resets, and a break on
  the next point of the CPU, Memory and Network histories (#113), as
  Memory Paused does.
- **The pause survives visits to other pages,** like
  `m_cpuResumeBreak` and `m_memoryPauseBreak`. Coming back while still
  Paused shows the frozen details, with the Network graph as it stands
  (Network doesn't fill off-page anyway).
- **Resuming:**
  - breaks the Network history;
  - reopens the watcher with a full resync;
  - re-reads the inventory;
  - and the first point after it carries the break.

**At 0.5 s on Network:** the counters, `/proc/stat`, `/proc/meminfo`
and, with Wi-Fi shown, the Wi-Fi details run every tick. Link speed,
addresses, routes and names still come only from inventory reads (page
entry and change events), never per tick.

**Settings submenu on Network (#99):**
- `popupAbove()` shows the submenu on CPU, Memory **and Network**, with
  the shown page's preference checked, set before it computes the
  menu's size and position.
- Hidden on Applications.
- A choice applies to the page the menu was opened on. A choice landing
  after a page switch is ignored, including switches between any two of
  CPU, Memory and Network with the root or the submenu open.
- Choosing the checked item changes nothing.
- F10, the Settings row, `Ctrl+1..4` while the menu is open, Esc,
  outside clicks and hover-back (#126, #127) behave as on CPU and
  Memory, in every rail state.
- Take Screenshot stays visible on Network (#145).

**Cross-page pause breaks:** generalize `updateDisplay()`'s CPU/Memory
pause-break propagation to all three pausable pages, so each page's
resume break and frozen view belong only to that page.

## Traps

- **Don't break CPU, Memory or Network steps 1–2:**
  - CPU and Memory at every interval, and their Paused states and
    frozen views;
  - the DIMM re-arm rules (#121);
  - #113 and #118;
  - Applications at 2 s and PSS at 4 s;
  - Network reading nothing off its page (choice 7), the leave-is-a-stop
    rule, and `ifindex`-keyed rings.
- **No crossed state:** CPU, Memory and Network Paused never pause each
  other. Each page's resume break and frozen view belong to that page.
  The shared stop rules (#113) still break every history on every stop.
- **Paused costs nothing:** no timer, no worker task, no watcher, no GUI
  work until the user acts. Measure it.
- **Sleeping NICs are never woken,** at any interval.
- **Privacy:** no live network name, address or hardware address in
  logs, tests, docs or screenshots. Screenshots come only from
  `ptm-network-mockup`.
- **Tests change on purpose, never loosened.** Step 2's assertion that
  the submenu is hidden on Network changes, with the reason.

## Tests

- **Preferences:**
  - each page's choice at each interval, with the other two pages
    unchanged;
  - Applications always at 2 s;
  - all three back to 2 s on a new window.
- **Network Paused:**
  - values, graph, tooltips and graph end stay frozen;
  - hover works;
  - language, locale, font and palette changes reformat from cache;
  - switching adapters while Paused shows cached details and reads
    nothing;
  - zero transport requests, no Wi-Fi details, the watcher closed and
    no worker tasks, counted;
  - a visit to Applications, CPU and Memory, then a return while still
    Paused, shows the frozen details;
  - resume breaks the Network history, reopens the watcher with a
    resync, and re-reads the inventory.
- **Cross-page:**
  - each page Paused with the others running, with switches in every
    order;
  - all three Paused;
  - hide, minimize and a suspend gap while any is Paused;
  - #118 at every interval on all three pages.
- **Interval change on Network while running:** a seed, no point, no
  break, and the next regular point has the new cadence.
- **Menu:**
  - the submenu visible on CPU, Memory and Network, and hidden on
    Applications;
  - the checked item follows the shown page;
  - a late choice after switching between any two of CPU, Memory and
    Network, with the root or submenu open, is ignored;
  - choosing the checked item changes nothing;
  - `Ctrl+1..4` with the menu open;
  - hover-back on Network (#126, #127);
  - Take Screenshot visible on Network.
- **0.5 s on Network:** inventory, link speed and routes are not read
  per tick. Sleeping adapters are still never requested.

**Mutation:** show these failing, then restore and byte-compare:
- route a Network interval change into `m_memoryInterval`, and the
  independent-preferences test fails;
- leave the watcher open while Network is Paused, and its test fails;
- drop the Network pause break, and the resume-break test fails.

## Measure (plan section 7)

Paired Release runs against `660f986`, with host load, affinity, theme
and scale matched. Record in `docs/PERFORMANCE.md`:
- **Network page idle at 0.5, 1, 2 and 5 s, Paused and hidden,** with
  Ethernet shown and with connected Wi-Fi shown: process, GUI and worker
  CPU, switches and wakeups.
- **Zero watcher wakeups** while Paused, hidden and off-page.
- **Actual tick spacing and late ticks** at 0.5 s.
- **Zero steady-state worker allocations.**
- **CPU and Memory at each interval, and Applications idle:** expected
  unchanged.
- **The generalized submenu on native Wayland:** first open, and open
  on Network against CPU and Memory (#99, #106).
- **RSS and PSS** after several minutes.

Network at 2 s must stay at or below the CPU page's idle at 2 s. Report
any regression with numbers and a reason. It needs the user's OK.

## Check

- Release `-Wall -Wextra` with no warnings, and
  `ctest --test-dir build/release` passes.
- `ctest --test-dir build/asan` passes with leak checking on.
- The no-libudev build and its tests.
- **Screenshots** from `ptm-network-mockup` only:
  - the Settings menu with the Update Interval submenu open on Network,
    with the rail folded and expanded, in Breeze Light, Breeze Dark and
    `--theme current`, at 100% and 150%;
  - one of the Network page Paused.

## Claims

Take `ui` (`aboutwindow.*`, `netpage.*`), `tests` and `shared`
(`tools/`, `CMakeLists.txt` if needed). Leave `data` (`netdata.*`)
alone. If something there seems needed, ask first. Clear the claims
when you hand back.

## Your sandbox

- Open the Codex chat on the project folder. **Never enable network
  access in the sandbox.**
- Only netlink queries to the local kernel. No scans, connects, setting
  changes or packets.
- Reference sources are in `build/network-refs/`.
- **Never signal or kill the user's real processes.** Signalling
  processes your tests or `tools/idle-cpu.sh` started is fine. Never use
  `pkill`, `killall` or name matching.
- Nested KWin needs commands the user approves.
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
  - `AUDIT.md`, with the interval and Paused parts of #140 and #142
    marked built, so #136–#142 can close once this step is verified.
- List the screenshot paths.
- Don't commit, push or install unless the user asks. Stop after
  step 3.
