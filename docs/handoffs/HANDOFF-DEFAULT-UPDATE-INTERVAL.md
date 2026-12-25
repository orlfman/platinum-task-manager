# Tabbed Preferences and default update interval

2026-12-19, Codex (GPT-6), working tree over 0aef02d. Uncommitted.
[Plan](../plans/PLAN-DEFAULT-UPDATE-INTERVAL.md), [costs](../PERFORMANCE.md),
[review log](../../AUDIT.md) #382–#401. No install or real privileged action.

- `src/preferences/interval.h` shares the rates. In AboutWindow,
  `intervalChoice()` is the raw choice and `pageInterval()` resolves
  Inherit. Apply both loaded keys in `applySettings()` before seeding.
  Applications and Processes stay fixed. No change to PSS timing.
- **Window size (user, 2026-12-19).** Both tabs share the CPU tab's size.
  In `fitDetails()`, `Full` sizes the window (opening, Details, font or
  screen changes), `Grow` only adds height for new content, `Layout` and
  `Resize` never size it. This replaces the per-tab height and the queued
  retry described below. Covered by `preferencesOneSize`.
- `clocksettings.*` retains the old filename and reads legacy files.
  The writer replaces the two-key snapshot atomically. Last complete
  save wins across desktop sessions. Failures keep live values and Retry
  writes the latest pair. Tests and idle benchmarks use isolated config.
- `preferences.*` keeps both pages in a single scroll container. The
  visible child sets natural height, the shared minimum width reserves
  CPU controls and the footer stays outside. CPU checks start on demand.
- Gemini reviewed the implementation. Codex addressed #397–#401 in
  preferences.cpp/.h and tests/aboutwindow-test.cpp. The shared width
  includes hidden controls without reserving space inside each row.
  Screen fit uses a decoration fallback. A stale checking size gets one
  queued retry after population. Focus follows tab navigation into the
  viewport, and Space opens the interval popup without entering text.
- Inspect `build/fix397/index.html` for 28 nested Breeze previews and
  `build/fix397/images/full-autofit-light-100.png` for full screen fit.
  The capture harness uses a test launcher. No real helper interaction.
- Latest logs in `build/fix397/complete/`. See `build/fix397/red` for
  new assertions run against the pre-fix implementation and compare
  `logs/{old-,}autofit-light-100.log` in that directory for #398.
- Next independent code review and desktop review. Verify selecting a
  default with GPU previously visited, pause and explicit equal choices,
  and reopening Preferences after navigating the tabs. Review #396
  before committing. No packaging changes.
