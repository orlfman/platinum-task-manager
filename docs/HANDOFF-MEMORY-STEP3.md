# Hand-off: Memory page step 3, details and composition bar

Written 2026-12-05 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request. Build **step 3 only** of `docs/PLAN-MEMORY-PAGE.md`, then
stop and hand back to the user. Step 4 (the update interval on Memory)
comes later.

Step 1 (`f9b2ba2`) built the data layer, and `MemoryPageSnapshot` already
carries every value this step shows. Step 2 (`3d97b0f`, installed) put
the page on screen: the heading, the In use graph and an empty
`m_detailsSpace` for this step. Step 3 fills that space with the
composition bar and the two detail columns, plus their tooltips. The
user saw and approved a mockup of the whole page on 2026-12-05. If
something can't work as written, stop and ask.

## Read first

1. `AGENTS.md`: **Performance rules**, **Accuracy rules**, **Checks**,
   **Legal** (SPDX lines).
2. `docs/PLAN-MEMORY-PAGE.md`:
   - **2**, items 3, 4, 5 and 7: the bar, the columns and sizes.
   - **3.3**: modules, the Slots tooltip, voltage, and never serials or
     asset tags.
   - **3.4, 3.5, 3.6**: Pressure, DIMM temperature, overcommit.
   - **4**: all of it. Every value and every tooltip line is defined
     there.
   - **6**: the user's choices.
   - **7**: cost.
   - **8**, step 3.
   - **9**: known limits that the tooltips mention.
3. `docs/PLAN-CPU-TAB.md` **1.3**, which covers the details layout and
   the caption-over-number style.
4. `AUDIT.md`:
   - #49 (hidden rows, as with Favored).
   - #100 and #105 (static text, row visibility, and reformatting cached
     values on language and locale changes). These rules apply from the
     start here.
   - #107–#110 (the definitions).
   - #114 (caption fit).
5. Code:
   - `memdata.h`: `MemoryPageSnapshot` (`:73–97`), which carries every
     value this step shows. Don't compute values in widgets, because
     step 1 already did.
   - `mempage.{h,cpp}`: the constructor (`:174`), `applySnapshot()`
     (`:223`), `changeEvent()` (`:249`), `retranslate()` (`:273`) and
     `updateHeights()` (`:308`), whose `m_detailsSpace` this step
     replaces.
   - `memorysize_p.h`: the shared size formatter. Use it everywhere.
   - `cpupage.cpp`:
     - `InfoLabel` (`:74`).
     - The details grids (`:1147–1148`).
     - `retranslate()` (`:1218`).
     - `setMachine()` (`:1257`).
     - The "Reading…" handling (`:1430`, `:1464`).
     - `changeEvent()` (`:1364`).
   - `graphhover_p.h`: the shared `Hover`, for the bar's tooltips.
   - `tools/memory-preset.h` and `tools/memory-mockup.cpp`: the fake
     snapshot path to extend.

## What to build (plan section 8, step 3)

- **Composition bar (2.3, 4.2):** one row under the graph caption.
  - Four segments in Windows' order: In use, Modified, Standby, Free.
    Their widths come from the snapshot's `inUse`, `modified`, `standby`
    and `free`, which sum exactly to `MemTotal`. Round the widths so the
    segments always fill the bar exactly, with no gap and no overflow
    pixel.
  - Each segment has a tooltip with its amount (size plus exact KiB) and
    the one line from the 4.2 table. When `MemFree` differs from the
    clamped Free, the Free tooltip also gives the real `MemFree`. The
    Standby tooltip carries the reserve explanation from 4.2.
  - A segment too narrow to see keeps a minimum hover width, so its
    tooltip can still be reached.
  - Colors come from the palette, readable in Breeze Light, Breeze Dark
    and the current theme. In use matches the graph's fill. Modified,
    Standby and Free are each told apart by more than hue alone, for
    example by lightness or outline, so the bar still reads with low
    color vision.
  - The bar has an accessible name and description with all four
    amounts.
- **Left column (2.4, 4.1, 4.3):** caption over a larger number, two per
  row, in four rows:
  1. In use (Compressed) and Available.
  2. Committed and Cached.
  3. Kernel reclaimable and Kernel unreclaimable.
  4. Swap and Pressure.

  Use the same fonts and spacing as the CPU page. Every value and
  tooltip follows plan 4 exactly:
  - **In use:** the "(Compressed)" amount in brackets, "(0 MB)" when
    nothing is compressed. The tooltip covers:
    - RAM used, compressed data and data stored, plus the effective
      ratio, but only when at least 1 MB is stored.
    - Non-swap zram, marked "not swap".
    - `GPUActive` and `GPUReclaim` when present.
    - The huge page pool when it is nonzero.
    - The ZFS note when `zfsArcPresent`.
  - **Committed:** shown as "used / limit" only when overcommit is 2
    with a nonzero `CommitLimit`. Otherwise show the committed amount,
    with a tooltip that gives `CommitLimit` and says it isn't enforced.
  - **Kernel unreclaimable:** hidden when `SUnreclaim` is missing.
    `VmallocUsed` appears in the tooltip only.
  - **Swap:** "used of total", or "None". The tooltip lists each device
    with its used amount and size, and the zram ratio.
  - **Pressure:** `some avg10` as a percentage with one decimal. The
    tooltip gives `full` and the 60 s and 300 s averages, plus one line
    each on what "some" and "full" mean. Hidden when PSI is missing.
- **Right column (2.5, 3.3, 3.5, 4.3):** label and value rows, in this
  order:
  1. Speed.
  2. Slots used.
  3. Form factor.
  4. Reserved.
  5. DIMM temperature.

  A row whose source is missing is **hidden**, never shown as "Unknown",
  the same as Favored on CPU (#49). Without libudev, or with no module
  data, the first four rows are hidden. Without sensors, DIMM
  temperature is hidden.
  - **Speed:** the lowest configured speed. The tooltip covers every
    module, plus the rated speed when it differs.
  - **Slots used:** the tooltip has one line per filled slot, giving its
    locator, size, type, speed, maker, part number, rank and voltage.
    Leave out each field that is missing. **Never** include the serial
    or asset tag.
  - **DIMM temperature:**
    - The row shows the hottest sensor in whole °C.
    - The tooltip lists each sensor by its hwmon device and bus address,
      to 0.25 °C.
    - The tooltip also gives the back-off reason for any sensor that has
      stopped. Take that from `DimmTemperature::consecutiveFailures` and
      `error`, worded in plain words, not as a raw errno.
    - Between 10 s reads, the row keeps showing the last reading.
- **Text from cached readings (#100, #105):** keep the latest snapshot.
  - `LanguageChange` rebuilds every caption, label, value and tooltip
    from it.
  - `LocaleChange` reformats every number and tooltip from it.
  - An open tooltip refreshes in place, as the graph's hover already
    does.
  - All of this works while the page is hidden or not sampling, without
    waiting for a new sample.
  - Static text (module rows, Slots tooltip) is rebuilt only when the
    module data actually changes, not on every tick.
- **Per tick, change only what changed:** compare each formatted value
  before you set it, as `InfoLabel::sync()` does on CPU. A tick that
  changes no text causes no relayout and no repaint of the details. The
  bar repaints only when a segment's pixel width changes.
- **"Reading…":** a page shown before its first sample shows "Reading…"
  in the values, like the CPU page (#44), and hides the right-column
  rows until module data arrives.
- **Fit (2.4, #114, decision 22):** both columns, the bar and the graph
  fit inside the CPU page's minimum width (`W_page`), at 100% and 150%.
  - The two Kernel captions may wrap to two lines, but must never widen
    the window or overlap.
  - Test this with a long pseudo-translated caption as well, for example
    one caption doubled in length.
  - The graph keeps the spare height, and the details take their natural
    height. Remove `m_detailsSpace`.

## Traps

- **No new data work.** The data layer is done. If a value or tooltip
  line has no source in `MemoryPageSnapshot`, stop and ask. Don't read
  files from the GUI.
- **Accuracy:** don't round before you sum, and don't show a value
  without the source plan 4 names. The bar must sum to `MemTotal` in
  pixels as well as in KiB.
- **No serials or asset tags** anywhere: in text, tooltips, accessible
  text, logs, test output or screenshots.
- **Don't break step 2:** the heading, the graph, hover and its numbers,
  and both histories across pages, including the #118 fix. Applications,
  CPU and the rail behave exactly as at `3d97b0f`.
- **No Memory interval yet.** The Update Interval submenu stays CPU-only;
  that is step 4.
- **Tests change on purpose, never loosened.**

## Tests

- **Every value and visibility rule from plan 4**, driven by fake
  snapshots:
  - No `MemAvailable`, and `MemFree` > `MemAvailable` (the Free tooltip).
  - No swap, disk-only swap, zram plus non-swap zram, zswap, and a ratio
    below 1 or under 1 MB stored.
  - Overcommit 0, 1 and 2, with and without `CommitLimit`.
  - No PSI.
  - No `SUnreclaim`.
  - `GPU*` fields, huge pages, and ZFS present.
  - No module data, mixed speeds, types and form factors, rated speed
    above configured, and placeholders.
  - No sensors, one stopped sensor, and a 0.25 °C reading.
- **Bar:**
  - Exact pixel fill at several widths, including odd widths and 150%.
  - A zero segment and a 1 KiB segment, which still gets hover width.
  - Tooltips per segment.
- **Text:**
  - Language and locale changes while the page is shown, hidden and
    frozen (window hidden), each with an open tooltip.
  - A long caption that doesn't widen the window.
  - "Reading…" before the first sample.
  - No relayout on a tick that changes nothing. Count it as the CPU
    tests do.
- **Privacy:** pass a property map that has `SERIAL_NUMBER` and
  `ASSET_TAG` through `parseMemoryModules()` into a snapshot and on to the
  page. Neither string may appear in any text, tooltip or accessible
  property of the page. Step 1 already drops both fields, and this test
  proves the page path stays clean.
- **Mockup:** extend the Memory preset in `ptm-memory-mockup` so it
  fills every row, plus a "minimal" preset that has no modules, PSI,
  swap or sensors.

## Measure (plan section 7)

Paired Release runs against `3d97b0f`, with host load, affinity, theme
and scale matched, and the commands logged in `docs/PERFORMANCE.md`:
- Memory page idle at 2 s: process, GUI and worker. The target is no
  higher than the CPU page's idle at 2 s.
- GUI time per tick on Memory, for both a tick that changes text and
  one that doesn't.
- The bar's paint.
- Details relayout on a font change.
- First Memory open.
- Cold and warm switches Applications ↔ Memory ↔ CPU.
- Resize with the rail folded and expanded (`ptm-resize-bench` memory
  preset).
- Language and locale change cost.
- RSS and PSS after several minutes.

Applications and CPU idle should not change. If they do, give numbers and
a reason.

## Check

- Release `-Wall -Wextra` with no warnings, and
  `ctest --test-dir build/release` passes.
- `ctest --test-dir build/asan` passes with leak checking on.
- Wayland screenshots of the full Memory page with real data. Hide or
  blur nothing; serials are never shown anyway. Cover:
  - Folded and expanded rail.
  - Breeze Light, Breeze Dark and `--theme current`.
  - 100% and 150%.
  - The minimal preset in one theme.
  - The page at its minimum window width.
  - One open tooltip each on the bar, Slots used and In use.

## Claims

Take `ui` (`mempage.*`, `aboutwindow.*` only if needed, and tests) and
`shared` (`tools/`, and `CMakeLists.txt` if needed). Take `data` only if
a display value really needs a snapshot field that step 1 left out, and
ask first. Clear the claims when you hand back.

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
  - `AUDIT.md`, with the status of #107–#110 and #114 for the parts
    step 3 covers.
- List the screenshot paths.
- Report any regression with numbers and a reason; it needs the user's
  OK.
- Don't commit, push or install unless the user asks. Stop after step 3;
  don't build the Memory interval.
