# Hand-off: menu plan step 2, the gear row and removing the menu bar

Written 2026-12-03 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request. Build **step 2** of `docs/PLAN-MENU.md`, the last step of
the menu plan, then stop and hand back to the user.

Step 1 is committed (`5cf7363`) and installed: the right-click menu on
application rows, with window-owned Close Application and End Task. The
design is decided (PLAN decision 24) and audited (`AUDIT.md` #80–#91).
Don't change anything else about how the app looks or behaves; if
something can't work as written, stop and ask.

## Read first

1. `AGENTS.md`: **Performance rules** (Startup: load what the first view
   needs), **Checks**, **README**.
2. `docs/PLAN-MENU.md` sections **1**, **3**, **4**, **5** (the user's
   choices), **6** (step 2) and **7** (cost).
3. `AUDIT.md` #83–#89 (step 2's requirements), #53–#57 (overlay focus
   history), #86's step 1 part (how Close and End Task were made
   window-owned).
4. `aboutwindow.cpp`: `NavigationRail` (`:901`, `reloadIcons()` `:937`,
   `updateWidths()` `:944`), `toggleRail()` (`:1218`, the overlay focus
   handler at `:1244`), `closeOverlay()` (`:1252`), `createMenus()`
   (`:1269`), `toggleMenuBar()` (`:1367`), `toggleShareMetric()`
   (`:1400`), `takeScreenshot()` (`:1408`), `~AboutWindow()` (`:1617`),
   `targetHeightForFourRows()` (`:1819`).

## What to build

In this order, so every commit-sized piece keeps the app working:

1. **Window-owned actions (#86):** Quit (Ctrl+Q), Applications (Ctrl+1),
   CPU (Ctrl+2), and Show Share of CPU / RAM become window-owned
   `QAction`s created at startup, before any menu exists. The Share
   header click must work before the gear menu is ever opened
   (`toggleShareMetric()` dereferences `m_toggleShareMetric` today).
2. **Gear "Settings" row (#83, #85):** at the bottom of the rail's panel
   (stretch above it), so it's there folded, docked and as the overlay
   (inside the overlay's one-pixel edge). Theme icon `configure`
   (fallback `settings-configure`), reloaded with the rail's icons.
   Folded: gear only, translated "Settings" as tooltip and accessible
   name; expanded: gear and "Settings". A stable object name for tests.
   Count it in `updateWidths()` (folded and expanded widths, so the fold
   threshold covers "Settings" in any translation) and in the rail's
   minimum height; both page rows stay visible without scrollbars.
3. **Gear menu (#83):** Take Screenshot, Show Share of CPU / RAM,
   separator, GitHub Repository, separator, Quit. Built on first use. One
   explicit opener for the click and **F10** (registered on the window at
   startup): pops the menu **above** the gear, anchored to it; the
   compositor may move it at a screen edge. Esc closes it and returns
   focus to the gear (or, after F10, to the widget that had it).
4. **Overlay focus (#84):** opening the gear menu from the overlay must
   not close the overlay; real outside clicks, focus leaving the rail and
   window deactivation still do. Tab reaches the gear after the page
   list, Shift+Tab goes back. Closing or destroying the window with the
   overlay and the popup open stays safe (keep the destructor's early
   focus-handler disconnect, #57).
5. **Screenshot from the popup (#87):** keep the deferred `grab()` and
   worker-side PNG writing; the popup and overlay must be gone before the
   capture, also when opened with F10 from the overlay.
6. **Remove the menu bar (#88):** `layout()->setMenuBar()`, `m_menuBar`,
   `m_menus`, `m_menuShown`, `toggleMenuBar()`, Ctrl+M, the Edit menu
   (Close and End Task stay on the right-click menu and Delete), the
   Preferences placeholder, and the menu term in
   `targetHeightForFourRows()` (keep its 330 px floor, the four-row
   viewport correction and the first-sample opening guard). Nothing is
   exported to a Global Menu applet.
7. **README:** point to the gear menu and F10; drop menu bar mentions.

## Traps

- **Startup cost:** the gear menu is built on first use; F10 and the
  window actions are cheap to register at startup. Startup and idle must
  not get slower; removing the `QMenuBar` should make them a little
  cheaper. Measure.
- **Rail resize cost:** the gear is one more widget in the rail; rail
  resize was measured before (#50). Measure folded, docked and across
  the threshold.
- **Shortcut collisions:** F10 is a window shortcut; Shift+F10 stays the
  table's context-menu key. Check both from both pages and every rail
  state.
- **Tests change on purpose, never loosened (#88):** `menuActions`,
  `navigationRail`, `cpuPagePausesApplications`, `screenshotSaves`,
  `shareBarToggle`, `tableSorting`, `translatedShareColumnWidths`; tests
  and tools that grab "the first `QToolButton`" (`resizesHorizontally`,
  `navigationRail`, `iconThemeChange`, `tools/resize-bench.cpp`,
  `tools/cpu-mockup.cpp`) switch to object names.

## Tests

- Ctrl+Q, Ctrl+1, Ctrl+2 and the Share header before the first gear
  open; Share both directions after, sort indicator kept.
- Gear: folded, docked, overlay; tooltip and accessible name; icon reload
  on theme change; rail widths and minimum height include it.
- Gear menu opens above the gear from click and F10, on both pages and in
  each rail state; Esc returns focus.
- Overlay stays open while its gear menu is open; outside click, leaving
  the rail and deactivation still close it; destroy with both open.
- Screenshot from the real popup, also via F10 from the overlay; the
  saved image doesn't show the popup or the overlay.
- No Ctrl+M, no menu bar, no global menu export; opening height keeps
  four rows.

## Measure

Release, paired against `5cf7363`, in `docs/PERFORMANCE.md` with machine
state and commands (plan section 7): launch to first paint and first
populated view; idle CPU, RSS and PSS with menus closed; gear menu first
open and warm reopen (folded, docked, overlay); rail minimum height and
four-row opening size; resize drags (folded, docked, across the
threshold) offscreen and on nested KWin Wayland.

## Check

- Release `-Wall -Wextra`, no warnings, `ctest --test-dir build/release`
  passes; `ctest --test-dir build/asan` with leak checking on.
- Screenshots at 100% and 150%, light, dark and `--theme current`: the
  window without the menu bar (rail folded and expanded), the gear menu
  open from the docked rail and from the overlay.
- `desktop-file-validate` still passes.

## Claims

Take `ui` (`aboutwindow.*`, tests) and `shared` (`tools/`, `README.md`)
in `PLAN.md`'s Claims table; clear them when you hand back.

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
  `docs/PERFORMANCE.md` and `AUDIT.md` (#83–#89 status) updated,
  screenshot paths listed.
- Any regression with numbers and a reason; it needs the user's OK.
- Don't commit, push or install unless the user asks. Stop when step 2 is
  done.
