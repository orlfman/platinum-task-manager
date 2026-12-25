# Hand-off: precise clocks, part 2 — window side (Codex)

Written 2026-12-17 by Claude Code (Claude Opus 5.5). **For Codex (GPT 6.3
Astra, High)** (user, 2026-12-17). **Start after part 1
(`docs/HANDOFF-PRECISE-CLOCKS-PART1.md`) is in the working tree and
audited.** Build, then stop and hand back. If something can't work as
written, stop and ask. **Don't commit.**

## Read first

1. `AGENTS.md`: Performance rules, README rules, Checks.
2. Part 1's CHANGELOG entry (the interfaces).
3. `docs/PLAN-CPU-CLOCKS.md` (fifth revision) **§3.4 (cells), §3.6
   (tooltips), §3.7 (wanted, the stop request), §3.8, §3.9**.
4. `docs/PLAN-PREFERENCES.md` (twelfth revision) **§3 (layout), §4.1
   (counters row, states, warning, Details), §4.3, §4.4, §5 (settings
   file)**.
5. Code: `aboutwindow.cpp` (`updateSampling()`, `refresh()`,
   `restartSampling()`, `collect()`, `drainSamples()`, `applyResult()`,
   `privilegesChanged()`), `cpupage.cpp` (`speedTip`, `speedTipChanged()`,
   `setSampleView()`, Per core cells), `preferences.*`, `privaction.*`,
   `privlauncher.*`.

Claim `ui`.

## Build

- **The stop request** (clocks §3.7): its own task kind on the existing
  `m_refreshActive` gate, served first and at every listed path, never
  cancelled; *wanted* computed from the setting, page, sampling, pause,
  visibility; a privilege reset sends stop then seed.
- **Settings file** (Preferences §5): the app's own INI file, strict
  reader, load on a worker with the checkbox disabled until it arrives,
  save thread with temp file, `fsync` and rename, coalescing, quit joins
  the save thread. Create `$XDG_CONFIG_HOME` (or `~/.config`) if it's
  missing, let tests point it elsewhere, use an exclusive temporary name
  in the same folder and remove it on any failure.
- **Preferences:** the CPU section with the Precise clocks checkbox and
  its note (reason from clocks §3.4), and the hardware-counters row with
  the eight states of §4.1, buttons gated like CPU power, warning,
  Details (including the existing-handle caveat), "untested" access until
  the CPU page's attempt, refreshed while open. Outcome messages for the
  counters actions (the current binary success text doesn't fit).
- **CPU page:** tooltips exactly per clocks §3.6 (two texts, per-group
  coverage, the fallback line); an idle group with interval clocks keeps
  §3.4's plain-mean wording plus coverage, never the busy-weighted
  sentence; group "—" texts by cause, per-core cells
  and their notes per §3.4, retention of source/reason/coverage with the
  values, never relabelling a retained precise reading.
- **README:** one short paragraph on Precise clocks and the hardware
  counters switch (lasts until restart, asks for your password), in the
  README's plain style.

## Tests

The window-side cases of clocks §3.4–3.7 and Preferences §4.1 and §5,
offscreen at 100% and 150%: stop ordering (hidden, paused, direct
refresh, in-flight task), every counters row, checkbox before and after
load, save and quit timing, tooltip refresh on source/coverage change at
equal MHz, paused Total → Per core switch, retention cases. Fake pkexec
for the counters actions, as for CPU power.

## Performance and checks

- `docs/PERFORMANCE.md`, Release: setting off must equal today (sample,
  idle CPU, memory); Preferences open with the new row; tooltip and cell
  formatting; stop latency; quit with a pending save (process exit time).
- AGENTS.md Checks, desktop file validation, stock Plasma light and dark
  screenshots at 100% and 150% of each counters state, the checkbox and
  the precise/fallback tooltips in `build/precise-clocks/` with an
  `index.html`.

## Deliver

`CHANGELOG.md`, `PLAN.md` status, `AUDIT.md` note, Claims cleared.
Uncommitted. The user's real try (Preferences §7) comes after the audit
and a system-wide install.
