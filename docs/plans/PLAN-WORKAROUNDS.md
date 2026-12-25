# Plan: a record of workarounds and assumptions

**Third version, 2026-12-24**, by Claude Code (Claude Opus 5.6), over `cbe11d6`, after
[Codex's review](../audits/2026/12/24.md#2026-12-24-codex-gpt-6--workarounds-plan-review) (#565, #566) and
[second check](../audits/2026/12/24.md#2026-12-24-codex-gpt-6--revised-workarounds-plan-recheck) (#565, #567). Section 8 says what changed. **Step 1 is done:** the
user started the survey on 2026-12-24, and [the record](../WORKAROUNDS.md) is written. The user
has skimmed it (step 2), Codex has reviewed it, and the rule is in [`AGENTS.md`](../../AGENTS.md#workarounds-and-assumptions) (step 3). **All three steps are done.**
This document authorizes no source change or commit.

## 1. Why

The user's reasons, 2026-12-24:

- One day Qt 7 comes out. The port gets harder with code that works around how
  Qt 6 behaves.
- Kernels never stay the same. Most of this app was built on 7.3, the machine now
  runs 7.4. A workaround for one version might not work with another.
- Over time things break, and silent breakage is the worst kind.
- "its not an issue of being against work arounds. its an issue of not knowing
  about them."

So this is a record for knowing. It isn't a list of debts to pay off, and adding a
workaround needs no new permission. Existing decisions stay as they are, such as
no workaround keyed to Qt internals for #343.

## 2. What is settled, and what is only proposed

Settled by the user: the purpose above, and that the record has assumptions as well as
workarounds, **marked separately**. Everything else is a proposal until the user
approves it.

## 3. What goes in

For each case, write down the smallest claim about other software that could change, and what
would break here if it did.

- **W, workaround:** we added special handling to get around a specific limit or
  behaviour of other software, **even a documented one**. It says what would let us
  simplify or remove it.
- **A, assumption:** our result, our cost or a disk's sleep depends on a detail
  that the other side doesn't promise. If the behaviour is documented in part, only
  the part that isn't goes in.
- **Unresolved:** it looks like one of them, but nothing shows why the code is there.
  It stays visible under this label. Nobody guesses a reason because the code
  looks familiar.

A workaround can rest on an assumption. They become two linked entries only when
they're checked differently or go away at different times.

Left out: ordinary use of documented interfaces, ordinary error handling, our own design
choices, and old fixes that nothing depends on today.

One entry is one behaviour that can be checked by itself, with all the places that use it.
An untested risk is never left out to keep the list short.

## 4. What an entry says

Each has a short title and its label, W, A or unresolved. No numbers. Then, in a few lines:

- **Relies on:** the claim, and whose software it is. All of them if several matter, such as Qt, its Wayland
  plugin and KWin. Conditions too: only on X11, only with this driver or filesystem.
- **Here:** what our code does about it, with file and function. Line numbers go stale.
- **Checked:** the exact versions, the date, and what kind of evidence it is: documentation, source
  at a version, seen live, a test fixture, or unknown. **Two checked versions are not
  a range.** A range is written only if something covers all of it.
- **If it changes:** what you'd see, or **silent**. Extra work and a woken disk count as silent.
- **Check again:** what to do and what should come out, and the test that covers
  it, if any. If the real check needs hardware or a session we don't have, it says so.
- **Can go when** (W only): the condition, and **anything else the same code does** that
  has to stay.

Long evidence is linked, not copied. `docs/WORKAROUNDS.md` is grouped by software (Qt, kernel, Plasma
and Wayland, systemd, Chromium and Electron, others). An entry with several stands
under the most important one and names the rest, so a search finds it. In each group workarounds and
assumptions are listed separately, silent ones first. The file holds only what is
true now. Git keeps what was deleted.

## 5. Examples from a first look

Eight cases, checked by Codex and then again by Claude Code. **Not a survey.**

1. **W, column widths on Applications and Disk.** `AboutWindow::fitColumns()` and the column
   fitting in `src/disk/diskpage.cpp` block the header's signals, because QTreeView answers
   `sectionResized` with a second paint from a 0 ms timer. Applications does so only during a resize and relies
   on the full repaint and on the scroll ranges being computed afterwards. Disk asks for its own repaint.
   **On Disk the block has a second job:** without it our own widths would reach `columnDragged()`
   and count as chosen by the user. It has to stay even if Qt stops painting twice.
   If it changes: stale pixels are visible, needless paints are silent.
2. **Unresolved, column widths on Processes.** `src/processes/procpage.cpp` blocks the same signal during a
   resize, without a comment or a recorded reason. This is a QTableView. Its private header in Qt 6.12.1 has the same
   `columnResizeTimer` as QTreeView, which makes the same reason likely. A comparison
   of paints and column positions would settle it.
3. **W with an assumption, menus on a row.** Qt hides a menu before it runs the chosen action, so both pages keep
   the row pinned past `aboutToHide` and clean up later. The assumption: the action still runs while the pin is held.
   In Qt 6.12.1 it does, `QMenu` calls it inside the same mouse or key event.
   - **Applications** (Close, End Task): a 0 ms timer asks for the release, and `ApplicationsMenu::event()` holds it back until
     the menu's event is over, even if other events run in between. If an action came *after the release*, the check of the
     pinned row would be skipped and it would go to **whatever is selected by then**. Close would start on that app, End Task would
     still ask first, with its name. `applicationMenuDispatch` in `tests/aboutwindow-test.cpp` covers the current order.
   - **Processes** (Ask to Quit, End Process, Show Command Line): a different guard, cleaned up by the 0 ms timer itself. A late
     action would do nothing.

   An action that runs *before* the menu hides does no harm. Among the first to check on Qt 7, also with
   events running in between.
4. **W, window too small on Wayland.** `AboutWindow::updateLayout()` widens the window again
   when a late configure made it too narrow, on every platform. Not needed any more: cheap.
   No longer enough: clipped contents.
5. **A, screenshots outside Wayland.** `waitForFrame()` in `src/app/screenshot.cpp` gives the repaint
   and the closing menu 32 ms to reach the compositor. Too short: old contents or the menu in the picture.
6. **A, Chromium's scope name.** `genericChromiumScope()` in `src/data/systemdata.cpp` treats exactly
   `app-org.chromium.Chromium-<number>.scope` as saying nothing about the app, because Electron apps can use it too. This isn't about all Electron
   scopes. Silent: apps grouped wrongly.
7. **A, free space without touching the disk.** `diskSpaceRule()` in `src/disk/diskmounts.cpp`. The evidence differs:
   ext4, xfs, btrfs, f2fs, exfat and ext2 in Linux 7.3, bcachefs in 6.7 to 6.17 and its own 1.40, ntfs3 in 5.15 to 7.3.
   The comment names nothing for ext3. The rule for `ntfs` depends on the kernel version. Nothing recorded for 7.4.
   Silent: a sleeping disk could wake up. A correct figure doesn't prove that it didn't.
8. **W, Wi-Fi with several links.** `StaDumpLinkStats` in `src/network/netdata.cpp` spells out number 367, which
   older kernel headers don't have (7.1 is installed here). Can go when the oldest headers we support
   have the name. How the *running* kernel answers the request is a separate matter: older ones ignore it.

Outside `src/`: the suppression in `tests/lsan.supp` (#4) is a workaround for a leak in Qt's PNG
writer, and hides any leak below `QImage::save`. Look at it again for a port to Qt 7.

## 6. Steps

1. **Survey, and `docs/WORKAROUNDS.md` only.** Read every file that `git ls-files -- src/` lists (83 on
   2026-12-24), not only the comments. Versions come from comments, audits, plans and Git history. No source
   changes, no commit. Something that turns out to be broken becomes a finding and isn't
   fixed along the way.
   At its end the record says which commit and local changes were read, by whom and when, how many files
   including those without an entry, what was skipped and what is unresolved. That shows
   what was read, not that nothing was missed. It also says that build files, tests, tools
   and the other projects' own code weren't covered.
2. **The user reads it** and can change anything.
3. **One rule in `AGENTS.md`.** Before changing a function, search the record for its name and its file. **The same change
   then updates the record:** a new entry for something new, also with why a proper fix isn't possible if it's a
   workaround. A changed entry if its conditions, numbers, fallback, check or places changed, or if
   another place now relies on the same thing. No entry any more if the code no longer relies on it.
   A function that keeps its name is no sign that its entry is still right.

No tags in the source, no numbers and no script for now. If the record drifts from the code anyway, a
small separate checker can come later. It could find entries whose file or function is gone,
never code that nobody wrote down.

## 7. When it's used

- **A newer Qt, Plasma or kernel feature release, or a backport that touches an entry:** search for that software and look at the
  entries not checked on it, silent and unknown ones first. The top of the record says which versions the last
  look was for, so it's visible when one is due. A patch release alone is no reason, and it
  never stops a build.
- **Qt 7:** compare the last working Qt 6 build with the new one under the same settings, in real Wayland and X11
  sessions: fractional scale, font changes, paints and scroll ranges while resizing, menus chosen and dismissed, and
  screenshots. Offscreen tests can't show what a compositor does. Build flags, removed functions,
  native interfaces, plugin loading and suppressions belong in the port's own plan.
- **Kernel:** the running kernel, the headers it's built with, distribution patches, driver, filesystem and mount
  options are different things. An entry names those that matter. Whether a disk stays asleep needs a look at the
  driver's code and a real disk, until then it's marked as not checked.

## 8. What the reviews changed

- #565: the inclusion rule in section 3, and all eight examples. The first version would have allowed removing the signal
  block on Disk once Qt is fixed, which would have broken the column widths. It also blamed the
  wrong order for the menus.
  The second version then missed the guard that Applications already has against an early release.
- #566: exact versions with their evidence instead of a range, several components in one entry, checks with an
  expected result, and a statement of what the survey covered.
- #567: the rule in section 6 now also covers changes to code that is already in the record.
- Simpler, as Codex suggested: no tags, no numbers, no script. So the source isn't touched, and the
  performance rules need no new exception.
- Not taken over in full: Codex lists more fields for each entry, such as separate affected, checked and fixed versions
  and a fallback. They go in where they matter, or the entries get too long to be read. A known version where
  something was fixed, or a fallback that changes the result, always matters.
