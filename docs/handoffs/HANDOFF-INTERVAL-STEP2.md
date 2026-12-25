# Hand-off: update interval step 2, the Settings submenu

Written 2026-12-04 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request. Build **step 2** of `docs/PLAN-UPDATE-INTERVAL.md`, the
last step of the feature, then stop and hand back to the user.

Step 1 (`4414181`) built the plumbing: `AboutWindow::CpuInterval` and
`setCpuInterval()` already do everything the menu needs, and tests drive
them directly. Step 2 only adds the **Update Interval** submenu to the
Settings menu and closes #99. The user accepted #103 (the 0.5 s Total
resize cost). If something can't work as written, stop and ask.

## Read first

1. `AGENTS.md`: **Performance rules**, **Checks**.
2. `docs/PLAN-UPDATE-INTERVAL.md` section **2** (first bullet), **5**
   (choices 1, 2, 4) and **5 / Settings submenu details (#99)**, **6**
   step 2, **7** (the menu lines).
3. `AUDIT.md` #99, and the menu findings it builds on: #83–#92
   (especially #90 menu dismissal on row moves and #92 native
   outside-click dismissal).
4. `docs/PLAN-MENU.md` (decision 24: Settings row, F10, right-click menu).
5. Code: `aboutwindow.h` `CpuInterval` (`:64`), `setCpuInterval()`
   (`:120`), `m_settingsMenu` (`:190`); `aboutwindow.cpp`
   `SettingsMenu` (`:777`, `popupAbove()` `:782`, its native close filter),
   the table's Shift+F10 (`:878`), F10 and the Settings row (`:1220–1235`),
   `selectPage()` (`:1258`), the overlay focus handler (`:1336`),
   `closeOverlay()` (`:1350`), `openSettingsMenu()` (`:1391`),
   `setCpuInterval()` (`:1812`); `main.cpp:74–125` (second launch raises
   the running window); tests `settingsMenuNavigation` (`:1123`),
   `settingsMenuPlatformDismissal` (`:1765`), `settingsMenuTeardown`
   (`:1800`) in `tests/aboutwindow-test.cpp`.

## What to build

- **The submenu (plan 5.2):** an **Update Interval** submenu at the top
  of the Settings menu, then a separator, then the existing items.
  Radio items in one exclusive group: "0.5 seconds", "1 second",
  "2 seconds (default)", "5 seconds", a separator, "Paused". All five
  show `m_cpuInterval`, across the separator. Choosing one calls
  `setCpuInterval()`; choosing the checked one changes nothing (step 1's
  early return already covers sampling, so don't add a second path).
  Translatable texts, keyboard reachable, accessible names that read as
  intervals.
- **CPU page only:** the submenu item (and its separator) is **hidden**,
  not disabled, on the Applications page. Set visibility and the checked
  item **before** `popupAbove()` reads `sizeHint()`, so the menu opens in
  the right place above the Settings row on both pages (#99).
- **Page change while open (#99):** an actual page change closes an open
  submenu and root in every rail state (folded, floating, docked);
  `closeOverlay()` returns early when the rail isn't floating, so don't
  rely on it alone. An interval choice that arrives after the switch
  (input dispatch finishing late) is ignored.
- **Popup family (#99):** the submenu counts as part of the Settings menu
  in the overlay's focus handler and in the native outside-click
  dismissal (#92), so opening it doesn't close the floating rail and an
  outside click still closes everything. Escape in the submenu goes back
  to the root, as QMenu does; Escape in the root keeps today's behavior.
- **Lazy as today:** the menu and submenu are still built on first open;
  nothing new at startup or per tick. Keeping the checked item in sync
  happens on open (or on change), never from the sampling path.
- **New windows start at 2 s;** a second launch that only raises the
  running window keeps its choice (plan 5.4). No settings file.

## Traps

- **Don't break the menu work:** F10 and the Settings row open the same
  menu; the table's Shift+F10 still opens the Applications right-click
  menu, not Settings; #90 and #92 behavior unchanged; teardown with the
  menu or submenu open stays clean (#57, `settingsMenuTeardown`).
- **Don't change step 1:** sampling, resets, breaks and the Paused view
  stay exactly as in `4414181`. The menu only calls `setCpuInterval()`.
- **Native placement:** Wayland places submenus itself; check the
  submenu opens beside the root on both screens' edges in the nested
  KWin, not only offscreen.
- **Tests change on purpose, never loosened.**

## Tests

Extend the Settings menu tests:

- Submenu hidden on Applications, shown on CPU; menu height and position
  correct on both pages and after switching pages between opens.
- Each of the five items sets the interval; the checked item tracks
  `m_cpuInterval` (including one set by a test before opening); choosing
  the checked item doesn't restart sampling or add a seed.
- Open by click and by F10; Shift+F10 on the table still opens the
  Applications menu.
- Page switch (Ctrl+1 / Ctrl+2 and the rail) with the root open and with
  the submenu open, in folded, floating and docked rail states: both
  close, the rail behaves as today, and a late activation is ignored.
- Escape from the submenu and from the root; outside click and native
  close with the submenu open (#92 path); window teardown with the
  submenu open.
- A new window starts at 2 s.

## Measure (plan section 7, menu lines)

Paired Release runs against `4414181`, matched host load, affinity, theme
and scale, logged in `docs/PERFORMANCE.md`: startup, first CPU page
open, first Settings menu open on each page, warm Settings open, first
and warm submenu open, an interval change through the menu (choice to
next painted sample), idle CPU at 2 s with the menu never opened, RSS and
PSS. Native Wayland for popup placement and open timing. Expect no
change when the menu isn't opened.

## Check

- Release `-Wall -Wextra`, no warnings, `ctest --test-dir build/release`
  passes; `ctest --test-dir build/asan` with leak checking on.
- Screenshots of the Settings menu with the submenu open on the CPU page,
  and the menu on the Applications page (submenu hidden): light, dark and
  `--theme current`, at 100% and 150%, with the rail folded and floating.

## Claims

Take `ui` (`aboutwindow.*`, `cpupage.*` if touched, tests) in `PLAN.md`'s
Claims table, plus `shared` only if you change `tools/` or `docs/PLAN-*`.
Clear them when you hand back.

## Your sandbox

- Open the Codex chat on the project folder. **Never enable network
  access in the sandbox.** Nested KWin needs commands the user approves.
- **Never signal or kill the user's real processes.**
- If a measurement or screenshot can't run, write "not measured: sandbox"
  with the exact commands for the user. Never present unmeasured work as
  done.
- Check `pgrep -af "platinum-task-manager|ptm-"` before you finish.

## Hand back

- `CHANGELOG.md` entry, `PLAN.md` status, Claims cleared,
  `docs/PERFORMANCE.md` and `AUDIT.md` (#99 status) updated, screenshot
  paths listed.
- Any regression with numbers and a reason; it needs the user's OK.
- Don't commit, push or install unless the user asks.
