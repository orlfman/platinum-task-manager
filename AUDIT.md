# Audit log

Status: open P1: 0, P2: 0, P3: 0.

Findings are numbered from 1 in this project. Earlier findings for this code
(#382–#414) are in the macos9-theme repo's `AUDIT.md`.

## 2026-12-02, Codex (GPT-6) — window resize audit of `cc976bf`

- **#1 (P3, fixed in the working tree).** The resize test checked the outer
  width and the Application column. It could miss changes to the two fixed
  columns, a system label that stayed elided when there was enough space, or a
  return to the minimum width after a font change. The tests now cover fixed
  column widths, elision on shrink and expansion, and retention of the chosen
  width when the font shrinks.
- In nested KWin 6.8.3 on native Wayland, at both 100% and 150% scale, a
  right-edge drag changed the client from 548×330 to 698×330 logical pixels.
  Dragging inward stopped at 548×330. Dragging the in-window grip then reached
  683×385. No runtime resize defect reproduced.
- Release with `-Wall -Wextra` and ASan/UBSan passed both CTest suites. The
  sanitizer launch ran for six seconds offscreen without a report. Leak
  detection was disabled. `desktop-file-validate` passed. User review in the
  regular desktop session is pending.

## 2026-12-02, Claude Code (Claude Opus 5.5) — performance gap in `cc976bf`

- **#2 (P2, fixed in the working tree, 2026-12-02; see below).** The horizontal resize fix (`cc976bf`, mine) was
  committed with tests and sanitizers but no performance numbers, against the
  Performance rules. New work it adds: while the window width changes, the
  label resize events schedule `updateLayout()` (coalesced to one pass per
  event-loop turn), which rebuilds fonts, re-elides the banner, system and swap
  text, and reactivates the layout. Before, the width never changed, so this
  never ran during a drag. Idle and sampling cost are unchanged (no sampling
  code touched). To close: measure CPU % and per-pass cost of `updateLayout()`
  during a sustained edge drag, Release build, before (`a5ff2fa`) and after,
  and record in `docs/PERFORMANCE.md`; cut the work if it's measurable.
- Codex's audit of the same commit (above) also recorded no performance
  numbers.

## 2026-12-02, Claude Code (Claude Opus 5.5) — #2 measured and fixed

- **#2 fixed (working tree).** Measured `cc976bf` against `a5ff2fa`: a
  horizontal drag step cost 666 µs offscreen and 1283 µs on nested-KWin
  Wayland (15.4% of a core at 120 Hz), against 407 and 670 µs for a vertical
  step. Cause: the table and header painted twice per width change (Qt's
  0 ms-timer stretch and column-repaint paths), and `updateLayout()` ran a
  redundant pass from the window's own Resize event. After the fix: 426 µs
  offscreen and 671 µs on Wayland horizontally; vertical also improved, to
  368 and 633 µs. Numbers, method and limits in `docs/PERFORMANCE.md`.
- No new findings. Checks: Release with `-Wall -Wextra` no warnings; ctest 2/2
  in Release and ASan/UBSan, including Codex's column-width and elision tests;
  idle CPU and memory unchanged. Not seen on the user's desktop.
