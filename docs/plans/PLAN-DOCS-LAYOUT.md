# Plan: organize `docs/`

Status: **done, 2026-12-24.** Written by Claude Code (Claude Opus 5.6) over
`f686f14` at the user's request and audited by Codex (#577 to #579,
`docs/audits/2026/12/24.md`). The user said to go ahead on 2026-12-24. The
plans and handoffs are in their folders, the README is there, and ten openings
are corrected (`build/docs-layout/openings.json`). Not checked by another agent.
The rest of this file is the plan as audited.

## 1. Today

At `f686f14`, `docs/` has 81 files side by side, plus `audits/`, which was organized on
2026-12-23 and stays as it is.

| Files | Count | Size |
| --- | ---: | ---: |
| `HANDOFF-*.md` | 54 | 0.48 MB |
| `PLAN-*.md`, without this one | 23 | 0.58 MB |
| `PERFORMANCE.md` | 1 | 0.83 MB |
| `FINDING-RECONCILIATION-2026-12-23.md` | 1 | 0.27 MB |
| `WORKAROUNDS.md` | 1 | 0.07 MB |
| `NEXT-WORK.md` | 1 | under 1 KB |

- **Too many files in one place.** Two of three are handoffs: instructions for
  one work step, of little use once it's done. Most of the rest are plans.
- **No list** says what there is or which plans still matter.
- **Some openings are out of date.** `PLAN-TEMPERATURE-COLOURS.md` and
  `PLAN-APP-CONTROL.md` say "Not built", and `PLAN-GPU-PAGE.md` says "No UI or
  application caller yet". All three are in the app.

## 2. Result

```
docs/
  README.md          new: what is where, and the state of every plan
  PERFORMANCE.md
  WORKAROUNDS.md
  NEXT-WORK.md
  FINDING-RECONCILIATION-2026-12-23.md
  plans/             new: all 24 plans, with this one
  handoffs/          new: all 54 handoffs
  audits/            unchanged
```

That leaves five files at the top. Files keep their names, so a search for an
old name still finds them. Nothing is deleted.

## 3. Links in the audit reports

Audit reports and the migration trace must not be edited. They have 28 links to
six of the plans: app control (15), workarounds (6), hidden app memory (3),
Preferences (2), AMD CPU power (1) and temperature colours (1). After the move
those links lead nowhere when clicked, and `tools/check-audits.py` would fail
on them.

- **The checker learns the new place, for these 28 links only (#577).** It gets
  the six file names and the last line with such a link in each source: the
  trace 164, December 23 1659, December 24 756. Reports only grow at the end,
  so no later link can count as old, not even one added the same day.
  - It decides for each link while reading the source, before links to the
    same place are merged into one, as `check_links()` does today. The line
    numbers count from the top of the file. `check_links()` skips the imported
    part, so its lines have to be added (834 on December 23).
  - The old path comes first. Only if it's missing in the version being
    checked (commit, staged or working tree) is `docs/plans/` tried in that
    same version. Headings and line numbers are checked in the file it found.
  - The register, the index and later reports get no exception. The four
    imported links keep their own.
- **Until the move, new reports name the six plans in plain text,** not as
  links.
- **The README** has working links to all plans, and says that older reports
  link to the old place.
- **Not chosen: small files left at the six old paths** that point to the new
  ones. The old links would work, but six files would stay in `docs/`.

No audit report or trace links to a handoff. `PERFORMANCE.md`,
`WORKAROUNDS.md` and the trace stay, because reports link to them as well.

## 4. Steps

One commit for each step. The app's code doesn't change.

0. **Commit this plan** and its audit records where they are (#578). Then all 78
   files are in Git before the move.
1. **Move the plans and handoffs.**
   - Codex found no handoff still in use on 2026-12-24. Look again in
     `PLAN.md` if other work has started since.
   - Write the list of files and links for section 5.
   - `git mv` the 24 plans and 54 handoffs.
   - Fix the links, 53 at the first audit: 25 in `PLAN.md` (22 to plans, 3 to handoffs), 9 in
     `CHANGELOG.md`, one each in `AGENTS.md`, `PERFORMANCE.md` and
     `WORKAROUNDS.md`, 13 that lead out of plans, and 3 in
     `HANDOFF-DEFAULT-UPDATE-INTERVAL.md`. Seven links between plans stay as
     they are. Count again first, because new entries add more (54 at the
     recheck).
   - Update the paths named in the text of `AGENTS.md`, `WORKAROUNDS.md`, the
     plans, and the parts of `PLAN.md` that aren't status history, such as the
     order of work. Leave plain mentions in `CHANGELOG.md`, `PLAN.md`'s
     history, `PERFORMANCE.md`, the audits and the handoffs. They're history.
     Leave paths that belong to other repositories.
   - Teach `tools/check-audits.py` the 28 old links (section 3), with tests for:
     an old and a new link to the same place in one daily file, the index
     using the old path, a plan that isn't one of the six, the plan missing
     in both places, a heading that doesn't exist, a line past the end, a
     commit before the move, the move itself, a later report, and staged
     files that differ from the working tree.
   - In `AGENTS.md`, update the Layout section and say that new plans go in
     `docs/plans/` and new handoffs in `docs/handoffs/`.
2. **Write `docs/README.md`.**
   - Start with the documents used all the time, then the plans grouped by
     subject: pages, sampling and hardware, app control and settings, project
     upkeep.
   - One line for each plan: link, what it covers, and its state (built,
     partly built, postponed). Take the state from `PLAN.md`, the changelog
     and the source, not from the plan's opening. `PLAN-AMD-CPU-POWER.md` is
     only partly built, and `PLAN-AUDIT-CLEANUP.md` is still the guide for
     the counting rules.
   - For handoffs, link the folder and don't list each one.
   - Add to `AGENTS.md`: a new plan, or one whose state changes, gets its line
     updated in the same change.
3. **Correct the openings** of plans that are wrong about their own state.
   List the sentences with their old and new text first, for section 5. Change
   only those, and keep the number of lines. Known so far: app control, GPU
   page and temperature colours. Look at AMD CPU temperature, background
   graphs, network page and screenshot decoration too. The trace cites
   line 115 of `PLAN-TEMPERATURE-COLOURS.md` and line 204 of
   `PLAN-PREFERENCES.md`, and the checker wouldn't notice if they shifted
   (#579).

## 5. Checks

A link that leads to some file isn't proof that it's the right one (#579). So a
small script, kept in `build/docs-layout/`, writes down every file, link and
heading before the move and compares them after each step, in the staged files
and in the working tree:

- **Files:** all 78 are at the expected new path with the expected name, and
  none is left at the old one. Git's own rename count isn't used, because it
  only goes by similarity.
- **Contents:** after steps 1 and 2, every moved file is the same as before,
  apart from the planned changes to links and paths. After step 3, the listed
  opening sentences may differ too, with the same number of lines. Anything
  else fails. The one exception is the status at the top of this plan, which
  says how far the work is.
- **Links:** every link leads to the same file and heading as before, with the
  new path, and none is missing or added by accident. The 28 old links are
  followed as in section 3.
- **Headings and marks** such as `source-layout-comparison` are all still there.
- **Cited lines:** the two lines from step 3 of section 4 have the same text.
- **History:** compared with `HEAD`, including staged changes, the trace is the
  same and the daily reports have only new entries at the end.
- **Links that already led nowhere** are the same seven as before: four in
  imported audit text, one example each in `AGENTS.md` and
  `PLAN-AUDIT-CLEANUP.md`, and one in `PLAN.md` to a file in `build/`. That
  one exists here but isn't in Git, so the script goes by Git's list of files.
- **README, after step 2:** every plan is in it exactly once, and every link in
  it works, also the one to the handoffs folder.

`python3 tools/check-audits.py` and `python3 tools/test-check-audits.py` pass
after every step, and `--commit` passes for the commits before the move.

## 6. Not part of this

- **Splitting `PERFORMANCE.md`** (14,882 lines). It's the largest file, but
  audit reports link to it 53 times, nearly always to a heading. Moving old
  entries out would break those links, so it needs a plan of its own.
- **Shortening `PLAN.md`.** About 3,700 of its 4,100 lines are earlier status
  notes. That's worth doing, but it isn't in `docs/`.
- **Deleting handoffs.** Audits and the changelog name them as evidence.

## 7. For the user to decide

Whether to go ahead. Decided: the plans get their own folder (user,
2026-12-24). The only cost is the 28 old links in section 3.
