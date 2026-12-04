# Plan: menu button in the rail, right-click on applications

Started 2026-12-03 by Claude Code (Claude Opus 5.5) at the user's request:
remove the menu bar, put a single menu button at the bottom of the rail,
and move Close Application and End Task to a right-click menu on the
Applications table. All choices in section 5 were decided by the user on 2026-12-03; sections 2–4 and 7 were revised after Codex's audit (#80–#89).

## 1. Today

`AboutWindow::createMenus()` (`aboutwindow.cpp:1171`) builds a
`QMenuBar` in the window's layout:

| Menu | Item | Shortcut | Where it goes |
| --- | --- | --- | --- |
| File | Preferences (disabled placeholder) | | Dropped (5.4) |
| File | Quit | Ctrl+Q | Menu button; shortcut stays on the window |
| Edit | Close Selected Application | | Right-click menu on a row, as "Close Application" (2) |
| Edit | End Task | | Right-click menu on a row; Delete (2) |
| View | Take Screenshot | | Menu button |
| View | Hide Menu Bar | Ctrl+M | **Removed** (nothing to hide) |
| View | Show Share of CPU / RAM | | Menu button; the Share header click keeps toggling it |
| View | Applications, CPU | Ctrl+1, Ctrl+2 | The rail; shortcuts stay on the window |
| Help | GitHub Repository | | Menu button |

Other things the menu bar does today:

- **Plasma's global menu:** a `QMenuBar` is exported to a Global Menu
  applet over D-Bus when one is in the panel (Ctrl+M already removes the
  exported entries). With no menu bar, the app shows nothing there.
- **Keyboard:** Alt and the `&` mnemonics open the menus; Ctrl+Q/1/2
  live on the window (`addAction()`), so they don't need the bar.
- **Height:** `targetHeightForFourRows()` (`:1675`) adds the menu bar's
  height to the opening size.

## 2. Right-click menu on the Applications table

Revised after Codex's audit (`AUDIT.md` #80–#82, #86, 2026-12-03).

- **Actions owned by the window (#86).** Close Application and End Task
  become window-owned `QAction`s (not children of a menu), shared by the
  Edit menu during step 1 and by the right-click menu. Their enable rules,
  `endSelectedApplication()`'s worker preparation, `confirmEndTask()`
  (Cancel as the default, explicit destructive confirmation) and
  `appcontrol.cpp`'s pidfd, owner, session, scope and executable re-checks
  stay exactly as they are.
- **Opening it (#80).** Handle every way in explicitly; don't rely on Qt
  generating a keyboard `QContextMenuEvent` (it doesn't, at least
  offscreen):
  - **Mouse:** hit-test the viewport; a hit on a row makes it current
    **and** selected (`selectedApplication()` reads `selectedRows()`)
    before the menu shows. A hit on empty space opens nothing, never the
    previously selected row's menu.
  - **Keyboard:** the Menu key and Shift+F10 (handled in the table) open
    it on the selected row, scrolled into view, anchored at that row's
    `visualRect()`. Native keyboard context events take the same path.
  - One popup per request.
- **System row:** a right-click on it opens the menu with both items
  greyed out (decided, 5.3); its empty app ID already makes both actions
  unavailable.
- **Pinned to its row (#82).** The menu remembers the row it opened for
  (a persistent index). Sampling can reorder or remove rows while it's
  open: if that row vanishes, or the selection moves to another row, the
  menu closes (or its actions disable) before anything can run. The guard
  holds through action dispatch, so a click can never act on a different
  application than the one right-clicked.
- **Readiness (#81).** Selecting a row loads the task plugin and builds
  the task model synchronously on the GUI thread (`updateApplicationActions()`),
  then its windows arrive asynchronously. Both actions need a matching
  window, so either can still be greyed out when the menu appears and
  enable while it's open (the shared actions update live). Keep loading on
  selection; a missing plugin or no matching window keeps them disabled.
  Measure the synchronous part and the readiness delay separately (7).
- **Delete** runs End Task through the same enabled action and
  confirmation (decided, 5.3), only while the table has focus, ignoring
  auto-repeat; nothing happens with no selection or on the System row.
- Label: **"Close Application"** (decided, 5.3).

## 3. Gear "Settings" row at the bottom of the rail

Revised after Codex's audit (#83–#85, #87).

- A button in the rail's column under the page list, with a stretch above
  it, inside the panel (so it also moves into the overlay, with the
  overlay's one-pixel edge). Folded: gear only, translated "Settings" as
  tooltip and accessible name; expanded: gear and "Settings", like the
  page rows. Icon `configure` (fallback `settings-configure`), reloaded
  with the rail's other icons on theme and icon changes (5.1, decided).
- **Opening it (#83).** One explicit opener for both the click and F10:
  build the `QMenu` on first use, then pop it up **above** the gear,
  anchored to it (Qt's stock `InstantPopup` opens below and doesn't show a
  menu set during the first click). The compositor may move it at a
  screen edge; that's fine. F10 is registered on the window at startup
  (cheap) and builds the menu on first use; bare F10 is distinct from the
  table's Shift+F10.
- **Contents:** Take Screenshot, Show Share of CPU / RAM, separator,
  GitHub Repository, separator, Quit (Preferences dropped, 5.4). Page
  switching stays in the rail.
- **Overlay focus (#84).** The overlay closes when focus leaves the panel
  (#53–#57); a popup menu takes focus, so opening the gear menu from the
  overlay must not close it, while real outside clicks, leaving the rail
  and window deactivation still do. Esc closes the popup first and returns
  focus to the gear (or, for F10, to the widget that had it). Tab reaches
  the gear after the page list, Shift+Tab goes back, and leaving the rail
  still dismisses the overlay. Closing or destroying the window with the
  overlay and the popup open stays safe (keep the destructor's early
  focus-handler disconnect, #57).
- **Measured into the rail (#85).** `NavigationRail::updateWidths()` and
  the rail's minimum height include the gear row in both folded and
  expanded widths (so the fold threshold `T` accounts for "Settings" and
  its translations); both page rows stay visible without scrollbars. Codex
  estimated the rail's height at 85–116 px against page minima of
  295–305 px, so the window minimum shouldn't grow; measure it on the
  built rail in Breeze, Platinum and at large fonts before claiming that.
- **Take Screenshot from the popup (#87):** keep the deferred `grab()` and
  the worker-side PNG writing; the popup and the overlay must be gone
  before the capture, including when the menu was opened with F10 from the
  overlay. Test the saved image from a real menu activation, not only
  `trigger()`.

## 4. Removing the menu bar

Revised after Codex's audit (#86, #88).

- **Window-owned actions first (#86):** Ctrl+Q, Ctrl+1, Ctrl+2 and the
  Share toggle become window-owned actions created at startup, so they
  work before the gear menu is ever opened. The Share header click calls
  `toggleShareMetric()`, which today dereferences `m_toggleShareMetric`;
  that action must exist from startup (or the label be derived from the
  model when the menu is built). Test a header click before the first
  menu open and both directions after, keeping the sort indicator.
- **Remove (#88):** `layout()->setMenuBar()`, `m_menuBar`, `m_menus`,
  `m_menuShown`, `toggleMenuBar()`, Ctrl+M, and the menu term in
  `targetHeightForFourRows()` (keep its 330 px floor, the four-row
  viewport correction and the first-sample opening guard). The window
  opens shorter by the old bar's height (22 px in Fusion, 29 px in
  Breeze at the default font) and keeps four rows.
- **Tests change on purpose, never loosened (#88):** `menuActions`,
  `navigationRail`, `cpuPagePausesApplications`, `screenshotSaves`,
  `shareBarToggle`, `tableSorting`, `translatedShareColumnWidths`; give
  the rail toggle and the gear stable object names, because tests and
  tools find "the first `QToolButton`" today (`resizesHorizontally`,
  `navigationRail`, `iconThemeChange`, `tools/resize-bench.cpp`,
  `tools/cpu-mockup.cpp`). Add: Ctrl+Q/1/2 before the first gear open; no
  Ctrl+M and no exported global menu after step 2.
- **README:** it tells users to use the Edit menu; point it at the
  right-click menu and the gear menu (plain words, AGENTS.md README rules).

## 5. Choices (the user's, all decided 2026-12-03)

1. **Menu button: decided (user, 2026-12-03): the gear row**, Windows 11
   style: a "Settings" row at the bottom of the rail, styled like the page
   rows, theme icon `configure` (fallback `settings-configure`); folded:
   the gear alone with "Settings" as tooltip and accessible name;
   expanded: gear and "Settings". It opens the menu upward from the row.
   (Not chosen: a "More" row with `⋯`; a small `⋮` button on the bottom
   edge.)
2. **Keyboard opener: decided (user, 2026-12-03): F10** (what KDE and
   GNOME apps with a hamburger menu use); Alt stays free. Not chosen: Alt,
   both.
3. **Right-click details:** System row: **decided (user, 2026-12-03):
   the menu opens with both items greyed out** (it can't be ended); not
   chosen: no menu. **Delete runs End Task** on the selected
   application, with the same confirmation (decided); the item reads
   **"Close Application"** (decided, was "Close Selected Application").
4. **Preferences placeholder: decided (user, 2026-12-03): dropped** until
   there are preferences.
5. **Global menu: decided (user, 2026-12-03): nothing** is exported to a
   Global Menu applet (no hidden `QMenuBar`).

All choices are made. Gear menu contents: Take Screenshot, Show Share of
CPU / RAM, separator, GitHub Repository, separator, Quit (Ctrl+Q).

## 6. Steps

1. **Right-click menu** (2): window-owned Close Application and End Task
   actions shared with the Edit menu, mouse and keyboard openers, the
   row-pinned menu, Delete. The menu bar stays, so nothing is lost on the
   way.
2. **Gear row and menu bar removal** (3, 4): window-owned Ctrl+Q, Ctrl+1,
   Ctrl+2 and Share actions, the gear row with its explicit opener and F10,
   overlay focus, rail measurements, then the menu bar, Ctrl+M and the
   height term removed; tests and README updated.

Each step: tests, Release and ASan/UBSan, startup and memory numbers,
context-menu open time (including the task model load), screenshots in
light, dark and the user's theme at 100% and 150%, and a look by the
user before the next.

## 7. Cost

Revised after Codex's audit (#89). Sampling and the collectors don't
change; the rail gains a widget, the opening geometry changes, and a cold
right-click puts the existing plugin load and task-model setup on the
path to the menu. Paired Release runs against `24b2167` for step 1 and
against step 1 for step 2, with machine state, theme, scale, sample
counts and commands in `docs/PERFORMANCE.md`:

- Launch to first paint and to the first populated view; idle CPU,
  wakeups, worker CPU per sample and sample-to-screen latency on both
  pages with menus closed; RSS and PSS after a few minutes, after first
  use of each menu, and after closing them and clearing the selection.
- Input to visible popup for both menus (mouse and keyboard), and input to
  each application action becoming enabled, split into first plugin load,
  plugin loaded with a new model, and a warm model, plus a no-match case;
  time the synchronous part and the asynchronous enumeration separately.
  Task readiness needs a native Wayland session with a real window.
- Gear menu first open and warm reopen with the rail folded, docked and as
  the overlay.
- Rail minimum height, the four-row opening viewport after the first
  sample, and resize drags (GUI CPU per event, paint counts, frame time),
  including fold and overlay transitions, with `ptm-resize-bench`.

Any measurable regression goes to the user before commit.
