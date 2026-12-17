# Hand-off: Preferences step 4, part 1 — the root helper (Codex)

Written 2026-12-16 by Claude Code (Claude Opus 5.5). **For Codex (GPT 6.3
Astra, High)** (user, 2026-12-16). Part 2, the app side, is Gemini's
(`docs/HANDOFF-PREFS-STEP4-APP.md`) and starts after this part is in the
working tree. **Start only after Gemini's check of the ninth revision is
recorded in `AUDIT.md` without open blockers.** Build, then stop and hand
back. If something can't work as written, stop and ask. **Don't commit.**

This is the only code in the app that runs as root. Follow the plan
exactly; where it is silent, choose the stricter option and say so.

## Read first

1. `AGENTS.md`: "The two exceptions", General rules (agents never run the
   real actions; the system-wide install note), Checks.
2. `PLAN.md` decision 38.
3. `docs/PLAN-PREFERENCES.md` **§4.0, §4.2, §4.3 and §7**, ninth
   revision. These are the specification.
4. `AUDIT.md` #287, #288, #290, #291, #311, #325–#330 (the reasons
   behind the rules).
5. Code: `cpudata.cpp` `selectRapl()`, `readRaplAccess()`,
   `raplZoneId()`, `raplZone()`; `CMakeLists.txt`; `cmake/uninstall.cmake`;
   `main.cpp` (install paths).

Claim `data`, `shared` (CMake) and the new helper files before starting.

## Build

All new code in this part is **pure standard C++20, no Qt**, except the
`cpudata.cpp` adapter.

1. **`raplselect.{h,cpp}`:** the selection rules (hex zone IDs, `package-N`
   and `package-N-die-M` labels, prefix precedence, duplicates, package
   coverage, `IncompleteZones`) over records only: zones `(prefix, name,
   label or unreadable)`, CPUs `(online, package)`. Never opens a file.
   `cpudata.cpp`'s `selectRapl()`/`discoverRapl()`/`readRaplAccess()`
   feed it from their existing readers. **CPU page and window results must
   not change**: every existing power test passes unchanged.
2. **`privprotocol.{h,cpp}`:** shared by helper and app.
   - `Request` (action, nonce, rule expectation, zones); `buildHelperArgs()`
     producing exactly `1 <action> <nonce> <expected…>` (#329);
     `parseHelperArgs()` implementing the closed grammar of §4.0 on raw
     bytes, ASCII only, no locale.
   - `ruleText(id)` and `parseRule(bytes)` (exact template, ID syntax).
   - `parseOutcome(normal exit?, code, stdout bytes, truncated, nonce)`
     returning Dismissed, NotAuthorized, Preflight, Status 0/4/6, or
     Uncertain, exactly per §4.3.
   - a nonce generator (32 hex from `getrandom`).
3. **`privhelper.{h,cpp}`:** the core of §4.0/§4.2: anchors (`/`, `/sys`,
   `/run`, rules directory) as descriptors, expected owner UID **and
   GID**, an operations table for every system call, a reload callback.
   Turn On and Turn Off as specified, with the status mapping of §4.3,
   the re-inspection rules after `renameat2`/`unlinkat` (§4.0, #288),
   `openat2` confinement, lock, publication, deletion, lookups.
   Also an **unprivileged, read-only `inspectPowerRule()`** with the same
   lookups (our rule: absent / intact with ID / changed / unknown;
   namesakes per loader directory), which the app's window will call
   with real anchors and owner 0. One implementation of the rules.
4. **`helpermain.cpp`:** the plain production `main()` of §4.0 (clear the
   environment first, no locale, EUID 0, close descriptors, open anchors,
   real `execveat` reload adapter, protocol lines on stdout only). No
   test links this file.
5. **CMake:** helper target `platinum-task-manager-helper` (C++20, no
   Qt, `SKIP_BUILD_RPATH`, empty `INSTALL_RPATH`) installed to
   `${CMAKE_INSTALL_LIBEXECDIR}` with mode 0755 in the normal install;
   its absolute path compiled into the app as `PTM_HELPER_PATH` (for
   Gemini's part); the `install(CODE)` prefix check; the generated
   `cmake/uninstall.cmake` from the four configured paths with parent
   checks and no manifest (#330). Keep normal user builds working (the
   user's `~/.local` install stays until they move).

## Tests

Everything in §7 that concerns the helper, protocol, selector, install
and uninstall, in process, under Release and leak-checked ASan/UBSan:
the injected failure at every step with the resulting status and files;
sibling sentinels never opened (absolute and relative links); every
argv the builder can produce round-tripped through the parser; the
grammar fuzzed; `parseOutcome` over every certain and uncertain case;
the selector against today's fixtures; `readelf -d` on the Release
helper (no `RPATH`/`RUNPATH`, allowed `NEEDED` only); the uninstall and
prefix-check cases under `DESTDIR`. Every test binary that can reach a
launch path sets `PR_SET_NO_NEW_PRIVS` with all-zero trailing arguments
first and refuses EUID 0 or any capability.

**Never** run the helper as root, pkexec, `udevadm` with root, or write
to `/etc`, `/run`, `/sys` or `/usr/local` on this machine.

## Performance and checks

- `docs/PERFORMANCE.md`, Release: CPU page power discovery and a steady
  sample before and after the selector change (must not regress); the
  helper's run time per action on fixtures; helper binary size and
  `NEEDED` list.
- AGENTS.md Checks: Release and leak-checked ASan/UBSan, all suites, no
  warnings with `-Wall -Wextra`.

## Deliver

`CHANGELOG.md`, `PLAN.md` status, `AUDIT.md` note on what of #287, #288,
#290, #291, #311, #327–#330 the code addresses (pending audit), Claims
cleared. List the public functions of `privprotocol.h` and
`privhelper.h`'s `inspectPowerRule()` in the CHANGELOG entry for Gemini.
Leave everything uncommitted.
