# Hand-off: GPU history on other pages

Written 2026-12-14 by Claude Code (Claude Opus 5.5) for Codex, at the user's
request, and corrected the same day after Gemini's audit (#267–#271).
Decision 35, `docs/PLAN-GPU-PAGE.md` section 11.

Once the GPU page has been opened, its graphs keep filling while another page is
shown. Today they get a gap. Build only this, then stop and hand back. If
something can't work as written, stop and ask. The base for paired measurements
is `8390645`.

## Read first

1. `AGENTS.md`: Performance rules, Checks.
2. `docs/PLAN-GPU-PAGE.md`: section **11**, then 4.3 and 4.5.
3. `aboutwindow.cpp`: `updateSampling()`, `restartSampling()`, `refresh()`,
   `updateDisplay()`, `chooseIntel()`, and how `CoreTemperatures` runs as its own
   task after a page's result. This works the same way.
4. `gpudata.cpp`: `Quiet`, `Device::sample()`, `sampleIntel()`. `gpupage.cpp`:
   `stop()`, `apply()`.
5. `AUDIT.md`: #267–#271 with my reply. Where they differ from this file, this
   file counts.

## When it records

All of these must be true:
- The GPU page was opened before in this window, and another page is shown.
- Updates are running: the window is visible and the shown page isn't Paused.
- The GPU page's own interval isn't Paused.
- The selected card is an `amdgpu` card, or an `i915` card on Whole card.

**For `amdgpu`, the worker decides at every reading** whether the card could
sleep. It's only read if one of these is true: `control` is `on`, the status is
`unsupported` or missing, or a connector it already knows is `connected`.
Otherwise read nothing more and record nothing.
- **A sleeping `amdgpu` card is never recorded,** so check this before the normal
  handling of sleep, which would give 0%.
- The worker reports "not recorded", and the page sets a pending break without
  moving the graph's end.
- Don't look for new connectors here. A dock plugged in later counts after the
  next visit to the GPU page. Known limit.

**For Intel, the driver must be `i915`** and the source Whole card, both on the
GUI thread and on the worker. If the worker finds no helper, it must not fall
back to a scan here. It reports that the helper is missing, and the GUI thread
changes the card to Apps only and stops recording.

## How often

- **On every restart of the shown page's updates** (page change, interval change,
  the window shown again): once, right after the page's first result.
- **On a regular update:** every time if the shown page updates as slowly as the
  GPU page's interval or slower. Otherwise when at least 85% of the GPU interval
  has passed since the last GPU reading started, on the GPU page or off it. Use
  `CLOCK_BOOTTIME`, like the graph, so suspending the computer makes it due.
- **The point's cadence** is the longer of the two intervals.

`build/claude-gpu-review/follow-sim.py` simulates this with early and late ticks
and random page changes: 2 false gaps in 804,000 readings. With the 85% rule
alone there were 1,653, and skipping the reading after a page change gave 3,563.

## How it runs

- **Its own task,** a new `SampleKind`, started when the page's result has been
  **completely** applied. `updateDisplay()` handles Applications last and has
  early returns, so make sure every path gets there.
- **One order for everything that's waiting,** used after every kind of task,
  `ProcessKeep` included: an entry, Processes after an action, core temperatures, a
  missed regular update, and only then the GPU. Put it in one function. Today each
  kind has its own partial list.
- A regular update that comes due while it runs is remembered, on every page, as
  with `CoreTemperatures`.
- A page change, hiding, an interval change or a helper failure cancels it and
  forgets a waiting one. The result also needs the current visit, card and source.
- If the GPU page was left before its first reading, the collector or the card's
  sensor files don't exist yet. Do the usual one-time setup then.
- It reads no `/proc/stat` or `/proc/meminfo`, and adds no CPU or Memory point.

**What's read**
- **`amdgpu`:** the status, usage, video and dedicated memory in use, from the
  files already in use. No temperatures, power, clocks, fan or limits. Cards that
  take video from `gpu_metrics` read that file.
- **`i915`:** the status and the helper's totals. No clock and no search for
  memory. But do the one-time look at the card's engines if it hasn't happened,
  for example because the GPU slept during the whole visit. Without it, Video
  can be wrong.
- Everything else about a reading stays as it is: the status check first,
  identity checks, failed values, suspending the computer, and 0% while the
  `i915` GPU sleeps.
- **It must not replace what the page remembers:** details, the power limit and
  its one-minute clock, shared memory, the low count for quiet windows. The
  exception is usage and video on `i915`: the worker must remember the newest ones,
  because coming back without a new helper line shows them (#272). It must
  record when the last read of an `amdgpu` card ended, because the windows count
  from that. It also ends a window that was still running, or coming back would
  show old details for up to 6 s.

**On the page**
- Only the history, its end time and a pending break change. Nothing is drawn,
  laid out or translated, and the last details stay as they were.
- A replaced card (new generation) still starts over. A recording alone must not
  mark the card as sampled, or the page could briefly say "Unavailable".
- **Leaving the GPU page doesn't break the line by itself anymore** when recording
  goes on, but it still clears the hover. The existing rule about late points does
  the rest: a gap appears once a point comes more than 1.5 times too late.
- **These always break it,** however short: leaving with a card that isn't
  recorded, hiding or minimizing the window, and Paused on either page, also when
  that happens on another page. `updateSampling()` only tells the GPU page about
  it while that page is shown.
- Coming back reads everything at once, as now, and joins the line.

**KDE's helper**
- It keeps running on other pages while the rules above hold, and stops when they
  don't: window hidden, either page Paused, another source. The same process
  carries on when coming back.
- If the GPU was asleep the whole time the page was open, the helper may start
  from another page, once the GPU is awake. Same checks as on the page.
- **If it fails on another page,** fall back to Apps only right there: remember
  the failure, clear the graphs, stop recording. This one update of the hidden
  page is fine. No scan, no retry. The GPU page
  then shows App usage with the reason. `chooseIntel()` returns early off the GPU
  page today.

## Traps

- **Never opened the GPU page:** no new work, timer, task or allocation.
- **A slow or stuck GPU file** must not hold up the shown page's own result or
  quitting any longer than on the GPU page today.
- **The same thing must not run twice:** going to the GPU page while this task
  runs, and the reverse.
- **No allocations** on steady recordings.
- **Tests change on purpose, never loosened.** Tests that expect a gap after
  visiting another page change, with the reason given. Keep one for each card
  that isn't recorded.

## Tests

- **Rules:** each row of the table in section 11; each condition in "When it
  records", also changing while away; a display unplugged and plugged in again.
- **Timing with a fake clock:** every pair of intervals, ticks 50 ms early and
  200 ms late, quick page changes. Compare the points with the expected times.
- **Joined line:** GPU to every other page and back within 2 minutes: no break, and
  the hover works on the points in between. More than 2 minutes: a full graph.
- **Gap:** hidden, minimized, Paused on either page, suspending the computer, Apps
  only, `xe`, an `amdgpu` card that could sleep.
- **Files:** exactly which ones are opened per reading, for both drivers. None for
  a card that isn't recorded, apart from its status, `control` and connectors.
- **Page:** no paint, layout or text change while away. Details, power limit and
  shared memory right after coming back.
- **Helper:** same process after coming back; sleep and waking while away; start
  while away; failure while away; stopped when hidden and on either Pause; none
  left after quitting from another page.
- **Quick round trips** well under 1.5 intervals: hidden, Paused, Apps only, `xe`,
  an `amdgpu` card that could sleep, one that is asleep, and a display that comes
  back. All of them show a gap.
- **Left before the first reading:** AMD with and without `gpu_metrics`, `i915`
  with and without the helper, `i915` asleep during the whole visit and then
  awake, with and without video engines.
- **Order:** core temperatures and Processes actions aren't delayed or lost; a slow
  GPU file doesn't delay the page's result; a page change during the task.

**Mutations.** Show each failing its test, then restore and byte-compare:
- run it inside the page's own task;
- drop the "every time if slower" rule;
- skip the reading after a page change;
- record a card that could sleep;
- record Apps only;
- replace the remembered details;
- break the line on leaving;
- let the failure return early off the page;
- keep the helper while the GPU interval is Paused;
- keep the `xe` helper after leaving;
- record 0% for a sleeping `amdgpu` card;
- scan the apps when the helper is missing;
- don't end a running quiet window.

## Measure

Paired Release runs against `8390645`, host state noted, in
`docs/PERFORMANCE.md`:
- **Every other page at its default interval,** and CPU and Memory at 0.5 and 1 s,
  each in three states: GPU page never opened, opened with AMD, opened with the
  `i915` card on Whole card. CPU, context switches, RSS and PSS. Include the
  helper.
- Expect no change if it was never opened, about 0.03–0.04% of one core more for
  AMD at 2 s, and about 0.02% for `i915`. Being clearly higher needs a reason.
- **Tick to screen** on every page, with and without: unchanged.
- **CPU per reading,** with and without the details. Page changes and quitting
  during a reading.
- **Sleep, live:** how much of the time the Intel GPU is awake on the CPU page with
  recording, against the app closed. Same method as 4b.

KDE's real helper may or may not run in your sandbox. If not, use the fake one,
write "not measured: sandbox" and list the commands. Claude Code runs them.

## Check

- Release with `-Wall -Wextra -DPTM_BENCHMARKS=ON`, ASan/UBSan with leak checking,
  and the no-libudev build: no warnings, all suites. Build folders from before
  2026-12-14 need a new `cmake` run, because KDE Frameworks moved to 6.33.
- No screenshots needed, the page looks the same.

## Claims, sandbox and hand-back

- Take `data`, `ui`, `tests` and `shared`. Clear them when you hand back.
- Never wake the Intel GPU on purpose. Never signal the user's processes. No
  `pkill` or `killall`.
- Update `CHANGELOG.md`, `PLAN.md` status, `docs/PERFORMANCE.md` and `AUDIT.md`.
  `README.md` needs no change.
- Give the user steps to try it.
- Don't commit, push or install unless the user asks.
