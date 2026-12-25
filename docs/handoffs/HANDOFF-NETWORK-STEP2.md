# Hand-off: Network page step 2, the page

Written 2026-12-08 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request. Build **step 2 only** of `docs/PLAN-NETWORK-PAGE.md`,
the page itself, then stop and hand back to the user. If something
can't work as written, stop and ask.

Step 1 (`de72b8a`) is committed: `netdata.{h,cpp}` gives an adapter
inventory, per-adapter counters, Wi-Fi details and a change watcher,
none of it wired in yet. Step 2 adds the Network page to the window and
wires it up. **Step 3 adds the Update Interval on Network.** Until then
Network samples at a fixed 2 s and the submenu stays hidden there.

Privacy still applies in full. No hardware address, network name or IP
address of the user's may appear in logs, tests, screenshots committed to
the repo, or `AUDIT.md`. Screenshots made on the live desktop must use
the mockup tool's made-up data (below), never the real network.

## Read first

1. `AGENTS.md`:
   - **Performance rules** (no idle work, the Startup rule, never wake a
     sleeping device);
   - **Accuracy rules**;
   - **Checks**, **Legal**.
2. `docs/PLAN-NETWORK-PAGE.md`, all of it. Sections **2** (layout),
   **4** (values), **5** (sampling) and **7** (cost) are this step.
   Choice 7 is the user's: **network counters are read only on the
   Network page.**
3. `AUDIT.md`:
   - #136–#144 and the step 1 entries;
   - #70, #67, #113, #118 and #119, for gaps, failed reads, shared
     stops, page-switch seeds and rail icons;
   - #100 and #105, for cached text that re-translates while frozen.
4. Code at `de72b8a`:
   - `aboutwindow.h`: `Page` (`:71`).
   - `aboutwindow.cpp`:
     - the page shortcuts (`:79–81`) and their wiring in
       `SettingsMenu::keyPressEvent()` and `createWindowActions()`
       (`:1535`);
     - `RailIconEngine` (`:1060`) and the rail rows (`:1122`);
     - `selectPage()` (`:1403`), with how the Memory page is created
       and shown, `showHistoryThrough()`, and seeds;
     - `updateSampling()` (`:2209`), `restartSampling()` (`:2258`) and
       `collect()` (`:2640`), with the capture-then-finish pattern for
       `/proc/stat` and the per-page branches;
     - `updateDisplay()` (`:2799`).
   - `mempage.{h,cpp}`: the model to follow for a page widget, its
     graph, hover and cached text.
   - `historyring.h`, `graphhover_p.h`, `memorysize_p.h`.
   - `netdata.{h,cpp}`: the API you'll call.
   - `tools/memory-mockup.cpp`, `tools/memory-preset.h` and
     `tools/resize-bench.cpp`: mockup and bench patterns.
   - `tests/mempage-test.cpp` and `tests/aboutwindow-test.cpp`: page and
     window test patterns, including the Memory page's seeds and stops.

## What to build

**The page widget** (`netpage.{h,cpp}`, like `MemoryPage`), as in plan
section 2:
- **Switcher:** "Ethernet" and "Wi-Fi", numbered only for two of a kind,
  with "Not connected" marking.
- **Header:** the kind on the left and the safe model name on the
  right, with the full name in a tooltip. Empty when there's no safe
  name.
- **Graph:** solid Receive, dashed Send, hover through `graphhover_p.h`,
  and the 1-2-5 ceiling over the **visible** 2 minutes, never below
  100 Kbps, labelled at the top right.
- **Details:**
  - Receive and Send, and Received and Sent with the honest tooltip;
  - Link speed (Ethernet) or Link rate, receive and transmit (Wi-Fi);
  - Connection type;
  - IPv4 and IPv6, with further addresses in a tooltip;
  - Network name, Signal strength (four bars, dBm in the tooltip) and
    Band (width in the tooltip), Wi-Fi only;
  - empty rows hidden.
- **Units and formatting:** plan section 2. Rates in Kbps, Mbps and Gbps
  with one decimal below 10, and totals through
  `readableSize(ByteSize)`.
- **Empty state:** "No network adapters".
- **Cached text:** language, locale, font and palette changes reformat
  from cached readings, without reading anything (#100, #105).
- **Width:** fits `W_page` (584 px Platinum, 548 px floor) with three
  switcher items and long translations.

**In the window:**
- **`Page::Network`:**
  - a rail row after Memory, icon `network-wired` through
    `RailIconEngine` (#119) with a fallback;
  - `Ctrl+4` wherever `Ctrl+1..3` are wired;
  - the page created lazily in `selectPage()`, like Memory.
- **Sampling (plan section 5):**
  - **Fixed 2 s cadence** on Network for now. The Update Interval
    submenu stays hidden on Network until step 3.
  - **On the Network page,** each tick reads:
    - `/proc/stat` and the counters of every connected, non-sleeping
      physical adapter, one request each, first;
    - then `/proc/meminfo`;
    - then, if a connected Wi-Fi adapter is shown, its Wi-Fi details.
  - Commit baselines only if the task wasn't stopped. The CPU and Memory
    graphs keep filling from those reads. The Applications walk stays
    paused.
  - **On every other page, no network reads at all.**
- **Rates and history:**
  - Rates are (bytes now − bytes before) × 8 ÷ elapsed seconds, from
    `CLOCK_BOOTTIME`. Elapsed ≤ 0 gives no point.
  - A rollback, a new registration, a failed read (#67), a gap over 1.5
    × the cadence (#70) or a suspend gives no point. The rate
    re-baselines, and the **next** valid point carries `breakBefore`.
  - One 241-point ring per adapter, keyed by `ifindex`.
  - A new adapter is baselined without a spike, and a removed adapter's
    ring is dropped.
- **Stops (#113, #118):**
  - Hide, minimize and suspend break every history.
  - **Leaving Network is a stop.** The Network rings keep their points,
    and the first point after returning breaks.
  - A seed onto Network re-baselines the counters without adding a
    point. Until the first real tick, details are filled, rates show
    "—", and the graph shows its history as it stands.
- **Inventory:**
  - Read on page entry, and when the change watcher says something
    changed.
  - The selected adapter falls back by the plan's rule if it goes away.
  - The default selection is from the inventory's default adapter.
- **The change watcher:**
  - Open only while the Network page is shown and the window is
    visible; closed on other pages, hidden and minimized.
  - A `QSocketNotifier` on the GUI thread only calls `drain()` and sets
    a coalesced flag. The worker re-reads the inventory on the next
    tick.
  - Resync fully on reopening.
- **Startup:** nothing network-related runs until Network first opens.

**Tools:**
- `ptm-network-mockup`, with a preset of made-up adapters and addresses
  (RFC 5737 and RFC 3849 ranges, a made-up SSID), like the memory
  mockup. Use it for every screenshot.
- A Network preset in `ptm-resize-bench`.

## Traps

- **No network reads off the Network page**, including during seeds for
  other pages, and no change-watcher wakeups there.
- **Don't break CPU or Memory:**
  - their intervals, Paused states, resume breaks and histories;
  - #113 and #118;
  - the Applications walk and PSS cadence;
  - the Settings submenu on CPU and Memory (#99, #126, #127).
- **No crossed state:** Network stops must not add breaks to CPU or
  Memory beyond what #113 already does for shared stops, and the reverse.
- **Sleeping NICs are never woken.** Step 1's skip must hold through
  the page.
- **Privacy:**
  - No live network name, address or hardware address in screenshots,
    logs, tests or docs.
  - Screenshots come from the mockup, or from a nested session showing
    only mockup data.
- **Tests change on purpose, never loosened.** Existing tests that
  assume three pages (shortcut counts, rail rows) change with the
  reason given.

## Tests

- **The page widget:**
  - the switcher (labels, numbering, marking);
  - header names;
  - graph ceiling steps and the floor;
  - hover;
  - every detail row hiding when empty;
  - formatting (rates, link rates in mixed units, totals up to TB);
  - signal bars and tooltips;
  - the empty state;
  - language and locale changes from the cache;
  - 150% DPR.
- **The window:**
  - the rail row, icon and `Ctrl+4` (rail, Settings menu open, window
    action);
  - lazy creation;
  - the default selection and the fallback on removal.
- **Sampling,** with step 1's injectable transport and clock:
  - counter reads only on Network, and **zero** off it, counted at the
    transport;
  - capture order;
  - Wi-Fi details only for a shown, connected Wi-Fi adapter;
  - sleeping and admin-down adapters never requested.
- **Rates:** every no-point case, with the break on the next point.
- **Hot-plug:** an adapter added and removed while shown; renamed with a
  new `ifindex`.
- **Stops:**
  - hide, minimize and suspend;
  - leaving and returning (a break, history kept);
  - more than 2 minutes away (empty);
  - a seed onto Network (no point, rates "—");
  - CPU and Memory histories unaffected beyond #113.
- **The change watcher:**
  - open only while Network is shown and the window visible;
  - a coalesced flag leading to one inventory read;
  - resync on reopening;
  - closed on page switch, hide and minimize.

**Mutation:** show these failing, then restore and byte-compare:
- reading counters on another page fails the zero-reads test;
- putting the break on the failing tick instead of the next point
  fails the break test;
- leaving the watcher open off-page fails its lifetime test.

## Measure (plan section 7, at 2 s for this step)

Paired Release runs against `de72b8a`, with host load, affinity, theme
and scale matched. Record in `docs/PERFORMANCE.md`:
- **Network page idle at 2 s:**
  - with Ethernet shown;
  - with connected Wi-Fi shown;
  - hidden.

  Process, GUI and worker CPU, switches, and RSS and PSS after several
  minutes. Expected about 93 µs per tick for this machine's Ethernet,
  plus Wi-Fi details when Wi-Fi is shown. Compare with the CPU page's
  idle at 2 s.
- **Applications, CPU and Memory idle:** expected unchanged, with zero
  network reads.
- **Zero change-watcher wakeups** off the Network page and while
  hidden.
- **Zero steady-state worker allocations** on Network.
- **The graph:** 241 points, two series; sync, paint, hover, and
  `ptm-resize-bench` with the Network preset.
- **First open, and adapter switches,** cold and warm.

Report any regression with numbers and a reason. It needs the user's OK.

## Check

- Release `-Wall -Wextra` with no warnings, and
  `ctest --test-dir build/release` passes.
- `ctest --test-dir build/asan` passes with leak checking on.
- The no-libudev build and its tests.
- **Screenshots** from `ptm-network-mockup` with made-up data, Ethernet
  and Wi-Fi shown, in Breeze Light, Breeze Dark and `--theme current`,
  at 100% and 150%.
- **Live, read-only:** open the real page in a private session and
  report row presence, adapter kinds, the default and the counts only.
  No live screenshots.

## Claims

Take `ui` (`aboutwindow.*`, the new `netpage.*`), `tests` and `shared`
(`CMakeLists.txt`, `tools/`). Take `data` (`netdata.*`) only if the page
needs a field step 1 doesn't give, and ask first. Clear the claims when
you hand back.

## Your sandbox

- Open the Codex chat on the project folder. **Never enable network
  access in the sandbox.**
- Only netlink queries to the local kernel. No scans, connects, setting
  changes or packets.
- Reference sources are in `build/network-refs/`. Ask if you need
  others.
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
  - `AUDIT.md`, with the page and sampling parts of #136–#142 marked
    built in the working tree.
- List the screenshot paths.
- Don't commit, push or install unless the user asks. Stop after
  step 2.
