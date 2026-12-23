# Plan: clean up `build/`

Status: **done, 2026-12-23.** Written by Claude Code (Claude Opus 5.6) at
`9185030`, audited by Gemini (Gemini Neon) without findings, and run by Claude
Code at the user's word. The rest of this file is the plan as audited.

Result: 27,181 files and the one known link deleted, nothing else. `build/`
went from 29 GB to 3.8 GB. All 33,186 evidence files are still there.

## Goal

`build/` holds 29 GB, nearly all of it compiled output of old tests. Remove
that, about 25 GB, and keep the evidence that `docs/PERFORMANCE.md`,
`PLAN.md`, `AUDIT.md`, `CHANGELOG.md` and the handoffs point to.

`AUDIT.md` needs a cleanup as well. That is separate and not part of this plan.

## Files to audit

Both are in ignored `build/cleanup/`:

- `cleanup.py`: the rules and the deletion.
  SHA-256 `083f3b8b0f16be54fe59789d900c6d3aac7ac0676c5f889cfad210be4e86dd20`
- `delete-list.tsv`: the 27,181 files it would delete, with size, time (ns),
  class and path.
  SHA-256 `c0cf1f0e060a853e20ac5ccd73f6da896329c2a569d7544c6fbb8af32b7424ad`

`cleanup.py list` only reads `build/` and writes the list. **Don't run
`cleanup.py delete` on the real `build/` during the audit**: it can't be undone.
Write new lists and test files outside `build/`.

## What goes

Only regular files in top folders that aren't kept whole (next section):

| Class | Rule | Files | Size |
| --- | --- | --- | --- |
| `compiled` | Starts with the ELF magic: programs, `.so`, `.o` | 9,686 | 23,363 MB |
| `static-library` | Starts with the `ar` magic | 294 | 921 MB |
| `generated` | Below a folder with a `CMakeCache.txt`, and in `CMakeFiles/` or `*_autogen/`, or a Ninja, CTest or CMake file named in `GENERATED` | 17,201 | 970 MB |

Links to a deleted file go too. One is known: `menu-step2/ptm-menu-input`.
Folders go only if the deletion emptied them. Folders that were already empty
stay, because they can be part of a test fixture.

## What stays

- Kept whole: `release`, `system`, `asan` (in use, `AGENTS.md`), `pools-vm`
  (`tools/pools-vm/` needs it), `gpu-plan-audit` (reference sources) and
  `cleanup`. 2.9 GB, of which `asan` is 2.3 GB.
- Kept whole because a file in them changed on 2026-12-23: `audit510`,
  `audit523`, `disk2`, `recheck509`, `recheck513`, `recheck518`, `recheck520`,
  `recheck521`, `recheck522`, `recheck527`, `recheck528`. 105 MB.
- In the other folders, everything not in the table above: logs, scripts,
  probe sources, results, screenshots, and each `CMakeCache.txt` as the record
  of how a build was configured. 762 MB.
- Loose files directly in `build/`, and files that can't be read.

## What is lost

- The deletion is permanent. `build/` isn't in git and has no backup.
- The documents name 52 of the files, mostly before and after test programs.
  Their recorded numbers stay, but the old commands need a rebuild first. Some
  were built from uncommitted code and can't be rebuilt exactly.

## Steps

1. Check that every row of the Claims table says `nobody`. Claim `shared`.
2. Make a new list and compare it with the audited one. Explain every
   difference before going on:

   ```bash
   cd ~/Files/Archive/projects/platinum-task-manager/platinum-tm
   python3 -I build/cleanup/cleanup.py list build build/cleanup/delete-list-new.tsv
   diff build/cleanup/delete-list.tsv build/cleanup/delete-list-new.tsv
   ```

3. With the user's word, delete:

   ```bash
   python3 -I build/cleanup/cleanup.py delete build build/cleanup/delete-list.tsv
   ```

   The script stops before the first deletion if a program from `build/` is
   running, or if any listed file is gone, has another size or time, or is no
   longer selected by the rules.
4. Check the result:
   - Run `list` again. It selects nothing, and the count of evidence files is
     unchanged.
   - `cmake --build` has no work to do in `build/release`, `build/asan` and
     `build/system`.
   - `ctest --test-dir build/release --output-on-failure` passes.
   - `build/system/platinum-task-manager` still matches the installed program.
5. Add the rule below to `AGENTS.md`, a `CHANGELOG.md` entry and the `PLAN.md`
   status. Clear the claim. Commit only when the user asks.

Proposed rule for `AGENTS.md`, Audits:

> When a finding is verified, delete the compiled files and build trees made
> for it in `build/`. Keep the logs, scripts, probe sources and results that
> the documents name.

## Checked so far

- On a small made-up `build/`, `delete` removed the listed files and the
  dangling link. It kept evidence, `CMakeCache.txt`, an empty fixture folder, a
  `CMakeFiles` folder outside a build tree, and the recent and in-use folders.
- There it also refused a file changed after listing, and a running program.
- In an earlier dry run with nearly the same rules, the only source-like files
  selected were ones CMake and Qt generate.
- The installed program equals `build/system` and has no library path into
  `build/`.
- Not tested: `delete` on the real folder.

## Questions for the auditor

1. Does the list hold anything that isn't compiled or generated?
2. Does a kept folder, a script in `tools/` or `tests/`, or open work in
   `PLAN.md` still need a listed file?
3. Is any "before" program worth keeping, because an open finding still needs
   it for a comparison?
4. Can `delete` remove anything outside `build/`, or anything not on the list
   other than links to listed files and folders it emptied?
5. Is the cutoff date enough to protect work in progress?

Record the result in `AUDIT.md` as usual.
