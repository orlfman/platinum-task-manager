# Plan: graphs that keep recording on other pages

**Both parts are built, 2026-12-21.** Part 1 is committed in `9b79bad`. Part 2 waits
for an independent review and the user (see `PLAN.md` status).

2026-12-20, Claude Code (Claude Opus 5.5), against `762ab59`. **Handed
off for building in two parts** (user), no code changed yet:
`docs/handoffs/HANDOFF-BACKGROUND-GRAPHS-PART1.md`, everything records by default, then
`docs/handoffs/HANDOFF-BACKGROUND-GRAPHS-PART2.md`, the switches. The user finds it annoying that some graphs pause
while another page is shown and asked for a list of what pauses and a plan.
The goal is a choice in Preferences: **one switch per graph page, all on by
default** (user, 2026-12-20). On keeps the graph recording on other pages, off
pauses it. **All four record from launch,** not from the first visit (user, same
day, after noticing that GPU waits until it is opened). **Every GPU that can be
read without keeping it awake records,** not only the selected one, and so does
every connected, awake network adapter (user, same day). **A fifth switch lets
recording go on while the window is minimized or hidden,** also on by default
(user, same day).

This replaces choice 7 of `docs/plans/PLAN-NETWORK-PAGE.md` and the
matching part of `PLAN.md` decision 28 (network counters read only on the
Network page), and "once the GPU page was opened" and "only the selected card" in
decision 35 and `docs/plans/PLAN-GPU-PAGE.md` section 11.

Revised the same day after Gemini's audit and recheck (`AUDIT.md` #409–#418). All
ten findings were right.

## 1. What happens today

Read from `src/app/aboutwindow.cpp` (`updateSampling()`, `refresh()`,
`collect()`, `applyResult()`, `recordGpu()`), not tested on screen.

| Page | On other pages, graph | On other pages, everything else |
| --- | --- | --- |
| CPU | Keeps recording | Clocks, temperatures, power, load, process and thread counts and the Per core view aren't read. They have no history. |
| Memory | Keeps recording | The details under the graph aren't read. They have no history. |
| GPU | Keeps recording after the first visit, selected card only. Not for `amdgpu` cards that could sleep, `xe`, or Intel on Apps only (`docs/plans/PLAN-GPU-PAGE.md` section 11). | Clocks, temperatures, power and fan aren't read. |
| **Network** | **Stops. Gap on return, empty after 2 minutes away.** | Rates, totals, link, addresses and Wi-Fi aren't read. The change watcher is closed. |

Also:

- **Before the first visit** GPU and Network have recorded nothing.
- **Point spacing** follows the shown page. Applications and Processes always
  update every 2 s, so a CPU graph set to 0.5 s gets a point every 2 s there.
- **Paused** on CPU or Memory freezes the view while recording goes on. Paused
  on GPU or Network stops that page's recording (decision 36).
- **Hidden, minimized or fully covered window:** every graph stops and gets a
  gap.

So three things are missing: Network can't record off its page, GPU and Network
don't record before their first visit, and nothing can be switched off.

## 2. The switches

A second card on the General tab of Preferences, under Default update interval.
**Look and wording approved by the user from a mockup, 2026-12-20.** The last row
was added afterwards at the user's request and replaces a note saying that all
graphs pause then.

> **Keep graphs going in the background**
> These graphs keep recording while you're on another page, so nothing is missing
> when you come back. Turn one off if you'd rather it pause.

| Icon | Row | Description |
| --- | --- | --- |
| `show-gpu-effects` | CPU | How busy your processor is. |
| `dialog-memory` | Memory | How much of your memory is in use. |
| `network-wired` | Network | Download and upload speed for each of your connections. |
| `monitor` | GPU | How busy your graphics cards are. Cards that go to sleep to save power are left alone. |
| `view-hidden` | When minimized or hidden | Keep recording even when you can't see this window. Uses a little more power. |

Each row has the sidebar's icon at 22 px, the name in the normal font with its
description below, and a `PreferenceSwitch(false)` on the right. A thin line
separates the rows. Pictures and the mockup's code are in
`build/background-graphs-mockup/` (ignored by git). The mockup skips three things
the real window needs (#415):

- Icons follow theme, palette and scale changes through `PreferenceIcons`, with
  the sidebar's fallback names (`NavigationRail::reloadIcons()`), and one for
  `view-hidden`, so other icon themes don't leave a blank.
- Row names are plain text and wrap, so large fonts and long translations don't
  widen the window.
- Each switch has its row name as accessible name and its description as
  accessible description, with the save error added while there is one.

What the switches do:

| Switch | On (default) | Off |
| --- | --- | --- |
| CPU | As today | No points off the page, one gap on return |
| Memory | As today | No points off the page, one gap on return |
| GPU | **From launch, every readable card** (sections 3.4, 3.5) | Only the selected card, only on its page |
| Network | **New, from launch,** section 3 | As today |
| When minimized or hidden | **New,** section 2.3 | Every graph stops and gets a gap, as today |

- **A switch only concerns other pages.** Paused on the page's own Update
  Interval keeps its meaning, also behind its own page (decision 36). Paused on
  GPU or Network still stops recording with the switch on.
- **Hidden, minimized or covered window:** the last switch decides. Off stops
  every graph. On keeps the graphs going whose own switch is on.
- **Applies at once and is saved,** like the default interval. Turning one off
  from another page cancels a running background reading of that graph and
  leaves one gap. Turning it on starts recording with the next reading.
- **GPU cards that could sleep** are still never recorded off the page.
- `PreferenceSwitch(false)` rows with accessible names, disabled until the
  settings are loaded. The shared save error and Retry cover them too.
- **Window size:** General becomes the taller tab. The window opens at the taller
  tab's height, 650x597 in the mockup against 650x551 today (Breeze, Noto Sans),
  and still doesn't change between tabs. Small screens scroll.

### 2.1 Saving

`UserSettings` gets five booleans, written by the existing writer in the same
file and the same whole-snapshot save:

```ini
[General]
DefaultUpdateIntervalMs=2000
RecordCpu=true
RecordMemory=true
RecordGpu=true
RecordNetwork=true
RecordHidden=true
```

Each key is parsed on its own. Only `true` and `false` count. Missing, repeated
or malformed gives `true` without affecting the other keys. An older version of
the app drops these keys when it saves. `applySettings()` takes the whole
`UserSettings` instead of a growing parameter list.

Built with two details this plan left open (2026-12-21). Until the settings are
loaded no graph counts as switched on, so a window that starts minimized reads
nothing until then. If they load between showing the window and its first expose
event, that event still chooses the first reading (#429).

### 2.2 CPU and Memory off

- Points are added only while the page is shown, or when it is Paused and shown.
- **Pausing a graph** happens when its page is left with its switch off, or its
  switch is turned off while another page is shown. Both do the same (#414):
  set the break (`m_usageBreakPending` or `m_memoryResumeBreak`), and drop a
  point from a reading still under way. For CPU also clear
  `m_currentUsageSample` right then, so returning never flashes an old value.
- **No baseline reset is stored for later** (#418). A reset that waits for the next
  seed could fire minutes after the switch was turned back on and draw a second
  gap. None is needed: the CPU collector already starts over by itself when
  readings were skipped, and the break above marks the one gap.
- Returning to Memory with its switch off uses the current time as the end of
  the graph, not its last point, so the graph doesn't jump when the seed arrives.
- **The reads stop only where nothing else needs them.** Applications and
  Processes need `/proc/stat` themselves and keep `captureStat()` and
  `finishCapturedUsage()`. Only the CPU point isn't published. On Memory, GPU
  and Network the stat read can go when CPU is off, and on CPU, GPU and Network
  the meminfo read when Memory is off.
- **Every result carries its own `sampleTime`.** Today Network's page update hangs
  on `result.memoryGraph`, so leaving that out would freeze the Network page. The
  time comes from the collector's clock, the one the tests replace, through a
  small `CpuCollector::now()`. No direct `clock_gettime()` in the window.
- Behind a paused page, the timer runs only if some graph still records, and
  turning a switch on starts it again. The frozen view depends on the page being
  Paused, not on that timer.

### 2.3 While minimized or hidden

- **On by default** (user, 2026-12-20). This changes the performance rule "Do no
  work nobody sees" in `AGENTS.md`, which pauses all sampling while hidden. When
  this is built the rule gets one exception: these cheap graph readings.
  Everything else still stops.
- **It costs something all the time the app is open,** also while minimized all
  day, where it uses practically nothing today. That includes the Intel helper
  with its 4.7 MB and one wakeup per second. Measure it before the commit and
  give the user the number.
- **Hidden means** what `visibleForSampling()` tests today: minimized, not visible,
  or not exposed, such as fully covered, on another virtual desktop or behind
  the lock screen, as far as the compositor reports it.
- **Only between the first show and closing** (#410). Nothing records before the
  window was shown once. `closeEvent()` stops recording, the helpers and the
  watcher before the window hides, and showing it again allows them. A window
  waiting to quit (`m_quitAfterPrivAction`) never records.
- **On:** only graph readings, as behind a paused page: CPU usage, meminfo,
  network counters and GPU history. No Applications or Processes walk, no PSS,
  clocks, temperatures, power, Wi-Fi or painting. Precise clock counters stop.
- **How often:** every 2 s for CPU and Memory. GPU and Network no more often than
  their own interval.
- **Hiding doesn't restart anything** (#416). No seed and no extra reading.
  - The pending tick stays. Its reading uses the interval it was started with, and
    only then the timer and later readings go to 2 s. With 2 s from the start,
    hiding a page that updates every 5 s would draw a false gap for CPU and Memory.
  - A reading under way may finish. `applyResult()` gets its own path for a
    normal reading that comes back after hiding: it keeps the points of graphs
    that still record and touches no widget. Changed precise clocks don't make
    its CPU usage stale. Other stale results are dropped as today.
  - A seed that was still waiting, right after a page switch, runs as a
    background seed.
- **What records is compared per graph** (#416). `updateSampling()` returns early
  when interval and background state haven't changed. That misses hiding a
  Paused page whose own switch is off. The check must include visibility and
  the set of graphs that record.
- **The shown page counts as another page** while hidden, so with its own switch
  off its graph pauses too. Paused on GPU or Network still stops them, and CPU
  and Memory go on as behind their paused page.
- **Coming back** shows the full graph with no gap and seeds the page as today.
  Section 3.1's rule keeps quick hiding and showing from adding points.
- **Close Application and End Task** are updated whenever page sampling starts or
  stops. Today that happens only when recording starts, which would leave them
  disabled after a restore.
- **The Intel helper and the network watcher keep running** while hidden when this
  is on and their graph records.
- **The switches work at any time.** Preferences is its own window and can cover
  the main one or stay open on another screen, and the settings can load after
  a minimize. `applySettings()` therefore runs `updateSampling()` whenever one of
  the five switches changes.
- Suspend still gives one gap.

## 3. Network on other pages

With its switch on, the Network graph records from launch while another page is
shown, for every connected adapter. Otherwise the same rules as the GPU
(decision 35).

- **Not while** the Network interval is Paused, or the window is hidden, minimized
  or covered with that switch off. Paused on another page doesn't stop it.
- **How often:** with the shown page's updates, but no more often than the
  Network interval (section 3.1).
- **Off the page, only the byte counters are read.** No `nl80211`, and no
  label, switcher or graph work for a normal reading.
- **First reading after the first page is on screen** (section 3.4).

### 3.1 Sampling

**Tasks.** New `SampleKind::NetworkHistory`, its own small task like `GpuHistory`,
after the shown page's result. The shown page then never waits for the network
driver or a netlink timeout. It calls only `captureNetworkCounters()`, takes its
time from `CpuCollector::now()`, and leaves the CPU and memory baselines alone.

**What records in the background** (#409). A graph records in the background when
the settings are loaded, its switch is on, its interval isn't Paused and its page
isn't being sampled:

- Network: `m_page != Page::Network || !m_samplingCadence`. While hidden the
  shown page isn't sampled, so this covers 2.3.
- GPU, per card: the same test, plus every card except the selected one while
  the GPU page is sampled (3.5).

**Order.**

- A finished `Seed` or `Regular` task queues the history tasks that are due.
  Only those two do. A history task never queues another one, or GPU and Network
  would keep starting each other.
- `drainSamples()` runs them one after the other on every page. Today its GPU
  page branch hides everything after it. It may only be taken when a card change
  is waiting.
- A regular tick that comes due meanwhile is kept through
  `m_regularSamplePending`, also for `NetworkHistory`.
- In the background with CPU and Memory both off there is no main reading.
  `refresh()` then starts the due history tasks directly.
- A cancelled or stale result is dropped, but its `resyncNetwork` flag goes back
  to `m_networkResyncPending`.

**When a reading is due** (#410, #412), for Network and for each GPU card:

- When the shown page updates as slowly as the graph's own interval or slower,
  at every regular tick. Otherwise, and after every seed, once at least 85% of
  the interval has passed since its last reading started.
- **Every reading in the background is a real point.** A seed never sets a
  baseline on its own. Byte counters give a correct average over whatever time
  passed, so nothing is thrown away, and switching pages quickly can't starve
  the graph or fill it with extra points.
- **On the graph's own page, a seed that isn't due** still reads everything for the
  details but adds no point (#417). "Last reading" in these rules always means the
  last one that counted as a point, or the baseline if there is none yet.
  - Whether it is due is decided when the task starts and goes with it.
  - Network: keeps the old baseline for the speeds. The totals shown come from
    the new reading, so they are stored apart from the baseline. With no baseline
    yet it becomes one. A failed reading, suspend, a changed adapter or counters
    that went backwards act as on any other reading.
  - `i915` on Whole card: the collector must not move its helper baseline, or the
    usage since the last point would be lost. It shows the last usage and video
    values. AMD values are momentary and need nothing special.
  - The end of the graph moves on, but not the time the gap rule measures from.
- **A gap** is drawn when recording was stopped, a reading failed, the computer
  slept, the adapter or card changed, or more than 2.25 times the longest
  interval in effect since the last reading passed. Points keep their normal
  cadence.
- **Hovering works wherever a line is drawn** (#417). `nearestHistoryPoint()` gets
  the rule `gpuPointAt()` already has: between two valid points without a gap the
  nearer one always counts. Otherwise points more than 1.5 intervals apart leave a
  spot without a tooltip. CPU and Memory use the same function and gain it too.
- This replaces the GPU's reading after every seed and its 1.5 limit.

Checked with `build/background-graphs-mockup/timing-sim.py`: 960,000 readings, all
intervals, random page switches from 0.05 to 60 s and hiding, 5% timer error. The
longest real spacing was 1.94 times the interval, so no false gaps, and no two
points were closer than half an interval. With this plan's first rule, fast
switching left up to 50 intervals without a point. The same script checks CPU and
Memory, which keep seeds and their 1.5 limit, over 2.2 million readings with
hiding: 27,587 false gaps when the pending tick uses 2 s, none with the rule in
2.3.

### 3.2 Page

- `selectPage()` no longer stops the Network history when leaving or entering
  while recording goes on. Pausing, suspend and hiding with 2.3 off still stop or
  break it, from **any** shown page. Today `updateSampling()` does that only
  when Network is the shown page.
- Background readings go into the store (3.4) and touch no widget. They never use
  the Wi-Fi details left in `NetworkCapture` from an earlier visit (#412).
- On return the graph and the last rates are drawn at once, then the normal
  seed fills totals and Wi-Fi. The last rates stay only while recording was
  continuous. A failed reading, a pending gap, suspend, a changed adapter or a
  last reading beyond the gap limit shows "—".
- `intervalChanged()` and `applySettings()` handle Network off its page as they
  do GPU: Paused, chosen directly or through the default interval, cancels a
  running reading and breaks the graph once.

### 3.3 Adapter changes

Keep the `NetworkWatcher` socket open while recording, not only on the page. It
sleeps until the kernel reports a change. A relevant change sets the resync
flag, and the next history reading refreshes the inventory on the worker.
Without it, an adapter connected while another page is shown isn't recorded,
and a disconnected one records 0 instead of a gap. It closes when the window is
hidden (unless 2.3 is on), Network is Paused or its switch is off.

It opens only after the settings are loaded and the first page is filled, so a
switched-off Network does no netlink work at launch. **Every start of recording
asks for the inventory, also when the watcher can't be opened** (#412). Today
that request follows a successful open, so a failure would leave the adapter
list empty for good. Without a watcher, retry opening it on the next start.

Sleeping and disabled adapters are still skipped before the counter query.

### 3.4 From launch

- **The histories move out of the pages.** Today `GpuPage` owns its cards and
  their graphs, and `NetworkPage` its adapters and theirs, so nothing can record
  until the page is built. The window gets plain objects for both, without
  widgets, holding the inventory or cards, the selection, the Intel source and
  the rings. The pages show them, as `CpuPage` does with `m_cpuHistory`. The
  pages themselves are still built on the first visit. Building them hidden at
  launch would cost startup time and memory for nothing.
- **Startup stays as fast.** The first GPU and Network readings are their own
  tasks after the first page's result is on screen. They also wait until the
  settings file is loaded, so a graph that is switched off is never read.
- **AMD:** the collector already sets up its sensors and connectors on a history
  reading and still refuses a card that could sleep. Two things are missing
  (#411). History readings leave out the video memory size, which the collector
  already has, and the page takes the size and "no video engine" or "no own
  memory" only from full readings. Without both the memory graph would be empty
  on the first visit. History readings must carry and store them.
- **Optional:** skip finding the temperature and fan sensors until the page is
  opened, if measuring shows it shortens the 1.6 ms first reading.
- **Intel `i915`:** resolve the source at launch without a visit. With KDE's
  helper installed it is Whole card, which starts the helper process then
  instead of at the first visit. Without the helper it isn't recorded.
- **Still not recorded off the page:** `xe`, Intel on Apps only and `amdgpu` cards
  that could sleep. Reading those would keep the GPU awake or cost a search
  through all apps. On such laptops the GPU graph starts when the page is
  opened, and the README says so.
- **The first visit** shows the recorded graph at once.

### 3.5 Every GPU

- Each card has its own ring, source and break state, so switching cards shows a
  full graph instead of a gap. This holds on the GPU page too: the selected card
  is read in full, the others get history readings.
- **Same limits per card:** `amdgpu` that can't sleep, and `i915` on Whole card.
  An AMD card that is awake but allowed to sleep is not read, since reading it
  every 2 s could keep it from ever sleeping. NVIDIA has no support yet.
- **A sleeping `i915` card** isn't woken. Its graph shows 0% while it sleeps, as
  today.
- **One history task reads all due cards** one after the other and checks for
  cancellation between them.
- **Each card has its own state** (#413): helper, visit counter, last reading and
  longest interval since then. `chooseIntel()` takes a card. Being due is
  decided per card, so switching cards or mixing drivers doesn't shift the
  others.
- **Changing the source or losing the helper** on one card breaks or clears only
  that card's graph.
- **Selecting another card:**

| Card that is left | GPU switch on | GPU switch off |
| --- | --- | --- |
| `amdgpu` that can't sleep | Goes on in the background | Stops, one gap on return |
| `i915` on Whole card | Goes on, helper keeps running | Stops with its helper |
| `xe`, Apps only, or `amdgpu` that could sleep | Stops with its helper | Stops with its helper |

- **No allocations per reading** (#413). The card requests and results use one
  buffer that lives as long as the window, like `m_networkCapture`. The GUI fills
  the requests before the task starts and reads the results before the next one
  does. `SampleTask` and `Refresh` carry no vectors. The collector's single
  published snapshot is copied into the buffer before the next card is read.

**The helper** (KDE's `ksystemstats_intel_helper`, one per recorded `i915` card,
also `xe` on Whole card while it is shown) runs only while its numbers are used:

| Situation | Helper |
| --- | --- |
| GPU interval Paused, on its page or another | Stopped |
| Window hidden, minimized or covered | Stopped, or running with the last switch and the GPU switch on |
| GPU switch off, another page shown, or another card selected | Stopped |
| GPU switch off, Intel card shown on the GPU page | Running |
| Another page Paused, GPU switch on | Running, GPU keeps recording |
| Card set to Apps only | Stopped |
| Card asleep before the helper was started | Not started until it is awake |

Stopping sends SIGTERM and SIGKILL after 1 s if needed, as today. Resuming starts
it again, and the graph gets one gap.

## 4. Cost

Measured 2026-12-20 with `ptm-network-sample-bench 201`, existing Release
build, core 2, load 0.29, three runs, CPU time on this machine:

| Read | CPU |
| --- | ---: |
| Ethernet (`igc`) counters | 93.3 µs |
| Wi-Fi counters | 2.1–2.3 µs |
| Empty watcher read | 0.2 µs |
| Inventory after an adapter change | 131–132 µs |

Both adapters together are about 95 µs per reading: **about 0.005% of one core
at 2 s** and 0.02% at 0.5 s. These are calculated from the reads alone. The
extra worker task and the GUI's append come on top and must be measured. All
of the cost is new work on other pages, so it needs the user's OK. Turning the
Network switch off removes it.

**GPU from launch** costs what it costs today after a visit, only earlier.
Measured on 2026-12-14 in paired runs with the RX 9070 XT, a visited GPU page
added 0.003–0.010 points of one core at 2 s on CPU, Memory and Network, and
0.014–0.030 at 0.5 s (`docs/PERFORMANCE.md`). The first AMD reading took 1.6 ms of
worker CPU on 2026-12-20, the first Network inventory 0.4–0.7 ms. Each graph also
needs its ring from launch, about 20 KiB per GPU and 10 KiB per adapter by
size estimate.

**The second GPU.** Recording the i915 card added 0.010–0.012 points of one core at
2 s on CPU, Memory and Network, including the helper, in the same 2026-12-14 runs.
The helper itself used about 4.7 MB RSS and one wakeup per second. Four 61 s legs
showed the card awake 60–61% of the time without recording and 59–62% with it.
That is short, so repeat it for longer.

Turning CPU off saves about as much as Network costs, but only on Memory, GPU
and Network: a `/proc/stat` usage read took 83–156 µs in the same session
(`ptm-cpu-sample-bench`, three runs, noisy). Memory saves almost nothing, 1.7 µs
per meminfo read. All of these are far below what anyone would notice.

Measure paired Release builds, both from a fresh launch and after visiting GPU and
Network. Part 1 against `762ab59`, with everything recording. Part 2 against the
finished part 1 with all switches on, and against `762ab59` with all off. The
Preferences row belongs to part 2:

- Launch to first paint and to the first filled page, 25 alternating launches.
- Applications, Processes, CPU, Memory and GPU at 2 s, CPU also at 0.5 s: CPU
  time, wakeups, RSS and PSS.
- Switches off without a visit, hidden, and Network Paused: no change, and zero
  netlink requests.
- Hidden for several minutes with the last switch on: CPU time, wakeups and
  memory, with both GPUs and without. With it off, still 0.0000% and no reads.
- Page switches in both directions, and sample-to-screen time of the shown page.
- No steady-state worker allocations.
- Preferences: open, tab switch, resize and one switch click with its save.
- Both cards recording against AMD only, and the Intel card's awake time over at
  least 10 minutes per leg, idle desktop.
- Watcher wakeups off the page over several minutes on this machine.

## 5. Tests

In `aboutwindow-test.cpp`, `netpage-test.cpp`, the data and Preferences tests and
the network fixtures.

### 5.1 Part 1

- Hidden with recording on, from every page: only graph reads, right spacing, no
  gap on return, no walk of processes. The same for minimized, covered and hide
  during a reading. Settings that arrive after a minimize start the recording.
- Points keep coming on all five other pages, at the right spacing for every
  mix of 0.5, 1, 2 and 5 s, with no false gaps over many random page switches.
- GPU and Network record from launch without a visit, with a fast and a
  slow settings load, and the first visit shows those points with no gap.
- No GPU or Network reads before the first page's result or the loaded settings,
  before the first show, after closing, while hidden with `recordHidden` off, or
  while that page is Paused.
- Hide from pages at 0.5, 1, 2 and 5 s, just before and after a tick, during a
  reading, with precise clocks on, and right after a page switch: no CPU or
  Memory gap and no lost point.
- Seeds that aren't due on the GPU and Network pages: totals update, `i915` usage
  over the next point includes the time before the seed, the first reading and a
  reconnect still set a baseline.
- Hover over two points 1.9 intervals apart, on all four graphs, and across a real
  gap.
- Hide, then restore: Close Application and End Task work. Quick hiding and
  showing adds no points and no gaps. No seed on hide.
- Fast page switching for longer than the interval still gives points, at all
  mixes of intervals.
- A history task never starts another one. GPU and Network both due, on the GPU
  page and while hidden from it.
- First GPU visit after recording from launch: the memory graph is drawn, and
  the video and memory graphs are right for cards without them.
- The watcher fails to open at launch and later: adapters still record.
- From launch: AMD that could sleep, `xe`, Intel with and without the helper, no
  GPU, no adapters, two cards with the second one selected.
- Hide with `recordHidden` off, suspend and Paused from another page each give
  exactly one gap.
- Another page Paused: recording goes on every 2 s, or at the Network interval
  if that is longer.
- Off the page: disconnect, reconnect, removal, a reused `ifindex`, counter
  rollback, a failed dump and a stalled query.
- No `nl80211` requests and no Network widget updates off the page.
- A page switch during a reading loses neither the resync flag nor the shown
  page's next update.
- GPU and Network due together, including at 0.5 s.
- Two and three cards: each records on every page, switching cards shows no gap,
  a slow, sleeping, removed or failing card affects only its own graph.
- Helper: the rows of the table in 3.5 without a GPU switch that is off, and hidden
  with `recordHidden` on and off, with the process count checked, one per
  card, none left after quit or a crash of the helper, quick pause and resume.
- Existing tests that expect zero requests or a closed watcher off the page
  (`networkSamplingAndWatcher` and the page tables near line 1258) change on
  purpose. Their Paused cases stay.
- **Existing hidden-window tests** expect hiding to stop everything (#415). They
  set `recordHidden` to off and keep testing that path, next to new cases with it
  on. Test cleanup that relies on `hide()` to stop sampling must stop it
  explicitly. `gpuHistoryHelper` also expects no GPU collector before the first
  visit, which changes on purpose.

### 5.2 Part 2

- Every switch, on and off, from its own page, another page, a paused page and a
  hidden window: points, reads and gaps as in section 2.
- All four off behind a paused page, or hidden: no timer and no reads.
- Settings: each key missing, repeated and malformed without touching the
  others, an old file without them, save failure and Retry, quit right after a
  click, settings that load after the first page switch.
- Preferences layout, keyboard, accessible names, 100% and 150%, light and dark,
  one window size on both tabs, scrolling on a small screen.
- CPU or Memory Paused with its own switch off and another graph recording:
  hiding stops it and showing resumes it.
- A switch turned off and on again from another page, then a page change minutes
  later: exactly one gap.
- Preferences open while the main window is covered or minimized: each switch
  acts at once. All off behind a paused page, then one on, starts recording.
- CPU off and Memory off each with Network shown: Network keeps updating.
- Hidden with the shown page's own switch off: that graph pauses, the others go on.
- No reads for a graph with its switch off before its page is opened, from launch
  with a fast and a slow settings load.
- Helper: the rows of the table in 3.5 with the GPU switch off, and selecting
  another card with it off.

After each part the full Release and leak-checked ASan/UBSan suites, and the
user's look at it on the desktop.

## 6. Order

Two parts (user, 2026-12-20). The app works fully after part 1, with everything
recording and nothing to configure yet. Part 2 adds the choice.

**Part 1, everything records by default**

1. Record the baselines from section 4.
2. Move the GPU and Network histories out of their pages into the window's
   stores, no change in behavior, with the existing tests passing. A safe place
   to stop.
3. Recording from launch, Network off its page and every GPU (section 3).
4. Recording while hidden (section 2.3), behind one internal `recordHidden`
   value that is on. Nothing saves or shows it yet. The tests turn it off to keep
   covering the present stop path.
5. Paired measurements, docs (`PLAN.md` decision, README, `AGENTS.md`,
   `PLAN-NETWORK-PAGE.md` section 5, choice 7 and known limits,
   `PLAN-GPU-PAGE.md` section 11), independent review. Then the user tries a
   build and decides on the commit.

What waits for part 2: sections 2.1 and 2.2, every rule about a graph's own switch
being off, and the switches changing while the window is open. One thing from 2.2
belongs to part 1, `CpuCollector::now()`, because the history tasks use it. What
records is decided in one function per graph, so part 2 only adds a condition to
it.

**Part 2, the switches**

6. The five settings: loading, saving and `applySettings()` (section 2.1).
7. The off paths for CPU, Memory, GPU and Network, also while hidden, and changing
   a switch at any time (sections 2.2 and 2.3).
8. The card in Preferences (section 2).
9. Paired measurements, docs (`PLAN.md`, README, `AGENTS.md`,
   `PLAN-PREFERENCES.md`, `PLAN-DEFAULT-UPDATE-INTERVAL.md` for the General tab
   and the window size), independent review. Then the user tries a build and
   decides on the commit.

## 7. Left as it is

- **GPU cards that reading would keep awake.**
- **Readings without a graph** (clocks, temperatures, power, Wi-Fi). Keeping
  them fresh off the page costs reads and saves only the wait for the first
  update.
