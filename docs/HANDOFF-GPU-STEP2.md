# Hand-off: GPU page step 2, the page

Written 2026-12-12 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request. Build **step 2 only** of `docs/PLAN-GPU-PAGE.md`, then
stop and hand back to the user. If something can't work as written, stop
and ask.

Step 1 is done: `gpudata.{h,cpp}` reads AMD cards, and nothing calls it.
Step 2 adds the GPU page and wires it up. Step 3 adds the Update Interval,
step 4 Intel readings, step 5 NVIDIA. Until step 3 the page samples at a
fixed **2 s**, and the Update Interval submenu stays hidden there. The base
for paired measurements is the working tree as you find it, with step 1 in
it. Keep a copy before you start if it isn't committed.

## Read first

1. `AGENTS.md`: Performance rules (graphs, no idle work, startup), Accuracy
   rules, Checks, Legal.
2. `docs/PLAN-GPU-PAGE.md`: sections **2**, **3**, **4.3**, **5**, **7**
   (the page and linked hover lists), **8** and **9**. Not 3.1, 4.2 or 4.5.
3. `AUDIT.md`: #239–#243 with my reply at the end, #206, #207, #216 (hover,
   width, timeline), #219, #222, #228 (sleep), and #67, #70, #100, #105, #113,
   #118, #119 (failed reads, breaks, cached text, stops, rail icons).
4. `gpudata.h`, all of it. It's the API you'll call.
5. Code to follow:
   - `netpage.{h,cpp}`: the closest model. Switcher, `DetailLabel`, graph,
     cached text, fonts.
   - `aboutwindow.{h,cpp}`: every place that handles `Page::Network`
     (`selectPage()`, `updateSampling()`, `refresh()`, `collect()`,
     `updateDisplay()`, the shortcuts and the rail rows).
   - `cpupage.cpp`: temperature colours (decision 32).
   - `graphhover_p.h`, `historyring.h`, `memorysize_p.h`.
   - `tools/network-mockup.cpp`, `tools/network-preset.h`,
     `tools/resize-bench.cpp`, `tests/netpage-test.cpp`,
     `tests/aboutwindow-test.cpp`.

## What to build

### The page widget, `gpupage.{h,cpp}`

From top to bottom:
- **Switcher:** "GPU 1", "GPU 2", in `MachineInfo::gpus` order, with the
  card's name in the item's tooltip. Hidden with one card.
- **Header:** "GPU" on the left, the card's name on the right.
- **Usage** and **Video engine** side by side, the same size, 12 px apart.
  Name at the top left, "100%" at the top right, one solid line each,
  0–100%.
- **Memory** across the full width, filled like the Memory page's graph,
  with the card's total at the top right.
- "Last 2 minutes" under the graphs.
- **Details,** laid out like the Network page. The user approved this
  arrangement in a mockup:

  | Large, left | Large, middle | Small rows, right |
  | --- | --- | --- |
  | Usage | Video engine | Status (only when not normal) |
  | Memory | Power | Hot spot |
  | Temperature | GPU clock | Memory temperature |
  | | | Memory clock |
  | | | Shared memory |
  | | | Fan |
  | | | Driver |

**Formatting,** all through the locale:
- Percentages, watts and MHz as whole numbers. Temperatures in °C.
- **Memory always in the total's unit:** "1.2 of 15.9 GB", "0.9 of 15.9 GB",
  never "926.0 MB of 15.9 GB", which is too wide (#242). The tooltip has the
  exact used amount in its own unit. `memorysize_p.h` needs a small helper
  that gives a number in a chosen unit. Don't cut up formatted text. If the
  total is missing, show the used amount alone.
- Fan "Stopped" at 0, else "1,193 RPM".
- **Power tooltip:** the limit when there's a fresh or kept one, "default
  limit" when `defaultLimit` is set, never "0 W", and always "On processors
  with built-in graphics, this includes the processor."
- **Temperatures:** colours and tooltips as in decision 32, each sensor
  with its own limits and severity. Share the CPU page's colour code
  without changing how the CPU page looks or behaves. Its text "Limits not
  reported by this processor" must say "by this card" here.

**How each state looks:**

| State | Page |
| --- | --- |
| `Active` | Everything. `Absent` hides the row or box. `Failed` keeps the row with "Unavailable" and the reason in the tooltip. |
| `Quiet` | The same as before. `Kept` values look normal. |
| `Asleep` | Status "Asleep". Usage 0%. Video as the snapshot gives it: 0%, "—" or hidden. Other rows show "—", except Driver. |
| `Gone`, `Unavailable` | Status says so, with the reason in its tooltip. Other rows show "—", except Driver. |
| Any state on `i915` or `xe` | Name, Driver, Status "Awake", "Asleep", "Gone" or "Unavailable", and "Live readings aren't supported for this card yet" in place of the graphs. |
| `Unsupported` | Name, Driver and that same sentence. |
| No cards | "No graphics cards found" and nothing else. |

- **The video box** hides only on `Absent`. Usage then takes the full
  width. On `NoReading` it stays, with "—" in the details.
- **The memory graph** hides only when the total is `Absent`.
- **Rows don't jump** (#241). A row is shown until the card reports it
  `Absent`, and then stays hidden until the card's `generation` changes. So
  a card first seen asleep shows every row with "—", and only rows it
  really lacks disappear, once, on its first reading.
- **Remember the memory total** the same way. A sleeping card's snapshot
  has none, and the memory graph must keep its scale and let its old line
  scroll off. Until a total is known, leave the label empty.
- Reasons are short and in plain words: "Access denied", "Couldn't read
  it". No errno numbers or file names.

**Linked hover,** exactly as in plan section 3:
- One owner on the page. One lookup on the card's timeline, one tooltip,
  one vertical line per visible graph.
- **Finding the sample** (#239). `nearestHistoryPoint()` isn't enough: it
  only reaches 0.6 of a point's own spacing, so after a quiet window it
  finds nothing for 2 s in the middle of a drawn line and then picks the
  farther point (reproduced). Where the timeline is joined, pick the nearer
  of the two points, however far apart. Elsewhere keep the 0.6 rule with
  the 2 s cadence. Don't change the function for the other pages.
- It ends when the tooltip hides, **is destroyed, or changes hands**. Qt
  reuses the same tooltip for another widget without a hide event, for
  example for the card switcher. Watch the tooltip's own events and compare
  its text with ours. Test all three.
- The other pages keep their hover. `graphhover_p.h` may gain shared
  helpers, but no behavior change there.

**Cached text:** language, locale, font and palette changes redraw from
what's already known, without a reading.

### History

- One ring per card: time, the 2 s cadence, usage, video and dedicated
  memory in use, each optional.
- **Two kinds of break** (#239): one for the whole timeline, which hover
  also respects, and one per line for a single missing value.
- **What adds a point:**

  | Result | Point |
  | --- | --- |
  | `Active` | The fresh values. A failed or absent one is missing. |
  | `Asleep` | Usage 0, video as given, no memory. |
  | `Quiet` | **None.** |
  | Anything else | None, and the next point breaks every line. |

- **A missing value breaks only its own line.**
- **A quiet window isn't a break.** The next point joins the last one if
  every update in between was `Quiet` and on time. The cadence stays 2 s,
  so the tooltip's "x s ago" keeps its format.
- **These break the whole timeline:** switching to another card, leaving
  the page, hiding, minimizing, `Gone`, `Unavailable`,
  `crossedSuspend`, and any other gap over 1.5 times the cadence that no
  quiet window explains.
- A new `generation` clears the ring. Switching cards keeps both rings.
- The first sample after entering the page **or switching cards** is a real
  reading, so it adds a point, after a break if there are older ones.
  Otherwise an idle card could show empty graphs for 8 s. That's different
  from the other pages, whose seeds only set a baseline.

### In the window

- **`Page::Gpu`,** last. Rail row after Network, `Ctrl+6` wherever `Ctrl+5`
  is wired, and the page created on first use.
- **Icon:** `video-card`, then `video-display`, then
  `QStyle::SP_ComputerIcon`, through `RailIconEngine`. Breeze has no
  `video-card`, so it shows a colored monitor. Breeze also has a plain chip
  (`show-gpu-effects`), which fits the other icons but looks like the CPU's.
  Take a screenshot of the rail with each, in Breeze, Breeze Dark and
  `--theme current`, for the user to choose from.
- **`collect()` on the GPU page:** capture `/proc/stat`, then read the
  selected card, then `/proc/meminfo`, then finish the CPU reading, as on
  Network. Only commit baselines if the task wasn't stopped. The CPU and
  Memory graphs keep filling. The Applications walk stays paused.
- **The task carries** the card's index and whether this is an entry (page
  entry, card change, becoming visible again).
- **The result carries a copy** of `GpuSnapshot`. The collector's pointer
  is only valid until the next reading.
- **The collector is created on the worker at the first GPU reading** and
  lives until the window closes. **Don't recreate it** on page changes:
  its sleep rules depend on that.
- **The cards** come from `MachineInfo`, which the first sample of any page
  delivers. If the GPU page is opened before that, show the page empty,
  not "No graphics cards found".
- **Switching cards must not touch the CPU and Memory graphs** (#240). Don't
  use `restartSampling()`: its seed adds no CPU or Memory point but moves
  Memory's clock, so a gap would be drawn as a solid line. Add a sample
  kind that reads only the card, like `ProcessKeep`:
  - no `/proc/stat`, no `/proc/meminfo`, no timer restart;
  - if a task is running, let it finish and read the new card right after;
  - the regular 2 s tick goes on as before.

  Drop any card result whose index or visit isn't current, also after
  switching away and back. The CPU and Memory parts of that same task still
  count.
- **Off the GPU page: no GPU reads at all,** and nothing at startup.

### Tools

- `ptm-gpu-mockup` with made-up presets: AMD gaming, AMD encoding video,
  asleep, quiet, failed readings, no video engine, no fan or hot spot, an
  Intel card, two cards, five cards, no cards.
- A GPU preset in `ptm-resize-bench`.

## Traps

- **Don't break CPU, Memory or Network:** intervals, Paused, resume breaks,
  histories, and the Settings submenu on those pages.
- **Opening the page must not widen the window** (#207). `QStackedWidget`
  takes the widest page's minimum. Give labels an ignored width, as
  `DetailLabel` does.
- **Minimum height** (#242). The other pages reserve six text lines for
  their one graph. Reserve **three for each of the two graph rows**, so the
  page isn't taller for having two. The user accepted height growth like Memory (#244, 2026-12-12).
  Keep the minimum close to Memory’s. A few pixels more is fine.
  Measure the minimum with every page open, before and after.
- **Minimum width** (#242). Network's columns leave 122 px for a large
  value. Split the details 3:2 like the Memory page (about 147 px). Large
  values wrap like the Memory page's, and are never cut off with "…".
- **A slow read:** one sensor read can block inside the driver. Leaving the
  page, quitting and the GUI thread must not wait on it longer than they
  wait on other pages today. If quitting does, say so and measure it.
- **The GUI thread touches no files.**
- **No unused code for Intel or NVIDIA.** The table above is all they get.
- **Tests change on purpose, never loosened.** Tests that count five pages
  change, with the reason given.

## Tests

- **Page:** each row of the state table; every value's states; switcher with
  one, two and five cards; a long name; German-length labels at the floor
  width; 14 pt text at the floor width with no number cut off; memory with a
  total under 1 GB; formatting at unit edges; tooltips; temperature colours in
  light and dark; language, locale, font and palette from the cache; 150%.
- **No jumping:** awake, asleep and awake again, with and without a video
  engine, and a card first seen asleep.
- **History:** every row of the point table; one missing value breaking
  only its line; a quiet window joined; each thing that breaks; a new
  generation; a full ring.
- **Linked hover:** the list in plan section 7, every 100 ms across a quiet
  window, and the card switcher taking over the tooltip.
- **Window:** rail row, icon, `Ctrl+6` (rail, open menu, window), created
  on first use, default card, card switch during a read, away and back with
  a late result, hide and minimize, opened before the machine info arrives.
- **Reads, with step 1's fake file operations:** none off the page, none at
  startup, only the selected card, the order in `collect()`.
- **CPU, Memory and Network** histories and intervals unaffected, including
  many quick card switches: every 2 s tick still adds its CPU and Memory
  point.
- **Window size:** opening the page keeps the opening width and may grow
  the height only as far as needed by the page’s minimum (#244).

**Mutations.** Show each failing its test, then restore and byte-compare:
- read the GPU on another page;
- recreate the collector on page entry;
- break the line at a quiet window;
- switch cards through `restartSampling()`;
- forget the memory total when the card falls asleep;
- add a point for `Quiet`;
- let a failed video value break the usage line;
- keep the hover lines when the tooltip changes hands;
- accept a result for the card that was selected before;
- hide the video box on `NoReading`.

## Measure

Paired Release runs, host state noted, in `docs/PERFORMANCE.md`:
- **GPU page idle at 2 s** with the AMD card, with the Intel card, and
  hidden: process, GUI and worker CPU, switches, RSS and PSS after several
  minutes. Compare with CPU Total at 2 s. The reading itself costs
  0.5–1 ms of driver time per update. That part is accepted. Show what the
  page adds to it.
- **The other pages' idle:** expected unchanged.
- **Painting** three graphs at 241 points, hover moving and still, and
  `ptm-resize-bench` with the GPU preset.
- **First open, card switch, leaving during a read,** and quitting during
  one.
- **Steady allocations** on the worker: zero.

Any regression needs numbers, a reason and the user's OK.

## Check

- Release with `-Wall -Wextra -DPTM_BENCHMARKS=ON`, ASan/UBSan with leak
  checking, and the no-libudev build: no warnings, all suites.
- **Screenshots** from `ptm-gpu-mockup`: AMD gaming, AMD encoding, asleep,
  no video engine and Intel, in Breeze Light, Breeze Dark and
  `--theme current`, at 100% and 150%.
- **Live, read-only,** in a private session: the page opens on the AMD
  card, readings match `amdgpu_top --json --no-pc -n 1`, and switching to
  the Intel card doesn't change its sleep state.

## Claims

Take `ui` (`aboutwindow.*`, `gpupage.*`, and `cpupage.*` only to share the
colour code), `tests` and `shared` (`CMakeLists.txt`, `tools/`, the Layout
list in `AGENTS.md`). Take `data` (`gpudata.*`) only if the page needs
something step 1 doesn't give, and ask first. Clear them when you hand
back.

## Your sandbox

- Open the Codex chat on the project folder. No network access.
- Reference sources are in `build/gpu-plan-audit/`.
- Never wake the Intel GPU, and our code never opens `/dev/dri`. Qt itself
  may, for a window on the live desktop. Offscreen and nested runs are fine.
- Never signal the user's processes. No `pkill` or `killall`.
- If something can't run, write "not measured: sandbox" with the exact
  command for the user.

## Hand back

- Update `CHANGELOG.md`, `PLAN.md` status with Claims cleared,
  `docs/PERFORMANCE.md` and `AUDIT.md`.
- Leave `README.md` alone until the user has seen the page.
- List the screenshot paths, and give the user steps to try the page.
- Don't commit, push or install unless the user asks. Stop after step 2.
