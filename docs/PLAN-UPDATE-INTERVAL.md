# Plan: CPU page update interval

Started 2026-12-04 by Claude Code (Claude Opus 5.5) at the user's request:
an "Update Interval" item in the Settings menu, shown only on the CPU
page, that changes how often the CPU page updates. All choices in
section 5 were decided by the user on 2026-12-04 (decision 25).

## 1. Today

- One 2 s `QTimer` for the whole window (`aboutwindow.cpp:1243`,
  `MemoryCollector::SampleInterval`, `systemdata.h:125`). On the CPU page
  the Applications walk is paused (CPU plan 3.2), so a CPU-page tick reads
  only the CPU sources: `/proc/stat`, clocks, package temperature, power,
  load, and core temperatures while Per core is shown.
- Code that assumes 2 s:
  - `cpudata.cpp:413`: a usage interval longer than 1.5 × 2 s is a gap
    (re-baseline, graph break, #70).
  - `cpudata.cpp:711`: power drops a sample when the gap is more than
    3 × 2 s.
  - `CpuHistory` (`cpupage.h:39`): 60 points over 120 s, allocated at
    startup; the graph spans 120 s.
  - `cpupage.cpp:263`: the graph's hover tooltip snaps to a point within
    1,200 ms.
  - "% usage over 2 minutes" (`cpupage.cpp:1043`) and the graph's
    accessible name (`:230`).
  - The Applications tooltips say "2-second interval"
    (`aboutwindow.cpp:405–416, 486`); they stay correct because
    Applications stays at 2 s.

## 2. What it does

- **Settings menu, CPU page only:** an **Update Interval** submenu with
  radio items (5.1), above the existing items. It's hidden (not just
  disabled) on the Applications page. F10 and the Settings row open the
  same menu.
- **Scope:** only CPU-page ticks follow it. The Applications page always
  samples every 2 s; switching pages switches the timer interval, and a
  switch already restarts the timer with an immediate sample (#72).
- **Paused** (5.1): the timer stops while the CPU page is shown;
  values and the graph stay as they were, and the graph shows a break when
  updates resume, the same as a hidden window.
- **Changing it** restarts the timer at the new interval and seeds the
  usage baseline with an immediate sample (the #72 path), so the next tick
  measures a full new interval with no stale point and no spurious break.

## 3. What has to follow the interval

- **Gap and power limits:** `CpuCollector` takes the current interval
  (set from the GUI with the next task, never read across threads), and
  the 1.5× gap and 3× power limits use it.
- **Graph history (5.3):** the span stays 2 minutes; the ring holds 240
  points (enough for 0.5 s), allocated at startup, and drops points older
  than 2 minutes as today. At 2 s it still holds 60 points' worth of
  time; paint cost grows with the number of points shown, so measure
  graph paint at 0.5 s with a full ring.
- **Hover snap:** 60% of the interval instead of a fixed 1,200 ms.
- **Speed tooltip and plan text** that call usage "a 2 s average" use the
  current interval.
- **Static detail texts built once (user, 2026-12-04).** Processor,
  Cores, Threads, Favored and Max clock (and their tooltips) come from
  `MachineInfo`, read once in the first sample, but `cpuPageView()` and
  `CpuPage::apply()` re-format them on every update and then skip the
  unchanged labels. That's avoidable work that grows with the interval
  (4× at 0.5 s). Build those strings once when `MachineInfo` arrives and
  again only on language, locale or font changes; each update touches
  only the values that move (Usage, Speed, Temperature, Power, Load
  average, and the offline list, which follows hotplug). Measure the
  per-update GUI cost before and after.

## 4. Accuracy and cost

The kernel counts CPU time in 10 ms ticks (`USER_HZ` = 100 here), so one
CPU's usage moves in steps of 1 tick ÷ interval:

| Interval | Per-CPU usage step | Total step (24 CPUs) | CPU page idle (Total) | Per core extra |
| --- | ---: | ---: | ---: | ---: |
| 0.5 s | 2% | 0.08% | about 0.16% of a core | about 0.44% |
| 1 s | 1% | 0.04% | about 0.08% | about 0.22% |
| 2 s (today) | 0.5% | 0.02% | 0.04% (measured) | 0.11% (measured) |
| 5 s | 0.2% | 0.008% | about 0.016% | about 0.04% |

Costs scale with the number of ticks (estimates from the measured 2 s
numbers; step 1 measures them). All of it is real work. Per core wakes
every core to read its temperature (coretemp caches about 1 s), so at
0.5 s it does that four times as often. Below 0.5 s, per-CPU numbers jump
in 2%+ steps and the cost keeps rising; not offered.

## 5. Choices (the user's, decided 2026-12-04, decision 25)

Picked after an interactive mockup.

1. **Intervals:** 0.5 s, 1 s, 2 s (default), 5 s and **Paused**.
2. **Labels:** times: "0.5 seconds", "1 second", "2 seconds (default)",
   "5 seconds", then a separator and "Paused". Radio items.
3. **Graph span:** **always 2 minutes**. `CpuHistory` is sized once at
   startup for the fastest interval (240 points with timestamps, about
   3 KB more than today); caption and accessible name stay "2 minutes".
4. **Not remembered:** every launch starts at 2 s, like the rail and
   Total / Per core; no settings file. **Per core follows** the chosen
   interval (no cap).

Not chosen: no Paused, a 1 s floor, names ("High", "Normal"), a span that
follows the interval, remembering it, capping Per core at 1 s.

## 6. Steps

1. Interval plumbing: per-page timer interval, `CpuCollector` limits from
   the interval, history and graph span, hover snap, texts, and the static
   detail texts built once; tests for each interval and for switching
   pages and intervals mid-sample.
2. Settings menu submenu (radio items, CPU page only); tests and
   screenshots in light, dark and the user's theme at 100% and 150%.

## 7. Cost to measure

Paired Release runs per offered interval: CPU page idle CPU (Total and
Per core), worker CPU per tick, sample-to-screen latency, RSS and PSS,
graph paint per tick and resize with a full history; Applications page
unchanged at 2 s; startup unchanged.
