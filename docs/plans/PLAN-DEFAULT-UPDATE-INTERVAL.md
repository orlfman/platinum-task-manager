# Default update interval in Preferences

Implementation requested 2026-12-19. This revises decisions 25 and 26
and [the original interval plan](PLAN-UPDATE-INTERVAL.md). The shared
default persists while individual page choices remain temporary.

## Preferences tabs

Use one Preferences dialog with native Qt tabs across the top and a
single Close button below them. Start with two tabs.

| Tab | Contents |
| --- | --- |
| General | Default update interval and its short explanation. Since 2026-12-21 also Keep graphs going in the background, five switches (`PLAN-BACKGROUND-GRAPHS.md` section 2) |
| CPU | Hardware counters with Precise clocks, then CPU power under System access |

Keep Hardware counters and Precise clocks together so the dependency is
visible. Keep each system-wide action beside its warning, status and
Details. Drop the repeated CPU heading inside the CPU tab. Add a new
tab when a distinct group of settings exists. Leave future tabs out
until they have content.

Open on General the first time. Remember the last tab for this session
only. If a system change is running or its result hasn't been seen when
the dialog reopens, show CPU. While the dialog is open, flag an unseen
result on its tab with an accessible description and leave focus alone.

**General is the taller tab since 2026-12-21.** With the five switches the window
opens at 650x597 in stock Breeze (650x551 before) and the CPU tab has the spare
height. The rule below is unchanged, the window opens at the size the taller
tab needs. A screen too small for that gets a scrollbar.

**One window size (user, 2026-12-19, after the desktop review).** The
window opens at the size the CPU tab needs, whichever tab is shown, and
switching tabs never changes it. This replaces fitting the height to the
active tab, described under Implementation order below. Only opening, the
Details buttons and font, style, language or screen changes size the window.
A CPU result or message only adds height when it needs more than was already
reserved, on top of the size the user chose. The "Checking…" line counts as
reserved space. The minimum height no longer depends on the tab.

## Default update interval

On General, label a native combo box **Default update interval**. Offer
0.5 seconds, 1 second, 2 seconds and 5 seconds. Start at 2 seconds for new and existing users
without a valid setting. Show a short explanation under the control.

> CPU, Memory, Network and GPU follow this setting unless you pause them
> or choose an interval for that page. Faster updates use more CPU.

Apply and save on selection. Keep this control independent of hardware
checks, authentication and system access. Applications and Processes
keep their fixed 2 s cadence. Leave exact PSS timing, other background
sampling rules and graph time spans alone.

In Settings → Update Interval, replace the hard-coded “2 seconds (default)”
with a plain “2 seconds” and add a first radio choice **Default (2 seconds)**
whose time follows Preferences. Keep all four explicit times and Paused.
Only one item is checked. Choosing Default clears the page override.
An explicit time stays fixed even when it equals the current default.

For example, pause CPU and set GPU to 1 second. Changing the default to
5 seconds immediately moves Memory and Network to 5 seconds. CPU stays
paused and GPU stays at 1 second. A fresh launch starts all four at
5 seconds. Raising the existing window keeps the session intact.

## Implementation order

1. **Tabs and sizing (#382, #384, #388–#392).** In
   `src/preferences/preferences.cpp`, place a native QTabBar above one
   scroll area with a shared footer outside it. Keep both pages in one
   container. Hide the inactive page in place so it contributes no height
   and retains its expanded Details. End each page with a vertical stretch
   to absorb spare height even with Details open (#378). Keep warnings
   and explanatory text at their natural wrapped heights.

   Give tabs accessible names and preserve logical focus order. Handle
   Ctrl+Tab and Ctrl+Shift+Tab across the dialog to cycle forward and
   backward with wraparound. Support arrow keys on the tab bar. If focus
   would be hidden, move it to the selected tab. Keep focused controls
   in view when scrolling. Use `setAccessibleTabName` and expose the
   unseen CPU result through `setTabToolTip`. Verify the tab child's
   accessible description and clear the indicator when viewed.

   Share sizing calculations between `fitDetails()` and `Preferences::event()`.
   Before measuring General, initialize the CPU “Checking…” placeholder
   without starting a probe. Reserve the widest translated PolicyLabel
   and room for the possible action buttons even while hidden. Take the
   wider page minimum (at least 504 px), plus scroll frame and scrollbar.
   Compare with tab bar and footer minima, then add dialog margins.
   Maintain that width floor on both tabs and preserve wider user sizes.

   Compute two separate heights (#391). Fixed overhead includes the tab
   bar, frame, margins, spacing and footer measured at its actual width.
   Use available screen geometry less window decorations as the budget.

   - **Automatic fit** adds the active page's natural wrapped height at
     viewport width to overhead, capped to the budget. Recheck wrapping
     with scrollbar space on overflow. Fit on opening, tab switch, Details
     toggle and visible content changes. Expanded Details may use the
     remaining budget. Scroll the whole page without nested scroll areas.
   - **Minimum** adds a small viewport to overhead. Reserve up to six
     lines of body text, capped at the page's natural height and a third
     of the remaining budget. Allow shrinking even with Details expanded.
     Keep the tabs and Close outside the viewport.

   Recompute constraints on width or layout changes. Never call or queue
   `resize()` from Resize or LayoutRequest. Replace the #362 correction
   loop with one constraint recheck after a fit, accepting a smaller
   compositor allocation by scrolling. Refresh metrics on screenChanged,
   available geometry, style, font, ApplicationFontChange and LanguageChange.
   Refit on those changes without resetting the user's chosen width.

   Open General without a power or counter probe. In `showAccess()`,
   tab activation, `refreshPolicy()` and action completion, request a
   snapshot only when CPU is visible and needs one. Read once on first
   CPU display per opening, reuse fresh results and coalesce pending reads.
   Reopening via `showAccess()` while visible keeps the current tab and
   marks CPU stale (#395). Refresh once immediately if CPU is active and
   idle, otherwise defer until visible and idle. Coalesce invalidations.
   Mark hidden changes stale for the next visit. Discard superseded reads
   before `policyRead`, including the first-paint path. Never let a late
   result resize General or clear an unseen action outcome. Keep sampler
   policy updates and post-action invalidation independent of the tab.
2. **One settings snapshot (#383).** Extend the existing owner in
   `src/preferences/clocksettings.*` following [Preferences §5](PLAN-PREFERENCES.md).
   Keep the fixture root and XDG file `platinum-task-managerrc`. Example
   after saving both values

   ```ini
   [CPU]
   PreciseClocks=true
   [General]
   DefaultUpdateIntervalMs=2000
   ```

   Since 2026-12-21 the five background graph switches follow in the same
   group ([Preferences §5](PLAN-PREFERENCES.md)).

   Retain the 4 KiB regular-file limit, no symlink following and strict
   CPU parsing. Accept only ASCII 500, 1000, 2000 or 5000 for the interval.
   Missing, duplicate, malformed or paused interval values give 2000
   independently of the CPU key. Scan the entire valid file even after
   duplicate PreciseClocks entries. Track invalidity per key so either
   valid value survives errors in the other (#395). No write on load.

   After loading, queue both current values on every edit. Coalesce whole
   snapshots on the existing writer. Keep temporary file, fsync and atomic
   rename, including replacement of oversized files and symlinks without
   touching their targets. Drain on quit. No lock, merge or automatic retry.
   Unknown entries are discarded. Across graphical sessions the last save
   wins for both keys, so it can overwrite another session's change.

   **Shared save error (#393).** Replace the CPU-only `m_saveRow` and
   its singular message with one wrapped footer on both tabs. Show
   “Couldn't save preferences. Your changes still apply for this session.”
   Drive it from one revision-aware save state in AboutWindow, including
   on reopen. Update the accessible descriptions of both controls without
   dropping their existing guidance. Refit on either tab when the row
   appears or disappears, measuring the label at the width left by Retry.

   **Retry** saves the latest pair without changing sampling. Keep the row
   visible and Retry disabled while another save is pending. Move focus
   from Retry to Close before disabling or hiding it. Leave other focus
   alone. Only the latest result can clear the error on success or enable
   Retry on failure. Log quit failures.

3. **Resolve page choices in AboutWindow.** Share the four validated times
   and translated labels across the menu and Preferences. Store a default
   plus an optional override per eligible page. Keep Paused distinct from
   inheritance. Route all interval checks through the effective value,
   including direct member checks in `src/app/aboutwindow.cpp`. Compare
   old and new effective times before invoking existing cadence and GPU
   history handling. Reconfigure the active timer at most once. Preserve
   hidden, frozen, in-flight sample and resume behavior. No new timer or
   per-sample config reads.
4. **Wire the controls (#385, #387, #394, #395).** Start at 2 s during
   the asynchronous load.
   Disable saved controls until it completes. Apply the loaded default to
   inheriting pages only, including when a menu selection happened first.
   Install both loaded values before doing any sampling work. Compare
   the old and final effective state. If cadence changes, let the single
   cadence transition configure counters and seed. Otherwise use the
   existing precise-only restart when needed on live CPU. Never seed a
   paused or hidden page on load. Refresh controls even if no seed runs.
   Refresh open and reopened menus, checked states and accessible labels
   without triggering writes. Keep the combo in sync across dialog opens.
   Use `QComboBox::activated`. Ignore closed-combo wheel events so the
   page can scroll. From closed, open the popup on directional arrows,
   PageUp, PageDown, Home, End or printable type-ahead (including digits).
   Apply the initiating key to popup navigation only. Keep the highlight
   provisional until activation. Escape restores the original choice
   without writing, reseeding or closing Preferences.
   A repeated choice does nothing. Retry is separate.

   Document the revised startup rule in README, PLAN.md
   decisions 25 and 26 (preserve their history), and the Memory, Network,
   GPU and Update Interval plans. Update PLAN-PREFERENCES §5 with both
   keys, failure handling and cross-session behavior.

## Verification before shipping

- Extend `preferencesLayout` to shrink below expanded content, scroll to
  the last line and check for repeated resizes under Wayland clamps.
  Exercise screen, font and language changes. In `preferencesWideState`
  start on General, verify zero probes and unchanged width on first CPU
  visit with long translations and visible actions.
- Update `preciseSettings` for the shared footer. Force a wrapped error
  on each tab, retry by keyboard, fail again then succeed. Check focus,
  stable pending height, accessible descriptions and unseen tab results.
- Exercise each closed navigation key and digit with cancel and commit.
  Delay loading 500 ms plus Precise clocks on live CPU and count at most
  one new seed at the final cadence. Repeat with overrides, paused and
  hidden pages. Test duplicate keys in both orders and re-trigger the
  open dialog on CPU (second read) and General (deferred read).

- Count probes on General, first CPU display, repeat visits and hidden
  invalidation. Check closed wheel, arrow navigation, cancellation, one
  commit per selection, no reseed on retry and stale save completions.
  Exercise oversized and symlink replacement and whole-pair last save wins.
- Adapt `preferencesSpareHeight` to the single viewport. Replace the
  dialog height-for-width and nested scroll growth assertions. Enlarge
  both tabs manually, checking stable warning and explanation heights
  with CPU Details closed and each section open. Switch away and back.
  Verify identical minimum widths, no horizontal scrolling, vertical
  reachability on short screens and the height cap with long Details.
- Test Ctrl+Tab and Ctrl+Shift+Tab from the bar and child controls,
  arrow navigation, focus order, Close and Escape. Switch
  with Details expanded, while a save is pending and during a fake
  helper operation. Verify late failures remain discoverable after
  switching or reopening. Check both pages on short screens and measure
  tab switching and dialog size alongside the existing dialog baseline.
- Use isolated config roots. Cover absent and legacy files, invalid keys,
  both save orders, rapid alternating edits, concurrent writers, write
  failure and retry, immediate quit and reload. Verify a page menu change
  alone never writes the file. Exercise a temporary XDG_CONFIG_HOME.
- Test each time on each eligible page, explicit equal values, return to
  Default, pause and resume, late load, switching pages mid-sample, hidden
  windows, GPU history and helper lifetime. Check fixed pages and PSS.
  Verify keyboard navigation, translated times and fit at 100% and 150%
  in Plasma light and dark. Include a regular desktop review.
- For #386 give `tools/idle-cpu.sh` a fresh private `XDG_CONFIG_HOME`
  with exit cleanup. Use the same isolation for the pre-change build.
  Keep Precise clocks identical. For a separate page benchmark set all
  four baseline pages by menu to match the candidate default. Compare
  before opening GPU and after visiting it with recording available.
  Measure background GPU samples and cost on CPU, Memory and Network
  at both rates. At 0.5 s, `gpuDue()` can record GPU every half second.
- Before coding, capture a Release baseline. Compare startup, idle CPU,
  RSS/PSS after several minutes, CPU per sample, sample-to-screen latency,
  dialog opening and selection/save cost. Compare 2 s and 0.5 s at matched
  rates using the existing menu on the baseline. Separate the cost of
  faster sampling from the preference itself. Record results in
  [PERFORMANCE.md](../PERFORMANCE.md) and flag regressions for user review.
- Run the full Release and leak-checked ASan/UBSan suites, sanitizer launch
  and desktop file validation. No privileged action is needed.
