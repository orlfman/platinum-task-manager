# Plan: menu button in the rail, right-click on applications

Started 2026-12-03 by Claude Code (Claude Opus 5.5) at the user's request:
remove the menu bar, put a single menu button at the bottom of the rail,
and move Close Application and End Task to a right-click menu on the
Applications table. All open choices in section 5 were decided by the user on 2026-12-03.

## 1. Today

`AboutWindow::createMenus()` (`aboutwindow.cpp:1171`) builds a
`QMenuBar` in the window's layout:

| Menu | Item | Shortcut | Where it goes (proposal) |
| --- | --- | --- | --- |
| File | Preferences (disabled placeholder) | | Menu button, still disabled (or dropped, 5.4) |
| File | Quit | Ctrl+Q | Menu button; shortcut stays on the window |
| Edit | Close Selected Application | | Right-click menu on a row (2) |
| Edit | End Task | | Right-click menu on a row (2) |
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

- `m_apps` gets `Qt::CustomContextMenu` (or a `contextMenuEvent`
  override). Right-click on a row **selects it first**, then opens a
  `QMenu` with **Close Application** and **End Task** (the same
  `QAction`s as today, so enable rules, the End Task confirmation and
  `appcontrol.cpp`'s target re-checks stay exactly as they are).
- **Keyboard:** the Menu key and Shift+F10 open it on the selected row,
  positioned at that row (Qt sends a keyboard `QContextMenuEvent`).
- **Empty area or the System row:** no menu on empty space; the System
  row gets the menu with both items disabled (it can't be ended; decided,
  5.3).
- **LibTaskManager timing:** Close Application needs the on-demand task
  model, which `updateApplicationActions()` loads when a row is
  selected. Its windows arrive asynchronously, so Close Application may
  be disabled for a moment after the right-click and enable while the
  menu is open (same `QAction`, it updates live). Measure how long that
  takes; if it's noticeable, consider loading the model on press.
- **Delete** runs End Task on the selected row, with the same
  confirmation (5.3), only while the table has focus so Delete keeps
  working in other widgets.
- Label: **"Close Application"** (5.3).

## 3. Menu button at the bottom of the rail

- A `QToolButton` with `QToolButton::InstantPopup` and a `QMenu`, added
  under the page list in the rail's column with a stretch above it, so it
  sits at the bottom whether the rail is folded, expanded, or open as the
  overlay. Folded: icon only, name as tooltip and accessible name;
  expanded: icon and name, like the page rows.
- **Look:** a gear "Settings" row (5.1, decided), distinct from the
  rail's top `application-menu` (☰) button.
- **Contents:** Take Screenshot, Show Share of CPU / RAM, separator,
  GitHub Repository, separator, Quit (Preferences dropped, 5.4).
  Page switching stays in the rail (no Applications/CPU items).
- **Keyboard:** F10 opens it (5.2, a window action so it works anywhere
  in the window); Tab reaches it after the page list; Esc closes it.
- **Built on first use:** the `QMenu` is created the first time the
  button is pressed, not at startup (Startup rule), unless the shortcut
  needs it earlier.
- **Rail height:** the button adds one row to the rail's minimum height;
  check it stays below the page's minimum so the window minimum doesn't
  grow.

## 4. Removing the menu bar

- Delete `m_menuBar`, `toggleMenuBar()`, `m_menuShown`, `m_menus` and
  Ctrl+M; keep Ctrl+Q, Ctrl+1, Ctrl+2 on the window.
- The opening height drops by the menu bar's height (about 25 px): the
  table keeps its four rows, the window is shorter. Startup does a bit
  less work (no `QMenuBar`).
- Tests that use the menu bar (`menuActions`, the Ctrl+M parts of
  `navigationRail`) change on purpose, never loosened.

## 5. Open choices (the user's)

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

1. Right-click menu on the table (works alongside the menu bar, so
   nothing is lost on the way).
2. Menu button in the rail, menu bar removed, Ctrl+M gone, opening height
   updated.

Each step: tests, Release and ASan/UBSan, startup and memory numbers,
context-menu open time (including the task model load), screenshots in
light, dark and the user's theme at 100% and 150%, and a look by the
user before the next.

## 7. Cost

Nothing on the sampling or paint paths changes. Measure startup and RSS
(expected slightly lower without the `QMenuBar`), the time from
right-click to a usable menu, and the rail's minimum height.
