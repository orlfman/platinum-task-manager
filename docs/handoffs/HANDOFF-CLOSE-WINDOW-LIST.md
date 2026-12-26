# Handoff: Close when it can't see windows (#603, #607)

From Claude Code (Claude Opus 5.6) to Codex, 2026-12-25. The user approved
[the plan](../plans/PLAN-CLOSE-WINDOW-LIST.md) (fifth version) and wants Codex to build it.
Gemini audited it twice. #617 to #621 are verified in plan. #622 and #623 were corrected
afterwards, so whoever checks the code checks them too.

**Build sections 3 and 4 of the plan as they are.** This page only adds what the plan doesn't say. If
something in the plan turns out wrong, stop and tell the user.

## State

- Base: `3f5e502`. The working tree has the uncommitted plan and audit records. Keep them. No app code
  is changed.
- Claims are free. Take `ui`, `tests` and `shared`, and `audit` when you publish.
- Not part of this: #604, #606 and #608. The other static `QMessageBox` calls stay as they are.
- Don't commit, push or install. The user decides.

## Do this first

**Section 5 of the plan: restart KWin in a nested session** while the real plugin's list is open, and log
each row that goes, in order. Expected: our own row goes too. If it stays while others go, section
3.1 isn't enough. Stop then, before building anything.

`tools/preview-plasma.sh` shows how to start a nested KWin with its own D-Bus. Never restart, signal
or replace the user's KWin. If a program can't survive the restart, say what was tried instead.

## Where things are

| What | Where in `src/app/aboutwindow.cpp` |
| --- | --- |
| Loading the plugin, the list and its timer | `createCloseWindowModel()` |
| Changes of the list, also called by `applyResult()` | `closeWindowsChanged()` |
| A request that finds a list already there | the `finished` handler in `closeSelectedApplication()` |
| Asking the windows | `startClosingWindows()` |
| The two deadlines and the signal | `advanceClose()` |
| Deleting the list, today only with the last request | `cancelClose()` |
| Splitting off the part for the button | `endSelectedApplication()`, `selectedApplication()` |
| A message box to follow | `showCloseRefused()` |

`cancelClose()` deletes the request. In `windowListLost()`, collect what the message needs (names,
stages, our own row) before cancelling, and don't touch a request afterwards. `quit()` for our own row
comes last.

## Easy to get wrong

- `closeWindow()` and creating the list can change the list, and so run `closeWindowsChanged()` inside
  the loop that is asking. `startClosingWindows()` already checks whether its request still
  exists. `windowListLost()` can now also delete `m_tasks` there.
- Our window can be in the list as soon as it's made, before any signal is connected.
- The first sight of our window restarts the 100 ms only once per list, never past the full second.
- With two requests, one in Preparing: it has no list yet and must make its own.
- End Task's own question has to come up. The button never signals anything itself.
- `m_endingTask` can be true when the message comes up, for another app.

## Trying it

In `build/close-607/` (ignored by Git):

- `probe.cpp`: lists rows and when our own window is seen, closes nothing. First argument is the
  plugin, second `min` or `hide`.
- `hide.c`: preloaded, it hides Plasma's window list from one program. The app then behaves as on a
  desktop without the list. Build with
  `gcc -shared -fPIC build/close-607/hide.c -o build/close-607/hide.so -ldl`.
- `before`: the Release program of `3f5e502`.

`QT_QPA_PLATFORM=xcb` also gives an empty list. Live tests only with children that the test starts.
Give a live copy its own `WAYLAND_DISPLAY` or a nested session, so it doesn't reach the user's running
app (`docs/PERFORMANCE.md`).

## Measuring

One Close from the click to the request to the window, before and after, on Plasma with a child of the
test. It should stay at about 100 ms. Also the time until the message without a list (about 1 s),
the size of the program, and one idle run with `tools/idle-cpu.sh`, which shouldn't change.

## Done when

1. Sections 3 and 4 are built, Release without warnings, with all 17 tests of the plan. Those that
   have to fail without their part were seen failing.
2. All tests pass in `build/release`, and in `build/asan` with leak checking.
3. The message was looked at in stock Plasma light and dark (`tools/preview-plasma-light.sh`,
   `-dark.sh`, with `--screenshot`).
4. The measurements and the records of plan section 7, step 3, are done. The plan's state in
   `docs/README.md` and Next work in `PLAN.md` are updated, with the user's trial in Next work.
5. #603, #607, #622 and #623 are set to Code recheck.
6. `build/system` is ready and the user has the `sudo cmake --install` command with its full path, and how to
   see the message on Plasma (plan section 7, step 4).
