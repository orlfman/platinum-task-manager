# Hand-off: Memory page step 4, the update interval on Memory

Written 2026-12-05 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request. Build **step 4 only** of `docs/PLAN-MEMORY-PAGE.md`, the
last step of the Memory page, then stop and hand back to the user. If
something can't work as written, stop and ask.

Steps 1–3 (`f9b2ba2`, `3d97b0f`, `9e1ea2b`) are committed and installed.
The Memory page samples at a fixed 2 s today. The Update Interval submenu
(decision 25, `docs/PLAN-UPDATE-INTERVAL.md`) shows on the CPU page only
and holds a single CPU preference. Step 4 gives the Memory page **its
own** preference and shows the submenu there too (plan 6.3).

## Read first

1. `AGENTS.md`: **Performance rules**, **Checks**, **Legal**.
2. `docs/PLAN-MEMORY-PAGE.md` **5** (sampling, stops and breaks, the
   Settings menu), **6.3**, **7** and **8** step 4.
3. `docs/PLAN-UPDATE-INTERVAL.md` **2**, **3**, **5** (including
   "Settings submenu details (#99)") and **7**. Everything it says about
   the CPU page's interval now applies to the shown page's interval, on
   CPU and Memory alike.
4. `AUDIT.md`:
   - #93–#99, the interval rules: preference vs timer, resets that can't
     be lost, and the menu rules.
   - #103 and #106, the accepted interval costs.
   - #113, the cross-page stops and breaks.
   - #118, page-switch seeds re-baselining the memory gap.
   - #112, DIMM reads, which stay at most every 10 s at any interval.
5. Code (current line numbers at `9e1ea2b` plus this handoff):
   - `aboutwindow.h`: `CpuInterval` (`:69`), `setCpuInterval()`
     (`:133`), `m_cpuResumeBreak` (`:173`), `m_cpuInterval` (`:175`).
   - `aboutwindow.cpp`:
     - `SettingsMenu`: submenu built at `:780–800`, `popupAbove()` at
       `:804` (CPU-only visibility and radio state at `:807–817`),
       `dismissForPageChange()` at `:827`.
     - `selectPage()` (`:1383`), with the Paused CPU branch at `:1403`.
     - `setCpuInterval()` (`:1954`), `updateSampling()` (`:1965`).
     - The seed's reset intent in `refresh()` (`:2376`).
     - The core-reading Paused branch (`:2485`).
     - Seed acceptance clearing `m_cpuResumeBreak` (`:2588`).
   - `mempage.{h,cpp}`: `setSnapshot()`, `showHistoryThrough()`, and the
     step 3 cached-text rules that let a frozen page still re-translate.
   - `memdata.cpp`: the DIMM 10 s limit and `reopen()`. Leave them as
     they are.

## What to build (plan 8, step 4)

- **Two preferences, one rule (6.3):**
  - Generalize `CpuInterval` into a page interval: Paused, 0.5, 1, 2 or
    5 s. Keep one value for CPU and one for Memory. Both are 2 s at every
    launch and are not saved.
  - Applications always samples at 2 s and its PSS every 4 s.
  - The two preferences never affect each other.
  - `updateSampling()` picks the cadence from the shown page's
    preference. It still stops for hidden, minimized and not exposed,
    the same as today.
  - Rename only what has to change. Keep the CPU behaviour and its tests
    exactly as at `9e1ea2b`.
- **Changing the Memory interval while running** follows interval plan
  2: restart the timer and run a seed. The seed adds no point and no
  break, and it re-baselines the memory gap (#118) and the CPU usage it
  captures.
- **Memory Paused:**
  - Cancel outstanding Memory work.
  - Freeze the page's values, tooltips, bar and graph end time. Hover
    and language and locale changes still work on the frozen page, from
    the step 3 cache.
  - Run no DIMM reads.
  - Arm the CPU usage and power resets and a break on the next point of
    **both** histories (#113).
  - Keep the pause across visits to other pages, like
    `m_cpuResumeBreak`, so resuming still breaks the line after a trip
    through Applications or CPU.
  - Applications and CPU keep filling both histories while Memory is
    Paused. Coming back while still Paused shows the frozen Memory
    details with the graph as it now stands (`showHistoryThrough()`),
    exactly as CPU does.
  - Resuming re-arms the DIMM read (`reopen()` / the 10 s clock), so the
    temperature updates promptly.
- **At 0.5 s on Memory:** the full Memory read and the CPU usage capture
  run every tick. DIMM reads stay at most every 10 s. A DIMM transfer
  still must not delay a page switch or window close beyond the read
  itself (#112).
- **Settings submenu on Memory (#99):**
  - `popupAbove()` shows the submenu on CPU **and** Memory, with the
    shown page's preference checked. It sets this before it computes the
    menu's size and position.
  - The submenu stays hidden on Applications.
  - A choice applies to the page the menu was opened on. A choice that
    lands after a page switch is ignored, including CPU ↔ Memory with
    the root or the submenu open.
  - Choosing the item that is already checked changes nothing.
  - F10, the Settings row, `Ctrl+1/2/3` while the menu is open, Esc and
    outside clicks behave as on CPU, in every rail state.

## Traps

- **Don't break steps 1–3 or the CPU interval:**
  - CPU at every interval, CPU Paused and its frozen view.
  - The Per core sensor reads.
  - #72 seeds, #70 gaps, #94 resets that can't be lost.
  - #118 page-switch seeds.
  - Applications at 2 s and PSS at 4 s.
- **No crossed state:**
  - CPU Paused must not pause Memory, and Memory Paused must not pause
    CPU.
  - Each page's resume break and frozen view belong to that page.
  - The shared stop rules (#113) still break both histories on every
    stop.
- **No DIMM reads off the Memory page or while Paused**, and never more
  than once per 10 s.
- **Paused costs nothing:** no timer, no worker task and no GUI work
  until the user acts. Measure it.
- **Tests change on purpose, never loosened.**

## Tests

- **Preferences:**
  - Each page's choice at each interval, with the other page unchanged.
  - Applications always at 2 s.
  - Both preferences back to 2 s on a new window.
- **Memory Paused:**
  - Values, bar, tooltips and graph end stay frozen.
  - Hover works on the frozen page.
  - Language and locale changes reformat the frozen text.
  - No worker tasks and no DIMM reads, counted.
  - A visit to Applications and to CPU, then a return while still
    Paused: frozen details, graph as it now stands.
  - Resume breaks both histories, and the DIMM read comes promptly.
- **Cross-page:**
  - CPU Paused with Memory running, and Memory Paused with CPU running,
    each with switches in every order.
  - Both Paused.
  - Hide, minimize and a suspend gap while either is Paused.
  - #118 still holds at every interval on both pages.
- **Interval change while running on Memory:** a seed, no point, no
  break. The next regular point has the new cadence.
- **Menu:**
  - The submenu is visible on CPU and Memory and hidden on
    Applications.
  - The checked item follows the shown page.
  - A late choice after CPU ↔ Memory with the root or the submenu open
    is ignored.
  - Choosing the checked item changes nothing.
  - `Ctrl+3` and `Ctrl+2` with the menu open.
- **0.5 s on Memory:** DIMM reads at most every 10 s with an injected
  clock.

## Measure (plan 7)

Paired Release runs against `9e1ea2b`, with host load, affinity, theme
and scale matched, and the commands logged in `docs/PERFORMANCE.md`:
- Memory page idle at 0.5, 1, 2 and 5 s, Paused and hidden: process, GUI
  and worker CPU, and wakeups.
- Worker CPU and wall per tick.
- Actual tick spacing and late or skipped deadlines. Include ticks with a
  DIMM read at 0.5 s.
- Zero steady-state worker allocations.
- CPU page at each interval and Applications idle, both expected
  unchanged.
- The generalized submenu on native Wayland: first open, and open on
  Memory vs CPU (#99, #106).
- RSS and PSS after several minutes.

Memory at 2 s must stay at or below the CPU page's idle at 2 s. Report
any regression with numbers and a reason; it needs the user's OK.

## Check

- Release `-Wall -Wextra` with no warnings, and
  `ctest --test-dir build/release` passes.
- `ctest --test-dir build/asan` passes with leak checking on.
- Wayland screenshots of the Settings menu with the Update Interval
  submenu open on the Memory page, folded and expanded, in Breeze Light,
  Breeze Dark and `--theme current`, at 100% and 150%.
- One screenshot of the Memory page Paused.

## Claims

Take `ui` (`aboutwindow.*`, `mempage.*`, tests) and `shared` (`tools/`,
and `CMakeLists.txt` if needed). Take `data` only if the DIMM re-arm
really needs a `memdata.*` change, and ask first. Clear the claims when
you hand back.

## Your sandbox

- Open the Codex chat on the project folder. **Never enable network
  access in the sandbox.** Nested KWin needs commands the user approves.
- **Never signal or kill the user's real processes.**
- If a measurement or screenshot can't run, write "not measured:
  sandbox" with the exact commands for the user. Never present
  unmeasured work as done.
- Check `pgrep -af "platinum-task-manager|ptm-"` before you finish.

## Hand back

- Update:
  - `CHANGELOG.md`, with an entry.
  - `PLAN.md` status, with the Claims cleared.
  - `docs/PERFORMANCE.md`.
  - `AUDIT.md`, with #113's status: this step finishes its last part,
    the Memory Paused stop.
- List the screenshot paths.
- Don't commit, push or install unless the user asks. Stop after
  step 4.
