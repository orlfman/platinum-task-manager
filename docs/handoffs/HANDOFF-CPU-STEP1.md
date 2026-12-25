# Hand-off: CPU page step 1, the rail skeleton

Written 2026-12-03 by Claude Code (Claude Opus 5.5) for Codex (GPT-6.2
Astra, medium), at the user's request. Build **step 1 only** of
`docs/PLAN-CPU-TAB.md`, then stop and hand back to the user. Steps 2–5
come later, after the user has looked at this one.

The plan is decided and audited (PLAN decisions 12–19, `AUDIT.md`
#44–#49, all addressed). Don't change what the user sees or how the app
behaves beyond what the plan says; if something can't work as written,
stop and ask.

## Read first

1. `AGENTS.md`, all of it: **Primary goal**, **Claims**, **Performance
   rules**, **Checks**. Unmeasured work is not done.
2. `docs/PLAN-CPU-TAB.md` sections **1.1** (rail, auto-fold, overlay),
   **1.2** (pages), **1.5** (tooltips, theming), **1.6** (window size) and
   **4** (step 1). Skip the data sections; nothing in step 1 reads new data.
3. `AUDIT.md` #45 and #49: the traps below come from there.
4. `docs/PERFORMANCE.md`: how to measure, and the current numbers.

## What to build

Turn today's one-column window into **icon rail + pages**:

- `QHBoxLayout` body: rail on the left, `QStackedWidget` on the right.
  The banner (Tux, distro, kernel, Plasma) sits at the top of the page
  area, above the stack, on every page.
- **Applications page** = today's System Information box + table,
  unchanged in look and behavior.
- **CPU page** = an empty placeholder widget, created the first time the
  page is shown (not in the constructor). It may say nothing, or "CPU"
  as a heading; no data, no timers.
- **Rail:** `QListView`/`QListWidget`, one row per page, theme icon +
  name (`view-list-details` for Applications, `cpu` with fallback
  `computer`). Toggle button at the top (`application-menu`, fallback
  `sidebar-collapse`) folds it to icons only. Folded rows: name as
  tooltip, accessible name kept.
- **Auto-fold** with the plan's width rules, 16 px hysteresis, manual
  choice wins, nothing remembered (always opens expanded on
  Applications).
- **Overlay** when the user opens the rail by hand below the threshold
  `T`: the expanded rail as a panel over the left edge of the page,
  closed by choosing a page, clicking outside, or Esc. No window resize,
  no animation, focus goes into it and back to the toggle on close.
- **Shortcuts:** Ctrl+1 Applications, Ctrl+2 CPU, in the View menu and
  added to the window with `addAction()` so they work while Ctrl+M hides
  the menu bar.
- **Size grip** stays at the window's bottom right, outside the stack.
- **Icons** reload on `ThemeChange`, `StyleChange` and
  `KIconLoader::global()` `iconChanged`.

## Where the code is

All in `aboutwindow.{h,cpp}` (and tests, bench). Line numbers as of
`6abc0a3`:

- Constructor (`:736–863`): builds `body` as a `QVBoxLayout` with
  banner, `m_systemInfo`, `m_apps`, `m_sizeGrip`, then
  `m_openingSize = QSize(minimumWidth(), targetHeightForFourRows())`.
- `updateLayout()` (`:1273`) and `updateMetrics()` (`~:1330–1384`):
  the metrics pass. `updateMetrics()` computes
  `neededWidth = max(548, layout()->minimumSize().width(), table needs)`
  and sets it as the window's minimum width.
- `targetHeightForFourRows()` (`:1305`): casts `layout()` to
  `QVBoxLayout`.
- `createMenus()` (`~:866`), `toggleMenuBar()` (`:902`).
- `updateApplicationActions()` (`~:1000–1060`): Close/End Task enable
  state and the on-demand LibTaskManager model. **Leave the pausing and
  model-release rules of plan 3.2 for step 4.** In step 1, sampling runs
  exactly as today on both pages.

## Traps

- **Qt's layout minimum will override the window minimum (#45).**
  `updateLayout()` re-runs the metrics pass whenever
  `layout()->minimumSize().width() > minimumWidth()`, and
  `updateMetrics()` floors the window minimum at
  `layout()->minimumSize().width()`. With the expanded rail in a
  `QHBoxLayout`, that includes the expanded rail, so the compositor's
  minimum width would rise to `W_page + W_expanded` and the window could
  never be dragged below `T`: auto-fold would never trigger. Fix as the
  plan says: the rail's **minimum** width is always `W_folded` (expanded
  is only its size hint), and the window minimum is computed explicitly
  as `W_page + W_folded` (+ margins), where `W_page` is what today's
  `neededWidth` computes for the page alone. Test that a drag from above
  `T` to `W_page + W_folded` is possible and folds the rail.
- **Use the window width for the fold test**, not the page width, so
  folding (which widens the page) can't feed back. Compute `T` only in
  the metrics pass, never per resize event; per resize event do one
  compare.
- **Opening size:** opening width = today's opening width + `W_expanded`,
  so the Applications table doesn't get narrower. `m_openingSize` can no
  longer be `minimumWidth()`. Height unchanged (four table rows). The
  small-font C1 width from plan 1.4/#48 is **step 2**, not now.
- **`targetHeightForFourRows()`** must work with the new body layout
  (it casts `layout()` to `QVBoxLayout` today).
- **Shortcuts with the menu bar hidden:** actions that live only in the
  menu bar stop working when it's hidden. Add them to the window too.
- **Tests change on purpose.** `tests/aboutwindow-test.cpp` checks widths
  and opening size in `resizesHorizontally`, `systemInformationLayout`,
  `columnsFollowScrollbar` and others (`window.width() ==
  window.minimumWidth()`, `minimumWidth()` floors, View menu item order
  in `menuActions`). Update them to the new rules; **don't loosen
  them**. Add tests for: opening expanded on Applications; fold toggle;
  auto-fold below `T` and unfold above `T + 16`; manual fold staying
  folded when widened; overlay below `T` (opens, closes on page choice,
  outside click and Esc, no window resize); Ctrl+1/Ctrl+2 with the menu
  bar hidden; the CPU page not existing before first show; the window
  can be dragged to `W_page + W_folded`.
- **Resize bench:** `tools/resize-bench.cpp` starts at `minimumWidth()`
  and sweeps +200 px, which would cross `T` twice per cycle. Add cases
  that stay expanded, stay folded, and deliberately cross `T`, so each is
  measured on its own (needs the `shared` claim).
- **Nothing per event that doesn't need to run:** no icon lookups, font
  metrics or allocations in resize or paint handlers; cache them in the
  metrics pass.

## Claims

Take `ui` (`aboutwindow.*`, tests) and `shared` (`tools/resize-bench.cpp`)
in `PLAN.md`'s Claims table before you start; clear both when you hand
back. If either is held by someone else, stop and ask the user.

## Measure

Release builds, quiet machine, state noted, against `6abc0a3` (code
identical to `9eda6c9`). Record before and after in
`docs/PERFORMANCE.md`:

- Idle CPU with Applications shown (must be unchanged within noise) and
  with the empty CPU page shown.
- Launch to first paint.
- RSS and PSS after a few minutes.
- Resize drags: horizontal, vertical, diagonal, each expanded and folded,
  plus a drag across `T`, offscreen and on Wayland in nested KWin
  (`docs/PERFORMANCE.md` → How to measure).
- One fold/unfold, one overlay open/close, one page switch.

## Check

- Release `-Wall -Wextra` with no warnings; `ctest --test-dir
  build/release` passes; `ctest --test-dir build/asan` passes with leak
  checking on (never `detect_leaks=0`).
- Screenshots with `tools/preview-plasma-light.sh`,
  `tools/preview-plasma-dark.sh` and `tools/preview-plasma.sh --theme
  current`, each `--screenshot FILE`: Applications expanded, Applications
  folded, CPU page, overlay open. Also at 150% scale.
- `desktop-file-validate` still passes on the generated launcher.

## Your sandbox

From earlier sessions with this user:

- Open the Codex chat on the project folder, not on `~`.
- **Never enable network access in the sandbox** for this project: it
  would reach the user's live desktop session.
- Nested KWin (preview scripts, Wayland resize bench) needs commands the
  user approves.
- Earlier sandboxes showed few processes in `/proc`, and offscreen runs
  hung on `plasmashell --version`. If a measurement or screenshot can't
  run, write "not measured: sandbox" in `CHANGELOG.md` and `PLAN.md` with
  the exact commands, and leave it as next work. Never present
  unmeasured work as done.
- Every test instance gets its own `WAYLAND_DISPLAY` and is cleaned up;
  check `pgrep -af platinum-task-manager` before you finish.

## Hand back

- `CHANGELOG.md` entry (files, numbers, what wasn't verified), `PLAN.md`
  status, Claims cleared, `docs/PERFORMANCE.md` updated.
- Any regression (resize, idle, startup) stated with numbers and a
  reason; it needs the user's OK before commit.
- Don't commit, push or install over `~/.local` unless the user asks.
- Stop. Don't start step 2.
