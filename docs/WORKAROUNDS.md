# Workarounds and assumptions

What our code in `src/` relies on in other people's software, beyond what they promise.
It's here so that a new Qt, a new kernel or a new Plasma doesn't break something nobody
remembered. It isn't a list of mistakes. Why and how: [plan](plans/PLAN-WORKAROUNDS.md).

- **W, workaround:** special handling to get around something other software does. It can go one day.
- **A, assumption:** ordinary code that is only right as long as other software keeps behaving like this.
- **Unresolved:** looks like one of them, but nothing shows why it's there.
- **Silent:** if it breaks, nobody sees an error. That includes extra work and a disk that wakes up.

"Checked" names only what is recorded. *Source* means somebody read that version of the other
project's code, *live* means it was seen on this computer, *test* means only our own fixtures.
For a version that isn't named, no evidence was found. That's not proof that nobody ever looked.
A source version counts only for the thing named beside it, not for the whole entry.

After an update, do what **Check again** says. Where an entry has only a test, run that. Tests for Qt entries
mostly run the real Qt, so they can notice a change there. Tests for the kernel, systemd, Plasma and other
apps mostly use prepared data: they show our own side and can't see that the other software has changed.
A few ask the real kernel, such as `realSpace`, and notice some changes.

Files are below `src/`. Each part lists workarounds and assumptions separately, the silent ones first.

**Last look at everything:** the survey of 2026-12-24, with Qt 6.12.1, Plasma and KWin 6.8.4, Linux 7.4.0,
systemd 263. That survey read our code. It did **not** check the kernel entries again on 7.4: nearly
all of them rest on 7.3 source.

## Look at these first

They're silent, and the result would be more than a wrong pixel.

| Entry | Software | What could happen |
| --- | --- | --- |
| [A menu's action runs while the row is pinned](#a-menus-action-runs-while-the-row-is-pinned--a-silent) | Qt | Close goes to another app |
| [Cancel must stay the default](#cancel-must-stay-the-default--w-silent) | Plasma and Qt | Pressing Return can end an app or a process and lose unsaved work |
| [Windows without process numbers](#windows-without-process-numbers--a-silent) | labwc | A tick suggests the wrong window or a late event refers to a released parent |
| [Nothing says that the window list is complete](#nothing-says-that-the-window-list-is-complete--w-silent), [our own window](#our-own-window-in-the-list--a-silent) and [which app a window belongs to](#which-app-a-window-belongs-to--a-silent) | Plasma | Close asks an app to end although its window is still open |
| [How LXQt starts apps](#how-lxqt-starts-apps--a-silent) and [the file manager's desktop](#the-file-manager-draws-the-lxqt-desktop--w-silent) | LXQt, KWin and labwc | An app is missing, Close reaches the wrong process or the background disappears |
| [Steam games](#steam-games--a-silent) | Steam and systemd | An unrecognized game can be ended with Steam |
| [Names of app units](#names-of-app-units--a-silent), and [which desktop an app is on](#which-desktop-an-app-is-on--a-silent) | systemd and others | A process is counted, closed or ended with the wrong app |
| [Chromium and Electron processes](#the-first-process-moves-to-a-scope-with-its-pid--a-silent), and [their helpers](#helpers-name-their-kind-first--a-silent) | Chromium | The same |
| [The view selects the next row when an app exits](#the-view-selects-the-next-row-when-an-app-exits--w-silent) | Qt | Close or End Task is aimed at another app |
| [The UTF-8 decoder needs at most 34 characters for 32 bytes](#the-utf-8-decoder-needs-at-most-34-characters-for-32-bytes--a-silent) | Qt | Memory could be overwritten |
| [Free space without touching the disk](#free-space-is-answered-from-memory--a-silent), and [mount numbers](#mount-numbers-are-used-again--w-silent) | Kernel | A sleeping disk wakes up |
| [Which reads keep a graphics card awake](#which-reads-keep-a-graphics-card-awake--w-silent) | Kernel | The card never sleeps, more power used |

## Qt

Checklist for a port to Qt 7. Functions that are gone fail to build and aren't listed.

### Workarounds

#### A column width paints the table twice — W, silent
QTreeView and `QHeaderView::Stretch` answer a new column width with a second paint from a 0 ms timer.
- **Here:** `AboutWindow::fitColumns()` (`app/aboutwindow.cpp`) sizes the Application column itself and blocks the header's signals, only while the window is resized. It relies on the full repaint and on the view computing its scroll ranges afterwards. `DiskPage::Overview::fitColumns()` (`disk/diskpage.cpp`) always blocks them and asks for its own repaint.
- **Checked:** live, measured 2026-12-02 (`docs/PERFORMANCE.md`), Qt version not noted. #2.
- **If it changes:** needless paints are silent. Stale rows or a wrong scroll range are visible.
- **Check again:** repeat the same width changes with the same rows, and with the scrollbar either there or not the whole time. Count the paints of the heading and of the table separately. Right: no extra queued paint that the new column width causes, and the right widths and scroll range at the end. More than one paint per step can be right, a scrollbar brings its own.
- **Can go when:** Qt paints once. **On Disk the block has to stay:** without it our own widths reach `columnDragged()` and count as chosen by the user.

#### New text in a label paints the group box again — W, silent
Same kind of 0 ms timer, after a label shortens or lengthens its text.
- **Here:** `AboutWindow::eventFilter()` fits these labels during their own resize event, before the paint.
- **Checked:** live, 2026-12-02, Qt version not noted.
- **If it changes:** needless paints. **Check again:** resize sideways until a label shortens its text, and count the paints of its group box. Right: fitting the text causes no extra queued one.
- **Can go when:** a label's new text no longer causes a second paint.

#### The view selects the next row when an app exits — W, silent
The table can move the selection to the next row when the selected one disappears.
- **Here:** `AboutWindow::applyResult()` clears the selection if the selected app is gone.
- **Checked:** in the code since `a3700ad` (2026-12-02). No version recorded.
- **If it changes:** if the selection moved at another moment, Close or End Task would be enabled for an app nobody chose. End Task still asks, with the name. Close doesn't.
- **Check again:** select an app, let it exit, nothing may be selected and both buttons are off. Test: `applicationMenuDispatch` checks the selection, with the app's menu open. Not with a closed menu, and not the buttons.
- **Can go when:** Qt never moves a selection by itself.

#### QProcess wakes the app for every line — W, silent
- **Here:** `GpuHelper::start()` (`gpu/gpuhelper.cpp`) gives KDE's helper a pipe of our own and reads it only when a sample is due.
- **Checked:** live, 2026-12-21 (#426), Qt version not noted. Test: `noWakeups`.
- **If it changes:** nothing breaks, the pipe is just no longer needed for this. **It has a second job:** closing it ends a helper that still writes (SIGPIPE), see `GpuHelper::stop()`. **Can go when:** QProcess can be told not to read by itself.

#### Destroying a running QProcess waits — W, silent
- **Here:** `GpuHelper::finishAll()` (`gpu/gpuhelper.cpp`) gives all helpers one shared second to end, then one more after killing them, and otherwise lets go of the process instead of destroying it.
- **Checked:** source, Qt 6.12.1 (`qprocess.cpp`). #421. Test: `quitSeveralHelpers`.
- **If it changes:** nothing breaks. **Can go when:** the destructor no longer waits **and** something else still ends the helpers, with one time limit for all.

#### Labels measure their text every time — W, silent
A wrapped QLabel lays out its text for every `heightForWidth()`, and layouts ask often.
- **Here:** `WrappedLabel` (`preferences/prefwidgets.cpp`) remembers three heights and forgets them on seven events.
- **Checked:** live, 2026-12-21 (`2842bf4`). Test: `preferencesTextHeights`.
- **If it changes:** a new reason for another height that isn't on the event list gives a cut-off text, visible. If Qt remembers heights itself, ours is needless.
- **Can go when:** QLabel remembers its height itself.

#### No palette event when a window becomes active — W, silent
A colour scheme can change while the window is inactive, and nothing is sent when it's active again.
- **Here:** colours that are kept come from the Active group: `seriesColors()` and `LineGraph::updatePens()` (`ui/linegraph_p.h`), `CpuGraph::colors()`, `CpuPage::apply()` (`cpu/cpupage.cpp`), `UsageColors::update()` (`disk/diskpage.cpp`).
- **Checked:** live with Breeze, 2026-12-16 (#344, #60). Test: `activePaletteColors`.
- **If it changes:** nothing. **Can go when:** never needed, the Active group is always right.

#### A finished task can stay in memory — W, silent
Qt may keep the function of a `QtConcurrent` task after its result has arrived.
- **Here:** `Capture` (`app/screenshot.cpp`) moves its end of the pipe into a local variable, because it has to be closed before the result is reported. `AboutWindow::saveScreenshot()` doesn't need it any more, its thread isn't one of Qt's.
- **Checked:** no version recorded. **If it changes:** nothing.
- **Check again:** before removing the move, try it without, on a screenshot that uses the pipe. Right: the pipe's end closes before the result is reported. Keep it until that's certain. With the move in place this shows nothing.
- **Can go when:** Qt frees the function with its result.

#### The end of the program waits for Qt's threads — W, silent
`~QCoreApplication()` waits without a limit for everything that `QtConcurrent` still runs, also for one that is stuck on a drive that doesn't answer.
- **Here:** what can wait for a drive runs through `Detached::start()` or `run()` (`data/detached_p.h`): screenshots, icon files, the desktop's version, Disk, the app list (`AppReader`), processes (`ProcessReader`) and every step of an action (`ActionJobs`). `main()` ends with `_exit()` if one is still busy. Whether a thread has ended is asked with `pthread_tryjoin_np()`, because Qt cleans up after the last code of ours has run (#737).
- **Checked:** live with FUSE, Qt 6.12.1, 2026-12-29 (#711, #716). Tests: `closing`, `closesWhileScreenshotHangs`, `detachedThreads`.
- **If it changes:** nothing. **Can go when:** Qt can leave such a thread behind safely.

#### Qt reads icon files on the window's thread — W, silent
`QIcon` reads a file with a full path when it's made or first drawn, and `QIcon::fromTheme()` does the same if it gets a path.
- **Here:** `IconFiles` (`ui/iconfiles.cpp`) reads, decodes and scales them on a thread of its own, for `ApplicationMemoryModel::loadIcon()` (`app/aboutwindow.cpp`) and `ProcessModel::ensureIcon()` (`processes/procpage.cpp`). Like `QIcon`, it goes by the content of the file and only then by its ending (#739), converts before scaling (#740), chooses among several sizes by area (#744), never enlarges a file itself, and if a file is missing, damaged or too small for a larger scale, it also takes a larger one like `icon@2x.png`, first the one for this scale, then the one with the highest scale up to that of any screen. `QIcon` gets both, or the larger one alone if there is no other, each larger one with its scale, because it takes the size of the icon from the first one (#745). Qt's switch `QT_HIGHDPI_DISABLE_2X_IMAGE_LOADING` counts here too. Of one size in an `.ico` file it takes the one with the most colours (#741). `icoBits()` reads that number from the file, because Qt keeps it in a private note. It relies on `QIcon` finding the scale itself from a picture that is as large as needed, so the picture says nothing about it.
- **Checked:** live, Qt 6.12.1, 2026-12-29: 139 PNG, SVG and ICO files at 100, 150 and 200 % have the same pixels, apart from four comparisons with pictures that aren't square, for which Qt chooses once more when it paints. If the first picture of an `.ico` file is damaged, Qt shows none and we show the next. If `icon@2x.png` has no more pixels than `icon.png`, Qt still takes it and we use `icon.png`. Qt puts `@2x` before `.9.` in a name, we don't. Both accepted by the user (decision 52). The rules are from the source of Qt 6.12.1 (`qicon.cpp`, `qicohandler.cpp`). Tests: `iconPixels`, `iconFormats` and `iconSizes` compare with the real `QIcon`, and `iconForScale`, `iconForScaleDetails`, `iconFiles`, `iconFileScale`, `iconOnDeadDrive`.
- **If it changes:** icons of the wrong size, softer, or missing. **Can go when:** Qt loads them elsewhere. Icons by name are still read by Qt on the window's thread.

#### The menu goes before its action runs — W
Qt hides a menu first and runs the chosen action afterwards.
- **Here:** `AboutWindow::openApplicationMenu()` and `ProcessPage::showMenu()` (`processes/procpage.cpp`) keep the row pinned after `aboutToHide` and clean up later. `SettingsMenu::dismissForPageChange()` forgets its page before hiding.
- **Checked:** source, Qt 6.12.1 (`qmenu.cpp`). Test: `applicationMenuDispatch`.
- **If it changes:** an action before the hide does no harm. After it, see [the assumption](#a-menus-action-runs-while-the-row-is-pinned--a-silent).
- **Can go when:** Qt runs the action first.

#### The desktop can close a menu without a click arriving — W
On Wayland the compositor closes a menu by itself when somebody clicks elsewhere. Qt also closes menus for its own reasons.
- **Here:** `SettingsMenu::eventFilter()` (`app/aboutwindow.cpp`) then closes the rail too. `SettingsMenu::event()` lists the five kinds of events in which Qt closes one itself.
- **Checked:** source, Qt 6.12.1 (`qmenu.cpp`, `qplatformwindow.cpp`), and live in a nested KWin, 2026-12-06 (#92, #126, #127). Test: `settingsMenuPlatformDismissal`.
- **If it changes:** the rail stays open, or closes while moving to a submenu.
- **Can go when:** Qt tells us who closed a menu.

#### A menu opens while the mouse button is still being handled — W
- **Here:** `ApplicationsView::contextMenuEvent()` (`app/aboutwindow.cpp`) and `ProcessView::contextMenuEvent()` open it a moment later.
- **Checked:** no version recorded. **If it changes:** the menu closes at once, or picks its first item.
- **Can go when:** a right click no longer reaches a menu that it opened.

#### Clicking a heading always moves the sort arrow — W
- **Here:** `AboutWindow::headerClicked()` puts it back. It also sizes the columns again, because some styles make room for the arrow only in the sorted column (#43).
- **Checked:** live, 2026-12-02. Tests: `tableSorting`, `tableSortingEdges`. **If it changes:** the arrow is on the wrong column.
- **Can go when:** a click no longer moves it by itself. The new widths stay for the styles.

#### Sizes that Qt remembers too long — W
Hidden pages don't pass on new sizes, children get a font or style change after their parent, and stacked pages keep old minimum sizes.
- **Here:** `Preferences::refreshPageGeometry()`, `queueMetricRefit()` (`preferences/preferences.cpp`), `AboutWindow::updateMetrics()`, `VolumeList::sync()` (`disk/diskpage.cpp`).
- **Checked:** live, 2026-12-03 and 2026-12-19 (#404, #405, #406). Tests: `preferencesHiddenFontChange`, `preferencesOneSize`.
- **If it changes:** a window that is too small or too large after a font change.
- **Can go when:** hidden and stacked pages report new sizes at once.

#### Heights of labels — W
A wrapped label may shrink to one line, and an empty one is as high as a line of text.
- **Here:** `InfoLabel::minimumSizeHint()` and `resizeEvent()` (`cpu/cpupage.cpp`), `IconLabel` (`preferences/prefwidgets.cpp`).
- **Checked:** no version recorded. Test: `cpuPowerErrorFits`. **If it changes:** cut-off error text, or rows that jump.
- **Can go when:** a wrapped label's smallest height is that of its text.

#### A style option gets the font's size but not the font — W
- **Here:** `NavigationRail::updateWidths()` sets the font as well.
- **Checked:** live, 2026-12-03 (#56). **If it changes:** nothing. **Can go when:** `initFrom()` sets the font.

#### Styles recolour the icon of a selected row — W
- **Here:** `RailIconEngine` (`app/aboutwindow.cpp`) draws it like an unselected one.
- **Checked:** no version recorded. Test: `selectedRailIcons`. **If it changes:** icons with too little contrast.
- **Can go when:** never needed to, unless every style leaves the icon alone.

#### Alt+Down closes an open list — W
- **Here:** `IntervalCombo::keyPressEvent()` (`preferences/preferences.cpp`) doesn't pass that key on after opening the list. It also expects Qt's codes from Home to Page Down to be in one row.
- **Checked:** live, 2026-12-19 (#402). Test: `intervalSettings`, with Alt+Down and Alt+Up. **If it changes:** the list closes again at once.
- **Can go when:** it only opens the list. The rest of the function stays, it's our own behaviour.

#### Focus changes after our window is half destroyed — W
- **Here:** `~AboutWindow()` disconnects first, and deletes the GPU, Network and Disk pages before what they show. `~GpuPage()` deletes its graphs itself.
- **Checked:** live crash, 2026-12-03 (#57). **If it changes:** a crash on closing, seen under ASan.
- **Can go when:** never, the order is right anyway.

#### Tooltips — W
Qt has one tooltip for the whole app, gives it to another widget without hiding it, and decides its width itself.
- **Here:** `Hover` (`ui/graphhover_p.h`) remembers who has it. `GpuPage::hover()` finds its window among all windows by the type `Qt::ToolTip`, and `GpuPage::eventFilter()` watches it. `DetailValue::event()` and `tipText()` (`memory/mempage.cpp`) start long tips at the page's left edge and use `<pre>`, so Wayland leaves them their width.
- **Checked:** source, Qt 6.12.1 (`qtooltip.cpp`), probe 2026-12-12. Tests: `linkedHover` for the graph, `labelTooltipFilterInstalled` only for the filter.
- **If it changes:** the line in the GPU graph stays or is missing, tips wrap.
- **Can go when:** Qt says which widget a tooltip belongs to and when that changes.

#### Screen readers don't hear that Details opens — W
- **Here:** `AccessibleDetails` (`preferences/preferences.cpp`). A checkable tool button only says "checked".
- **Checked:** no version recorded. **If it changes:** it could be said twice. **Can go when:** Qt reports it.

#### The screenshot pipe stays open in a sent message — W
- **Here:** `Capture::requestCapture()` (`app/screenshot.cpp`) takes the descriptor back out of the message right after sending. It relies on the message having its own copy by then.
- **Checked:** live, 2026-12-09, KWin 6.8.4. Test: `decoratedScreenshot`. **If it changes:** the screenshot falls back to one without a frame, once that step runs out of time. Asking who owns the service, waiting for the frame and checking the window have limits of their own.
- **Can go when:** Qt closes it as soon as the message is out.

### Assumptions

#### A menu's action runs while the row is pinned — A, silent
Qt calls the chosen action inside the same mouse or key event that closed the menu.
- **Here:** `ApplicationsMenu::event()` (`app/aboutwindow.cpp`) holds the release of the row back until that event is over, even if other events run in between. `ProcessPage::showMenu()` has a different guard: a late action does nothing there.
- **Checked:** source, Qt 6.12.1 (`qmenu.cpp`: `activateAction()` from the mouse and key handlers). Test: `applicationMenuDispatch`, passed 2026-12-24. #565.
- **If it changes:** an action after the release skips the check in `createWindowActions()` and goes to **the app that is selected by then**. Close starts at once, End Task asks with the name.
- **Check again:** the test, also with events running in between, and on a real Wayland and X11 desktop.

#### The UTF-8 decoder needs at most 34 characters for 32 bytes — A, silent
- **Here:** `sanitizeNetworkName()` (`network/netdata.cpp`) decodes a network's name into a buffer of 34, a fixed number. It doesn't ask `requiredSpace()`.
- **Checked:** live, Qt 6.12.1: `requiredSpace(32)` is 33 (2026-12-24).
- **If it changes:** `requiredSpace()` is what Qt promises never to exceed, not what it always writes. If it grew past 34, nothing would promise any more that the buffer is enough. The name comes from outside, so this one counts. **There's a second limit:** the loop after it copies into a name of 32 without a check of its own.
- **Check again:** `requiredSpace(32)` must be at most 34. Test: `wifiSignalAndNames` has 32 invalid bytes that become 32 characters, run it with ASan. Codex tried 8,192 inputs on 6.12.1: 33 needed at most, 32 written at most.

#### We compute what Qt computes — A
Places where our code repeats Qt's own rules, because Qt has no function for it.
- **Here:** `CoreText` (`cpu/cpupage.cpp`): where `drawText()` puts a centred text. `labelTextArea()` (`ui/labeltips_p.h`): which side a label's text is on (`QLabelPrivate::textDirection`, #347). `RailSettingsButton::presentationSize()`: the size of a tool button. `ProcessPage::updateColumnMetrics()`: bold headings while a row is selected, and the margins of a cell. `DiskPage::reserveRows()`: an empty row gets no spacing.
- **Checked:** text direction by a probe on Qt 6.12.1, 2026-12-17. The others: no version recorded. Tests: `tooltipsOnlyOverText`, `headingsInNarrowWindow`.
- **If it changes:** text one pixel off, tips in the wrong place, headings cut off.

#### Names that Qt keeps for itself — A
- **Here:** `Qt::WA_WState_InPaintEvent` in `Preferences::setClockState()`, `QEvent::ScreenChangeInternal` in `WrappedLabel::event()`, `Qt::WA_SetPalette` in `GpuPage::display()`.
- **Checked:** in the headers of Qt 6.12.1. **If it changes:** it no longer builds, or a resize happens during a paint.

#### Styles draw a progress bar without a progress bar — A
- **Here:** `ShareDelegate::paint()` (`app/aboutwindow.cpp`) asks the style for one inside a table.
- **Checked:** no version recorded. **If it changes:** the Share column looks wrong in that style.

#### A changed row moves, whichever column changed — A, silent
`QSortFilterProxyModel` places new and changed rows in a list that it takes to be sorted. In our trace it also did that when only another column had reported a change.
- **Here:** `ProcessModel::apply()` (`processes/procpage.cpp`) reports the sort column first, then the others, and adds rows last.
- **Checked:** live trace with Qt 6.12.1, 2026-12-28, not in the source. #685. Tests: `orderMatchesFullSort`, `orderAfterMixedSamples`.
- **If it changes:** rows on the Processes page are out of order until the next full sort. The values stay right.

### Unresolved

#### Column widths on the Processes page — unresolved
- **Here:** `ProcessPage::fitColumns()` blocks the header's signals during a resize. No comment, no recorded reason, there since the page was made (`c67e406`, 2026-12-08).
- **Known:** probably the [double paint](#a-column-width-paints-the-table-twice--w-silent). QTableView's private header in Qt 6.12.1 has the same `columnResizeTimer`.
- **To settle it:** compare paints, column positions and the scroll range with and without the block.

## Plasma, KWin and Wayland

### Workarounds

#### Cancel must stay the default — W, silent
KDE's native message helper can show a second box. Qt's native dialog options do not pass the default button to that box, so requesting Cancel on the first one still leaves End Task focused on screen.
- **Here** — `AboutWindow::windowListLost()`, `confirmEndTask()` and `ProcessPage::confirmAction()` (`processes/procpage.cpp`) set `QMessageBox::Option::DontUseNativeDialog` so Qt shows the widget with the default we chose. They still open asynchronously. Every new question with a button that ends something needs it too.
- **Checked** — On Plasma 6.8.4 with Qt 6.12.1 in nested KWin, two Returns forced a disposable app to quit before this change (#624). With the option set, Return cancels either dialog. See `closeListButtons:return` and `closeListButtons:return-confirm`. On the Processes page Delete and Return ended the selected process (#625), see `processMenuAndConfirm`.
- **Check again** — Use a disposable child and private nested KWin with `QT_QPA_PLATFORMTHEME=kde`. Check the focused button of the visible `QApplication::activeWindow()`. A child search on the main window can find the unused wrapper. Send Return to the focused button on each dialog and check the child survives.
- **Can go when** — All three dialogs reliably preserve Cancel through the native helper on supported desktops.

#### Nothing says that the window list is complete — W, silent
Plasma's window list fills up after it's created, and no signal tells when it's done.
- **Here:** `AboutWindow::createCloseWindowModel()` and `closeWindowsChanged()` wait 100 ms from creation, a change in the number of windows or the first sight of [our window](#our-own-window-in-the-list--a-silent), whichever came last. The limit is one second from creation (`CloseQuietMs`, `CloseSettleCapMs`). If our window is still missing after the quiet period, wait for the rest of that second. Only the first sight restarts the quiet period for a late PID, even if a sample spots it.
- **Checked:** live, 2026-12-08: ten runs, done after at most 2.3 ms. Plasma version not noted. Tests include `closeSettleCap`, `closeLateList` and `closeMissingList`.
- **If it changes:** Close waits two more seconds after this, and a new window that matches the app stops it. An open window is missed if it's still not in the list by then, or [matches neither by process nor by name](#which-app-a-window-belongs-to--a-silent). Close may then ask its processes to end (SIGTERM), and the app may not get to ask about unsaved work.
- **Check again:** time the list on a loaded desktop with many windows. **Can go when:** the library reports the end.

#### The file manager draws the LXQt desktop — W, silent
PCManFM-Qt shares one process between its windows and the background. It can take over the desktop after starting. The command line cannot tell us whether it is safe to end just the file manager. There is no separate process to signal.
- **Here** — `SystemPaths::drawsDesktop()` and `AboutWindow::advanceClose()` use the LXQt desktop and the `pcmanfm-qt` row ID. Close asks verified windows and never signals the row. With a usable list, after checking unverified windows, it explains an empty list only if it asked no window. With no list it offers End Task. End Task is still a separate force action.
- **Checked** — [Isolated LXQt trial and decision](plans/PLAN-LXQT-APPS.md#45-close-must-not-take-the-desktop-along), 2026-12-25. KWin listed file windows only. SIGTERM lost the background, SIGKILL led to a restart. Tests include `closeDesktopFiles` and the message in isolated LXQt. The real login trial is pending.
- **If it changes** — A different row ID or desktop name could let Close end the desktop. A background listed as a window could get a close request. Repeated crashes can exhaust the session's restart allowance.
- **Check again** — On LXQt with KWin close the row with file windows and again without. The background should stay both times. On labwc check the picker with a file window, the empty-list explanation without one and that neither offers Ask to Quit. On Plasma the same app follows ordinary Close.
- **Can go when** — LXQt uses a separate process for its desktop or guarantees that closing the file manager leaves the desktop running.

#### An old window size arrives late — W
- **Here:** `AboutWindow::updateLayout()` widens the window again if it's narrower than its minimum, on every platform.
- **Checked:** live, 2026-12-03, two of three tries with Breeze (#58). **If it changes:** needless is cheap. If it no longer helps, contents are cut off.
- **Can go when:** no desktop does it any more. That can't be shown for all.

#### The size of the window frame is unknown — W
- **Here:** `Preferences::fitDetails()` assumes at least 50 pixels when `frameGeometry()` has no frame.
- **Checked:** live, 2026-12-19 (#398). **If it changes:** Preferences is a little too high for a small screen.
- **Can go when:** Qt knows the frame on Wayland.

#### A window counts as visible before it is — W
The first show comes before the window is on screen, and after a restore the old state can linger.
- **Here:** `AboutWindow::event()` waits for the first expose, and for Processes one more round. `visibleForSampling()` relies on `isExposed()`.
- **Checked:** no version recorded. Tests: `startupAndResumeSeedFirstTick`, `intervalPauseAndVisibility`.
- **If it changes:** silent in part: readings while nobody can see the window.
- **Can go when:** a shown window is reported as exposed only once it is.

### Assumptions

#### Our own window in the list — A, silent
On a working list, our visible or minimized window should have the PID that `getpid()` gives us. Losing the list should remove that row too. Seeing it alone cannot prove that every other window has arrived.
- **Here** in `app/aboutwindow.cpp`, `AboutWindow::ownWindowListed()` checks the list during settling, on every subsequent change, before asking windows and at both deadlines. `windowListLost()` stops requests using that list, releases it even if another request is preparing and tells the user. A signal already sent cannot be recalled.
- **Checked** on Plasma 6.8.4, 2026-12-25. The [probe](plans/PLAN-CLOSE-WINDOW-LIST.md#2-how-to-tell-no-windows-from-cant-see-windows) saw a minimized window and lost a hidden one. During a nested KWin restart the real plugin reset all three rows together, including ours. They returned about 263 ms later. Hiding the protocol from a test copy produced the message and left its child running.
- **If it changes**, missing our own PID (for instance in a different PID namespace) stops Close even on a working desktop. A stale own row while other rows disappear would silently let Close mistake a windowed app for a tray app.
- **Check again** after KWin or LibTaskManager changes. In a nested session only, watch the real plugin through a compositor restart with several test windows. Check the order of removals and resets. Run `closeListLost`, `closeFreshList`, `closeTeardown` and `closeCancellation` for our side.

#### Which app a window belongs to — A, silent
The KWin list on Plasma and LXQt gives each window a process and an app name. For the [LXQt file manager](#the-file-manager-draws-the-lxqt-desktop--w-silent) and [Steam game rows](#steam-games--a-silent), Close stops after the window checks. `checkSteamWindow()` freezes the pending handles, PIDs and names, checks membership and process identity again on the worker before each request and cancels on changed evidence. The Steam client requires its own window ID (ignoring case and a .desktop suffix). An unfamiliar name can therefore leave Steam open. A game can have a native window name, but a Steam client name or a different numeric game vetoes it. Close trusts that at least one of them is there in time and means what it does today.
- **Here:** `processes/windowtasks.cpp` (`AppPid`, `AppId`, `IsClosable`), `AboutWindow::applicationWindows()`, `unverifiedWindows()`, `closeWindowsChanged()`, `startClosingWindows()`, `advanceClose()` (`app/aboutwindow.cpp`).
- **One match is enough** to count a window as the app's: a process that Close checked, one it couldn't check, one that's in the row now, or the app's name in upper or lower case, even if the process is 0. While such a window is open, nothing gets a signal. A new one during the last two seconds stops Close.
- **Checked:** live with Plasma 6.8, 2026-12-08. Tests: `closeWindowOfNewProcess`, also with a name that comes late.
- **If it changes:** only a window that misses **all** of these until the last look isn't seen, even if the list itself came at once. Close then asks the processes to end although it's open. The quiet period restarts for a row count change or the first sight of our own PID. A late PID or app name on another existing row triggers a new check without extending the wait.
- **Check again:** `closeSequence`, `closeUnverifiedWindow` and `closeWindowOfNewProcess` for prepared cases. On the desktop, Wayland and X11, log process, name and row of each window until the last look.
  - Right: a window that matches and is still open means no signal, and a new one that matches during the last two seconds stops Close, even if it's gone again at once.
  - Right: a window that matches nothing leaves Close alone. If a window of another app does match, look into it.
  - Only a window that can be closed, of a process that was checked and still runs, may be asked to close.

#### KDE's helpers for Intel graphics — A, silent
`ksystemstats_intel_helper` and `ksystemstats_xe_helper` are private programs of KDE's system monitor.
- **Here:** `findGpuHelper()` (where they are), `HelperStream::line()` (their output), `LineLimit` (one line a second) in `gpu/gpuhelper.cpp`.
- **Checked:** source, ksystemstats commit `a22dd385`. Live, 6.8.4, on i915, and the xe helper on 2026-12-24: it ran for over a minute, its output was accepted, and its usage during a film, about 26 % (user), fits the kernel's render counter. Its video figure wasn't noted. Tests: `gpuHelperBadOutput`, and `lines`, `failure`, `silence` in `tests/gpuhelper-test.cpp`.
- **If it changes:** three bad lines in a row, a line that is too long, or silence make us fall back to App usage, and the page says so. One missing or bad line doesn't. Silence is only noticed when a sample is taken: if the last line is more than 4.2 seconds old by then, the helper gets one more second. So a longer gap can also pass without falling back. A changed **meaning** of a number would be silent.
- **The two aren't alike:** the i915 one gives a time and growing totals, the xe one a percentage for each line, without compute.
- **Check again:** idle and with a film, compare Render and Video **separately** with another tool: the same card, the same time, the same engines, and allow for rounding. Leave compute out of Render on xe. One figure for everything can rightly differ. For late and bad lines run `silence` and `failure`.

#### Windows without process numbers — A, silent

- **Here** — `processes/windowtasks.cpp` uses the registry on the Qt display. The KWin protocol takes precedence, even when unusable. Otherwise the plugin needs version 3 of [wlr foreign toplevel management](../src/processes/PROTOCOL.md) for parent handles. Wait for complete window details and Platinum's own name. Keep the handles through the manager's final event even when the picker is already gone.
- **Risk** — labwc cannot prove which process owns a window or show every hidden one. Another app can claim any name. `MemoryCollector::windowNames()` and `ForeignClose::match()` compare visible desktop IDs, short names, StartupWMClass, program names before and after links, and parents. The picker uses the program word and StartupWMClass saved at entry refresh. Entries share a group only if their program identifies each one. A web app stays separate from its browser, and an alias shared across groups stays unticked. A mistake can offer the wrong tick, hide a window or leave a name unknown.
- **Limit** — `AboutWindow::askSelected()` only asks handles the user confirmed, dialogs first. A surviving shown window, a new possible document or a lost list prevents the follow-up. None of These is explicit. The LXQt desktop and Steam games omit it and never offer Ask to Quit. A numeric `steam_app_N` belongs only in that game's picker. Exact Steam game shortcuts contribute no program alias. Their IDs and window classes still count. A native game's unidentified window can still be selected by hand. Cancel stops. Only a separate warning with Cancel focused offers Ask to Quit for the original checked targets. An unverifiable process may require the separate End Task action.
- **Checked** in isolated labwc with a private home and bus on 2026-12-26. Repeat `windowNameCache`, `foreignNames`, `endDuringClosePreparation`, `foreignClose`, `foreignActions` and rapid open and cancel with a real parent and child. Check a tray app beside an unknown window, an editor that asks to save and both lists advertised. Verify the two tables in [the plan](plans/PLAN-LXQT-GAPS.md#43-the-rule-the-user-picks-the-windows).

#### LibTaskManager — A
Its headers are public, but its interface isn't promised, and `CMakeLists.txt` asks for no version.
- **Here:** `processes/windowtasks.cpp`, in a plugin of its own, so only Close needs it.
- **Checked:** builds and runs with Plasma 6.8. **If it changes:** the plugin doesn't load after an update until it's built again. Close logs the loader error, shows the reason it stopped and offers End Task with its own confirmation for a single app. A loaded plugin without a usable list also stops Close. The button is omitted if End Task is busy.
- **Check again** with `closePluginRetry` and a real Close on a test child after a Plasma update. What the values mean is in [the KWin entry](#which-app-a-window-belongs-to--a-silent).

#### KWin's screenshot service — A
- **Here:** `imageInfo()`, `verifyWindow()`, `Capture::requestCapture()` (`app/screenshot.cpp`): names and exact types of the fields of `org.kde.KWin.ScreenShot2` and `getWindowInfo`, and the permission line in our `.desktop` file, which only Plasma 6.7 and older look at. Both questions go to the same owner of the service on D-Bus.
- **Checked:** source, KWin 6.8.4, 2026-12-09. Test: `decoratedScreenshot`. **If it changes:** a screenshot without the window frame. Never another window, all fields and the owner must match.

#### The repaint has arrived — A
- **Here:** `Capture::waitForFrame()`. On Wayland it relies on `repaint()` sending its picture before our own marker, and waits 250 ms at most. **Everywhere else it just waits 32 ms**, which is a guess.
- **Checked:** Wayland, 2026-12-09, by taking apart the installed Qt library, version not noted (#165). X11: nothing recorded.
- **If it changes:** old contents or the menu in the picture.

#### Plasma's version — A
- **Here:** `plasmaVersion()` (`data/systemdata.cpp`), only in a Plasma session: a key in the session's `.desktop` file, else the words of `plasmashell --version`, which is looked for in `PATH`. `desktopVersion()` runs on a detached thread.
- **Checked:** no version recorded. Tests: `distro`, `desktopVersionOnDeadDrive`. **If it changes:** the header says KDE Plasma without a version.

#### LXQt's version — A
The version of LXQt is that of its library `liblxqt`, and the library's file has it in its name.
- **Here:** `lxqtVersion()` (`data/systemdata.cpp`): where the link `liblxqt.so.2` leads, in six folders. The library has to exist, since a link can be left behind (#627). `desktopName()` looks for `LXQt` in `XDG_CURRENT_DESKTOP`, on KWin it's `LXQt:kwin_wayland`.
- **Checked:** source of `liblxqt` and `lxqt-wayland-session`, 2026-12-25, and the file lists of Arch, Debian and Fedora. Live on LXQt 2.5.1 with labwc and KWin, 2026-12-25. Test: `desktopOfSession`.
- **If it changes:** the header says LXQt without a version. That also happens with LXQt 3, whose library will be `liblxqt.so.3`, or when a distro keeps it in another folder.
- **Not used:** `lxqt-session --version`. It asks D-Bus for the name of the session manager before it prints anything.

## systemd, udev, polkit and udisks

### Assumptions

#### How LXQt starts apps — A, silent
LXQt starts many apps in the login scope, even with an active `app.slice`. The Wayland socket's owner must be in that scope or a subgroup for Platinum to include it.
- **Here** — `currentGraphicalDisplays()`, `unixSocketPeer()`, `MemoryCollector::resolveSession()` and `readAppInventory()` use the socket peer's UID and unified cgroup once on the worker. The user's systemd manager must exist. Neither our process nor the manager's environment identifies this login. `scopedControlPids()` checks an outside parent in its own enclosing unit, including its owner, before trusting it for a session child.
- **Checked** — [Saved sessions](plans/PLAN-LXQT-APPS.md#41-the-login-session-is-one-more-unit), 2026-12-25. labwc and the KWin wrapper were in the LXQt scope. Plasma's wrapper was in the user manager. Tests include `displayScope`, `sessionInventory` and `sessionTargets`. Concurrent logins were fixtures only.
- **If it changes** — A socket provided by the manager or a different wrapper can hide apps. An unreadable or foreign peer leaves out the scope. Scripts and shared runtimes can still lack an identifiable launcher.
- **Check again** — Compare the socket owner's `/proc/PID/cgroup` to a menu app and to Konsole's shell. Both pages should agree and an unrelated login must stay out. Check another login by fixture.

#### Steam games — A, silent

- **Here** — In the display login scope, `MemoryCollector::steamClient()` uses the kernel path ending in `/steamrt64/steam` or `/ubuntu12_32/steam`, in our own mount namespace, with a visible identifying `steam` entry and no rival launcher. This works on an overlay. A matching suffix elsewhere can give a false row.
- **Ownership** — `unitApp()` treats `app-steam-appN-PID.scope` below `app.slice` as the whole game, including containers. Both fields must be decimal. Only that unit gives `steam/N`. In `resolveAppAttribution()` the same two runtime directories ending in `/reaper` instead of `/steam` identify a tree to subtract from Steam across namespaces, including deleted programs. Use process ticks when the unit total would include it. `scopedControlPids()` checks fresh membership before actions, including each Steam signal. Walk through outside parents. Reject missing or cyclic links, including omitted members of monitored units. Cache ancestry per inventory only. The verified display peer can end the walk. The user manager can hide its executable. At that boundary require access denial, the user's exact init.scope, UID, comm systemd and parent 1. Incomplete ancestry can leave a helper behind.
- **LXQt with KWin** — The Wayland socket can belong to the wrapper while its child starts the session. With executable access denied, only pass through a process named `kwin_wayland` whose direct parent is that socket peer and runs `/usr/bin/kwin_wayland_wrapper`. Require both in the same verified login scope, owned by the session user. This can restore Steam below the compositor. Neither the hidden child nor the wrapper becomes a Steam target. Other wrapper paths or changed process names can still hide Steam.
- **Packaged clients** — For existing rows `steamClientId()` applies the same restrictions and warnings to steam, com.valvesoftware.Steam and steam_steam, ignoring case. This grants no launcher evidence. Other IDs may lack protection. A shared container can still exit with the client.
- **Labels** — `displayEntry()` uses a visible `steam steam://rungameid/N` shortcut, then the folder in the last absolute `steamapps/common` path from the unit's verified reaper, then the number. Cache misses too. Rebuild labels on desktop index changes. Without complete inotify coverage, check file stamps while game labels are cached, even if the Processes page would reuse its rows. A runtime folder can give the wrong label. No manifest reads. Neither labels nor window names can authorize signals.
- **If it changes** — With neither a game unit nor a recognizable reaper left above it, a game may count as Steam. A game can stop working without Steam or exit with a shared Flatpak container even if Platinum leaves it alone. Game Close only asks windows to close because saving can continue after the window goes away.
- **Checked** — [User observations](plans/PLAN-LXQT-STARTS.md#31-a-game-survives-steam), 2026-12-27, one Proton game. New code checked with private replays, isolated labwc stand-ins and fixtures only. The isolated labwc launcher was adopted by the user manager on 2026-12-27. A different scope with the same process name failed the fixture. Three saved KWin sessions with injected Steam and game processes passed on 2026-12-27. Repeat `steamShortcutWithoutWatches`, `steamBoundaries`, `steamWindowBatch`, `steamStarts`, `steamPartialTree`, `steamCpu`, `steamGame`, `steamNames`, `steamWindowConflict`, `gameClose` and `steamQuestions`. After Steam updates compare both pages with the actual units, process tree and window names on Plasma and LXQt. Check the warning and the picked windows before confirming anything.

#### Names of app units — A, silent
systemd documents how desktops *should* name units. The rest is habit. Without the user manager there is only the system row. In `collectUnit()` the first non-slice below `app.slice` includes its subgroups. A PID in two units is excluded for that inventory, including a move to or from the [login scope](#how-lxqt-starts-apps--a-silent). See `duplicateUnits` and `sessionTargets`.
- **Here:** `appId()`, `unitApp()`, `excludedUnit()`, `readAppInventory()` (`data/systemdata.cpp`): `app.slice` in `user@UID.service`, prefixes of launchers, `app-dbus`, `app-flatpak-`, `snap.`, `@autostart`, a tab's `vte-spawn-` and `tmux-spawn-` scope, GNOME Terminal's slice.
- **Checked:** live with Plasma up to 2026-12-24 on Linux 7.4.0. GNOME Terminal, other VTE terminals and tmux from their source, versions not noted (#559). Snap, Flatpak and other desktops: prepared data only. Tests: `systemdApps`, `terminalTabs`, `launcherPrefixes`, `sandboxedScopes`.
- **If it changes:** processes in the wrong row, and Close and End Task use the same answer.
- **Check again:** start an app from the menu, from a terminal and at login. Each time compare `/proc/PID/cgroup` and `systemd-cgls --user-unit app.slice` with the row that has the PID.

#### Which desktop an app is on — A, silent
- **Here:** `currentGraphicalDisplays()`, `Target::matchesSession()`, `prepareEndTask()`, `signalTargets()` (`processes/appcontrol.cpp`): `WAYLAND_DISPLAY` and `DISPLAY` in the app's environment. An app that names none is only touched if this is the user's only graphical session. When needed, `graphicalSessionCount()` asks `systemLoginSessions()` (`processes/loginsessions.cpp`) for all sessions, including closing ones. Only `wayland` and `x11` count. A failed lookup, another owner, an unknown type or a changed list blocks that target. The count is reused when the signal is sent.
- **Checked:** live, 2026-12-09, one session. On 2026-12-25, one graphical session on systemd 263. Tests include `endTaskSessions`, `endTaskLogindState` and `systemLoginSessions`. The separate `login-sessions-test` checks the count with a closing graphical session.
- **If it changes:** a display named in another way isn't seen, and the app counts as one that names none. With two sessions it can't be ended. A second graphical session that starts after preparation won't be seen by this action.
- **Check again:** two graphical sessions of one user, an app without a display in each. Right: neither is ended, and it says so.

#### The DIMM list — A, silent
udev reads it from the firmware (`MEMORY_DEVICE_…`). Nothing promises the names, or that `PRESENT` only comes for empty slots.
- **Here:** `parseMemoryModules()`, `readUdevMemory()` (`memory/memdata.cpp`).
- **Checked:** source, systemd 262.2, and live, 2026-12-05 (#111). **Not checked on 263**, which is installed now. Tests: `modules`, `placeholders`.
- **If it changes:** speed, slots or installed memory missing or wrong.

#### Parts of the desktop — A
- **Here:** `desktopCritical()` checks `session-ID.scope` against the session owner and graphical type from libsystemd. It also checks `session.slice`, `init.scope`, `plasma-*` services in `background.slice`, `dbus.service` and `dbus-broker.service`. For graphical login scopes it always checks display owners and `windowingProcess()`, even with a session slice. `ordinarySessionApp()` builds a fresh inventory for this check alone. Uncertain ownership, a compositor, or the LXQt file manager keeps the warning. Outside these scopes the existing socket check still works without a session slice.
- **Checked:** live with Plasma, 2026-12-09, and the login session's scope on 2026-12-25 with systemd 263. Tests include `criticalCategories` and `graphicalSessionWarning`. Check again with KCalc and the panel on LXQt, cancelling both actions. Only the panel should have the desktop warning.
- **If it changes:** the stronger warning before ending a part of the desktop is missing. The ordinary one still comes for End Process.

#### udev's database — A
- **Here:** `lookupUdevGpus()` reads `/run/udev/data/+pci:…` directly, which is private.
- **Checked:** live, 2026-12-02. **If it changes:** names come from `pci.ids`, nearly the same.

#### pkexec — A
- **Here:** `checkInstalledHelper()` (`preferences/privlauncher.cpp`) wants `/usr/bin/pkexec` with mode 4755. `parseOutcome()` (`helper/privprotocol.cpp`) reads 126 and 127 as "dismissed" and "not allowed".
- **Checked:** 126 and 127: source, polkit 126. How it starts a program: source, polkit 128. Mode live, 2026-12-24. Test: `preferencesHelperCheck`.
- **If it changes:** another mode or place: the two switches are greyed out with a reason. Other exit codes: "dismissed" or "not allowed" is no longer said, and the result counts as uncertain.

#### Where removable disks are mounted — A
- **Here:** `diskMountName()` (`disk/diskmounts.cpp`): `/run/media/USER/` and `/media/`, and what an identifier looks like as a name (udisks).
- **Checked:** test only, `mountNames`. **If it changes:** a user name or a long identifier shows in the page.

## Chromium, Electron and other apps

### Assumptions

#### The first process moves to a scope with its PID — A, silent
Chromium and Electron move their main process out of the unit it was started in. Its helpers stay behind. Only app units may identify a PID this way. A session number can match an unrelated PID (`sessionNumber`).
- **Here:** `scopeProcess()`, `scopeNamedAfter()`, `resolveAppAttribution()`, `scopedControlPids()` (`data/systemdata.cpp`).
- **Checked:** live with ChatGPT, Bitwarden and others, 2026-12-07 to 2026-12-24 (#534 to #558). **Versions of Chromium and Electron were never noted.** Tests: `movedMainProcess`, `movedWithoutLaunchers`, `unitMadeForChild`.
- **If it changes:** the main process is missing from its row, or is ended with another app.
- **Check again:** start a Chromium and an Electron app and note their versions. Look at the row's processes, and separately at the ones Close and End Task would take. Right: where it's clear whose a process is, it's in its own app's row. A process that hides can be in the row of the app that started it, although it belongs to another. Close and End Task must leave that one out, and may leave out others they can't be sure of. **So the second list may be shorter, that's intended.**

#### An Electron app can call itself Chromium — A, silent
- **Here:** `genericChromiumScope()` gives `app-org.chromium.Chromium-NUMBER.scope`, and only that form, no app of its own.
- **Checked:** live with ChatGPT, 2026-12-07 (#135). Test: `chatGptScope`. **If it changes:** such an app is counted as Chromium.

#### Helpers name their kind first — A, silent
- **Here:** `chromiumHelperCommand()`: `--type=` with zygote, utility, gpu-process or renderer as the first option. `commandNamesOtherApp()`: helpers start as `/proc/self/exe`.
- **Checked:** live, 2026-12-23. Tests: `helperBeforeExec`, `joinedCommandOfOtherApp`. **If it changes:** more than a name. These answers also decide which processes belong to a row and may be ended.
- **Check again:** as above, once with an app that hides (Bitwarden).

#### A command line can be one string — A, silent
Programs rewrite theirs with spaces instead of zeros (for example newer Electron versions on the main process, #666).
- **Here:** `commandStart()` (`data/systemdata.cpp`), `CommandApps::owner()` (`data/commandapps.cpp`), `readName()` (`processes/procdata.cpp`).
- **Checked:** test only, `joinedCommandOfOtherApp`, `commandRules`, `names`. **If it changes:** a wrong name, or a process that is left alone. The `commandRecheck` test covers a bundle whose path starts with another registered file name followed by a space. Splitting there could authorize the wrong app (#667).

#### What tells one program from another — A, silent
- **Here:** `sameProgram` in `resolveAppAttribution()` (`data/systemdata.cpp`): the same path in the same mount namespace is the same program. If the process that started it hides, their two short names are compared. `MemoryCollector::commandNamesOtherApp()` looks for signs that a hiding process belongs to **another** launcher. A match there gives it no app by itself.
- The kernel keeps 15 **bytes** of a short name, so fewer than 15 letters if some aren't plain ASCII.
- **Checked:** live with KeePassXC and Bitwarden, 7.4.0. Tests: `helperOfOtherApp`, `sharedExecutableAttribution`, `movedMainProcess`.
- **If it changes:** a process of a hiding app is taken for one of its helpers, or a real helper is left out. Close and End Task follow that.
- **Check again:** two program files with the same first 15 bytes, look at `/proc/PID/comm` to be sure. A hiding starter and its Chromium helper in different units, as in `movedMainProcess`. Look at the row's processes and at the ones that would be ended separately, and compare both with what you know. Right: nothing of the other app is ever ended. **Close may leave out some of the row, that's intended and must not be "fixed".**

#### Commands in a display login scope — A, silent

- **Here** — In the display owner's login scope and a neighboring Chromium scope, a process can hide its program or share a runtime. The user accepts a matching command as evidence for the row and for actions. `CommandApps::owner()` in `data/commandapps.cpp` checks a bounded command against visible entries. A hidden program also needs a matching kernel name. Only a matching interpreter script or Electron's own file identifies a runtime. For a visible `electron` process that rewrote its command into one space-separated string (possibly zero-padded), `owner()` requires the exact kernel program path, one space and a single absolute bundle path with no spaces. Joined commands with options or extra arguments lose this match (#666, #667). `commandNamesOtherApp()` can still refuse.
- **Risk** — A process can give a false command for itself and its descendants. Rewriting arguments can leave a stale row. `scopedControlPids()` walks the ancestry again for actions. `prepareEndTask()` keeps command fingerprints and `recheckWindowPids()` repeats the check for KWin before asking windows. Normally the group check precedes individual signals so a parent can exit first. [Steam](#steam-games--a-silent) repeats the membership check for each signal.
- **Shell scripts** — `shellStarts` checks the display login scope alone. Require a readable shell program in the same mount namespace with a matching root device and inode (`/proc/PID/root` compared with `/`), a non-login command with an absolute script immediately after the program, one identifying entry and a complete script up to 16 KiB with a supported shell interpreter line, direct or via env, without options. A hidden command cannot use a recognized shell script as a direct program even when its first argument and kernel name agree. Missing root evidence or a chroot can lose a row. A detached Wine helper can serve several apps and stays outside the row.
- **Files** — Keep the existing script and link reads for named units ([#653](audits/INDEX.md#finding-653)). They can wait for a remote file, on the thread of `AppReader`, which notices it ([#654](audits/INDEX.md#finding-654)). An error of the drive leaves the whole check without a result ([#714](audits/INDEX.md#finding-714)). Only new lookups check the mount table before following each link. Unknown, overlay, network, FUSE and automount paths give no new positive proof. An unreadable file keeps its stamp so it can recover on a permission change. A former rival still blocks a match while its program word is unchanged. Changing that word retires the old claim. A blocked or uncertain earlier PATH candidate stops the search. File stamps cover possible rivals even when the old file was empty, oversized or a binary. A script can replace it in place. Above 16 KiB only a complete interpreter line within the first 256 bytes can identify a Python script. The Electron rule requires a complete wrapper of at most 16 KiB with a final literal exec. Other shell syntax can leave an app unlisted.
- **Checked** on 2026-12-26 with synthetic processes, private session replay and an isolated KWin child. Added [action and picker checks](audits/2026/12/27.md#2026-12-27-codex-gpt-6--lxqt-audit-fixes) on 2026-12-27. Repeat `largeScript`, `unreadableScript`, `changedLauncher`, `commandRecheck`, `hiddenPath`, `scriptInterpreter`, `scriptOnOverlay`, `commandMountGuard`, `scriptChanges`, `scriptInPath`, `commandCloseRecheck` and `commandBeforeSignal` after changes to launchers, kernel process access or packaging. Try KeePassXC, Bitwarden and Lutris on both LXQt sessions after updates.

#### Changes to launchers are noticed — A, silent
- **Here:** `desktopFilesChanged()`, `ensureProcessIndex()` (`data/systemdata.cpp`): the times of the folders, where links lead, and inotify for files that are edited in place. `ProgramWatch` (`data/programwatch.cpp`) does the same for what they start: scripts, links, places of `PATH` and login shells (#651). It relies on inotify naming the changed file in a watched folder, and looks itself where a folder can't be watched. Only the pages rely on this: `readEntriesForAction()` reads everything again before an action (#699). `search()` finds programs itself, by the rules of `QStandardPaths::findExecutable()`, because that hides errors (#698, #714).
- **Checked:** no version recorded. Tests: `launcherMetadataChanges` (edited in place), `desktopLinkTargets` (links), `terminalScope` (a second launcher comes and goes), `entryChangesDuringAction` (two change), `changedStart`, `changedShells`, `changedShellsInLogin`, `actionsReadAgain` and `programWatch`, live with inotify on tmpfs, Linux 7.4, 2026-12-28. **Not tested:** only the rival is edited, and filesystems that report nothing.
- **If it changes:** a process keeps the app that an old launcher gave it.
- **Check again:** take an app without a unit of its own, so that its program decides the row. Edit only the `Exec` line of another launcher to the same program, in place, then change it back. Right: the row is no longer certain, and then it is again. Where a unit already names the app, nothing changing is right too. Also on a home folder over the network, where inotify may say nothing.

#### Errors of a drive and missing files — A, silent
- **Here:** `Evidence` (`data/evidence.cpp`), used by `ProgramWatch`, `CommandApps` and `MemoryCollector`. `ENOENT`, `ENOTDIR`, `ELOOP`, `ENAMETOOLONG`, `EACCES` and `EPERM` mean that a file isn't there for us. An interrupted call is repeated. Every other error means that it isn't known, and then there is no app information (#714, #717). Three calls can also fail because they can't be done at all, which says nothing about the file: inotify without room for another watch (`ENOSPC`, `ENOMEM`), `openat2()` for another mount or on an older kernel (`EXDEV`, `EINVAL`, `ENOSYS`, `E2BIG`, `EAGAIN`) and `faccessat()` on an older kernel (`EINVAL`, `ENOSYS`). Then it goes on without them (#777). Files are looked at with `O_PATH` first, so that nothing but a regular one is opened for reading (#725).
- KConfig reads files itself and hides errors. So it never gets a menu entry's own file. `EntryParser` (`data/evidence.cpp`) writes the text that `Evidence` has read to a temporary file in `XDG_RUNTIME_DIR`, or without room there in the folder for temporary files (#730), and lets `KDesktopFile` parse that (#724, #725, #727). Giving it the text from memory doesn't work, because it resolves the path first. The file is made only for texts that have changed and removed after each reading. The copy ends with a group of our own, and the parser has to know its key, so it has read everything before it. An entry of more than 16 MiB isn't known, because its end can decide, too (#728). If there is no place for the copy, there is no app information. A text counts as the same if its length and two 64-bit hashes are.
- `programIdentity()` (`processes/appcontrol.cpp`) asks for the device and inode of a running program with `statx()` and `AT_STATX_DONT_SYNC`. The kernel answers from memory then, also if the drive doesn't (#690). SMB asks its server anyway if it has marked what it knows as out of date. So this runs in a step of `ActionJobs`, with a limit.
- **Checked:** on 2026-12-28 with failing system calls in the tests (`driveErrors`, `driveMissing`, `driveRetry`, `driveProcess`, `driveDuringCheck`, `driveDuringAction`, `driveWarning`, `driveCommands`, `driveInterrupted`, `driveRollback`, `driveOtherProcess`, `driveTwoProcesses`, `drivePipe`, `driveUnused`, `noRoomForWatches`, `errorWhileGivenUp`, `entryTexts`, `entryCopy`, `entryFull`, `entrySize`, `driveFileName`) and with a FUSE drive, Linux 7.4. **Not tested:** NFS and SMB.
- **If it changes:** an error that counts as missing can give a process to the wrong app. A harmless one that doesn't blocks Close and End Task for all apps.

#### How packages start their programs — A, silent
Start scripts end in `exec`, private folders are below `/usr/lib`, `/usr/lib64`, `/usr/local/lib` or `/opt`, all snaps share one program, and a list of interpreters runs other apps.
- **Here:** `startScriptTarget()`, `wrapperDirectory()`, `runtimeProgram()`, `desktopExecutable()`.
- **Checked:** live with the apps on this computer only. Tests: `startScripts`, `generalPrograms`, `sameFolder`. **If it changes:** an app without a row, or a process in the wrong one. A new interpreter has to be added to the list.

## Kernel

"7.3" below means the source of Linux v7.3, unless it says live. Live checks until about
2026-12-23 ran on 7.3.x, later ones on 7.4.0.

## Kernel: processes and memory

### Workarounds

#### Waiting time can go backwards — W, silent
The kernel documents that `iowait` may shrink.
- **Here:** `cpuInterval()` and `totalCpuDelta()` leave that field out for the sample. `difference()` (`cpu/cpudata.cpp`) drops the CPU's sample instead. So the CPU page and the tables treat it differently.
- **Checked:** documented. Tests: `appCpuDeltaAndSystem`, `usageAndHotplug`. **Can go when:** never.
- **If it changes:** nothing, the field is then never left out.

### Assumptions

#### A process that hides — A, silent
It refuses its memory, program and namespace, but still answers `stat`, `statm`, `comm` and `cmdline`.
- **Here:** `refusesReading()`, `MemoryCollector::read()`, `commandNamesOtherApp()` (`data/systemdata.cpp`), `processFingerprint()` (`processes/appcontrol.cpp`). The estimate also assumes that an app's processes mostly share the same files.
- **Checked:** source, v6.14 (2026-12-08). Live with KeePassXC and Bitwarden, 7.4.0. Tests: `hiddenMemory`, `scopedControlLocked`.
- **If it changes:** two separate things. Without `statm` its memory is missing, and a row with other processes shows too little and says it's partial. Without `cmdline`, `comm` or `stat` it can't be ended, whatever its memory says.

#### Every new program moves the stack — A, silent
Field 28 of `stat` normally changes with an `exec`, and is 0 once a process hides.
- **Here:** `Detail::programHash()` (`data/samplefile_p.h`). It notices that a process has become another program.
- **Checked:** live, 2026-12-23 (#551), version not noted. It's a hint, not a proof: with address randomization off it need not move, and two programs can land on the same address.
- **If it changes:** a row can keep the old app. Ending a process checks the program again anyway.
- **Check again:** `ownershipProgramChange`. Right: with the same PID, start time and short name, another stack address makes us look again, and the row changes if the new program is another app's. If the program hides or the address happens to be the same, a row that stays proves nothing.

#### Start times include sleep — A, silent
- **Here:** `readBootTicks()`, `currentBootTicks()` compare a process's start with `CLOCK_BOOTTIME`.
- **Checked:** no version recorded. **If it changes:** wrong CPU figures for new processes after the computer slept.
- **Check again:** sleep for some minutes. After waking let the app take one good sample, then start a new program with one busy thread, outside a unit that's measured, in the middle of an ordinary interval. Its start has to be later than that sample and not later than the next one. Right: the first ordinary sample that has it shows the time it has used so far, as a share of the time of all CPUs, give or take some rounding. An empty figure is wrong only if all of this was so.

#### Opening `smaps_rollup` is cheap and checks access — A, silent
- **Here:** `MemoryCollector::read()`, `ProcessCollector::sample()` open it to reuse a figure. The walk only happens on reading. Reading it, `cmdline` or `environ` takes the lock of the process's memory, which a process can hold while it maps a file on a drive that doesn't answer (Linux 6.18, `show_smaps_rollup()` and `nfs_file_mmap_prepare()`). So Processes and Applications read them on threads with a limit (#753).
- **Checked:** the access check in source, v6.14. That opening walks nothing: no version recorded. **If it changes:** much more CPU time on every sample, or a process counts as readable that isn't.
- **Check again:** time opening and reading separately for a large process. Opening has to stay in the microseconds.

#### A move between units is reported on `cgroup.procs` — A, silent
The kernel documents such reports for `cgroup.events` only, and that stays the same when both units stay occupied. The file of the unit a process moves to reports the write.
- **Here:** `Ownership::watchCgroups()` and `watchGroups()` (`processes/procdata.cpp`) cover `app.slice` and the selected login scope with subgroups. The destination alone may report a move. On ordinary Plasma there is no extra watch. Test `sessionMoves` checks both directions.
- **Checked:** source, 2026-12-09, version not noted (#168). Tests: `ownershipOccupiedMove`. **If it changes:** a process keeps its old app until the next change.

#### Reading a little of `/proc/cpuinfo` is cheap — A, silent
- **Here:** `readFirstCpuinfoBlock()`: reads of 2,048 bytes, so the kernel doesn't ask every CPU for its clock.
- **Checked:** live, measured 2026-12-02: 7.9 µs instead of 113.3 for the whole file (`docs/PERFORMANCE.md`). **If it changes:** a slower start.
- **Check again:** time the first block against the whole file.

#### Fields near the start of a file — A, silent
- **Here:** `usage_usec` in the first 256 bytes of `cpu.stat` (`readScopeCpu()`), the user in the first 4 KB of `status` (`matchingCredentials()`).
- **Checked:** no version recorded. **If it changes:** less exact CPU figures, or a process that can't be ended. Both safe.
- **Check again:** look where the two fields are in the files of the new kernel.

#### A unit's CPU time goes on counting — A, silent
- **Here:** `readScopeCpu()` and the loop that uses it (`data/systemdata.cpp`): the same unit and app, the same device and number of its `cpu.stat`, and a figure that hasn't shrunk mean it's still the same unit. Only the difference is counted. If the number of the file is another one, the processes are counted one by one.
- **Checked:** no version recorded. Test: `appCpuScopeAccounting`, also with a unit that was replaced.
- **If it changes:** if a new unit of the same app got the same path, device **and** number and had used as much as the old one or more, the difference between the two would count for one sample. With the same figure that's 0 %, even if the new processes did work.
- **Check again:** only in a test environment, never with a unit that's in use: make an empty test group again at the same path between two samples, and be sure that the old folder was gone. Right: device or number of `cpu.stat` is another one, and the processes are counted one by one. If both are the same, let the new one use as much or more, and compare with CPU time measured in another way.

#### Kernel threads have a flag — A, silent
- **Here:** `readStat()` (`processes/procdata.cpp`), `0x00200000` in field 9, a number the kernel doesn't promise.
- **Checked:** like htop 3.5.3. **If it changes:** the flag is looked at for every process, not only root's. If the number came to mean something ordinary, the user's own processes would be missing from the table.
- **Check again:** `PF_KTHREAD` in the new kernel's `include/linux/sched.h` must still be `0x00200000`.

## Kernel: processor

### Assumptions

#### The reference clock is the one from CPUID — A, silent
APERF and MPERF give a speed only if MPERF counts at the base clock of CPUID leaf 0x16, the same on all CPUs.
- **Here:** `ClockSession::verifyReference()`, `evaluate()`, `Perf::discover()` (`cpu/clockcounters.cpp`).
- **Checked:** live, Core Ultra 7 270K Plus: 3700 MHz, equal to `turbostat`. The reference: our check on every CPU, and the formula of `turbostat` 7.3 (`docs/plans/PLAN-CPU-CLOCKS.md`). That the counters can be read: source 7.3 (`msr.c`). **Only this processor.** Test: `counterReplay`.
- **If it changes:** more than 101 % of the expected count switches precise clocks off. That only shows on a CPU that's busy nearly all the time. **A faster one can go unnoticed on a CPU that's partly idle, a slower one always**, and all speeds would be off.
- **Check again:** compare with `turbostat` under full load.

#### Open files outlive a permission — A, silent
- **Here:** `ClockSession::probe()`, `CpuCollector::Data::recheckRapl()` open them afresh once a minute, the counters on one CPU each time, in turn.
- **Checked:** no version recorded. Tests: `counterRecheck`, `powerWithdrawal`. **If it changes:** if a permission reached open files too, that part would be needless. **Keep the energy part anyway:** it also notices a zone that was replaced.

#### Names of the energy zones — A, silent
- **Here:** `Rapl::prefixOf()`, `packageOf()`, `select()` (`cpu/raplselect.cpp`), the udev rule in `ruleText()`: `intel-rapl:N`, `package-N` and `package-N-die-M`. The number of a folder can be hexadecimal, the one of a package is decimal. The `mmio` zones count the same energy again. A removed zone's files stay dead, even if the name comes back.
- **Checked:** the names of packages and dies in source 5.15, 6.1, 6.6, 6.12, 6.18, 7.3 (#307). The other three statements: #296, #437, #439, not on all of these versions. Live: one package. Tests: `powerZones`, `powerPrefixCoverage`.
- **If it changes:** no power figure, or one that is counted twice.

#### Favored cores — A, silent
- **Here:** `readFavoredCores()`: the value 255 means "not given", then the highest clock decides, only with `intel_pstate`.
- **Checked:** source, `intel_pstate.c` of an unnamed `master`, 2026-12-02 (#14, #16). Test: `favoredCores`. **If it changes:** the wrong cores are marked.

#### Labels of sensors — A, silent
- **Here:** `discoverIntelTemperatures()`: "Package id N" and "Core N" are the numbers from the topology. `discoverAmdTemperatures()`: `Tdie` before `Tctl`, and the PCI slot gives the node. `discoverDimms()` (`memory/memdata.cpp`): `spd5118` and `jc42`.
- **Checked:** source 7.3 for processors (`coretemp.c`, `k10temp.c`). The names of the DIMM sensors: no version recorded. AMD never live. Tests: `temperatures`, `amdTemperatures`, `dimmSensors`. **If it changes:** missing, or at the wrong core.

#### A changed file mode lasts until the zone goes — A
- **Here:** `grant()` (`helper/privhelper.cpp`) makes `energy_uj` readable, and the state in Preferences is that mode.
- **Checked:** live, 2026-12-16. **If it changes:** the switch shows Off again.

#### Two kinds of cores — A
- **Here:** `readCpu()`: P- and E-cores from `/sys/devices/cpu_core` and `cpu_atom`, only if both together cover every CPU. A processor with a third kind isn't recognized.
- **Checked:** live, 7.4.0: 0–7 and 8–23. Test: `cpuTopologyDetails`. **If it changes:** all cores look alike.

## Kernel: graphics

### Workarounds

#### Which reads keep a graphics card awake — W, silent
Reading most amdgpu files, and `fdinfo` on xe, wakes a card or restarts the time until it sleeps. The status files and i915's `fdinfo` don't.
- **Here:** in `gpu/gpudata.cpp`, both ask the status first. Between that answer and the read the card can still fall asleep.
  - **AMD** (`Quiet`, `Device::sample()`): the pause of its delay plus a quarter plus 50 ms comes only after three low readings or two minutes. Not with a connected display, that's taken as "won't sleep". Some readings in the background are left out.
  - **Intel xe** (`Intel::policy()`, `IntelRead::allowed()`): the same length, counted from the end of the last reading that was started, also if it failed. One that was refused because the card sleeps doesn't count. Displays aren't looked at. Only a status of "active" brings the pause: none if the status is missing or "unsupported", if `control` is on or the delay negative, and **none on Whole card** once KDE's helper sends figures, because that keeps it awake anyway. On Apps only there are also at least 1.7 seconds between the starts of two scans. On Whole card, once the helper sends figures, the clock can be read with every sample while the card is awake. The memory comes with the first sample that's at least 9.7 seconds after the last scan, or 1.7 if it's due sooner.
  - **Intel i915:** no pause.
- **Checked:** AMD, only for `gpu_metrics`: source 6.12 to 7.3 (`amdgpu_pm.c`). 6.12 could wake a card with it, 6.13 no longer. Other files: 7.3. xe: 7.3 (`xe_gt_freq.c`, `xe_drm_client.c`). Tests: `desktop`, `displays`, `delays`, `intelWindows`.
- **Seen live:** the Intel graphics here (i915) really sleep and wake, and we don't keep them awake. Reading `fdinfo` ten times a second changed nothing (2026-12-12), nor did KDE's helper (2026-12-11, 7.3.8), nor the app recording in the background: awake 54.8 % of the time with both cards recorded, 54.0 % without the app (2026-12-21). On 7.4.0 they still go to sleep, not measured with the app.
- **The pause, on xe:** seen live on the same Intel graphics, booted once with the `xe` driver (user, 2026-11-19), but with **htop-gpu**, where this rule comes from. Two tests, with a pause of different length. Delay plus 50 ms, at a 0.5 s refresh: awake 24.5 % of the time, 96.1 % without a pause, 23 % with nothing running. The extra quarter, at 0.1 s: 21 to 37 % with it, 54 to 77 % without, 23 to 30 % with nothing running. Source 7.3.4 (`runtime.c`) says why: the timer may end up to a quarter late.
- **This app, on xe:** live on 7.4.0, 2026-12-24 (user), [measured](performance/2026/12/24.md#2026-12-24-claude-code-claude-opus-56--first-live-run-on-intels-xe-driver). Awake 26 % of the time with the GPU page on Apps only, 22 % without the app, 100 % on Whole card as announced, 24 % after switching back.
- **No live run found:** the pause on AMD. The card here never sleeps (`runpm=0`).
- **Check again:** the same four steps. Right: without the app and on Apps only nearly the same, close to 100 % on Whole card, and back afterwards. **With the usual delay of one second this can't show whether the pause works,** the ordinary limit hides it. Tests for that: `intelWindows`, `intelInterruptedXe`. Also `docs/plans/PLAN-GPU-PAGE.md`, section on tests.
- **If it changes:** a card that never sleeps, or gaps nobody needs. **Can go when:** reading no longer counts as use.

#### Video usage of older Radeon cards — W, silent
Some RDNA 2 cards have no file for it. Which ones is a list of chips in the kernel, not a whole generation.
- **Here:** `File::video()`, `Sensors::prepare()`: byte 20 of `gpu_metrics`, only for table 1.3 with 120 bytes and graphics 10.3.0, .2, .4 and .5.
- **Checked:** source 7.3 (`kgd_pp_interface.h`, `sienna_cichlid_ppt.c`, #205). No live run found. Test: `binaryVideo`. **If it changes:** with another size or version the value is missing. **The same size and version with another unit would be silent.** **Can go when:** the kernel has a file for these cards.

#### Old Radeon cards wait for their power figure — W, silent
- **Here:** `Sensors` (when it's made), `Sensors::prepare()` and `live()`: no power reading without a `gpu_metrics` file.
- **Checked:** source 7.3 (`smu7_hwmgr.c`, #209). Test: `legacy`. **If it changes:** samples that hang. **Can go when:** the read no longer waits.

#### An idle Intel card has no clock — W
- **Here:** `readClock()` shows the requested clock when the real one is 0.
- **Checked:** source 7.3 (`intel_rps.c`). Live on i915, and on xe 7.4.0, where it reads 0 between the frames of a film. **If it changes:** nothing.
- **Can go when:** the kernel gives a clock for an idle card.

### Assumptions

#### Client numbers only grow — A, silent
- **Here:** `GpuClients::commit()` (`gpu/gpuclients.cpp`) takes a higher number for a new client of the driver and counts it from zero. An app can have several. On xe the time it's measured against comes from the other clients' last reading.
- **Checked:** source 7.3 (`drm_file.c`). Test: `intelNew`. **If it changes:** a client's usage since its start appears as one spike, or is left out.

#### Names of engines and memory — A, silent
- **Here:** `parse()` (`gpu/gpuclients.cpp`): `render`, `compute`, `video` and `system0` on i915, `rcs`, `ccs`, `vcs`, `system` and `gtt` on xe.
- **Checked:** source 7.3. Live on i915. xe live on 7.4.0, 2026-12-24: usage and video matched the kernel's counters during a film (user). Also with htop-gpu, 2026-11-19. **If it changes:** "not supported", or a part is missing. On xe all clients of an engine also have to report the same clock and number of engines, or the figure is wrong or missing.
- **Check again:** `grep drm- /proc/PID/fdinfo/*` of a program that uses the card, and a film beside the page.

#### Errors that mean asleep — A, silent
- **Here:** `File::fail()`, `Device::sample()`: `EPERM` or `EBUSY` from amdgpu, then the status is asked again.
- **Checked:** source 7.3 (`amdgpu_pm.c`, #221, #226). Test: `midRead`. **If it changes:** the error only makes us ask again, it's no proof of sleep. If the status still says awake, the figures stay "Unavailable" for as long as the error comes.

#### Drivers that aren't a graphics card — A
- **Here:** `readGpus()`: `vgem` and `vkms` never count. `simple-framebuffer`, `efi-framebuffer` and `of-display` only when there's nothing else.
- **Checked:** source, unnamed `master`, 2026-12-02 (#9, #15, #17). Test: `gpusAndNames`. **If it changes:** a card too many in System Information.

## Kernel: disks

### Workarounds

#### Counting can be switched off — W, silent
Nothing announces a change of `queue/iostats`, and the counters just stand still.
- **Here:** `AboutWindow::applyDisks()` looks again every ten seconds, only while the Disk page is open. In the background the next visit finds out.
- **Checked:** source 7.3. Tests: `countingOff`, `countingUnverified`. **If it changes:** a busy disk looks idle.
- **Can go when:** the kernel reports the change.

#### USB sticks say they turn — W, silent
- **Here:** `removableMotor()` asks `vpd_pgb1` instead of `rotational`. Since 5.19, as a comment in the code says. **No page counts as no motor, and so does a speed of zero or one that isn't allowed.** A page that can't be read counts as unknown.
- **Checked:** source 6.16 for what's removable and what turns (#524). The page and who may read it: live in a virtual machine, 7.3.9 (2026-12-23). 5.19: no source recorded. Tests: `motors`. **If it changes:** both ways. A stick that counts as a hard disk is only asked less often. **A hard disk without a page, or with a wrong one, counts as a stick and can be started once per mount.**
- **Can go when:** the kernel gives removable media a right `rotational`.

#### Mount numbers are used again — W, silent
- **Here:** `openMount()` compares ordinary numbers and checks before every step that nothing was mounted or unmounted. Only after that `identity()` asks for the unique number, since 6.8, to know the same mount again later. `DiskMountWatch::changed()` relies on `poll()` reporting every change. `AboutWindow::watchMounts()` and `DiskPools` rely on it too.
- **Checked:** source 7.3 for `poll()` (`proc_namespace.c`). The unique number since 6.8: no source recorded. Tests: `looksRemounted`.
- **Can go when:** not with 6.8. The checks on the way stay, and so does the case without a unique number: a newer kernel can also fail to give one.
- **If it changes:** if a change of mounts isn't reported, the wrong filesystem or a sleeping one is asked, and a pool keeps its old disks. If the unique number went away, sizes would be forgotten after every change of mounts and every new visit. For FAT and the old ntfs it then depends on the disk. **One that counts as having a motor would show no used space while it's quiet.** If all its disks count as having no motor, it can be asked again without having been used. If [that's wrong](#usb-sticks-say-they-turn--w-silent), a hard disk can start, but only when the answer has to be read from it. The disk's own size isn't affected.

#### SCSI cuts the model to 16 letters — W
- **Here:** `readModel()` prefers udev's `ID_MODEL_ENC`, `joinedModel()` drops the vendor "ATA".
- **Checked:** no version recorded. Test: `models`. **If it changes:** a short name.
- **Can go when:** never for disks on the SCSI layer.

#### A program that hangs can't be ended — W
- **Here:** `Stuck`, `runDiskTool()`, `startTool()` (`disk/diskpools.cpp`). While one is stuck, a thread waits for it, and `main()` then ends with `_exit()`. Two separate things: `clone()`, because `posix_spawn()` can't tie a child to our end, and limits on how long we wait, with a list of those that are stuck in the kernel.
- **Checked:** live in a virtual machine. Tests: `diskTools`, `diskToolsEnd`. **Can go when:** `clone()`, when the C library offers it. The limits and the list stay.
- **If it changes:** if killed programs always end, the list of stuck ones stays empty.

### Assumptions

#### Free space is answered from memory — A, silent
- **Here:** `diskSpaceRule()` (`disk/diskmounts.cpp`) lists filesystems that may be asked even when nobody knows whether the disk is awake. Even then no device above the disk may say that it sleeps. "unsupported" and a missing file count as awake, and none of it says that the motor turns. FAT and the old ntfs read the disk once per mount. They're asked only if every disk that may have a motor has just finished something, or this very mount has answered before, which needs its unique number (`DiskScanner`, `disk/diskscanner.cpp`).
- **Checked:** source 7.3 for ext4, xfs, btrfs, f2fs and ext2 as the comment in the code says, no audit of its own. exfat 7.3, also in 5.7, 5.10, 5.15, 6.1, 6.12. bcachefs in 6.7, 6.12, 6.17 and its own 1.40.2. ntfs3 in 5.15, 6.1, 6.12, 7.3. **Nothing names ext3. Nothing on 7.4.** Test: `neverAsked`.
- **If it changes:** a sleeping hard disk can be started, while the Disk page is open: there's a chance every ten seconds, on each visit and shortly after a change of mounts. A right figure doesn't prove that it didn't.
- **Check again:** two things. **What the kernel does:** read each `statfs` function of the new one and look for reads of the disk. A real sleeping hard disk would prove it, there is none here. **Whom we ask:** the tests `neverAsked`, `awake`, `looksWhenAwake`, `looksStick` and `looksRemounted`. Right: a quiet disk that may have a motor isn't asked about FAT without an earlier answer from that very mount.

#### `ntfs` means a different driver in each kernel — A, silent
- **Here:** the same function trusts the running kernel's **number**: from 6.9 on it's ntfs3, from 7.1 on a new driver.
- **Checked:** source 6.1, 6.9, 7.0, 7.3 (#510), not 7.1 itself. Live in a virtual machine, 7.3.9. **If it changes:** a distribution that ships another driver under that number gets the wrong rule.
- **Check again:** which driver calls itself `ntfs` in the new kernel, and whether its `statfs` reads the disk.

#### Which files wait for a disk — A, silent
`stat` and `diskseq` don't take that lock. `rotational` and `iostats` wait for one that is held while a disk is asked something.
- **Here:** `DiskCollector` reads the first two on the sampling thread. `readDiskCounting()`, `readDiskType()` (`disk/diskdata.cpp`) run only on the disk thread.
- **Checked:** source 7.3 (`blk-sysfs.c`, `blkdev.h`, #453). It shows the lock, not that the other two can never wait for anything. **If it changes:** every page waits for a slow disk.
- **Check again:** which files in the new `blk-sysfs.c` use `QUEUE_LIM_RW_ENTRY`.

#### A folder's number is never used again — A, silent
- **Here:** `diskId()`, `DeviceTree::walk()`, `NetworkAdapter::registration`: the inode in sysfs tells one device from the next. With `diskseq` since 5.15.
- **Checked:** source 7.3 (`kernfs/dir.c`). Test: `sameNameAgain`. **If it changes:** two disks or two network adapters share one graph, and counters of one go on from the other's.

#### Which disks are in this computer — A, silent
- **Here:** `connection()`, `nvmeConnection()`, `readDisk()`: names of buses, `transport` with `pcie` or `apple-nvme`, `session`, `rport-` and `srp_host` for disks over a network, `hidden` for extra paths.
- **Checked:** source 7.3 (`multipath.c`, `tcp.c`, `scsi_transport_srp.c`, `rbd.c`). Tests: `remoteDisks`, `localDisks`, `multipath`. **If it changes:** a network disk is listed, or a new kind of local one is missing.

#### Disks of a filesystem over several — A, silent
- **Here:** `Members`, `firstDevice()`, `diskFilesystems()`: btrfs's `devices` and `devinfo`, bcachefs's `dev-N/block` and its list with colons, ZFS volumes as `zdN`.
- **Checked:** source btrfs 7.3. bcachefs 6.7, 6.12, 6.17, 1.40.2, live in a virtual machine. Tests: `btrfs`, `bcachefsMembers`. **If it changes:** "Can't tell if it's mounted", or a sleeping member is asked. That the list of members is still right also relies on [reported mounts](#mount-numbers-are-used-again--w-silent).

#### A path is walked without waking anything — A, silent
Two different ways. To a mount: the last step of a path starts no automount and follows no link, and certain filesystems can't hang. To a device in `/dev`: links are followed, but only inside `/dev`.
- **Here:** `openMount()` and `walkable()` for mounts, `blockDevice()` for devices (`disk/diskmounts.cpp`).
- **Checked:** no version recorded, only a function's name in the comment (`follow_automount`). Tests: `changesOnTheWay`, `hiddenMounts`. **If it changes:** an automount starts, or the disk thread hangs.

#### "unsupported" isn't asleep — A, silent
- **Here:** `diskAwake()`, `diskPowerFiles()`: only the devices above can sleep. The same words in `AdapterFiles::suspended()` (`network/netdata.cpp`), which looks at one file only and takes a missing one as awake.
- **Checked:** source 7.3 (`power/sysfs.c`). Tests: `awake`, `awakeMultipath`. **If it changes:** a sleeping disk is woken, or none is ever asked.

#### All zero means not allowed — A
- **Here:** `readDiskSpace()`: zero blocks, for ntfs-3g and other programs. **Checked:** source 7.3 (`fuse_statfs`). Test: `ntfs3g`. **If it changes:** another answer for "not allowed" could look like a real size.

## Kernel: network

### Workarounds

#### No signal is 0 dBm — W
- **Here:** `parseStation()` leaves 0 out. **Checked:** no version recorded. Test: `wifiSignalAndNames`. **If it changes:** nothing.
- **Can go when:** every driver leaves the field out instead.

### Assumptions

#### The order of answers about Wi-Fi 7 links — A, silent
- **Here:** `StationDump::add()` (`network/netdata.cpp`): the links follow the access point they belong to. Older kernels put them inside.
- **Checked:** the order in the kernel's `nl80211.c` (2026-12-08, exact version not recorded), the older form in iw 6.17. Live with one link. **No live run with several was found.** Test: `wifiMultiLink`. **If it changes:** signal and speed of another link.

#### It's still the same Wi-Fi connection — A, silent
- **Here:** `NetworkCollector::readWifi()` (`network/netdata.cpp`): the same adapter and the same name, and no connection time that has shrunk. A disconnect that a reading sees clears everything, also without a time.
- **What it's for:** with several links, one whose traffic grew since the last reading is shown first. Then the one used last, then the one that receives faster. A Wi-Fi generation that this reading lacks is kept from the last one.
- **Checked:** no version recorded. Test: `wifiMultiLink`.
- **If it changes:** if a quick reconnect falls between two readings and the time doesn't show it, another link can be shown for one reading. The old generation stays for as long as the driver gives a speed without one. Traffic is never added up from it.
- **Check again:** reconnect to the same name with several links, once so that a reading sees the disconnect or a smaller connection time, and once so that neither is seen. Right: only the second may keep anything from before. `wifiMultiLink` tests which link is chosen, not this.

#### Asking for the list wakes no adapter — A, silent
- **Here:** `readInventory()` asks without statistics, `readCounters()` only when the adapter is awake.
- **Checked:** source, 2026-12-08, version not noted (#137): statistics can wake an adapter. That leaving them out is enough for every driver isn't shown. Test: `sleepingAndDown`. **If it changes:** a sleeping adapter wakes up.

#### Which adapters are real — A, silent
- **Here:** `readInventory()`, `deviceType()`: Ethernet type, no "kind", a device outside `devices/virtual`, and the words `wlan`, `bluetooth`, `wwan`.
- **Checked:** type and kind like ksystemstats 6.8.4. The other rules are ours. Test: `inventory`. **If it changes:** a VPN or bridge is listed, or a card is missing.

## Kernel: building and the helper

### Workarounds

#### Numbers that older headers lack — W
- **Here:** `StaDumpLinkStats` = 367 (`network/netdata.cpp`, headers before 7.3) and `STATX_MNT_ID_UNIQUE` = 0x4000 (`disk/diskmounts.cpp`).
- **Checked:** 367 in the header of 7.3 (2026-12-08). 7.1 headers are installed here. Neither number can change. Older **running** kernels ignore the request or don't set the bit. Test: `wifiMultiLink`.
- **Can go when:** the oldest headers we build with have the names.
- **If it changes:** they're part of the kernel's fixed interface.

#### A safe lookup can fail for no reason — W
- **Here:** `openBeneath()` (`helper/privhelper.cpp`) tries 16 times on `EAGAIN`, as `openat2`'s manual says (#364).
- **Checked:** documented. Test: `beneathRetry`. **Can go when:** never.
- **If it changes:** nothing, the first try succeeds.

## ZFS

### Assumptions

#### Output of its tools and its history — A, silent
Nothing in `/sys` says which disks a pool is on.
- **Here:** `parseDiskPool()`, `readDiskPoolSpace()`, `readDiskPoolState()`, `diskPoolName()` (`disk/diskpools.cpp`): columns of `zpool list -HvPLp` and `zfs list -Hpo`, how reservations and limits add up, the states `S` and `C` in `txgs`.
- **Checked:** source of the list 0.8.6, 2.1.15, 2.2.7, 2.3.4, of the history 0.8.6, 2.1.15 and 2.3.4. Live in a virtual machine, 2.4.5. Tests: `poolLists`, `zfsSpace`, `zfsSpaceChanges`, `zfsState`.
- **If it changes:** a line with too few columns is skipped. **If other disks of the pool can still be read, one is then missing and nothing says so.** Space is normally one answer and is shown also while something writes. **Only if the pool's first dataset has a `refquota` that cuts it off** are two answers put together. Then nothing may be written in between: no `S`, the same newest `C` before and after, and a later group after it. A changed meaning of either would be silent. If it doesn't work out, the last figure stays until it's too old.
- **Check again:** `tools/pools-vm/run.sh` with the new version. Look at the disks of each pool and at its space separately, and with a `refquota` on the pool also while something writes.

## Fonts and databases

### Workarounds

#### The average width of a letter — W
Some fonts, such as SF Pro Text, give about twice the real width.
- **Here:** `letterWidth()` (`disk/diskpage.cpp`), `ProcessPage::updateColumnMetrics()` measure the letter n.
- **Checked:** live, 2026-12-24 (#564). Tests: `headingsWithLargeFonts`. **If it changes:** nothing.
- **Can go when:** never needed to, measuring a letter is as good.

### Assumptions

#### AMD's list of names — A
- **Here:** `lookupAmdGpuIds()`: `device, revision, name` in libdrm's `amdgpu.ids`.
- **Checked:** live, 2026-12-02. Test: `gpusAndNames`. **If it changes:** the less exact name from `pci.ids`.

## Support for older kernels

Not workarounds to watch. They can go when the app no longer supports these kernels.

| Where | For |
| --- | --- |
| `diskId()`, `DiskCollector` | before 5.15: no `diskseq` |
| `identity()` in `disk/diskmounts.cpp` | before 6.8: no unique mount number. **Keep it anyway,** a newer kernel can also fail to give one. The checks in `openMount()` stay too |
| `removableMotor()` | before 5.19 the page is always missing. The case itself stays: a newer kernel can lack it too, for a disk that doesn't have one |
| `blockDevice()`, `Members::btrfs()` | 5.6: `openat2` and `devinfo` |
| `CommandApps::resolve()` | before 5.6: no `openat2`, before 5.8: no `faccessat()` for a descriptor. Looking at each part of a path stays, links and other mounts need it |
| `diskFilesystems()` | bcachefs up to 6.17 has a device number |
| `ProcessCollector::sample()` | no `smaps_rollup`: plain RSS |
| `Intel::discover()` | i915 without a `gt` folder |
| `DiskThermometer::open()` | NVMe sensor beside the controller's files |
| `parseTicks()`, `parseDiskStat()` | fewer fields |
| `readCpu()` | `thread_siblings_list` instead of `core_cpus_list` |

## What the survey covered

By Claude Code (Claude Opus 5.6), 2026-12-24, over commit `cbe11d6`. `src/` had no local changes.

- **Read:** all 83 files of `git ls-files -- src/`, 34,918 lines, completely. 33 of them have an entry. Most of the other 50 are headers of those, the rest are plain code of our own such as `app/main.cpp`, `network/netpage.cpp` and `preferences/privaction.cpp`.
- **Skipped:** none.
- **Unresolved:** one, the column widths on the Processes page.
- **Not covered:** the build files, `tests/`, `tools/`, and the code of the other projects themselves. One is known there: `tests/lsan.supp` hides a leak in Qt's PNG writer, and any other below `QImage::save` (#4). Look at it for Qt 7.
- **This shows what was read, not that nothing was missed.** Whether something is promised or only habit was often a judgement. Nothing was run on other hardware, and no kernel source was read for this.
- **Second reading:** Codex (GPT-6), 2026-12-24, all silent entries and some others, and parts of six files without the record. It found six missing dependencies and evidence that was wrong or too broad (#568 to #576). They're in now. Three more checks the same day corrected details in the new entries and in what the checks expect (#570 to #572, #575, #576).
