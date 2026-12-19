# Hand-off: Preferences new look, and Precise clocks only when available (Codex)

Written 2026-12-18 by Claude Code (Claude Opus 5.5). **For Codex.** The
user approved the look from Breeze mockups the same day. Build, then
stop and hand back. If something can't work as written, stop and ask.
**Don't commit.**

## Read first

1. `AGENTS.md`: Performance rules (no animation timers, Dependencies),
   Checks.
2. `docs/PLAN-PREFERENCES.md` **§3b** (thirteenth revision): the whole
   design, the switch mapping table and the availability rule. Also §3,
   §4.1, §4.2 and §4.3 for the states and actions, which don't change.
3. `docs/PLAN-CPU-CLOCKS.md`: the minute access recheck (note added for
   §3b).
4. The mockups: `build/prefs-mockups/sheet-light.png`,
   `sheet-dark.png`, per-state PNGs in `light-1/`, `dark-1/`, `light-1.5/`,
   `dark-1.5/`, and `mockup-source.cpp`. The mockup source is a scratch
   program: reuse its colour choices, not its structure (it has no
   states, no actions, no tests).
5. Code: `src/preferences/preferences.{h,cpp}` (`counterRow()`, the power row mapping
   around line 90, `buildCounterControls()`, `updateActionUi()`,
   `fitDetails()`, `setClockState()`), `src/app/aboutwindow.cpp`
   (`updateCountersWanted()`, `privilegesChanged()`,
   `updateClockPreferences()`, where `counterAccess` arrives around line
   3629), `src/cpu/clockcounters.cpp` (`ClockSession::retire()`, `openSet()`,
   `probe()`, the minute schedule), `src/cpu/cpudata.{h,cpp}` (`CounterAccess`,
   `ClockStatus`).

Claim `ui` and `data` (one session, user's call).

## Build

**Window (ui)**

- New small widgets, in their own file pair (for example
  `src/preferences/prefwidgets.{h,cpp}`): the switch (checkable `QAbstractButton`,
  palette-painted, font-sized, focus ring, no animation), the warning
  note, the status pill, the card frame. All colours from the palette and
  `KColorScheme` as §3b says; nothing hard-coded; correct after a
  palette or colour scheme change (`QEvent::PaletteChange`,
  `ApplicationPaletteChange`).
- Rebuild the Preferences layout per §3b: CPU section with the counters
  card and Precise clocks nested; System access with CPU power; the
  shorter counters warning (the CPU power sentence moves into the
  counters Details); Close at the bottom right.
- The switch mapping table for every counters and power state,
  including the Apply now button and the hidden cases. The helper check
  still disables every action. A flip never moves the switch: it goes
  disabled with "Changing setting…" until the outcome, then the row is
  read again.
- Keep accessibility at least as good as today's buttons: accessible
  names for each switch ("Hardware counters", "CPU power", "Precise
  clocks") and for Apply now; the greyed Precise clocks switch carries
  the hint as its accessible description.
- Keep today's height handling (#362): wrapped notes and hints must
  never clip, at 100% and 150%, with Details open or closed.

**Availability (data and ui)**

- One availability rule (§3b), computed in one place and used both by
  the worker and by the Preferences read: counters present (`msr` PMU
  directory, and not rejected by the reference checks), live value ≤ 0
  or `CAP_PERFMON`/`CAP_SYS_ADMIN` effective (`capget` once at start),
  and not refused at this live value.
- While not available the clock session opens nothing and tries nothing;
  the minute check only `pread`s `perf_event_paranoid` (descriptor kept
  open on the worker). A live value that makes counters available starts
  them at the next sample when the saved setting is on. A refusal while
  allowed is remembered until the live value changes. The held-groups
  minute probe is unchanged.
- The new counters state **Not available on this CPU** (§3b).
- Precise clocks is greyed and disabled exactly when not available, with
  the hint for the cause; its saved position never changes from
  greying. Un-greying needs no click.
- The CPU page's Speed tooltip keeps its fallback reasons; check the text
  still fits each cause.

## Tests

Offscreen at 100% and 150%:

- Every row of the §3b mapping table: switch visible, enabled and
  checked as listed; Apply now only for the two Rule installed states;
  no note when Not available on this CPU.
- Flip with the fake `pkexec`: success, cancelled prompt, failure, and
  "Change didn't finish"; the switch never moves before the outcome.
- Precise clocks for each availability cause (hint text, disabled,
  saved position kept, accessible description), and un-greying with the
  saved position on and off.
- No clipping of notes or hints at either scale, with Details open and
  closed.
- Data: not available → zero `perf_event_open` calls across several
  minutes (fake events), one live read a minute; live 2 → 0 starts
  counters at the next sample; refused at 0 remembered until the value
  changes; capability path with live 2; missing PMU → Not available on
  this CPU.

## Performance and checks

- `docs/PERFORMANCE.md`, Release, before and after: Preferences first
  paint and reopen (today 1,121 and 280 µs), resize, PSS with the window
  open, a switch repaint; CPU sample cost with the setting on and
  counters available (must equal today), and while greyed (no opens,
  the minute `pread` only).
- AGENTS.md Checks (Release 0 warnings with `-Wall -Wextra`, ctest,
  ASan/UBSan with leak checking).
- Stock Plasma light and dark screenshots at 100% and 150% of the five
  mockup states, plus Details open, in `build/prefs-new-look/` with an
  `index.html`, next to the mockups for comparison.

## Deliver

`CHANGELOG.md`, `PLAN.md` status, `AUDIT.md` note, `AGENTS.md` layout for
the new files, Claims cleared. Uncommitted. Then Gemini audits, and the
user sees it on screen after a system-wide install.
