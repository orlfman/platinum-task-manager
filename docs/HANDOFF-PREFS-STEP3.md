# Hand-off: Preferences step 3, the read-only window

Written 2026-12-16 by Claude Code (Claude Opus 5.5) for Codex, at the user's
request ("step 3 now"). **Two phases. Do phase 1, then stop and hand back;
start phase 2 only when the user says so.** If something can't work as
written, stop and ask. **Don't commit.**

Scope: `docs/PLAN-PREFERENCES.md` section 2 (where it opens) and **§3a**
(the read-only first window, fourth revision). Not in scope: Turn On, Turn
Off, Show commands, pkexec, any file this app writes, the
hardware-counters row, Precise clocks, the config file, AMD sources. Nothing
in this step writes, asks for permission or runs a command.

## Read first

1. `AGENTS.md`: Performance rules (including "The two exceptions"),
   Accuracy rules, Checks.
2. `PLAN.md` status and decision 38.
3. `docs/PLAN-PREFERENCES.md` sections 2, 3 and **§3a**, §4.2 (grant set
   rules, which define the selected set), §7 (measurements).
4. `AUDIT.md` #292 (the parts §3a addresses: policy vs this app's access,
   no zones, locked primary) and #307.
5. Code at `6abc8fe`: `aboutwindow.cpp` `SettingsMenu` (790 on) and the
   rail Settings button; `cpudata.cpp` `discoverRapl()`, `raplZoneId()`,
   `raplZone()`; `tools/cpu-mockup.cpp` and `tools/preview-plasma*.sh` for
   previews.

## Phase 1: mockups (then stop)

- Real Qt widgets in a scratch tool or ignored build folder (like the P/E
  mockups in `build/pe-mockups/`), not the app.
- The window as §3a describes: "Preferences" title, "System access"
  heading, the CPU power row (name, state, the warning "Lets any program
  see how much power your CPU uses. In rare cases that can help someone
  guess private data."), Close.
- One picture per state: On (set outside this app), Off, Partly on, Not
  available on this CPU, Unknown, Checking…; plus the open tooltip for On
  and for Off with a readable MMIO alias. Stock Plasma light and dark, 100%
  and 150%, default size.
- Also the Settings menu with the new Preferences… item.
- `build/prefs-mockups/index.html` like the earlier galleries. Hand back
  with the path; the user looks before phase 2.

## Phase 2: build (after the user's OK)

### Data

- One shared function in `cpudata.{h,cpp}` that both `discoverRapl()` and
  the window use to pick the selected set, so the rules exist once. Its
  results for the CPU page must not change (all existing power tests pass
  unchanged).
- A read for the window: for each zone of the selected set, `stat`
  `energy_uj` (mode) and one fresh `open(O_RDONLY | O_CLOEXEC)` + close
  (this app's access). Returns the state per the §3a table, the prefix,
  per-zone modes, this app's access, and whether a world-readable MMIO
  alias exists while the primary is selected. Takes a `SystemPaths` root
  so it's testable on fixtures.

### UI

- Preferences… in the Settings menu, icon `configure`, shortcut
  `QKeySequence::Preferences` registered on the main window at startup.
  One non-modal window, built on first use; a second open raises it.
- The read runs on a worker when the window opens or is raised, never on
  the GUI thread, never while closed. "Checking…" only if the result isn't
  there by the first paint. A result that arrives after the window closed
  is dropped.
- Tooltip as in §3a. Keyboard: Close is the default button, Escape closes.
- **User's decisions after the mockups (2026-12-16):** the Details toggle
  (§3a) with the tooltip's text inline, collapsed by default, in the Tab
  order; and Unknown when `sys/class/powercap` can't be listed, Not
  available only for a confirmed absence (§3a table). Mockup the Details
  toggle collapsed and expanded in the phase 2 screenshots; no extra stop.

### Tests

- Data, on fixtures: each state; hex IDs (9, a, 10); a missing `name`; a
  repeated package; multi-die names; incomplete coverage; no powercap at
  all; a `stat` failure; mixed modes including 0440 and 0400; this app
  able to read with the policy Off (group or owner bit); locked primary
  with a world-readable MMIO alias; an unlistable `sys/class/powercap`
  (Unknown) against a missing one (Not available). Skip the denial cases
  as root.
- Window (offscreen, 100% and 150%): menu item and shortcut open it; a
  second open raises the same window; Tab reaches Details and Space
  expands it with the tooltip's text, and collapsing restores the height;
  the read is not on the GUI thread;
  closing drops a late result; no reads while closed; Escape closes.

### Performance and checks

- `docs/PERFORMANCE.md`, Release: §3a's list (first and repeat open to
  first paint and to filled row, worker read CPU and wall, idle app CPU
  with the window closed and open, RSS/PSS settled after open and close).
- AGENTS.md Checks: Release and leak-checked ASan/UBSan, all suites, no
  warnings with `-Wall -Wextra`, desktop file validation.
- Screenshots of the real window in stock Plasma light and dark, 100% and
  150%, in `build/prefs-window/` with an `index.html`, including this
  machine's real state (the user's rule makes it On (set outside this
  app)).

## Deliver

After each phase: `CHANGELOG.md` entry, `PLAN.md` status, Claims cleared,
and after phase 2 an `AUDIT.md` note on what of #292 is addressed (pending
audit). Leave everything uncommitted.
