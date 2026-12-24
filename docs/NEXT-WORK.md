# Next work

Wanted by the user, in this order. Everything up to #559 is checked and
committed. Each gets its own commit. The feature freeze continues.

1. **A memory figure for apps that hide themselves** (user, 2026-12-23).
   KeePassXC and Bitwarden show "Unavailable" on the Applications page. Plan:
   [PLAN-HIDDEN-APP-MEMORY.md](PLAN-HIDDEN-APP-MEMORY.md), built and checked on 2026-12-24.

2. **The "Threads" heading on the Processes page is cut off** (user, 2026-12-23,
   seen at 100% and 200% scale). No finding number yet.
   - Cause: while a row is selected, Qt draws the headings of its columns in bold.
     `ProcessPage::updateColumnMetrics()` measures them with the header's normal font
     (`src/processes/procpage.cpp`). With SF Pro Text 10 and Breeze, "Threads" is 50
     px wide in normal type and 54 px in bold, so with 2 × 6 px margins the column
     has 62 px and needs 66. The other numeric columns are wide enough
     through their values or minimum widths.
   - Measured with a small Qt program, and read from the code. Not yet reproduced in
     the app or a test.
   - Fix: measure the headings in bold. Turning the highlight off
     (`setHighlightSections(false)`) would also work but changes the look, so that
     would be the user's choice.
   - Check the other tables with headings, longer translations, the column with the
     sort arrow, and the narrowest window. Test that every heading fits with and
     without a selection, at 100% and 150%.

3. **A needless log line** (#562). One line in `startScriptTarget()`, together with the "Threads" heading.
