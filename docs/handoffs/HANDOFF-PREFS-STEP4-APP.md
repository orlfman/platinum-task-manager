# Hand-off: Preferences step 4, part 2 — the app side (Gemini)

Written 2026-12-16 by Claude Code (Claude Opus 5.5). **For Gemini (Neon 4,
High)** (user, 2026-12-16). **Start only after Codex's part 1
(`docs/HANDOFF-PREFS-STEP4-HELPER.md`) is in the working tree** and its
CHANGELOG entry lists `privprotocol.h` and `inspectPowerRule()`. Build,
then stop and hand back. If something can't work as written, stop and
ask. **Don't commit.**

## Read first

1. `AGENTS.md`: "The two exceptions", General rules (agents never run the
   real actions; the system-wide install note), README rules, Checks.
2. `PLAN.md` decision 38 and Codex's part 1 CHANGELOG entry.
3. `docs/PLAN-PREFERENCES.md` **§4.2 (state table, buttons, wording),
   §4.3 (launcher, outcome reading, lifetime and quitting), §4.0 (the
   app-side helper and pkexec check, the migration steps), §3a (the
   existing window) and §7** (app-side tests and measurements), ninth
   revision.
4. `AUDIT.md` #291, #292, #305, #328, #329.
5. Code: `preferences.{h,cpp}`, `aboutwindow.cpp` (`privilegesChanged()`,
   `quit()`, `closeEvent()`, `main.cpp` lifetime), and Codex's
   `privprotocol.h`, `privhelper.h` (`inspectPowerRule()`) and
   `raplselect.h`.

Claim `ui` and the app-side test files before starting. Don't edit
Codex's helper, protocol or selector files; a problem there becomes an
`AUDIT.md` finding.

## Build

- **Window reading (worker only):** the §3a read plus
  `inspectPowerRule()` with the real anchors and owner 0, the rules
  directory's existence, and the app-side helper/pkexec check of §4.0.
  The row shows the §4.2 state, with "Rule installed · Off now" and
  "· Partly on now", "Readable now, no rule from this app", Name
  conflict and Changed outside explained in Details.
- **Buttons:** Turn On / Turn Off exactly per the §4.2 table and gates
  (both disabled when the helper or pkexec check fails; Turn On also for
  a missing rules directory or more than 64 zones). The security warning
  stays visible.
- **Running an action:** a fresh nonce per click; the argv from
  `buildHelperArgs()`; `QProcess` running `/usr/bin/pkexec
  --disable-internal-agent <PTM_HELPER_PATH> …`; both channels drained
  while it runs with the §4.3 caps; the outcome from `parseOutcome()`
  only. Messages: dismissed (none), "Couldn't get permission",
  "Couldn't start the change", done, "Partly done, check the state
  below", "Unknown, check before trying again". After Turn Off success:
  "This app's rule was removed. Other rules may still allow access until
  the next restart." Re-read after every outcome; `privilegesChanged()`
  after 0, 6 and uncertain.
- **Lifetime and quitting (#305):** one action at a time in an app-level
  object; closing Preferences doesn't stop it; Quit and last-window close
  hide the windows, keep the event loop and notify "Finishing a system
  change…" until the process ends; never destroy or kill a running
  `QProcess`.
- **README:** the system-wide install and update (`/usr/local`, a fresh
  build folder, `sudo cmake --install`), uninstall (the generated target,
  and that the CPU power rule isn't removed by it), and the one-time move
  from `~/.local` (§4.0 steps, in plain words). README style rules apply.

## Tests

The app-side parts of §7, offscreen at 100% and 150%: every row of the
§4.2 table from fixture inspection results (owner substituted in tests);
button gates; the helper/pkexec check on fixture trees (wrong owner,
group, mode 0750/0644, writable parent, symlinked component, setuid
helper, pkexec without its set-ID bit, missing file); a **fake pkexec**
bound in a test-only unit that **parses the received argv with
`parseHelperArgs()` first** and then prints each certain and uncertain
case (#329); overflow of stdout/stderr; Quit and last-window close during
a running fake action; `privilegesChanged()` calls per outcome. Every
test binary sets `PR_SET_NO_NEW_PRIVS` with zero trailing arguments
before threads and refuses EUID 0 or any capability. No test reaches the
real pkexec or helper.

## Performance and checks

- `docs/PERFORMANCE.md`, Release: window open and refresh with the rule
  inspection and helper check added (first and repeat), a fake action
  from click to refreshed state, idle app CPU with the window closed
  (must equal today) and open, RSS/PSS settled.
- AGENTS.md Checks: Release and leak-checked ASan/UBSan, all suites, no
  warnings with `-Wall -Wextra`, desktop file validation, stock Plasma
  light and dark screenshots at 100% and 150% of each §4.2 state and
  each message in `build/prefs-switch/` with an `index.html`.

## Deliver

`CHANGELOG.md`, `PLAN.md` status, `AUDIT.md` note on what of #291, #292,
#305, #328, #329 the app side addresses (pending audit), Claims cleared.
Leave everything uncommitted. The user's real try (§7: their rule moved
aside, Turn On, Turn Off, restart, rule back) comes after both audits and
the system-wide move, never by an agent.
