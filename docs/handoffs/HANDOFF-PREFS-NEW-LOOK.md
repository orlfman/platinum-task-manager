# Hand-off: Preferences new look, and Precise clocks only when available (Codex)

Written 2026-12-18 by Claude Code (Claude Opus 5.5). **For Codex.** The
user approved the look from Breeze mockups the same day. **Revised
2026-12-19** for Gemini's plan audit (`AUDIT.md` #370–#373). Updated by Codex 2026-12-19 for #374. Build, then
stop and hand back. If something can't work as written, stop and ask.
**Don't commit.**

## Build handback, 2026-12-19, Codex (GPT-6)

Revision 15 built on 5c43ef9, uncommitted. #370–#374 re-checked in
the plan before implementation. Release and leak-checked ASan/UBSan
passed 21/21 each. See `build/prefs-new-look/index.html` for the
24 Breeze captures alongside the approved mockups, `*-final.log` in
the same directory for suites and `logs/` for measurements.

Gemini verified #370–#374. Codex fixed #376–#377. The user accepted
#375 on 2026-12-19. A worker seed prompted by a Preferences read cannot
immediately request another read in return. A stricter fresh denial
takes precedence if the worker would otherwise open events. Live policy
is sampled again on the minute schedule. No install or real
privileged actions. User desktop review after a future system update,
real event access and physical CPU changes remain unverified.

## Read first

1. `AGENTS.md`: Performance rules (no animation timers, Dependencies),
   Checks.
2. `docs/PLAN-PREFERENCES.md` **§3b** (fifteenth revision): the whole
   design, the switch mapping table and the availability rule. Also §3,
   §4.1, §4.2 and §4.3 for the states and actions, which don't change.
3. `docs/PLAN-CPU-CLOCKS.md`: §3.2 (when a reference rejection ends),
   §3.4 (new reasons 3a and 3b), §3.7 (minute access recheck).
4. The mockups: `build/prefs-mockups/sheet-light.png`,
   `sheet-dark.png`, per-state PNGs in `light-1/`, `dark-1/`, `light-1.5/`,
   `dark-1.5/`, and `mockup-source.cpp`. The mockup source is a scratch
   program: reuse its colour choices, not its structure (it has no
   states, no actions, no tests, and it builds `KColorScheme` while
   painting, which ours must not). Where its texts differ from §3b,
   §3b wins.
5. Code: `src/preferences/preferences.{h,cpp}` (`counterRow()`, the power row mapping
   around line 90, `buildCounterControls()`, `updateActionUi()`,
   `fitDetails()`, `setClockState()`), `src/app/aboutwindow.cpp`
   (`updateCountersWanted()`, `privilegesChanged()`,
   `updateClockPreferences()`, where `counterAccess` arrives around line
   3629), `src/cpu/clockcounters.cpp` (`ClockSession::retire()`, `openSet()`,
   `probe()`, the minute schedule), `src/cpu/cpudata.{h,cpp}` (`CounterAccess`,
   `ClockStatus`).

Claim `ui`, `data`, `tests` and `shared` (`CMakeLists.txt` and the
`AGENTS.md` layout change too). One session.

## Build

**Window (ui)**

- New small widgets, in their own file pair (for example
  `src/preferences/prefwidgets.{h,cpp}`): the switch (checkable `QAbstractButton`,
  palette-painted, font-sized, focus ring, no animation), the warning
  note, the status pill, the card frame. All colours from the palette and
  `KColorScheme` as §3b says; nothing hard-coded, resolved once and cached,
  never in `paintEvent()`; correct after a
  palette or colour scheme change (`QEvent::PaletteChange`,
  `ApplicationPaletteChange`).
- Rebuild the Preferences layout per §3b: CPU section with the counters
  card and Precise clocks nested; System access with CPU power; the
  shorter counters warning (the CPU power sentence moves into the
  counters Details); Close at the bottom right.
- The switch mapping table for every counters and power state,
  including the Apply now button and the hidden cases, with the gates
  under the table (the helper check for every action,
  `buildTurnOnRequest()` for power's Turn On only). A flip never moves
  the switch (`nextCheckState()` does nothing on the two system
  switches; act on `clicked`, not `toggled`): it goes disabled with "Changing setting…" until the outcome, then the row is
  read again.
- Keep accessibility at least as good as today's buttons: accessible
  names for each switch ("Hardware counters", "CPU power", "Precise
  clocks") and for Apply now; the greyed Precise clocks switch carries
  the hint as its accessible description.
- Keep today's height handling (#362): wrapped notes and hints must
  never clip, at 100% and 150%, with Details open or closed.

**Availability (data and ui)**

- One availability rule (§3b), one function, used by the worker and by
  the Preferences result.
- The CPU check (PMU files and CPUID leaf 0x16) runs in the Preferences
  read, sharing the parser with `Perf::discover()`. It opens no perf
  event. **Not available on this CPU replaces only Off** (#370).
- `AboutWindow` owns "refused at value *n*" and both reference and event
  rejection (#374) and
  passes them down and back (#371). `ClockSession` keeps neither.
- While not available the clock session opens nothing and tries nothing:
  one live read at session start, then one a minute. A denial is followed
  by a fresh live read and one retry before it counts as a refusal. The
  held-groups minute probe itself is unchanged.
- #374 applies to real leader/member opens after good discovery, including
  per-CPU reopen. Close all, show row 4 during the one remaining whole-set
  retry, then disable as unsupported if exhausted. Clear on observed online
  set change or app restart only. Publish directly, keep the policy row
  independent and compare raw observations for refreshes to avoid loops.
- The capability is read once (`capget` version 3, two data words) and
  passed in as a value.
- Precise clocks: switch and line exactly as §3b's table, first match
  wins, plus the separate save-failed line (#372). Its saved position
  never changes from greying, and un-greying needs no click.
- Both directions of "Keeping both sides in step" (§3b).
- The CPU page's Speed tooltip keeps its fallback reasons; add the
  two new reasons (clocks §3.4 rows 3a and 3b).

## Tests

Offscreen at 100% and 150%. New window test slots also go on the
`about-window-cpu-150` list in `CMakeLists.txt`, or they only run at
100%:

- Every row of the §3b mapping table: switch visible, enabled and
  checked as listed; Apply now only for the two Rule installed states;
  no note when Not available on this CPU.
- Flip with the fake `pkexec`: success, cancelled prompt, failure, and
  "Change didn't finish"; the switch never moves before the outcome.
- Not available on this CPU crossed with every record and live value:
  it shows only for no record and live ≥ 1. With an intact record, Turn
  Off and the warning stay. `ENOENT` against `EACCES`/`EIO` on each PMU
  file. CPUID leaf missing (an AMD CPU).
- Click, Space and an accessibility press on a system switch: one
  request, `isChecked()` unchanged.
- Power's Turn On blocked (no `rules.d`, more than 64 zones): the switch
  disabled in Off and Partly on; only Apply now disabled in the Rule
  installed states.
- Every row of the Precise clocks table (line, disabled, saved position
  kept, accessible description), the order of the rows, no wrong hint
  before the first read arrives, and un-greying with the saved position
  on and off. Save failed together with each kind of line.
- No clipping of notes or lines at either scale, with Details open and
  closed, save failed included.
- Data, with fake events and a fixture live value: not available → zero
  opens across several minutes, one live read at the start and one a
  minute; 2 → 0 starts counters at the next minute check; 0 → 2 found by
  the probe, by an open and by a reopen is never remembered as refused;
  refused twice at 0 is remembered across leaving the page, pausing and
  switching the setting, and forgotten when the value changes or after
  our own action; a reference rejection survives a page visit and ends
  with an online CPU change; a check that couldn't run is retried;
  capability with live 2 works, and a refusal there falls back to "Turn
  on hardware counters"; unreadable live value; an old generation's
  result is ignored.
- #374: reject leader and member separately after good discovery. Verify
  retry success, exhaustion, closed descriptors, hint and saved position,
  Turn Off and warning, no new attempts across minutes, dialog reopen,
  policy change and page visits. Change the online set and recover.
- Both sync directions: a Preferences read of 2 while groups are held
  closes them; a worker change refreshes an open Preferences window.

## Performance and checks

- `docs/PERFORMANCE.md`, Release, before and after: Preferences first
  paint and reopen (today 1,121 and 280 µs), resize, PSS with the window
  open, a switch repaint; CPU sample cost with the setting on and
  counters available (must equal today), and while greyed (no opens,
  the live reads only); the added CPU check in the Preferences read.
- AGENTS.md Checks (Release 0 warnings with `-Wall -Wextra`, ctest,
  ASan/UBSan with leak checking).
- Stock Plasma light and dark screenshots at 100% and 150% of the five
  mockup states, plus Details open, in `build/prefs-new-look/` with an
  `index.html`, next to the mockups for comparison.

## Deliver

`CHANGELOG.md`, `PLAN.md` status, `AUDIT.md` note, `AGENTS.md` layout for
the new files, Claims cleared. Uncommitted. Then Gemini audits, and the
user sees it on screen after a system-wide install.
