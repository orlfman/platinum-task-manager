# Hand-off, part 1: every graph records in the background

Written 2026-12-20 by Claude Code (Claude Opus 5.5), split in two the same day at
the user's request. **For GPT-6.3 Astra.** Build **part 1 only**, steps 1 to 5 of
`docs/PLAN-BACKGROUND-GRAPHS.md` section 6, except the independent review, then
stop and hand back. Another agent reviews, the user installs. If something can't
work as written, stop and ask instead of choosing another design. **Don't commit,
push or install.**

In short: CPU, Memory, Network and every GPU that can be read without keeping it
awake record from launch, on any page and while the window is hidden. The app is
complete and usable after this part. **No Preferences change, no saved settings.**
The five switches come in part 2 (`docs/HANDOFF-BACKGROUND-GRAPHS-PART2.md`), don't
prepare them beyond what this file asks for.

## State of the folder

- Base for all paired measurements: `762ab59`. Build it from `git archive` in its
  own folder under `build/`.
- What was added since is only documents: the plan, this file, and the audit,
  changelog, status and performance entries. `src/`, `tests/`, `tools/` and
  `CMakeLists.txt` are unchanged.
- `build/background-graphs-mockup/` isn't in git and exists only in this folder.
- The plan was audited three times by Gemini, and this hand-off once before it was
  split. #409–#418 are settled.

## Read first

1. `AGENTS.md`: Performance rules, Accuracy rules, Checks, General rules.
2. `docs/PLAN-BACKGROUND-GRAPHS.md`, all of it, so part 2 fits later. It is the
   design. For this part: sections 2.3, 3, 4, 5.1 and 6. **Where this file
   and the plan differ, the plan wins.**
3. `AUDIT.md` #409–#418 with the replies, for the reasons behind the rules.
4. `build/background-graphs-mockup/timing-sim.py` for the due and gap rules.
5. `docs/PLAN-GPU-PAGE.md` sections 4.3, 4.5 and 11 and `docs/HANDOFF-GPU-HISTORY.md`,
   section "What's read". Those limits still hold unless the plan changes them.

## Decided by the user, don't reopen

- Everything records by default, also while minimized or hidden.
- Recording starts at launch, not at the first visit.
- Every readable GPU and every connected, awake adapter records.
- Paused on the GPU page stops the Intel helper.

## Where it lives now

Line numbers are for `762ab59`, in `src/app/aboutwindow.cpp` unless noted.

| What | Where |
| --- | --- |
| Page switch, stops Network and GPU histories | `selectPage()` 1500 |
| Close, show, hide, expose | `closeEvent()` 2230, `event()` 2346, `eventFilter()` 2401, `showEvent()` 2441 |
| What counts as visible | `visibleForSampling()` 2455 |
| Cadence, background state, early return, stop path | `updateSampling()` 2525 |
| Watcher, resync request only after a successful open | `updateNetworkWatcher()` 2606 |
| Settings arrive, recording waits for this | `applySettings()` 2634, constructor 1318 |
| Tick, pending regular sample | `refresh()` 3049 |
| Intel source, no card argument | `chooseIntel()` 3093 |
| Worker | `collect()` 3170, `captureNetworkCounters()` 3324 |
| Network result, needs `memoryGraph` | `updateNetworkPage()` 3369, 3575, 3679 |
| Memory gap rule | `appendMemoryPoint()` 3486 |
| GPU due rule and follow-up order | `recordGpu()` 3501, `gpuDue()` 3506, `drainSamples()` 3512 |
| Stale rule, points, queueing GPU history | `applyResult()` 3548, 3555, 3625 |
| CPU gap rule | `src/cpu/cpudata.cpp` `usageGap()`, `readUsage()` |
| GPU history readings, missing memory size | `src/gpu/gpudata.cpp` `Sensors::live()`, `Intel::readings()`, `GpuCollector::sample()` |
| GPU cards and graphs, owned by the page | `src/gpu/gpupage.{h,cpp}` `Card`, `apply()`, `gpuPointAt()` |
| Network adapters and graphs, owned by the page | `src/network/netpage.{h,cpp}` `NetworkSeries`, `AdapterView`, `applySample()` |
| Hover | `src/ui/graphhover_p.h` `nearestHistoryPoint()` |

## Build

**Each step builds without warnings and passes all suites before the next one
starts,** so the work can be handed over after any step.

1. **Baselines** (plan section 4), into `docs/PERFORMANCE.md`, before any code.
2. **Stores.** Move the cards with their graphs, and the adapters with theirs, into
   plain objects owned by the window, for example `src/gpu/gpuhistory.{h,cpp}` and
   `src/network/nethistory.{h,cpp}`. No behavior change. Test accessors may move,
   expected values may not. **If usage runs low, stop here and hand back.**
3. **Recording** from launch, Network off its page, every GPU (plan section 3).
   Recording waits until the existing settings load has finished, because the
   default interval comes from it.
4. **The hidden window** (plan section 2.3), behind one internal `recordHidden`
   value in the window, on by default. No setting, no menu, no Preferences. Off
   must behave exactly as the app does today, and the tests use it for that.
   Leave out what 2.3 says about a graph's own switch and about changing the
   switches. But the settings can finish loading after the window was minimized,
   and recording must start then too.
5. **Paired measurements and docs** (plan section 6, step 5).

`CpuCollector::now()` from plan section 2.2 belongs to this part, the history tasks
need it. The rest of 2.2 waits.

Put "does this graph record now" in one function per graph, and compare the whole
set plus visibility in `updateSampling()` (#416). Part 2 adds the switches there.

For `AGENTS.md`, the user has approved an exception to "Do no work nobody sees".
Suggested text, after that rule:

> **One exception (user, 2026-12-20).** While the window is hidden, the CPU,
> Memory, Network and GPU graphs keep recording. Only the graph readings run,
> nothing else.

## Traps

- **A history task must never queue another one.** Only seeds and regular readings
  do. The present check, `task.page != Page::Gpu`, isn't enough with Network added.
- **The first hidden tick** uses the interval it was started with, then 2 s. Using
  2 s at once draws a false gap when leaving a 5 s page.
- **A seed that isn't due** must not move the Network speed baseline or the `i915`
  helper baseline.
- **The gap limit** counts the longest interval in effect since the last point,
  including one that was only shown briefly. Leaving that out gave false gaps in
  the simulation.
- **Nothing before the first show, nothing after closing.** The settings load
  starts in the constructor.
- **No page may be built early.** The stores must work with `m_gpuPage` and
  `m_networkPage` still null.
- **The NIC and GPU sleep rules stay:** never read a sleeping adapter, or an AMD
  card that is allowed to sleep. No `xe` and no search through all apps in the
  background.
- **No worker allocations** on steady readings, with two GPUs too.
- **Close Application and End Task** must work after minimizing and restoring.
- **Existing hidden-window tests** turn `recordHidden` off and keep their expected
  results. Tests change on purpose with a reason, never loosened.
- New window test slots also go on the `about-window-cpu-150` list in
  `CMakeLists.txt` when they depend on layout.
- **Don't clear `build/`.** The mockup, the simulation and old baselines are there.

## Tests

Plan section 5.1. Then show that each of these changes makes a test fail,
restore, and byte-compare:

- let `NetworkHistory` queue `GpuHistory`;
- keep the GPU page branch in `drainSamples()` as it is;
- pass 2 s to the first hidden tick;
- drop the result that comes back after hiding;
- seed on hide;
- record before the first show, and after `closeEvent()`;
- move the Network or `i915` baseline on a seed that isn't due;
- use 1.5 instead of 2.25 for Network and GPU gaps;
- leave the video memory size out of history readings;
- ask for the network inventory only after a successful watcher open;
- record an AMD card that could sleep;
- share one helper or one last-read time between cards;
- default `recordHidden` to off.

## Measure

Plan section 4, paired Release runs against the base, host state noted, in
`docs/PERFORMANCE.md`. The user will be shown these numbers before any commit, so
put them in one short table at the top of the entry:

- CPU, wakeups, RSS and PSS **while minimized**, before and after. Today it is
  practically zero.
- The same with the window open, on every page.
- Launch to first paint and to the first filled page.
- The Intel GPU's awake time with and without recording, at least 10 minutes per
  leg. If recording clearly keeps it awake, stop and report it.

If something can't be measured in your sandbox (KDE's helper, live netlink, the
real GPUs), use the fakes for the tests, write "not measured: sandbox", and list
the exact commands. Claude Code runs them.

## Check

- Release with `-Wall -Wextra -DPTM_BENCHMARKS=ON`: no warnings, all suites (21
  today).
- ASan/UBSan with leak checking on: all suites and one launch.
- `desktop-file-validate`, and a `DESTDIR` staging install and uninstall.
- No screenshots needed, nothing looks different except fuller graphs.
- Offscreen or nested sessions only. No live desktop session.

## Claims, sandbox and hand-back

- Take `data`, `ui`, `tests` and `shared` in `PLAN.md`. Clear them when you hand
  back.
- Never wake the Intel GPU on purpose. Never signal the user's processes. No
  `pkill` or `killall`. The user's installed copy may be running.
- No privileged actions, no `sudo`, no clicks on the two system switches.
- Update `CHANGELOG.md`, the `PLAN.md` status and a new decision,
  `docs/PERFORMANCE.md`, `AUDIT.md`, the `AGENTS.md` layout and the exception
  above, `README.md` in plain words, and the plans listed in plan section 6 step 5.
- New findings start at #419.
- If you stop partway: name the last finished step, the state of the next one, and
  which files are half done.
- Hand back with the measured cost, what wasn't verified, and short steps for the
  user to try it. Say plainly that recording can't be turned off yet, except by
  pausing GPU or Network. Rebuild `build/system` only after the review.
