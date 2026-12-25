# Plan: organize `docs/PERFORMANCE.md`

Status: **done, 2026-12-24.** Written
by Antigravity (Gemini Neon) over `4c3bac9` after discussion with the user,
audited by Claude Code (Claude Opus 5.6) in `docs/audits/2026/12/24.md` (#583
to #589 verified, with the user's decision on #589 included), and committed and
pushed to `origin/main` as `c181e01` (step 0). Step 1 (the split over `c181e01`,
with #590 to #593 verified) is committed and pushed to `origin/main` as
`7e59ddd`. Step 2 (the Current baselines table in `docs/PERFORMANCE.md`) is
done, with #594 and #595 verified.

## 1. Today

At `4c3bac9`, `docs/PERFORMANCE.md` is the largest file in the repository:

| Metric | Value |
| --- | ---: |
| Size | 827,274 bytes |
| Lines | 14,900 |
| Words (`wc -w`) | 141,949 |
| Opening section (intro, replay note, `## How to measure`) | lines 1–46 |
| Dated entries (`## 20…`) | 294 |
| Distinct dates (`2026-12-02` to `2026-12-24`) | 23 |
| Out-of-order dates or duplicate level-two headings within a day | 0 |
| Largest day | 93,789 bytes on `2026-12-03` (22 entries) |
| Most entries in one day | 44 on `2026-12-23` (62,805 bytes) |

Key properties checked at `4c3bac9`:

- **Heading format.** 293 of the 294 dated entries match
  `## YYYY-MM-DD, <Agent> (<model>) — <title>`. Only the first entry, line 47
  (`## 2026-12-02, Codex (GPT-6)`), has no ` — <title>`.
- **Links inside `docs/PERFORMANCE.md`.** There are 11 non-HTTP markdown links:
  - Line 11 (`../AGENTS.md#layout`) is in the opening and stays valid on the
    front page.
  - Seven links in `2026-12-23` entries (lines 14363, 14457, 14495, 14547,
    14604, 14644, 14685) point to other `2026-12-23` headings and stay valid in
    the same daily file.
  - **Three links break on split** (section 3): line 4062 (a `2026-12-05` entry
    linking to a `2026-12-06` heading by bare `#anchor`), line 11048 (relative
    link to a plan), and line 14268 (relative link to `AUDIT.md`).
- **Custom HTML anchor.** Line 10593 (`2026-12-18`) contains
  `<a id="source-layout-comparison"></a>`, which has no date in its name.
- **Incoming markdown links across the repo.** 107 total (98 anchored, 9 plain):
  - **58 anchored in immutable daily audit files:** 1 imported link in
    `docs/audits/2026/12/09.md:980` (baseline line 10941; live replacement in
    the `docs/audits/INDEX.md` row for baseline line 10941), 28 in
    `docs/audits/2026/12/23.md` (lines 877–1702), and 29 in
    `docs/audits/2026/12/24.md` (lines 11–899). Every one of these 58 anchors
    begins with its matching `YYYY-MM-DD-` date prefix.
  - **40 anchored in editable files:** `CHANGELOG.md` (34), `AGENTS.md` (1,
    L639), `PLAN.md` (1, the `xe` live-run link in Earlier status; L97 at
    `4c3bac9`, shifts as status entries are prepended), `docs/WORKAROUNDS.md`
    (1, L482), `docs/plans/PLAN-GPU-PAGE.md` (1, L722),
    `docs/plans/PLAN-SOURCE-LAYOUT.md` (1, L5 `#source-layout-comparison`), and
    `docs/audits/INDEX.md` (1, the row for baseline line 10941).
  - **9 plain links (no `#anchor`):** `docs/README.md` (1),
    `docs/audits/2026/12/11.md` (2, imported), `docs/audits/2026/12/24.md` (1,
    L713), `docs/audits/INDEX.md` (2, the rows for baseline lines 13880 and
    14582), `docs/handoffs/HANDOFF-DEFAULT-UPDATE-INTERVAL.md` (1),
    `docs/plans/PLAN-DEFAULT-UPDATE-INTERVAL.md` (1), and
    `tests/fixtures/clock-replay/README.md` (1). All 9 stay valid because
    `docs/PERFORMANCE.md` remains in place.
- **Line-number citations (#586).** Twelve plain-text `PERFORMANCE.md:<line>`
  references appear in older audit reports (`2026/12/06.md` ×5, `09.md` ×2,
  `10.md`, `12.md`, `16.md`, `24.md` ×2), and `docs/audits/2026/12/24.md:713`
  links `../../../PERFORMANCE.md` while citing lines 380–386 and 545–546 in
  prose. Commit `b3b751a` (2026-12-19) grew the opening by seven lines (first
  dated entry moved from line 40 to line 47), so the five citations from
  December 9–16 match `41e2413` (the commit before `b3b751a`), the five from
  December 6 match no committed version and must be found by text, and only the
  December 24 citations match `<PERF_BASE>`.
- **Home paths (#589).** Since `829a9b4` replaced home paths with `~/`, 17
  lines of `docs/PERFORMANCE.md` (lines 4547 to 12685 at `4c3bac9`) still have
  a full `/home/<user>/` path — all unquoted in command blocks (4 in
  `2026/12/07.md`, 6 in `2026/12/08.md`, 2 in `2026/12/13.md`, 4 in
  `2026/12/21.md`, 1 in `2026/12/22.md`). One more unquoted `cd` path appears
  in `CHANGELOG.md` (line 3108 at `4c3bac9`), and seven appear in immutable
  audit reports (`2026/12/09.md` ×3, `13.md` ×1, `16.md` ×3).
- **Code comment.** `src/app/aboutwindow.cpp:1492` says
  `See docs/PERFORMANCE.md, 2026-12-02.` It stays untouched: it still leads to
  the right place, and this work remains purely a docs and tools change.
- **Historical edit.** Commit `0aef02d` edited an earlier entry in
  `docs/PERFORMANCE.md` to record user acceptance of #381. That stays intact in
  the pre-split baseline; the append-only rule below is new and applies from
  the split onward.

## 2. Result

```text
docs/
  PERFORMANCE.md             Short front page: intro, replay note,
                             How to measure, archive & baseline lookup note,
                             Current baselines table (filled in step 2)
  performance/
    2026/12/02.md            All 2026-12-02 entries in original order
    …                        One append-only file per America/Phoenix day
    YYYY/MM/DD.md            Newest day at the split, then append-only
```

Design choices settled with the user:

- **No `INDEX.md`, no `MANIFEST.tsv`, no "Recent entries" list, no calendar.**
  - `docs/PERFORMANCE.md` replaces the old opening line ("Measurement log,
    newest last.") so it explains that new measurements go in today's
    `docs/performance/YYYY/MM/DD.md` (#587). It keeps **Replaying older
    commands** and **How to measure**, links to `docs/performance/`, and gives
    `grep -n '^## 20' docs/performance/*/*/*.md` for listing all entries in
    date order in bash and fish (#587; `grep -rn` follows filesystem order).
  - `docs/PERFORMANCE.md` includes a short note for readers arriving via an old
    pre-split audit link (`docs/PERFORMANCE.md#YYYY-MM-DD-…`): the date at the
    start of the anchor names the daily file `docs/performance/YYYY/MM/DD.md`
    (#587).
  - `docs/PERFORMANCE.md` names **both** `41e2413` (for December 9, 10, 12, and
    16 `PERFORMANCE.md:<line>` citations, before `b3b751a` added seven lines to
    the opening) and `<PERF_BASE>` (the parent of the step 1 commit, for
    December 24 line citations including `docs/audits/2026/12/24.md:713`), and
    notes that the December 6 citations match no committed version and must be
    found by their text (#586).
  - `docs/PERFORMANCE.md` adds a **Current baselines** table with columns
    `Area | Date | Commit | Entry` (linking to the daily entry; never copying
    numbers into the front page so they cannot go stale). The `Commit` column
    gives the base commit (short hash) and marks working-tree measurements
    explicitly (e.g., `<hash> (working tree)`), or says `unknown` when an older
    entry names no commit (#588). Filling this table is step 2, separate from
    the mechanical split in step 1; any area without a clear baseline says so
    explicitly.
  - `MANIFEST.tsv` is unnecessary because `tools/check-audits.py` splits
    `git show <PERF_BASE>:docs/PERFORMANCE.md` directly and checks exact byte
    prefixes against every daily file, which is stronger than checking hashes.

## 3. Links, replacements, and cutoffs

### Baseline replacements applied during the split

Two exact sets of replacements are applied to the baseline bytes during step 1
and listed explicitly in `tools/check-audits.py` so every other byte of every
imported daily file must match `git show <PERF_BASE>:docs/PERFORMANCE.md`
verbatim. Do not change `docs/PERFORMANCE.md` before step 1.

1. **Three internal links that break across daily files:**

| Daily file | Baseline line (`4c3bac9`) | Old link | Replacement |
| --- | ---: | --- | --- |
| `docs/performance/2026/12/05.md` | 4062 | `[#125](#2026-12-06-codex-gpt-6--memory-snapshot-storage-125)` | `[#125](06.md#2026-12-06-codex-gpt-6--memory-snapshot-storage-125)` |
| `docs/performance/2026/12/19.md` | 11048 | `[verification plan](plans/PLAN-DEFAULT-UPDATE-INTERVAL.md#verification-before-shipping)` | `[verification plan](../../../plans/PLAN-DEFAULT-UPDATE-INTERVAL.md#verification-before-shipping)` |
| `docs/performance/2026/12/23.md` | 14268 | `[the audit log](../AUDIT.md)` | `[the audit log](../../../../AUDIT.md)` |

2. **Seventeen home paths masked to `~/` (#589, user decision, 2026-12-24):**
   Replace the `/home/<user>/` home path with `~/` in the 17 lines of the log
   that have it (lines 4547 to 12685 at `4c3bac9`). All 17 are unquoted in
   command blocks, so the logged commands still work and the line count stays
   the same. List them in `tools/check-audits.py` as exact replacements with
   the expected count for each daily file (matching the `/home/<user>/` path
   pattern without writing the literal username into the public checker):

| Daily file | Expected count (`4c3bac9`) |
| --- | ---: |
| `docs/performance/2026/12/07.md` | 4 |
| `docs/performance/2026/12/08.md` | 6 |
| `docs/performance/2026/12/13.md` | 2 |
| `docs/performance/2026/12/21.md` | 4 |
| `docs/performance/2026/12/22.md` | 1 |

All other baseline days have count 0. Recount when step 1 starts (and inspect
any new measurement appended before step 1 for relative links, cross-day
`#anchor` links, or `/home/` paths). Afterwards `docs/performance/` must have
no path under `/home/`.

### Old links in immutable audit reports

Audit reports and the migration trace must not be edited.

- **Imported link (`docs/audits/2026/12/09.md:980`, baseline line 10941).** Its
  live replacement in the `docs/audits/INDEX.md` row for baseline line 10941
  cannot simply be edited on its own, because `check_links()` currently
  requires `INDEX.md` to contain the exact string in `EXCEPTIONS[10941]`
  (`docs/PERFORMANCE.md#2026-12-09-…`). Find that row by baseline line 10941
  (not by line number, which moves as new findings are added). In the same
  commit as the split:
  - Update the `docs/audits/INDEX.md` row for baseline line 10941 to link to
    `../performance/2026/12/09.md#2026-12-09-codex-gpt-6--processes-cgroup-ownership-watches-168172`
    (keeping the rows for baseline lines 13880 and 14582 pointing to
    `docs/PERFORMANCE.md`, since those two imported links have no anchor).
  - Separate the raw imported URL check (`EXCEPTIONS`) from the expected live
    replacement in `tools/check-audits.py` so the row for baseline line 10941
    in `INDEX.md` must use the new `docs/performance/2026/12/09.md#…` target
    when the performance archive is active, while pre-split commits and
    fixtures still match the old target.
- **Post-import anchored links (`2026/12/23.md`, `2026/12/24.md`, and any day
  added before step 1).** At `4c3bac9` the last anchored `PERFORMANCE.md#…`
  links are on line 1702 of `docs/audits/2026/12/23.md` (28 links) and line 899
  of `docs/audits/2026/12/24.md` (29 links). Because today's audit report can
  still grow before step 1 runs, **take the final cutoff line numbers
  (`PERF_MOVED_UNTIL`) from step 1's parent commit**, counting from line 1 of
  the full file (including the 834 imported lines on December 23).
  - In `check_links()`, decide per link while reading the source (before
    deduplicating targets), just as `MOVED` / `MOVED_UNTIL` does for the six
    moved plans: if a daily audit report links to `docs/PERFORMANCE.md#<anchor>`,
    `<anchor>` is not on `docs/PERFORMANCE.md`, and the line number
    `n <= PERF_MOVED_UNTIL.get(path, 0)`, extract the leading `YYYY-MM-DD` from
    `<anchor>` and resolve it to `docs/performance/YYYY/MM/DD.md#<anchor>`.
    Require that daily file and heading to exist.
  - Plain links to `docs/PERFORMANCE.md` (such as `2026/12/24.md:713`) and
    links to headings that remain on `docs/PERFORMANCE.md` (such as
    `#how-to-measure`) resolve directly on `docs/PERFORMANCE.md` without using
    the fallback.
  - `AUDIT.md`, `docs/audits/INDEX.md`,
    `docs/FINDING-RECONCILIATION-2026-12-23.md`, `docs/PERFORMANCE.md`,
    `docs/performance/*.md`, and any audit report line after the cutoff get no
    fallback.

### Editable files updated in step 1

Update the 40 anchored links (recounted from step 1's parent commit):

- `CHANGELOG.md` (34 anchored links; leave plain-text mentions of
  `docs/PERFORMANCE.md` untouched as history; also mask its single
  `/home/<user>/` path — line 3108 at `4c3bac9`, unquoted `cd` — to `~/` in the
  same commit per the user's 2026-12-24 decision on #589)
- `AGENTS.md` (1: L639)
- `PLAN.md` (1: the `xe` live-run link in Earlier status)
- `docs/WORKAROUNDS.md` (1: L482)
- `docs/plans/PLAN-GPU-PAGE.md` (1: L722)
- `docs/plans/PLAN-SOURCE-LAYOUT.md` (1: L5 `#source-layout-comparison` →
  `../performance/2026/12/18.md#source-layout-comparison`)
- `docs/audits/INDEX.md` (1: the row for baseline line 10941)

Leave `docs/plans/PLAN-AUDIT-CLEANUP.md:253` untouched (it is a backticked code
span in the historical proposal, not a link), leave the seven `/home/<user>/`
paths in the immutable audit reports of December 9 (×3), 13 (×1), and 16 (×3)
untouched (user decision, 2026-12-24), and leave `src/app/aboutwindow.cpp:1492`
untouched.

## 4. Checker (`tools/check-audits.py`)

Extend `tools/check-audits.py` rather than adding a second script. One command
already handles worktree, staged index (`:`), and `--commit REV` snapshots, and
already has to read `docs/performance/` for link checks.

1. **Snapshot loading.** Add `PERF_ARCHIVE = "docs/performance/"` to `FILES`
   and generalize `snapshot(None)` to walk every directory entry in `names`
   ending in `"/"`.
2. **Activation rule (no bypass on deletion).** Define `has_perf(snap)` as
   whether `snap` contains any `docs/performance/…` path.
   - Skip the performance-archive checks **only** when
     `not has_perf(files) and not has_perf(previous)` (commits before the split
     and pre-split fixtures such as `RegisterTest`).
   - If `has_perf(previous)` and `not has_perf(files)`, **fail** immediately
     (deleting `docs/performance/` must never pass).
   - If `has_perf(files)` and `not has_perf(previous)` (the split commit),
     require `previous["docs/PERFORMANCE.md"]` to match `PERF_BASE`
     (`sha256 == PERF_DIGEST`), and use the split baseline days as `old` (which
     still permits a complete new entry, such as step 1's checker timings, to
     be appended to the newest day or a later day in the split commit itself).
   - Reject any unexpected file under `docs/performance/` that does not match
     `docs/performance/YYYY/MM/DD.md`.
3. **Permanent baseline, redaction, and front-page checks (#589).** Whenever
   performance checks are active (on the split commit and every commit after):
   - Split `git show <PERF_BASE>:docs/PERFORMANCE.md` at `^## 20` (verifying
     `sha256 == PERF_DIGEST` and non-decreasing baseline dates, preserving day
     boundaries exactly as `split()` does for `AUDIT.md`), apply both the three
     exact link replacements and the 17 home-path replacements (verifying the
     exact expected count per daily file — 4, 6, 2, 4, 1, and 0 on all other
     days — without writing the literal username into the checker), and require
     every baseline daily file to exist in `files` and start with its exact
     expected baseline bytes. This guards imported history permanently, not
     just one commit at a time.
   - **Listed redactions for private data (#589).** Removing private material
     from a committed performance entry (either an imported baseline day or an
     entry added after the split) is allowed only with the user's OK and
     through an explicit redaction entry listed in `tools/check-audits.py`
     (file path, exact replacement rule without embedding private text verbatim
     in the public checker, and exact expected count). For baseline days, the
     rule is applied alongside the baseline replacements; for post-split
     entries, the rule is applied to `previous[path]` before the append-only
     prefix check when `previous[path]` still contains the unredacted bytes, so
     unlisted edits always fail while an approved redaction passes both on the
     redaction commit and under `--commit`.
   - **Reject paths under `/home/` (#589).** Require that no file under
     `docs/performance/` (imported baseline files after the split, or any new
     entry appended later) contains a path under `/home/` (e.g., matching
     `/home/[^/\s`"'<>)]+`).
   - Require `docs/PERFORMANCE.md` to contain **no** `## 20…` headings (so an
     agent appending a measurement to the front page out of habit fails the
     check).
4. **Shared append-only history check.** Factor the shared daily append-only
   logic out of `check_history()` and use it for both `docs/audits/` and
   `docs/performance/`:
   - `floor = max(old)` (the newest committed day in `previous`, or in the
     split baseline on the split commit).
   - Every file in `old` must remain present and start with its committed
     bytes; files strictly earlier than `floor` must stay byte-identical.
   - Modified or newly created daily files must have `path >= floor` and
     `stamp <= today` (America/Phoenix today locally; committer date in
     America/Phoenix for `--commit`). An entry written before midnight and
     committed after midnight still passes.
   - Appended bytes (`extra = blob[len(before):].decode()`) must end with `\n`,
     start with `## ` after leading newlines, and consist of complete entries
     whose headings match `## YYYY-MM-DD, <Agent> (<model>) — <title>` with
     date equal to the file's date and a non-empty body.
   - Across all daily files (imported and new), require the first entry to
     start on line 1, every `## ` heading's date (`lines[n-1][3:13]`) to match
     the file's date, and all level-two headings within a day to produce unique
     anchors (imported `2026/12/02.md` line 1 has no ` — <title>`, so the full
     `HEADING` regex applies to newly appended entries, just as in
     `check_history()`).
5. **Link checks.**
   - Index headings and `<a id="…"></a>` anchors from `docs/PERFORMANCE.md` and
     every `docs/performance/YYYY/MM/DD.md` file.
   - Validate all non-HTTP markdown links in `docs/PERFORMANCE.md` and in
     **all** `docs/performance/YYYY/MM/DD.md` files (old entries included).
   - Apply the `PERF_MOVED_UNTIL` cutoff fallback for old anchored
     `docs/PERFORMANCE.md#YYYY-MM-DD-…` links in daily audit reports (section
     3), and enforce the updated `INDEX.md` replacement for baseline line
     10941.
   - Fail with a clear message if `PERF_BASE` is missing from Git history (the
     same way `BASE` is checked).
6. **Tests (`tools/test-check-audits.py`).** Keep existing tests passing
   (updating `test_commit_uses_phoenix_day_and_parent` if `main()` loads both
   baselines) and add tests covering at least:
   - a commit before the split (passes with the old `INDEX.md` replacement for
     baseline line 10941 and no `docs/performance/`);
   - the split commit itself (passes with exact baseline parent, the three link
     replacements, and the 17 home-path replacements with exact per-day counts,
     both with and without an appended new entry on the newest or a later day;
     fails with wrong parent baseline, a missing/wrong replacement, an unmasked
     home path, or a wrong per-day replacement count);
   - a later append (same day, delayed commit after midnight, new day);
   - a changed or truncated old entry (both in imported baseline bytes and in
     post-split committed bytes), plus a listed redaction applied to a
     post-split committed entry (passes when exact, fails if the count is wrong
     or other bytes change);
   - a new appended entry containing a path under `/home/` (fails);
   - a deleted `docs/performance/` folder and a deleted or renamed daily file;
   - a `## 20…` entry added to `docs/PERFORMANCE.md`;
   - a backdated entry (edit to an older day, creation before `floor`), a
     future date, a heading date/file mismatch, a malformed new heading, and a
     duplicate level-two heading within a day;
   - an old-style anchored audit link at its cutoff (passes, and fails if the
     target heading is missing), one line after its cutoff (fails), on a later
     day (fails), and in `INDEX.md` or `AUDIT.md` (fails);
   - a broken link inside `docs/PERFORMANCE.md` or a daily performance file,
     and the `INDEX.md` row for baseline line 10941 still pointing to the old
     `docs/PERFORMANCE.md#…` after the split (fails).

## 5. Workflow and agent instructions

Update every reference to `docs/PERFORMANCE.md` in `AGENTS.md` in step 1 (#583):

- **Read first (item 4, L95–96):** keep pointing to `docs/PERFORMANCE.md` for
  how to measure and the current baselines table.
- **Read first (note below the list, L101–102):** currently says "Record
  sampling and painting baselines in `docs/PERFORMANCE.md` before changing
  code." Update to record them in `docs/performance/YYYY/MM/DD.md` (and link
  current baselines from `docs/PERFORMANCE.md`).
- **Layout (L154):** document `docs/PERFORMANCE.md` (front page: how to
  measure, replay note, baseline commit, and current baselines) and
  `docs/performance/YYYY/MM/DD.md` (append-only daily measurement logs,
  validated by `tools/check-audits.py`).
- **Claims (L291):** `shared` covers `docs/PERFORMANCE.md` outside the Current
  baselines table. Appending a measurement to today's
  `docs/performance/YYYY/MM/DD.md` and updating the Current baselines row that
  your measurement replaces stay claim-free.
- **Finishing a session (L311), Audits / Evidence (L393), and Performance rules
  (L408):**
  - Append new measurements to today's America/Phoenix file
    `docs/performance/YYYY/MM/DD.md` with a unique
    `## YYYY-MM-DD, <Agent> (<model>) — <title>` heading.
  - Committed daily performance files are append-only. Put corrections in
    today's file and link the original entry. Removing private material from a
    committed entry requires the user's OK and an explicit redaction entry in
    `tools/check-audits.py` (#589).
  - Write home paths as `~/` rather than paths under `/home/` (#589; enforced
    by `tools/check-audits.py`).
  - **Current baselines upkeep (#588):** whoever measures an area that has a
    row in `docs/PERFORMANCE.md`'s Current baselines table must update that row
    to the new entry (using the base commit, marking working-tree runs
    explicitly) or state in the measurement entry why the previous baseline
    stays.
  - Audit reports, `CHANGELOG.md` entries, and session summaries link directly
    to `docs/performance/YYYY/MM/DD.md#…`; audits check numbers in
    `docs/performance/YYYY/MM/DD.md` (and `docs/PERFORMANCE.md` for baselines
    and how to measure).
  - Run `python3 tools/check-audits.py` after adding or updating performance
    records (and `python3 tools/test-check-audits.py` after changes to the
    checker).
- **Checks (L597):** currently says "Performance measured and recorded in
  `docs/PERFORMANCE.md` (Performance rules)". Update to record measurements in
  `docs/performance/YYYY/MM/DD.md` and update the matching Current baselines
  row in `docs/PERFORMANCE.md` (or state in the entry why the previous baseline
  stays) (#583, #588).
- **Test machine facts (L639):** update the `[live run]` link to
  `docs/performance/2026/12/24.md#2026-12-24-claude-code-claude-opus-56--first-live-run-on-intels-xe-driver`.

Update `docs/README.md`:

- Now (with this plan): add `Performance layout` under **Project upkeep** as
  `Planned`.
- Step 1: update `Performance` under **Used all the time**, add a bullet for
  `docs/performance/` under **History**, and mark this plan `Split done,
  baselines pending`.
- Step 2: mark this plan `Done`.

## 6. Steps

One commit per step. No application code changes.

0. **Audit and commit this plan.** Have another agent audit this plan, apply
   any fixes, and commit `docs/plans/PLAN-PERFORMANCE-LAYOUT.md`, its
   `docs/README.md` line, and the audit records with the user's OK. Nothing is
   moved or split yet.
1. **Mechanical split, link updates, checker, and docs.**
   - Take the baseline when step 1 starts: `<PERF_BASE>` is the parent of the
     split commit. Capture its full commit hash, byte size, and SHA-256
     (`PERF_DIGEST`) from `git show <PERF_BASE>:docs/PERFORMANCE.md`. Recompute
     day count, entry count, internal links, per-day `/home/` path counts,
     editable incoming link counts, and `PERF_MOVED_UNTIL` cutoff lines. If
     `docs/PERFORMANCE.md` or any audit report changes before the split commit,
     take the baseline, cutoffs, and counts again. Do not change
     `docs/PERFORMANCE.md` before step 1.
   - Run a small verification script kept in `build/performance-layout/` before
     making edits to record every file, heading/`<a id>`, and markdown link
     across the repository (including `CHANGELOG.md`, `PLAN.md`,
     `docs/WORKAROUNDS.md`, and `docs/plans/`).
   - Split `docs/PERFORMANCE.md` at `^## 20` into
     `docs/performance/YYYY/MM/DD.md`, preserving exact bytes except for the
     three documented link replacements and the 17 home-path replacements
     (user decision, 2026-12-24).
   - Replace `docs/PERFORMANCE.md` with the short front page: rewritten intro
     (dropping "Measurement log, newest last."), replay note,
     `## How to measure`, archive pointer with
     `grep -n '^## 20' docs/performance/*/*/*.md`, the old-link landing hint,
     the historical line-lookup note naming both `41e2413` and `<PERF_BASE>`
     (plus text lookup for December 6), and an empty `## Current baselines`
     section for step 2.
   - Update the editable anchored links (section 3), mask the single home path
     in `CHANGELOG.md` to `~/` (#589, user decision, 2026-12-24), and update
     `AGENTS.md` and `docs/README.md`.
   - Extend `tools/check-audits.py` and `tools/test-check-audits.py` (section
     4).
   - Measure `tools/check-audits.py` before and after the checker change (#585,
     the same way the docs move measured it in the `2026-12-24, Codex (GPT-6) —
     Documentation move checker` entry), pinned on one P-core with machine
     state noted, because the checker now also splits and scans the 827 KB
     performance log. Record that measurement in today's
     `docs/performance/YYYY/MM/DD.md` (if included in the split commit, it goes
     after the baseline bytes for that day or in a new later daily file).
   - Run the verification script and checker checks (section 7), have the split
     audited, and commit with the user's OK.
2. **Fill in the Current baselines table.**
   - Review the latest valid measurements per area (such as Startup,
     Applications idle/sampling/resize, Processes, CPU Total & Per core /
     clocks / background, Memory, Disk, Network, GPU AMD & Intel i915/xe, App
     control, Preferences & helper).
   - Populate `## Current baselines` in `docs/PERFORMANCE.md` (`Area | Date |
     Commit | Entry`) without copying numbers, giving the base commit and
     marking working-tree measurements explicitly (or `unknown` when an older
     entry names no commit) (#588). Where an area has no clear baseline, say so
     in the table.
   - Update `docs/README.md` (plan state → `Done`), run
     `python3 tools/check-audits.py`, have the baseline choices reviewed, and
     commit with the user's OK.

## 7. Checks

The script in `build/performance-layout/` verifies both the staged index and
the working tree after step 1:

- **Byte-for-byte preservation and home-path masking (#585, #589).** Each
  baseline daily file under `docs/performance/YYYY/MM/DD.md` must **start
  with** its exact expected baseline bytes (with the three documented link
  replacements and the per-day home-path replacements applied). Undoing both
  sets of replacements on the baseline prefixes (checking the exact expected
  replacement count per daily file) and prepending lines 1–46 of
  `<PERF_BASE>:docs/PERFORMANCE.md` must reproduce
  `git show <PERF_BASE>:docs/PERFORMANCE.md` byte for byte. Any bytes after the
  baseline prefix on the newest baseline day — or in a newly created later
  daily file — are allowed only when they are complete, valid appended
  measurement entries (such as step 1's checker timings). Afterwards
  `docs/performance/` must contain no path under `/home/`, and the single home
  path in `CHANGELOG.md` must be masked to `~/`.
- **Every markdown link before and after (#584).** Because
  `tools/check-audits.py` does not scan `CHANGELOG.md`, `PLAN.md`,
  `docs/WORKAROUNDS.md`, or `docs/plans/`, the script compares every markdown
  link across all tracked Markdown files before and after step 1 (following
  `PLAN-DOCS-LAYOUT.md` section 5):
  - **Old performance links in immutable audit reports** (57 at `4c3bac9` in
    `2026/12/23.md` and `2026/12/24.md`, plus any added before `<PERF_BASE>`,
    recounted when step 1 starts) keep their old `../../../PERFORMANCE.md#…`
    path on purpose. Follow them through `PERF_MOVED_UNTIL` to
    `docs/performance/YYYY/MM/DD.md#<anchor>` just as `tools/check-audits.py`
    does, and verify each resolves to the same heading as before.
  - **Old moved-plan links from the 2026-12-24 docs move** (28 links: 24 in
    `2026/12/23.md` and `2026/12/24.md`, 4 in
    `docs/FINDING-RECONCILIATION-2026-12-23.md`) keep their old
    `docs/PLAN-*.md` path; follow them through `MOVED` / `MOVED_UNTIL` just as
    `tools/check-audits.py` does.
  - **Links that already led nowhere before step 1** must be the exact same
    seven as in `PLAN-DOCS-LAYOUT.md` section 5 (none newly broken): four in
    imported audit text (`docs/audits/legacy-status.md:576`,
    `docs/audits/2026/12/09.md:980`, `docs/audits/2026/12/11.md:8`,
    `docs/audits/2026/12/11.md:710`), one example each in `AGENTS.md` (in
    inline backticks) and `docs/plans/PLAN-AUDIT-CLEANUP.md` (in a fenced
    template block), and one in `PLAN.md` to an untracked file under `build/`.
    (If the script ignores inline backticks and fenced code blocks, only the
    four imported audit links and the `build/` link remain.)
  - **Planned new links added by step 1** are explicitly allowed as additions
    and must all resolve to real tracked files, directories, or headings: the
    `docs/performance/` link (and any front-page archive note link) in
    `docs/PERFORMANCE.md`, the `performance/` link under History in
    `docs/README.md`, any updated/added links in `AGENTS.md`, and the new
    session/measurement links in `PLAN.md`, `CHANGELOG.md`, step 1's checker
    timing entry in `docs/performance/YYYY/MM/DD.md`, and step 1's audit report
    (if included in the commit).
  - **Every other existing link** (including all updated editable links and the
    three fixed links inside `docs/performance/`) must resolve to the exact
    same target file and heading/`<a id>` as before (with moved entries
    resolving to `docs/performance/YYYY/MM/DD.md#<anchor>`), with no links lost
    or added by accident.
- **Unchanged boundaries.** `src/` is untouched (including
  `src/app/aboutwindow.cpp:1492`); `docs/FINDING-RECONCILIATION-2026-12-23.md`
  is unchanged; daily audit files are unchanged except for any new audit report
  appended at the end.
- **Checker and tests.**
  - `python3 tools/check-audits.py` passes on staged files and working tree.
  - `python3 tools/test-check-audits.py` passes all tests.
  - `python3 tools/check-audits.py --commit <rev>` passes on pre-split commits
    (including `6c8c60c`, `4c3bac9`, and `<PERF_BASE>`), on the split commit,
    and on step 2.

## 8. Not part of this

- **Shortening `PLAN.md` or splitting `CHANGELOG.md`.** Separate future work.
- **Changing `src/app/aboutwindow.cpp:1492` or any C++/CMake file.** This stays
  a docs and tools change.
- **Rewriting Git history.** Keep all prior revisions (including `0aef02d` and
  `<PERF_BASE>`) reachable.
