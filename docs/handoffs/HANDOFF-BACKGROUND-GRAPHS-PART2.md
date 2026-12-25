# Hand-off, part 2: the background graph switches

Written 2026-12-20 by Claude Code (Claude Opus 5.5). **For GPT-6.3 Astra. Start only
after part 1** (`docs/HANDOFF-BACKGROUND-GRAPHS-PART1.md`) is built and reviewed.
Build steps 6 to 9 of `docs/PLAN-BACKGROUND-GRAPHS.md` section 6, except the
independent review, then stop and hand back. If something can't work as written,
stop and ask. **Don't commit, push or install.**

In short: five switches on the General tab of Preferences, all on by default and
saved. One each for CPU, Memory, Network and GPU, and one for recording while the
window is minimized or hidden.

## Before you start

- Check the `PLAN.md` status: part 1 finished, reviewed, its findings settled. If
  not, stop and ask.
- Part 1 may be uncommitted. **Don't revert or stash it.** Save a copy of its source
  under `build/` as the base for the paired measurements.
- **Read what part 1 changed** (`CHANGELOG.md`, `AUDIT.md`, the code). Function names
  and lines may have moved. If part 1 had to differ from the plan, its CHANGELOG
  entry says so, and that counts.

## Read first

1. `AGENTS.md`: Performance rules, Checks, General rules.
2. `docs/PLAN-BACKGROUND-GRAPHS.md`: sections 2, 2.1, 2.2, 2.3, 3.5 (both tables), 4,
   5.2 and 6. **Where this file and the plan differ, the plan wins.**
3. `AUDIT.md` #410, #414, #415, #416 and #418 with the replies.
4. `build/background-graphs-mockup/`: `preferences-light.png` and
   `preferences-dark.png` are the approved look, `mockup.diff` has the spacing and
   widgets. It is not finished code (plan section 2 lists what it skips).
5. `src/preferences/clocksettings.{h,cpp}`, `preferences.cpp` (General tab,
   `fitDetails()`), `prefwidgets.{h,cpp}`, and in `src/app/aboutwindow.cpp`
   `applySettings()`, `saveSettings()`, `updateSampling()` and the per-graph
   recording functions from part 1.

## Decided by the user, don't reopen

- The five switches, **all on by default**, and their meaning (plan section 2).
- The look and the exact wording.
- Paused on a page's own Update Interval keeps its meaning.

## Build

Each step builds without warnings and passes all suites before the next one.

6. **Settings.** `RecordCpu`, `RecordMemory`, `RecordGpu`, `RecordNetwork` and
   `RecordHidden` in `UserSettings`, parsed, saved, and passed to `applySettings()`
   as one struct. `RecordHidden` replaces part 1's internal `recordHidden`.
7. **Off paths.** Each graph's switch goes into its recording function. Then pausing
   a graph, skipped `/proc/stat` and meminfo reads, `sampleTime` in every result,
   the background with CPU and Memory both off, the GPU and helper rows for an
   "off" switch, and switches changed while the window is covered or minimized.
8. **The card** on the General tab, with icons, wrapping, accessibility and the one
   window size as plan section 2 says.
9. **Paired measurements and docs.**

In `AGENTS.md`, the exception from part 1 gets "unless the user turns that off in
Preferences".

## Traps

- **Missing or broken keys mean on,** each on its own. An old settings file must not
  turn anything off.
- **The whole file is written on every save.** Precise clocks and the default
  interval must survive a switch click, and the other way round.
- **Nothing that is switched off is read before the settings are loaded,** also when
  loading is slow.
- **Turning Memory off must not stop the Network page.** Its update hangs on
  `memoryGraph` today, unless part 1 already changed that.
- **No CPU baseline reset stored for later** (#418).
- **A Paused page with its own switch off** has to stop on hide and resume on show.
- **Turning a switch on** starts a timer that had stopped behind a paused page.
- **Preferences is a separate window** and can cover the main one, which then counts
  as hidden. Every switch still acts at once.
- **General becomes the taller tab.** The window still opens at one size for both tabs
  and never resizes on a switch. Fix only what that needs, #382 to #408 took a lot
  of work.
- New window test slots also go on the `about-window-cpu-150` list in
  `CMakeLists.txt`.
- **Don't clear `build/`.**

## Tests

Plan section 5.2, and 5.1 again with all switches on. Then show that each of these
changes makes a test fail, restore, and byte-compare:

- default any of the five settings to off;
- let one broken key reset another;
- leave a switch out of the comparison in `updateSampling()`;
- tie the Network page to `memoryGraph`;
- store a CPU baseline reset for a later seed;
- keep the old CPU usage when its page is left with the switch off;
- keep the `i915` helper with the GPU switch off and another card or page shown;
- keep the timer running behind a paused page with nothing recording;
- drop the save error from a switch's accessible description.

## Measure

Paired Release runs, host state noted, in `docs/PERFORMANCE.md`, with a short table
at the top for the user:

- All switches on against part 1: no change expected.
- All switches off against `762ab59`, open and minimized: no more than today, and
  practically zero while minimized.
- Only "When minimized or hidden" off: the same while minimized.
- Preferences: first open, reopen, tab switch, resize, and one switch click with its
  save.
- Launch to first paint.

## Check

- Release with `-Wall -Wextra -DPTM_BENCHMARKS=ON`: no warnings, all suites.
- ASan/UBSan with leak checking on: all suites and one launch.
- `desktop-file-validate`, and a `DESTDIR` staging install and uninstall.
- The General tab in stock Plasma light and dark at 100% and 150%, next to the
  mockup, in `build/background-graphs/`. Also another icon theme and a small screen.
- Offscreen or nested sessions only. No live desktop session.

## Claims, sandbox and hand-back

- Take `data`, `ui`, `tests` and `shared` in `PLAN.md`. Clear them when you hand
  back.
- Never signal the user's processes. No `pkill` or `killall`. The user's installed
  copy may be running. No privileged actions, and no clicks on the two system
  switches.
- Update `CHANGELOG.md`, the `PLAN.md` status and decision, `docs/PERFORMANCE.md`,
  `AUDIT.md`, `AGENTS.md`, `README.md` in plain words, and the plans listed in plan
  section 6 step 9.
- If something can't be measured in your sandbox, write "not measured: sandbox" and
  list the exact commands. Claude Code runs them.
- If you stop partway: name the last finished step, the state of the next one, and
  which files are half done.
- Hand back with the measured cost, what wasn't verified, and short steps for the
  user to try each switch. Rebuild `build/system` only after the review.
