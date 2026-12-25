# Plan: CPU page update interval

Started 2026-12-04 by Claude Code (Claude Opus 5.5) at the user's request:
an "Update Interval" item in the Settings menu, shown only on the CPU
page, that changes how often the CPU page updates. All choices in
section 5 were decided by the user on 2026-12-04 (decision 25). Sections
2–4, 6 and 7 were revised after Codex's audit (`AUDIT.md` #93–#104).

## 1. Today

- One 2 s `QTimer` for the whole window (`aboutwindow.cpp:1243`,
  `MemoryCollector::SampleInterval`, `systemdata.h:125`). On the CPU page
  the Applications walk is paused (CPU plan 3.2), so a CPU-page tick reads
  only the CPU sources: `/proc/stat`, clocks, package temperature, power,
  load, and core temperatures while Per core is shown.
- `updateSampling()` treats "the timer is running" as "the window should
  sample": it starts the timer on show, expose and unminimize, and
  `restartSampling()` only dispatches while it runs (#93).
- Code that assumes 2 s:
  - `cpudata.cpp:413`: a usage interval longer than 1.5 × 2 s is a gap
    (re-baseline, graph break, #70).
  - `cpudata.cpp:711`: power drops a sample when the gap is more than
    3 × 2 s.
  - `CpuHistory` (`cpupage.h:39`, `append()` at `cpupage.cpp:859`): 60
    points; evicts when full or when the oldest point is *more than*
    120 s old, so both ends of the window are kept (#97).
  - `cpupage.cpp:254–263`: the graph's hover tooltip snaps within a fixed
    1,200 ms and formats ages in whole seconds (#98).
  - "% usage over 2 minutes" (`cpupage.cpp:1043`) and the graph's
    accessible name (`:230`) stay valid: the span stays 2 minutes.
  - The Applications tooltips say "2-second interval"
    (`aboutwindow.cpp:405–416, 486`); they stay correct because
    Applications stays at 2 s, and `SampleInterval` and `PssInterval`
    (2 s, 4 s) stay the Applications constants (#104).
  - Tests and tools (#104): `fixedHistory` asserts 60 slots at 2,000 ms;
    the mockup presets and `ptm-resize-bench` use a 2 s preview history;
    `ptm-cpu-sample-bench` sleeps between samples without telling the
    collector what cadence it stands for; `cpudata-test` assumes 2 s for
    gap and Speed and uses 6 s / 6 s + 1 ms for the power limit.

## 2. What it does

- **Settings menu, CPU page only:** an **Update Interval** submenu with
  radio items (5.1), above the existing items, hidden (not disabled) on
  the Applications page. F10 and the Settings row open the same menu.
- **Scope:** only CPU-page ticks follow it. The Applications page always
  samples every 2 s (and refreshes PSS every 4 s); switching pages
  switches the cadence.
- **The setting is a preference, separate from the timer (#93).**
  Whether the window samples is worked out from four things: visible,
  not minimized, exposed; the page shown; and, on the CPU page, the
  chosen interval. Show and expose resume sampling only if the current
  page's setting allows it, so Paused survives a hide or an expose, and
  Applications always resumes at 2 s even when the CPU page is Paused.
  A change made while hidden is only recorded and takes effect on show.
- **Changing the interval while running** restarts the timer at the new
  cadence and runs an immediate seed sample (the #72 path): usage and
  power get new baselines, no point is added, **no break** (5.1).
- **Changed 2026-12-14 (decision 36, #273):** Paused only freezes its own page.
  CPU and Memory history and the GPU recording go on every 2 s, the frozen graph
  has its own copy of the history, and resuming CPU or Memory adds no break. See
  `docs/handoffs/HANDOFF-PAUSE.md`. The rest of this list describes the state before that.
- **Paused (#93):** cancels any outstanding work, including a deferred
  tick or a Per core sensor read, and leaves the last published view as it
  was: values, tooltips and the graph's end time don't move (the CPU page
  stops calling `updateCpuPage(nullptr, …)`, which advances the graph to
  "now"). Hover still works on the frozen graph. A Total / Per core switch
  while Paused shows the cached values without reading sensors.
  - **Leaving a Paused CPU page:** Applications samples at 2 s as usual
    and keeps appending to the shared history (CPU plan 3.3). Coming back
    while still Paused shows the frozen CPU details with the graph as
    it now stands (including the points Applications added), not the
    frozen graph. Codex noted the ring can't keep both; this is the
    simple, honest choice.
  - **Resuming from Paused** (or after a hide): usage and power are reset,
    the first new point carries a **break**, even after a short stop.
- **Resets that can't be lost (#94):** a pending usage or power reset and
  an owed break stay owed until a seed actually ran and its result was
  accepted by the GUI, not just until a task was queued. Each task
  carries what it needs by value (page, cadence in milliseconds, task
  kind, reset intent, stop token), applied on the worker in that same
  task, including the Applications path's captured stat read. Results
  from a superseded task are dropped even if their page matches again
  after a quick switch back.

## 3. What has to follow the interval

- **Collector limits (#95):** the cadence travels with each task as
  milliseconds (not `std::chrono::seconds`, which would truncate 0.5 s and
  1.5 × 1 s), to both `CpuCollector::sample()` and the Applications
  `finishCapturedUsage()` path; Paused is a separate state, never a
  duration. Limits, tested at equality and one millisecond past:

  | Cadence | Usage gap starts above | Power valid through |
  | ---: | ---: | ---: |
  | 500 ms | 750 ms | 1,500 ms |
  | 1,000 ms | 1,500 ms | 3,000 ms |
  | 2,000 ms | 3,000 ms | 6,000 ms |
  | 5,000 ms | 7,500 ms | 15,000 ms |

  The suspend check stays on both measured deltas and seeds; #67 (a
  failed read only re-baselines), #70 (a gap re-baselines, the next point
  breaks) and the sensor-only read (touches no baseline) are unchanged.
  At 5 s, check the 15 s power limit against the packages' RAPL range,
  since only one counter wrap can be corrected.
- **Cadence is nominal, spacing is measured (#96):** the timer starts
  before the worker reads `/proc/stat`, and a sensor-only read can delay a
  regular tick. Keep the regular deadline while an undisturbed sensor read
  runs; on a page, pause or interval change, drop that read's result and
  any deferred regular tick, seed first, then run at most the Per core
  read still needed; never carry deferred CPU work into Applications or
  republish old temperatures. Tests and measurements check the actual
  spacing between `/proc/stat` captures, especially the first regular tick
  after a seed.
- **Graph history (#97):** the window is half-open, `(end − 120 s, end]`:
  a point exactly 120 s old is dropped, everywhere the graph uses the
  window (`append()` eviction, `sync()`, paint, hover, the accessible
  minimum and maximum). Capacity is **241** points, so a full 2 minutes at
  500 ms fits even with clock jitter; at 2 s that keeps 60 points and at
  5 s 24. Memory: `CpuPoint` is 48 bytes and `QPointF` 16 here, so the
  ring adds about 8.6 KB at startup and the graph's polygon reserve about
  5.8 KB once the CPU page opens, before allocator overhead. Test cutoff,
  wrap, mixed spacing, gaps and the first point after a long pause.
- **Hover (#98):** snap per point, by the cadence that point was sampled
  at (stored with the point), within 60% of it; never across a missing
  point or a `breakBefore`; ages shown with the resolution of their
  cadence (0.5 s points don't all read "1 s"). Test both switch
  directions and hovering on either side of a break.
- **Texts (#102):** the Speed tooltip says Speed is the busy-weighted
  average of recent clock readings over the measured interval (no "2 s"
  there today); Power keeps "over the measured interval". The CPU plan's
  2 s notes (`docs/plans/PLAN-CPU-TAB.md`) are updated when this is built.

### Static texts and repeated GUI work

- **Built once, per `MachineInfo` (#100):** Processor (text and tooltip),
  Cores with the P / E split, the Favored list and its explanation, and
  Max clock with its grouped max and base tooltip. Rebuilt when hardware
  data first arrives or actually changes (`setView()` also replaces it in
  previews), and on language, locale and font changes.
- **Still live:** Usage, Speed, Temperature, Power, Load average, the
  **Threads** tooltip (offline CPUs) and the online-unknown state, from the
  latest accepted `/proc/stat` result, including recovery after a failed
  read and newly seen CPUs. `MachineInfo`'s thread count is the startup
  count; if Threads is meant as a current count, it needs the live source.
- **Visibility:** Favored hides with an empty list and Max clock with no
  group maximum (keep the base-only fixture); set when the static texts
  are built, not every update.
- **Language and locale (#100):** `CpuPage::changeEvent()` handles locale,
  font and palette but not `LanguageChange`; constructor captions,
  accessible names and the Total / Per core buttons need retranslating.
  Format with the widget's locale (or follow `QLocale()` changes). After a
  language, locale or font change, refresh the visible tooltip, current
  values and graph accessibility from cached readings, also while Paused.
  Keep the elision and glyph caches invalidated on font changes.
- **Other repeated work (#101):** `cpuPageView()` re-converts the clock
  limits and maps reason texts each update; `apply()` re-applies legend
  and row visibility and rebuilds the owned tooltip even when its inputs
  didn't change; the Per core path re-merges topology, re-sorts and
  re-groups cells and calls `prepareText()` on every sync, though order and
  groups only change with topology or online siblings. Compare the inputs
  instead (keeping the ones that can vary, like P-core capacity and
  availability), without preparing tooltips nobody opened. Measure the
  Details update and the Per core update separately.

## 4. Accuracy and cost

The kernel counts CPU time in 10 ms ticks (`CLK_TCK` = 100 here). Nominal
steps, from 1 tick ÷ the interval (`readUsage()` divides by the ticks
actually seen, so online changes, missing deltas and jitter move them):

| Interval | One CPU | Total (24 CPUs) |
| --- | ---: | ---: |
| 0.5 s | 2 points | about 0.08 points |
| 1 s | 1 point | about 0.04 points |
| 2 s (today) | 0.5 points | about 0.02 points |
| 5 s | 0.2 points | about 0.008 points |

The Usage value rounds to one decimal. At 0.5 s Speed is noisier: a
single busy tick can dominate the weighting at light load, the busiest
CPU changes more often, and with no busy CPU the plain mean is shown
(#102). Power divides measured energy by measured time; at 0.5 s check
the RAPL update cadence and quantization against a matched reference
(idle, fixed load, bursts, wraps, unavailable).

**Cost (#103):** today's measured whole-process CPU-page idle is about
0.05% of one core on Total and 0.11% on Per core at 2 s (CPU step 5; 0.04%
and 0.072% in other runs), so Per core's extra is about 0.06 points.
Faster intervals add work per tick, but sysfs caching (coretemp keeps a
value about 1 s), graph point counts and text reuse mean cost doesn't
scale exactly with the tick count: no estimate replaces measuring each
interval. All of it is real work. Below 0.5 s per-CPU numbers move in 2+
point steps and the cost keeps rising; not offered.

## 5. Choices (the user's, decided 2026-12-04, decision 25)

Picked after an interactive mockup. The saved default revision of
2026-12-19 supersedes the original fixed 2 s startup rule.

1. **Intervals** include Default, 0.5 s, 1 s, 2 s, 5 s and **Paused**.
2. **Labels** begin with “Default (2 seconds)” using the saved value,
   then "0.5 seconds", "1 second", "2 seconds",
   "5 seconds", then a separator and "Paused". Radio items.
3. **Graph span:** **always 2 minutes**, with the history sized once at
   startup for the fastest interval (241 points; about 8.6 KB plus a
   5.8 KB polygon reserve, corrected from "about 3 KB" by #97); caption
   and accessible name stay "2 minutes".
4. **Only the General default persists.** A new session starts each
   eligible page at that value. A second launch that only raises
   the running window keeps that window's choice. **Per core follows**
   the chosen interval (no cap).

Not chosen: no Paused, a 1 s floor, names ("High", "Normal"), a span that
follows the interval, remembering it, capping Per core at 1 s.

### Settings submenu details (#99)

- Set the submenu item's visibility and radio state **before** the menu
  computes its size and position above the Settings row.
- On a page change, close an open Settings menu and its submenu (today
  `selectPage()` only closes it through `closeOverlay()`, which returns
  early when the rail isn't floating), and ignore an interval choice that
  lands after the switch.
- The submenu belongs to the same popup family as the root in the
  overlay's focus rules and the native outside-click dismissal.
- All five radio items, across the separator, show the CPU page's
  preference; choosing the item that's already checked changes nothing.
- Verify click, F10, the table's separate Shift+F10, native placement,
  Esc, activation and outside clicks, and page switches with the root and
  submenu open, in every rail state.

## 6. Steps

1. **Interval plumbing:** sampling worked out from visibility, page and
   preference (#93); per-task cadence, resets and stale-result rejection
   (#94); millisecond limits in the collector (#95); seed and sensor-read
   ordering (#96); half-open 241-point history (#97); per-cadence hover
   (#98); texts (#102); static texts, live Threads tooltip, language
   handling and the other repeated work (#100, #101); tests, fixtures and
   tools updated (#104). The submenu doesn't exist yet: tests drive the
   preference directly.
2. **Settings submenu** (#99): radio items, CPU page only; tests and
   screenshots in light, dark and the user's theme at 100% and 150%.

## 7. Cost to measure (#103, #104)

Paired Release runs against the commit before each step, with host load,
CPU affinity, theme and scale matched and commands logged:

- Total and Per core at every interval, Paused and hidden: idle process,
  GUI and worker CPU, wakeups, worker CPU and wall time per tick, actual
  tick spacing, late or skipped deadlines, sample-to-paint latency.
- Details, graph and Per core update costs; `CpuGraph::sync()`, paint,
  hover and resize with a full 241-point history (hybrid polygons).
- Startup, first CPU page and first Settings menu open, warm submenu, an
  interval change.
- RSS and PSS after several minutes.
- The Applications page still at 2 s and PSS at 4 s in the same runs.
- Cold and cached sensor reads separately; native Wayland for the popup,
  focus and presentation timing.
- `ptm-resize-bench` with a dense (0.5 s) preview history as well as the
  2 s one; `ptm-cpu-sample-bench` given the cadence it stands for, apart
  from the measured elapsed time.
