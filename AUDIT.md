# Audit log

Status: open P1: 0, P2: 0, P3: 0.

Findings are numbered from 1 in this project. Earlier findings for this code
(#382–#414) are in the macos9-theme repo's `AUDIT.md`.

## 2026-12-02, Codex (GPT-6) — idle PSS sampling at `2e825ec`

- **#5 (P2, addressed in the working tree).** The pristine Release build
  used 3.47% of one core across 120 s offscreen. In a separate 20 s trace,
  fresh `smaps_rollup` reads represented 95.52% of traced syscall time.
  The approved 4 s cadence cut paired idle CPU by 35–42% while preserving
  the PSS metric and keeping app inventory, RAM and swap on the 2 s tick.
- Fixture tests cover exact and cached ticks, fresh System calculation,
  PID reuse, joining and leaving a group, forced refresh and unreadable
  PSS. The window suite verifies the label, and the existing hide and
  minimize checks pass. Both CTest suites passed in Release and ASan/UBSan
  with leak checking on. The leak-checked app launch and graceful quit
  passed on nested KWin, where the label was visible.
- Fully covering the window in nested KWin still left it sampling. In a
  controlled shared mapping, PSS changed by 32 MiB with identical PID start
  time, CPU counters and RSS. The per-process reuse candidates were only
  replayed. The measured workloads, commands and display latency scope are
  in `docs/PERFORMANCE.md`. Regular desktop review is pending.

## 2026-12-02, Codex (GPT-6) — window resize audit of `cc976bf`

- **#1 (P3, fixed in the working tree).** The resize test checked the outer
  width and the Application column. It could miss changes to the two fixed
  columns, a system label that stayed elided when there was enough space, or a
  return to the minimum width after a font change. The tests now cover fixed
  column widths, elision on shrink and expansion, and retention of the chosen
  width when the font shrinks.
- In nested KWin 6.8.3 on native Wayland, at both 100% and 150% scale, a
  right-edge drag changed the client from 548×330 to 698×330 logical pixels.
  Dragging inward stopped at 548×330. Dragging the in-window grip then reached
  683×385. No runtime resize defect reproduced.
- Release with `-Wall -Wextra` and ASan/UBSan passed both CTest suites. The
  sanitizer launch ran for six seconds offscreen without a report. Leak
  detection was disabled. `desktop-file-validate` passed. User review in the
  regular desktop session is pending.

## 2026-12-02, Claude Code (Claude Opus 5.5) — performance gap in `cc976bf`

- **#2 (P2, fixed in the working tree, 2026-12-02; see below).** The horizontal resize fix (`cc976bf`, mine) was
  committed with tests and sanitizers but no performance numbers, against the
  Performance rules. New work it adds: while the window width changes, the
  label resize events schedule `updateLayout()` (coalesced to one pass per
  event-loop turn), which rebuilds fonts, re-elides the banner, system and swap
  text, and reactivates the layout. Before, the width never changed, so this
  never ran during a drag. Idle and sampling cost are unchanged (no sampling
  code touched). To close: measure CPU % and per-pass cost of `updateLayout()`
  during a sustained edge drag, Release build, before (`a5ff2fa`) and after,
  and record in `docs/PERFORMANCE.md`; cut the work if it's measurable.
- Codex's audit of the same commit (above) also recorded no performance
  numbers.

## 2026-12-02, Claude Code (Claude Opus 5.5) — #2 measured and fixed

- **#2 fixed (working tree).** Measured `cc976bf` against `a5ff2fa`: a
  horizontal drag step cost 666 µs offscreen and 1283 µs on nested-KWin
  Wayland (15.4% of a core at 120 Hz), against 407 and 670 µs for a vertical
  step. Cause: the table and header painted twice per width change (Qt's
  0 ms-timer stretch and column-repaint paths), and `updateLayout()` ran a
  redundant pass from the window's own Resize event. After the fix: 426 µs
  offscreen and 671 µs on Wayland horizontally; vertical also improved, to
  368 and 633 µs. Numbers, method and limits in `docs/PERFORMANCE.md`.
- No new findings. Checks: Release with `-Wall -Wextra` no warnings; ctest 2/2
  in Release and ASan/UBSan, including Codex's column-width and elision tests;
  idle CPU and memory unchanged. Not seen on the user's desktop.

## 2026-12-02, Antigravity (Gemini 4 Neon) — window resize audit of `cc976bf`..`3e8fccf`

- Audited Claude's horizontal resize and single-paint changes (`cc976bf`,
  `3e8fccf`, and `d966de2`) in `aboutwindow.{h,cpp}`, `CMakeLists.txt`,
  `tools/resize-bench.cpp`, and `docs/PERFORMANCE.md`.
- **#3 (P3, fixed in `e81de9b`, verified 2026-12-02 by Antigravity (Gemini 4 Neon)).** On every 1 px horizontal resize step, the label `Resize`
  events trigger `updateLayout()`, which recomputes font metrics, formats
  `typicalZram`, calls `setColumnMinimumWidth()`, re-measures `Memory`/`Share`
  headers, calls `fitColumns()` again, and calls `layout()->activate()`, even
  though only label elision/banner stretch depends on width. Offscreen
  (`ptm-resize-bench -platform offscreen 1000 5`, pinned to P-core 2):
  horizontal is 298.4 µs/step vs 241.8 µs/step vertical (+56.6 µs/step, matching
  the +58 µs offscreen / +38 µs Wayland delta in `docs/PERFORMANCE.md`). Not a
  regression from `3e8fccf` (which cut horizontal cost roughly in half and
  verified 1.00 paints/step per widget), just leftover per-step work to split
  from font/DPR/style updates when optimizing `updateLayout()` / idle cost.
- Edge-case verification (offscreen probe against `3e8fccf`):
  - `Qt::WA_StaticContents` is false on both `m_apps->viewport()` and
    `header->viewport()`, and a +1 px widen repaints the full viewport rect
    (`515×88`) once (`vpPaints=1`, `hdrPaints=1`), so blocking `header` signals
    in `fitColumns(true)` does not cause partial-repaint smearing of `Memory`
    or `Share of RAM`.
  - Vertical scrollbar appearing without a window resize (+30 rows, 14 px
    scrollbar) and disappearing on a tall resize both keep
    `Application + Memory + Share == viewport->width() == header->length()`
    (`501` with scrollbar, `515` without). (Consider adding a regression test
    for scrollbar toggle in `tests/aboutwindow-test.cpp`.)
  - Banner font stretch un-stretches cleanly when widened (48 → 87) and
    re-stretches when narrowed (→ 47); column viewport positions align to the
    exact pixel (`0`, `446`, `536`, total `700 == vp.width`).
- Checks run:
  - Clean Release build with `-Wall -Wextra` and `-DPTM_BENCHMARKS=ON`: 0
    warnings.
  - `ctest --test-dir build/release`: 2/2 passed.
  - `ASAN_OPTIONS=detect_leaks=0 ctest --test-dir build/asan`: 2/2 passed
    (with leak detection enabled, `about-window-test` reports a pre-existing
    2640-byte `QImage::save`/libpng leak in `screenshotSaves()`'s
    `RLIMIT_FSIZE` test, unrelated to resize).
  - `desktop-file-validate build/release/io.github.orlfman.PlatinumTaskManager.desktop`:
    clean.
  - `taskset -c 2 build/release/ptm-resize-bench -platform offscreen 1000 5`:
    vertical 241.8 µs/step, horizontal 298.4 µs/step, diagonal 317.6 µs/step,
    none 1.3 µs/step; all widgets 1.00 paints/step.
  - Confirmed no leftover `platinum-task-manager` or benchmark processes.
- Limits: offscreen only in the sandbox (no nested KWin / live Wayland desktop
  run in this audit; Wayland drag numbers rely on `docs/PERFORMANCE.md` and
  user on-screen review is still pending).

## 2026-12-02, Claude Code (Claude Opus 5.5) — review of Gemini's audit; #3 fixed

- **#3 verified, smaller than reported, fixed.** Instrumented `updateLayout()`
  at `d966de2` (offscreen, P-core 2, 2000 × 5): one call per horizontal step,
  22.2 µs total = 10.7 µs width-independent metrics (fonts, zram column
  minimum, header sections, minimum width, penguin pixmap) + 2.1 µs
  `activate()` + 9.2 µs banner and elision. Gemini attributed the whole
  horizontal-minus-vertical delta (+56.6 µs) to `updateLayout()`; the rest of
  that delta is painting a wider window. The same full pass also ran after
  every 2 s sample. Fix: `updateLayout()` split into `updateMetrics()` (font,
  style, DPR, menu, show) and `fitText()` (label resizes and samples), with
  the banner base font and text width cached until the next metrics pass; a
  cheap check reruns the metrics pass if new sample text ever raises the
  layout minimum. Result (same session, HEAD vs fix): horizontal 465 → 441 µs
  offscreen, 707 → 681 µs on nested-KWin Wayland; vertical unchanged; paints
  per step unchanged (1 per widget); idle CPU unchanged within noise.
- **Scroll bar edge case verified and now under test.** New test
  `columnsFollowScrollbar` (40 apps, scroll bar appears, disappears on a tall
  window, reappears; columns and header length equal the viewport width each
  time). It fails when the viewport-resize `fitColumns(true)` call is
  removed, so it guards the blocked-signal path.
- **#4 (P3, accepted by the user 2026-12-02: suppressed in tests, not worked around in the app; see below).** Gemini's leak note verified: with
  `detect_leaks=1`, `screenshotSaves` leaks 2,640 bytes from `new[]` inside
  `libQt6Gui` under `QImage::save()`, on the test's forced write-failure path
  (`RLIMIT_FSIZE`). Third-party (Qt's PNG writer on libpng's error path), not
  our code; present since `a5ff2fa`. In use it would leak once per failed
  screenshot. Mechanism confirmed with a standalone ASan program saving
  incompressible PNGs into a file capped by `RLIMIT_FSIZE`: the leak is
  exactly 8 bytes × image height (330 → 2,640, 500 → 4,000, 1000 → 8,000
  bytes), i.e. Qt's per-row pointer array, which libpng's `longjmp` on the
  write error skips freeing. Any failed PNG write does it (disk full, quota,
  I/O error), not only this limit. Options: accept, or add an LSan suppression for the test so leak
  checking can be on for the rest of the suite.
- Process notes: Gemini's numbers (vertical 241.8 µs) can't be compared with
  earlier sessions' (368–407 µs for the same code) because machine state
  wasn't recorded; compare builds within one session only. Gemini's other
  checks (desktop entry, no leftover processes, Release and ASan/UBSan) agree
  with mine.
- Checks: Release `-Wall -Wextra` no warnings; ctest 2/2 Release and
  ASan/UBSan (3 resize-related tests now); bench and idle numbers above; no
  leftover processes or D-Bus names afterwards.

## 2026-12-02, Claude Code (Claude Opus 5.5) — #4 accepted and suppressed in tests

- User decision: accept the Qt PNG leak in the app (it only happens when a
  save fails and can't be fixed in our code), suppress it in tests so leak
  checking can stay on. `tests/lsan.supp` (`leak:QImage::save`, with the
  reason) is passed by CTest through `LSAN_OPTIONS` for both tests.
- Verified: the ASan suite passes 2/2 with leak checking on and the
  suppression used exactly once (1 allocation, 2,640 bytes); without the
  suppression `screenshotSaves` reports the leak; a planted leak in
  `AboutWindow::fitText()` failed the suite with a stack into our code, then
  was removed and the suite passed again. Until now every agent ran the ASan
  suite with `detect_leaks=0`, so this is the first leak-checked run of the
  whole suite: no other leaks.

## 2026-12-02, Antigravity (Gemini 4 Neon) — verification audit of `e81de9b` (#3) and `fb2242f` (#4)

- Audited `e81de9b` (`ui: refit text without rerunning the metrics pass (#3)`)
  and `fb2242f` (`tests: keep leak checking on, suppress Qt's PNG error-path
  leak (#4)`). **No new findings.**
- **#3 verified (`e81de9b`):**
  - `scheduleLayout(bool metrics)` coalesces `m_metricsDirty` with logical OR,
    so a label resize (`false`) cannot drop a pending font/style/DPR/menu/show
    metrics pass (`true`).
  - `m_bannerBaseFont` / `m_bannerBaseWidth` are invalidated in
    `updateMetrics()` and computed lazily in `fitText()` once `m_machine` is
    populated; `updateLayout()` also reruns `updateMetrics()` if new sample text
    raises `layout()->minimumSize().width()` above `minimumWidth()`. (Minor
    comment nit on `aboutwindow.cpp:946`: `updateLayout()`, not `fitText()`,
    catches a grown layout minimum.)
  - `columnsFollowScrollbar` in `tests/aboutwindow-test.cpp` covers scrollbar
    appearance and disappearance cleanly.
- **#4 verified (`fb2242f`):** `tests/lsan.supp` scopes suppression to
  `leak:QImage::save`, CTest wires `LSAN_OPTIONS` for both tests, and
  `AGENTS.md` now requires leak-checked ASan runs.
- Checks run (Core Ultra 7 270K Plus, P-core 2, Qt 6.12.1, offscreen):
  - Release build with `-Wall -Wextra -DPTM_BENCHMARKS=ON`: 0 warnings.
  - `ctest --test-dir build/release`: 2/2 passed.
  - `ctest --test-dir build/asan --output-on-failure -V` (leak checking ON):
    2/2 passed (41/41 `SystemDataTest`, 12/12 `AboutWindowTest`); LSan reported
    1 suppression (`2640` bytes in `QImage::save`) and 0 other leaks.
  - `desktop-file-validate`: clean.
  - `taskset -c 2 build/release/ptm-resize-bench -platform offscreen 1000 5`:
    vertical 427.5 µs/step (min 404.0, max 441.8), horizontal 444.8 µs/step
    (min 444.4, max 451.1), diagonal 463.0 µs/step (min 462.4, max 473.4),
    none 1.3 µs/step; 1.00 paints/step per widget on horizontal and diagonal.
    Matches the `fix` numbers in `docs/PERFORMANCE.md` (441 µs offscreen).
  - Confirmed no leftover `platinum-task-manager` or benchmark processes.
- Limits: offscreen only in this audit; Wayland drag numbers rely on
  `docs/PERFORMANCE.md` and user on-screen review is still pending.

## 2026-12-02, Antigravity (Gemini 4 Neon) — audit of Codex's idle CPU work (working tree on `2e825ec`, #5)

- Audited Codex's uncommitted 4 s PSS cadence changes in `systemdata.{h,cpp}`,
  `aboutwindow.{h,cpp}`, `tests/systemdata-test.cpp`,
  `tests/aboutwindow-test.cpp`, and `docs/PERFORMANCE.md`. **No new findings.**
- Correctness & edge cases verified by code review:
  - `m_recentPss` is swapped with `nextPss` at the end of each completed
    `MemoryCollector::read()` and reused groups are not copied into `nextPss`,
    so each group's PSS is reused at most once (and never if
    `sampleStarted - m_previousSample >= PssInterval`, e.g. after a stall or
    suspend). Cancelled reads return before swapping `m_recentPss`.
  - `processStartTime()` parses `/proc/<pid>/stat` field 22 after the last `)`,
    returns `std::nullopt` for `Z`/`X`/`x` states (preventing cache reuse on
    zombies), and `read()` re-checks `processStartTime()` after reading
    `smaps_rollup` so a PID replaced mid-sample never seeds the cache or
    contributes another process's PSS.
  - Reused ticks still verify `smaps_rollup` opens cleanly without triggering a
    page-table walk, falling back to a fresh read on permission/race errors.
  - `AboutWindow::updateSampling()` sets `m_refreshPssOnNextSample = true` when
    resuming from hidden/minimized/unexposed, and `refresh()` consumes it only
    after the `m_refreshActive` guard, handling hide-and-show while a worker is
    in flight.
  - `updateMetrics()` sizes the `Memory` column to the max of `"Memory (4 s)"`
    and `"Unavailable"` + 24 px so neither header nor cell text elides.
  - Small non-blocking note: `processStartTime()` uses `readFile()` (one
    `QByteArray` allocation per call, twice per PID on fresh ticks) rather than
    reusing `m_readBuffer` via `readFileInto()`; negligible next to kernel
    `smaps_rollup` time, worth tidying if touching `systemdata.cpp` again.
- Performance & checks run:
  - Reviewed paired idle measurements in `docs/PERFORMANCE.md` (3.76% → 2.18%
    and 3.40% → 2.21% of one core, swapped P-cores, RSS/PSS_Anon unchanged) and
    replay methodology.
  - Clean Release build with `-Wall -Wextra -DPTM_BENCHMARKS=ON`: 0 warnings.
  - `ctest --test-dir build/release`: 2/2 passed.
  - Plain `ctest --test-dir build/asan --output-on-failure -V` (leak checking
    ON): 2/2 passed (42/42 `SystemDataTest` incl. `appPssCadence`, 12/12
    `AboutWindowTest`); LSan reported 1 expected suppression (`2640` bytes in
    `QImage::save`) and 0 other leaks.
  - `desktop-file-validate`: clean.
  - `taskset -c 2 build/release/ptm-resize-bench -platform offscreen 1000 5`:
    vertical 411.1 µs/step, horizontal 459.9 µs/step, diagonal 493.7 µs/step,
    none 1.3 µs/step; 1.00 paints/step per widget (no resize regression from
    the wider `Memory (4 s)` header).
  - Confirmed no leftover `platinum-task-manager` or benchmark processes.
- Limits: did not re-run `tools/idle-cpu.sh` live in this sandbox (sandboxed
  `/proc` has only a few processes and `QT_QPA_PLATFORM=offscreen` hangs
  `plasmashell --version` in the sandbox); idle CPU reduction relies on Codex's
  paired runs in `docs/PERFORMANCE.md`. Regular desktop review is pending.

## 2026-12-02, Claude Code (Claude Opus 5.5) — review of Gemini's verification audit

- Gemini's verification of `e81de9b` (#3) and `fb2242f` (#4) holds: the
  OR-coalesced `m_metricsDirty`, the lazy banner cache, the min-width guard,
  the scroll bar test and the scoped suppression all read as described.
  Test counts reproduced (SystemDataTest 41/41, AboutWindowTest 12/12 under
  ASan with the suppression).
- Comment nit verified and fixed (working tree): `aboutwindow.cpp:946` now
  says `updateLayout()`, not `fitText()`, catches a grown layout minimum.
  Comment only: the stripped Release binary is byte-identical before and
  after (same SHA-256), so no performance measurement applies. No reinstall
  needed.
- Note on Gemini's numbers: vertical 427.5 µs had a 404–442 µs spread (about
  9%, against under 1% in earlier runs), so that machine was noisy during the
  run; horizontal (444.8 µs, under 2% spread) agrees with the fix numbers.
  Comparing against another session's numbers happened to work here but isn't
  reliable; compare builds within one session.
- No new findings. Open: none.

## 2026-12-02, Claude Code (Claude Opus 5.5) — review of Codex's idle CPU work (#5) and Gemini's audit

- Codex's 4 s PSS cadence holds up on review: each group's PSS is reused at
  most once (2 s old at most, 4 s age bound), never after a gap of 4 s or
  more, never across a PID with a different start time, never from a
  partial reading; hide/show forces fresh PSS; cancelled reads don't touch
  the cache. Gemini's audit agrees and found nothing new; I agree with it,
  with one exception below.
- **#6 (P3, fixed in `e175492`, verified 2026-12-02 by Antigravity (Gemini 4 Neon)).** Exit race in the post-read PID
  check: after a successful `smaps_rollup` read, `read()` re-reads the start
  time to catch a PID replaced mid-sample. If the process exited or became a
  zombie in between, `processStartTime()` returns nothing and the code
  treated that as "replaced": it dropped a valid reading and marked the row
  partial for one tick. Before #5, exited processes were never flagged
  partial. Now only a different start time counts as replaced; a vanished
  process keeps its reading (as before #5) and just isn't cached. Not covered
  by a unit test: the fixture tree can't change between the two reads inside
  one `read()` call.
- Gemini's tidy-up note applied: `processStartTime()` reads into the
  collector's reusable buffer instead of allocating a `QByteArray` per call
  (about 94 calls per tick, twice per PID on fresh ticks).
- Independent idle measurement (Gemini couldn't run it in its sandbox),
  `tools/idle-cpu.sh`, side by side, cores swapped, 60 s: `2e825ec` vs
  Codex's tree 6.55% → 3.73% (heavy load from an ffmpeg encode) and 3.82% →
  2.15% (−43% both rounds). Codex's tree vs this fix: 2.07% vs 2.11% and
  2.07% vs 2.06%, no difference beyond noise.
- Checks: Release `-Wall -Wextra` clean; ctest 2/2 Release and ASan/UBSan
  with leak checking on (42/42, 12/12, one expected `QImage::save`
  suppression). Reinstalled to `~/.local`. No leftover test instances.
- Noted from Codex's report for later: KWin doesn't tell the app when its
  window is fully covered, so sampling continues behind other windows; and
  Codex's extra "reuse unchanged processes" option (about 0.4–0.5 points
  more) is still a user decision.

## 2026-12-02, Antigravity (Gemini 4 Neon) — verification audit of `e175492` (#6)

- Audited Claude's fix `e175492` (`data: keep readings of processes that exit
  mid-sample (#6)`) in `systemdata.cpp`. **No code findings; #6 verified.**
- Verified:
  - Post-read PID check (`systemdata.cpp:877-892`) now distinguishes a replaced
    PID (`now && *now != *start`: drop reading, `cacheable = false`,
    `row.partial = true`) from a vanished/zombie process (`!now`: keep the
    valid reading, `cacheable = false`, do not falsely mark partial).
  - `processStartTime(process, m_readBuffer)` reuses `m_readBuffer` via
    `readFileInto()`, which truncates to 0 while keeping capacity; neither call
    site holds a view into `m_readBuffer` across the call (`parsePss` returns
    `PssReading` by value before the second call).
- Stray file spotted in repo root: untracked 416 KiB stripped ELF binary
  `platinum-tm/-` (likely left by a `strip -o -` check); left untouched for
  cleanup (`rm -- ./-`).
- Checks run:
  - Clean Release build (`-Wall -Wextra -DPTM_BENCHMARKS=ON`): 0 warnings.
  - `ctest --test-dir build/release`: 2/2 passed.
  - Plain `ctest --test-dir build/asan --output-on-failure -V` (leak checking
    ON): 2/2 passed (42/42 `SystemDataTest`, 12/12 `AboutWindowTest`), 1
    expected `QImage::save` suppression (`2640` bytes), 0 other leaks.
  - `desktop-file-validate`: clean.
  - Confirmed no leftover `platinum-task-manager` or benchmark processes.
- Limits: idle CPU neutrality (`2.07%` vs `2.11%`/`2.06%`) relies on Claude's
  paired runs in `AUDIT.md`/`docs/PERFORMANCE.md` (sandboxed `/proc` here);
  regular desktop review is still pending.

## 2026-12-02, Claude Code (Claude Opus 5.5) — review of Gemini's #6 audit; a correction

- Gemini's verification of #6 (`e175492`) holds.
- Gemini's stray-file note was right, and it was mine: the untracked `-` in
  the repo root came from my `strip -o - … | sha256sum` check after
  committing `32cbd79`. `strip` wrote a file named `-` instead of stdout, so
  both checksums were of empty input and my statement that `32cbd79` "matches
  Codex's tested binary" was **not actually verified**. Deleted the file and
  redid the check properly: the stripped binaries differ in the build ID and
  in 4 bytes of `.rodata`, which decode to the Tux GIF's modification time
  that `rcc` embeds (26 Nov in the working tree, the commit time under
  `git archive`). `.text`, `.data`, `.data.rel.ro`, `.init_array`, `.dynsym`
  and `.dynstr` are identical, so `32cbd79` builds the same code Codex tested.
- No findings open.
