# Hand-off: Processes page step 2, the page

Written 2026-12-08 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request. Build **step 2 only** of `docs/PLAN-PROCESSES-PAGE.md`,
the page itself, then stop and hand back to the user. If something
can't work as written, stop and ask.

Step 1 (`9c3e7f2`) is committed: `procdata.{h,cpp}` gives the user's
processes with status, threads, CPU, PSS or marked RSS (in cost-balanced
half sweeps, #155), names, and app ownership through
`MemoryCollector::readProcessOwners()`. Step 2 puts the page in the
window and wires it up. **Step 3 adds the actions:** Ask to Quit, End
Process, Show Command Line, the right-click menu, Delete, and critical
detection. Step 2 has **no right-click menu and no Delete action** on
the Processes table.

Privacy: no command-line text anywhere in this step. The name tooltip
shows the program path only (choice 6). `environ` is never read. Agent
screenshots come only from a mockup with made-up names and paths.

## Read first

1. `AGENTS.md`:
   - **Performance rules** (no idle work, the Startup rule);
   - **Accuracy rules**;
   - **Checks**, **Legal**.
2. `docs/PLAN-PROCESSES-PAGE.md`, all of it. Sections **2** (choices
   1, 2, 4, 5, 6 and 7), **3** (layout), **4** (values and sampling),
   **6** (cost) and **7** (code touchpoints) are this step.
3. `AUDIT.md`:
   - #148–#156, with the step 1 entries, and #156 in particular;
   - #43, #48 and #78 (column widths and the window's minimum width);
   - #45 and #53 (Esc and the floating rail);
   - #100 and #105 (cached text);
   - #113 and #118 (stops and seeds);
   - #119 (rail icons);
   - #145 (Take Screenshot on every page).
4. Code at `9c3e7f2`:
   - `procdata.h`:
     - `ProcessRow`, `ProcessMemory` and its source and reason, and
       `processStatusLabel()`;
     - `ProcessCollector::captureCpu()`;
     - `sample(cpu, sweep, update, apps, stop)`, with `Sweep` (`Full`,
       `Even`, `Odd`) and `CpuUpdate` (`Regular`, `Seed`, `Keep`).
   - `systemdata.h`: `readProcessOwners()` and `OwnerProcess`.
   - `aboutwindow.h`: `Page` (`:76`).
   - `aboutwindow.cpp`:
     - the page shortcuts (`:81–84`);
     - `SettingsMenu::popupAbove()`'s `hasInterval` (`:817`);
     - the rail;
     - `selectPage()`, `collect()`, `updateSampling()` and
       `updateDisplay()`;
     - the Applications table (`ApplicationMemoryModel`, `ShareDelegate`)
       for the patterns to follow.
   - `netpage.{h,cpp}` and `mempage.{h,cpp}`: how a lazily created page
     reads only while shown.
   - `tests/aboutwindow-test.cpp`, `tests/cpupage-test.cpp` and
     `tools/resize-bench.cpp:235`: the hard-coded page indexes and
     shortcuts.

## What to build

**The page widget** (`procpage.{h,cpp}` with a model), as in plan
section 3:
- **Filter box:**
  - "Filter processes", matching the name case-insensitively or an
    exact PID, with no re-reads;
  - `Ctrl+F` focuses it on the Processes page only;
  - Esc clears it only while it has focus, and never takes Esc from the
    floating rail overlay or a popup.
- **Columns:** Name (with the owning app's icon), PID, Status, CPU,
  Memory, Threads and Application. All are sortable, and the default is
  Name ascending with PID as the tie-breaker.
  - Memory sorts PSS and marked RSS together by value, with hidden
    values last.
  - Empty Application cells sort last.
  - The sort lasts for the window's life.
- **Memory text:**
  - "MB"/"GB";
  - "< 0.1 MB" for tiny values;
  - marked RSS as "≈ 123.4 MB", with an accessible "approximate" text
    and a tooltip saying it's larger because shared memory is counted in
    full;
  - hidden as "—", with a tooltip giving the reason from
    `ProcessMemoryReason` (locked, no memory, not yet measured, kernel
    too old, read failed).
- **CPU:** "—" until the first regular tick after a seed.
- **Name tooltip:** the program path only, or "Unavailable".
- **Widths** (#48, #78): Name stretches and elides in the middle. PID,
  CPU, Memory and Threads size to their content with minimums. Status
  and Application elide on the right. No horizontal scroll, and the
  columns never raise the window's minimum width. Check it at 548 px
  with long German and Russian strings and the sort indicator.
- **Selection** is kept by PID and start time across updates, sorting
  and filtering.
- **Model updates:** diff rows by `(pid, start time)`, inserting,
  removing and updating in place. No full reset per tick, and zero
  steady-state allocations in the diff where practical (measure).
- **Cached text** reformats on language, locale, font and palette
  changes (#100, #105).
- **Empty state:** if the filter matches nothing, "No matching
  processes".

**In the window (plan section 7):**
- **`Page::Processes`** at index 1. CPU, Memory and Network move to 2, 3
  and 4.
  - Fix every `static_cast<Page>(row)`.
  - Fix the rail rows and `reloadIcons()`'s hard-coded items.
  - Fix the accessible names.
- **Rail row** after Applications: icon `view-process-all` through
  `RailIconEngine`, with `system-run` as the fallback.
- **Shortcuts:** `Ctrl+1` Applications, `Ctrl+2` Processes, `Ctrl+3`
  CPU, `Ctrl+4` Memory, `Ctrl+5` Network. Wire them in the rail,
  `SettingsMenu::keyPressEvent()` and `createWindowActions()`.
- **`SettingsMenu::popupAbove()`:** an explicit allow-list of CPU,
  Memory and Network for the Update Interval submenu. Share of RAM/CPU
  stays Applications-only. Take Screenshot shows everywhere (#145).
- **Lazy creation** in `selectPage()`.
- **Sampling (plan section 4):**
  - Only while the Processes page is shown, with nothing at startup.
  - A fixed 2 s cadence.
  - **Page entry and resume:** a full sweep with a CPU seed.
  - **Then** alternate the half sweeps on each 2 s tick.
  - **Capture order in `collect()`:**
    1. `/proc/stat` (`captureStat`, `captureCpu`);
    2. `/proc/meminfo`;
    3. the process walk;
    4. the PSS sweep.

    Then finish the captured usage, and commit baselines only if not
    stopped.
  - **The CPU and Memory graphs keep filling** from those reads.
    Applications stays paused and Network stays off.
  - **Stops (#113, #118):** hide, minimize and suspend break the
    histories, and leaving the page stops its reads. The pause rules of
    the other pages are unchanged.
- **#156, app ownership:**
  - Run `readProcessOwners()` only on page entry, and when the set of
    `(pid, start time)` changed since the last ownership read, or a
    cgroup or desktop-file change is noticed. Otherwise reuse the last
    map.
  - Pass the walk's captured process data in, so it opens no extra
    per-process files (`OwnerProcess`).
  - If this needs a small `procdata` change (for example, `sample()`
    keeping the last owners when `apps` is null), make it, keep it
    minimal, and explain it.

**Tools:**
- `ptm-processes-mockup`, with a preset of made-up processes, paths
  and app owners. Include a locked one with marked RSS, a zombie, a
  long name and several states. Use it for every screenshot.
- A Processes preset in `ptm-resize-bench`. **Fix
  `tools/resize-bench.cpp:235`**, which presses `Ctrl+2` for CPU. It
  becomes `Ctrl+3`.

## Traps

- **The index shift breaks things quietly.** Every test that names
  `selectPage(n)`, `item(n)`, `rail->count()` or `Key_n` changes on
  purpose. Check `tests/cpupage-test.cpp` and the benches too. A missed
  one tests or measures the wrong page.
- **The Update Interval submenu** must not appear on Processes.
- **No crossed state:** CPU, Memory and Network intervals, Paused
  states, resume breaks, Network's off-page rule, and the Applications
  PSS cadence all stay exactly as at `9c3e7f2`.
- **No Processes reads off its page,** including during other pages'
  seeds.
- **Privacy:**
  - No command-line text in the UI, logs, tests or docs in this step.
  - Screenshots come only from the mockup.
  - Live checks report counts only, with no process names.
- **Tests change on purpose, never loosened.**

## Tests

- **The page:**
  - columns and sorting (every column; mixed PSS, RSS and hidden
    memory; empty Application cells; PID ties);
  - the filter (name and PID, no re-reads);
  - the empty state;
  - the Memory text, the "≈" mark and the tooltips for each reason;
  - CPU "—" after a seed;
  - name tooltips;
  - selection kept across updates, sorting and filtering;
  - diff updates (rows inserted, removed and updated without a reset);
  - language and locale changes;
  - 548 px with long strings;
  - 150% DPR.
- **Keys:**
  - `Ctrl+F` only on Processes;
  - Esc in the filter against the floating rail;
  - Delete in the filter edits text, and does nothing on the table in
    this step.
- **The window:**
  - the rail row, icon and order;
  - all five shortcuts from the rail, with the Settings menu open, and
    as window actions;
  - the submenu hidden on Applications and Processes, and shown on CPU,
    Memory and Network;
  - lazy creation;
  - every existing page test moved to the new indexes.
- **Sampling,** with step 1's fixture seams:
  - reads only on Processes, and zero off it, counted;
  - a full sweep on entry and resume, then alternating halves;
  - capture order;
  - stops and seeds;
  - the CPU and Memory graphs filling.
- **#156:** ownership is read on entry and on a changed process set
  only. A steady tick does no ownership read, counted.

**Mutation:** show these failing, then restore and byte-compare:
- read processes on another page, and the zero-reads test fails;
- run ownership every tick, and the #156 test fails;
- leave `Ctrl+2` on CPU, and the shortcut test fails.

## Measure (plan section 6)

Paired Release runs against `9c3e7f2`, with host load, affinity, theme
and scale matched. Record in `docs/PERFORMANCE.md`:
- **Processes page idle at 2 s:** process, GUI and worker CPU, switches,
  RSS and PSS after several minutes. Compare with the Applications page
  idle. The plan expects slightly higher; report the numbers.
- **Worker time per tick:** a half-sweep tick against a full-sweep tick,
  and ownership-read ticks against steady ticks.
- **GUI time** for the model diff and paint per tick, with 140 and with
  1,000 synthetic rows; and sorting and filtering at both sizes.
- **First open, and cold and warm page switches.**
- **`ptm-resize-bench`** with the Processes preset.
- **Other pages unchanged,** with zero Processes reads off its page.
- **Startup unchanged.**

Report any regression with numbers and a reason. It needs the user's OK.

## Check

- Release `-Wall -Wextra` with no warnings, and
  `ctest --test-dir build/release` passes.
- `ctest --test-dir build/asan` passes with leak checking on.
- The no-libudev build and its tests.
- **Screenshots** from `ptm-processes-mockup` only: Breeze Light, Breeze
  Dark and `--theme current`, at 100% and 150%, with the rail folded and
  expanded.
- **Live, read-only:** open the real page in a private session and
  report row counts, how many show PSS, marked RSS or hidden memory, and
  the status counts. No names, no command lines, no live screenshots.

## Claims

Take `ui` (`aboutwindow.*`, the new `procpage.*`), `tests` and `shared`
(`CMakeLists.txt`, `tools/`). Take `data` (`procdata.*`) only for the
minimal #156 change, explained. Ask before touching `systemdata.*`.
Clear the claims when you hand back.

## Your sandbox

- Open the Codex chat on the project folder. **Never enable network
  access in the sandbox.**
- **Never signal or kill the user's real processes.** This step sends no
  signals.
- **Never print, log or store command lines or environments** of real
  processes.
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
  - `AUDIT.md`, with the page parts of #151–#154 and #156 marked built
    in the working tree.
- List the screenshot paths.
- Don't commit, push or install unless the user asks. Stop after
  step 2.
