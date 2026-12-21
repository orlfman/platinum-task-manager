# Hand-off: graphs that keep recording in the background

Written 2026-12-20 by Claude Code (Claude Opus 5.5). **For GPT-6.3 Astra**, at the
user's request. Build steps 1 to 7 of `docs/PLAN-BACKGROUND-GRAPHS.md` section 6,
except the independent review, then stop and hand back. Another agent reviews,
the user installs. If something can't work as written, stop and ask instead of
choosing another design. **Don't commit, push or install.**

In short: CPU, Memory, Network and every GPU that can be read without keeping it
awake record from launch, on any page and while the window is hidden. Five
switches in Preferences, all on by default, turn that off per graph and for the
hidden window.

## State of the folder

- Base for all paired measurements: `762ab59`. Build it from `git archive` in its
  own folder under `build/`.
- The commit after it only adds documents: the plan, this file, and the audit,
  changelog, status and performance entries. `src/`, `tests/`, `tools/` and
  `CMakeLists.txt` are the same in both.
- `build/background-graphs-mockup/` isn't in git and exists only in this folder.
- The plan was audited three times by Gemini and this file once. #409–#418 are
  settled.

## Read first

1. `AGENTS.md`: Performance rules, Accuracy rules, Checks, General rules.
2. `docs/PLAN-BACKGROUND-GRAPHS.md`, all of it. It is the design. **Where this file
   and the plan differ, the plan wins.**
3. `AUDIT.md` #409–#418 with the replies, for the reasons behind the rules.
4. `build/background-graphs-mockup/`: the approved look (`preferences-light.png`,
   `preferences-dark.png`), `mockup.diff` for spacing and widgets, and
   `timing-sim.py` for the due and gap rules. The mockup is not finished code (plan
   section 2 lists what it skips).
5. `docs/PLAN-GPU-PAGE.md` sections 4.3, 4.5 and 11 and `docs/HANDOFF-GPU-HISTORY.md`,
   section "What's read". Those limits still hold unless the plan changes them.

## Decided by the user, don't reopen

- One switch each for CPU, Memory, Network and GPU, plus "When minimized or
  hidden". **All on by default.**
- The look and the wording in plan section 2.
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
| Settings arrive, only cadence and clocks handled | `applySettings()` 2634, constructor 1318 |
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
| Settings file | `src/preferences/clocksettings.{h,cpp}` |
| General tab | `src/preferences/preferences.cpp`, `prefwidgets.{h,cpp}` |

## Build

Follow the plan's order. **Each step builds without warnings and passes all
suites before the next one starts**, so the work can be handed over after any step.

1. **Baselines** (plan section 4), into `docs/PERFORMANCE.md`, before any code.
2. **Stores.** Move the cards with their graphs, and the adapters with theirs, into
   plain objects owned by the window, for example `src/gpu/gpuhistory.{h,cpp}` and
   `src/network/nethistory.{h,cpp}`. No behavior change. Test accessors may move,
   expected values may not.
3. **Settings.** Five booleans in `UserSettings`, parsing, saving, and
   `applySettings()` taking the whole struct. Nothing uses them yet.
4. **Recording** from launch, Network off its page, every GPU (plan section 3).
5. **Off paths and the hidden window** (plan sections 2.2 and 2.3).
6. **The card in Preferences** (plan section 2).
7. **Paired measurements and docs** (plan section 6, step 7).

For `AGENTS.md`, the user has approved an exception to "Do no work nobody sees".
Suggested text, after that rule:

> **One exception (user, 2026-12-20).** While the window is hidden, the CPU,
> Memory, Network and GPU graphs keep recording unless the user turns that off
> in Preferences. Only the graph readings run, nothing else.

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
- **Existing hidden-window tests** set `RecordHidden=false` and keep their expected
  results. Tests change on purpose with a reason, never loosened.
- New window test slots also go on the `about-window-cpu-150` list in
  `CMakeLists.txt` when they depend on layout.
- **Don't clear `build/`.** The mockup, the simulation and old baselines are there.

## Tests

Plan section 5, all of it. Then show that each of these changes makes a test fail,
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
- tie the Network page to `memoryGraph` again;
- store a CPU baseline reset for a later seed;
- default any of the five settings to off.

## Measure

Plan section 4, paired Release runs against the base, host state noted, in
`docs/PERFORMANCE.md`. The user will be shown these numbers before any commit, so
put them in one short table at the top of the entry:

- CPU, wakeups, RSS and PSS **while minimized**, switches on and off. Today it is
  practically zero.
- The same with the window open, all on and all off.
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
- Preferences in stock Plasma light and dark at 100% and 150%, next to the mockup,
  in `build/background-graphs/`. Both tabs keep one window size.
- Offscreen or nested sessions only. No live desktop session.

## Claims, sandbox and hand-back

- Take `data`, `ui`, `tests` and `shared` in `PLAN.md`. Clear them when you hand
  back.
- Never wake the Intel GPU on purpose. Never signal the user's processes. No
  `pkill` or `killall`. The user's installed copy may be running.
- No privileged actions, no `sudo`, no clicks on the two system switches.
- Update `CHANGELOG.md`, the `PLAN.md` status and a new decision,
  `docs/PERFORMANCE.md`, `AUDIT.md`, the `AGENTS.md` layout and the exception
  above, `README.md` in plain words, and the plans listed in plan section 6 step 7.
- New findings start at #419.
- If you stop partway: name the last finished step, the state of the next one, and
  which files are half done.
- Hand back with the measured cost, what wasn't verified, and short steps for the
  user to try it. Rebuild `build/system` only after the review.
