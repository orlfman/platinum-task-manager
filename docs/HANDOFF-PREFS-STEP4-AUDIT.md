# Hand-off: audit the CPU power switch plan (Preferences step 4)

Written 2026-12-16 by Claude Code (Claude Opus 5.5) for Codex, at the user's
request ("start step 4 plan"). **Audit only: no app code, no commits.**
Record findings in `AUDIT.md` as usual, then hand back.

## What changed

`docs/PLAN-PREFERENCES.md` **fifth revision**: §4.0 (common rules, with a
stated threat model), §4.2 (the CPU power switch), §4.3 (running as root,
the result channel) and §7's test isolation and power switch cases. §4.1
(hardware counters) is deliberately not revised; it waits for precise
clocks.

The user decided (2026-12-16, PLAN decision 38): **Turn Off removes this
app's udev rule and takes effect after the next restart.** It never
changes live permissions back. That removes the per-zone restore and its
record, which is where most of #288 and #290 came from.

## Please check

1. Whether the revision closes, for the CPU power row, each of: #287
   (test isolation, now argued from "tests never run as root; only the
   real pkexec is dangerous; it isn't linked into tests"), #288 (expected
   state with nonce, zone inodes and file state; publication with
   `ln -T`; intact-file rules; leftovers; interruption boundaries), #290
   (both prefixes in the rule; inode identity; no restore), #291 (one
   result channel on fd 3, certain and uncertain outcomes, status order),
   #292 (the §4.2 state table, a way out in every state of ours), #311
   (unique rule basename, every udev loader directory checked). Mark each
   fixed in plan, partly or open, with reasons.
2. **The threat model in §4.0.** It deliberately doesn't defend against a
   concurrent root process. Say if that leaves a real gap for an
   unprivileged attacker or for an ordinary system (package manager,
   udev, systemd-tmpfiles) that should be handled.
3. **Facts to verify on this machine or in upstream source** (pinned
   versions, as before): `/run` is root-only here and on common distros;
   GNU `ln -T` refuses an existing target, a directory and a symlink to a
   directory; udev's rules directories and same-name replacement;
   `udevadm control --reload` without a trigger leaves existing devices'
   modes alone; sysfs gives a re-created zone's `energy_uj` a new inode;
   `exec 3>&1 1>&2` survives pkexec (pkexec passes stdout through to the
   child, fd 3 is created inside the child); the udev rule text matches
   only top-level package zones of both prefixes (use the fixture trick
   from the earlier audits: no real udev).
4. **Every row of the §4.2 state table** is reachable and has the right
   buttons, and every interruption point lands in one of them.
5. Anything simpler that would be as safe.

## Don't

- Don't run pkexec, udevadm with root, or change anything in `/etc`,
  `/run` or `/sys` on this machine (AGENTS.md: agents never run the real
  actions). Scratch experiments go under a private temporary directory
  as the normal user.
- Don't change `docs/PLAN-PREFERENCES.md`; findings go in `AUDIT.md`.

## Deliver

`AUDIT.md` entry with each finding's status and any new findings,
`CHANGELOG.md` entry, `PLAN.md` status, Claims cleared.

## Re-audit of the sixth revision (2026-12-16)

Codex's audit (#324, #325 new; #287, #288, #290, #291, #292, #311
partly) and Gemini's check of it are answered in the **sixth revision**
of `docs/PLAN-PREFERENCES.md` §§4.0, 4.2, 4.3 and 7. Same rules as above:
audit only, no real actions, findings in `AUDIT.md`.

What changed, mostly by taking Codex's "simplify first":

- **Dropped:** the off marker in `/run` (rows 3 and 7 are gone; the
  result message and Details carry the restart note) and Show commands
  (#324; Details describes the action, path and content instead, and for
  conflicts names the paths and why).
- **#288:** staging with `set -C` and the nonce name, `mv -T
  --update=none-fail` (`RENAME_NOREPLACE`, coreutils ≥ 9.3, fails closed),
  `sync` of file and directory; an installation ID in the rule;
  expected state now includes zone modes and the rule ID, and Turn Off is
  independent of zones; leftover cleanup only for an exact name pattern
  and content.
- **#325:** lock checks on `/run` and the lock path before opening,
  `umask 077`, append mode, descriptor checks, 0600 root.
- **#290:** `chmod` through `/proc/self/fd/N` on a descriptor whose inode
  was checked, recheck after; Turn On needs a non-empty complete set; the
  "now: selected set, at restart: both prefixes" difference stated.
- **#291:** `PTM-PREFLIGHT` for refusals before START, START write
  failure exits before changes, fd 3 closed for tools, paired codes only
  0/3/4/5/6, 126/127 only on a normal exit with no output, stdout capped,
  status 5 vs 6 redefined (6 = any change left), `privilegesChanged()`
  after 0, 6 and uncertain outcomes.
- **#292:** new nine-row state table with "couldn't inspect" first; the
  real round trip restarts before checking that Power is gone.
- **#311:** positive absence (`-e` or `-L`), unreadable loader directory
  fails closed, checked on every action; a namesake with our rule intact
  deliberately gets no Turn Off (reason in §4.2).
- **#287:** no_new_privs and no capabilities in every test runner,
  owner check bound to the test UID in the test unit only, bindings
  rejected before launch, `env -i` fake pkexec, empty `PATH` in the script;
  symlinked tool entries allowed when their resolved targets and
  directories pass the ownership checks.

Please mark each of #287, #288, #290, #291, #292, #311, #324, #325 for the
CPU power row (fixed in plan, partly, open), check the new state table
and interruption list the same way as before, and say whether the
deliberate choices (no Turn Off on a name conflict; no defence against a
concurrent root writer) are acceptable.

## Re-audit of the seventh revision (2026-12-16)

The sixth-revision re-audit (Codex; Gemini's check) is answered in the
**seventh revision** of `docs/PLAN-PREFERENCES.md` §§4.0, 4.2, 4.3 and 7.
Same rules: audit only, no real actions, findings in `AUDIT.md`.

**The big change (user's decision and install spec, 2026-12-16):** the
root step is no longer a shell script. It's a small compiled helper,
installed root-owned (`root:root 0755`, never setuid) at a compile-time
path (`/usr/local/libexec/platinum-task-manager-helper` for local builds),
installed by the user with one root command; the app refuses to call
pkexec unless the helper and every parent directory are root-owned and
not group or world writable. It uses `renameat2(RENAME_NOREPLACE)` with no
fallback, `O_EXCL | O_NOFOLLOW` creation, `fstatat` with real errno,
`fchmod`/`fstat` on descriptors, `fsync` of file and directory, `flock` on
a 0600 root file, and `posix_spawn` of `udevadm` with an empty
environment. The core is tested in process against a fixture directory
with injectable system calls; no test launches the helper or pkexec.

Also: statuses reduced to 0/3/4/6 (4 = before any change, 6 = after);
one step order (preflight, START, lock, expected state, changes, result);
a fresh whole-set selection after the grants; Turn On disabled above 64
zones; the namesake exception made explicit; row 7 reworded to
"Readable now, no rule from this app"; staging debris never swept;
missing rules directory refused; stale Show commands text removed.

Please mark each of #287, #288, #290, #291, #292, #311 and #326 for the
CPU power row, check the table and interruptions again, and look hard at
the helper itself: its install and path check, what it trusts from argv
and environment, how the shared QtCore selection unit behaves when run as
root, and whether anything in it could be pointed at a file outside the
fixed directories.

## Re-audit of the eighth revision (2026-12-16)

The seventh-revision re-audit (Codex; Gemini's check and its pure-C++
recommendation) is answered in the **eighth revision** of
`docs/PLAN-PREFERENCES.md` §§3, 4.0, 4.2, 4.3 and 7. Same rules: audit
only, no real actions, findings in `AUDIT.md`.

- **User decision:** the whole app is installed system-wide (`/usr/local`
  for local builds, `/usr` for packages); the helper is part of the
  normal install, so the separate CMake component is gone. Root uninstall
  only removes manifest entries inside the prefix and on a fixed list.
- **Helper:** pure C++20, no Qt, no RPATH/RUNPATH; plain `main` clears
  the environment, no locale, requires EUID 0. Selection rules move to a
  record-based pure C++20 unit shared with `cpudata.cpp` and the window;
  each side has its own reader.
- **#327:** closed argv grammar written out in full (protocol version,
  action, nonce, ID, zone/inode/mode with ranges, counts, one prefix);
  argv never supplies a path component; `openat2` with `RESOLVE_BENEATH |
  RESOLVE_NO_MAGICLINKS | RESOLVE_NO_XDEV` from a pinned `/sys` for every
  sysfs read, pinned zone directories, no `/proc` fallback, PREFLIGHT
  without `openat2`; `RESOLVE_NO_SYMLINKS` plus per-component ownership
  for `/etc/udev/rules.d`, `/run` and loader directories, `/lib` →
  `usr/lib` handled explicitly; `udevadm` opened `O_PATH` and run with
  `execveat`.
- **#328:** exact helper check (owner 0, group 0, mode 0755, regular,
  path components, known top-level aliases), pkexec 4755 as the only
  set-ID exception.
- **#288:** cleanup only after a successful exclusive create, full
  read/write loops, special files rejected before reading, errno-specific
  publication outcomes with verification for ambiguous ones.
- **#290:** baseline defined: same prefix and exact `zone@inode=mode` set
  from a fresh selection under the lock and again at the end; the other
  prefix isn't compared.
- **#291:** statuses 0/4/6 only (3 dropped too), mapping written out;
  fork + `execveat` + exact `waitpid` with normal exit 0.
- **#292:** "Rule installed · Off now" / "· Partly on now", no boot
  promise; Turn On disabled with a reason for a missing rules directory,
  an unsafe helper or more than 64 zones; stale §3 wording fixed.
- **#311:** dangling final link vs intermediate errors made explicit, in
  the plan and §7.

Please mark #287, #288, #290, #291, #292, #327 and #328 for the CPU power
row, recheck the table (now ten rows) and interruptions, and look at the
system-wide install itself: what it means for the trust chain, the
uninstall restriction and the migration from `~/.local`.

## Check of the ninth revision and the two build hand-offs (Gemini only, 2026-12-16)

**For Gemini (Neon 4, High).** To save Codex usage (user, 2026-12-16),
this last plan check is Gemini's alone. Same rules: audit only, no real
actions, findings in `AUDIT.md`.

The ninth revision of `docs/PLAN-PREFERENCES.md` answers Codex's
eighth-revision re-audit and Gemini's notes: the version argument in the
launcher with a round-trip test (#329); the uninstall generated from the
four configured paths with parent checks and no manifest (#330); an
install prefix check and the step-by-step move from `~/.local` (#328);
`renameat2` and `unlinkat` outcomes decided by re-inspection, `EEXIST`
as an occupied destination (#288); a failed fork or exec as a failed
reload; stdout overflow remembered; both buttons gated on the helper
check; owner and group bound in test fixtures; Release ELF checked apart
from sanitizer builds; the §7 label and wording.

Please check:

1. That #288, #328, #329 and #330 are closed for the CPU power row, and
   nothing in §§4.0–4.3 and 7 contradicts itself.
2. `docs/HANDOFF-PREFS-STEP4-HELPER.md` (Codex) and
   `docs/HANDOFF-PREFS-STEP4-APP.md` (Gemini): together they cover every
   step 4 requirement in the plan, nothing falls between them, the shared
   interfaces (`privprotocol`, `inspectPowerRule()`, `raplselect`,
   `PTM_HELPER_PATH`) are owned by one side, and the order (Codex first)
   works.

If nothing blocking remains, say so in the status line: Codex then starts
part 1.
