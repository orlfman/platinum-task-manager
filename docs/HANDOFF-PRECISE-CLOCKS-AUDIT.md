# Hand-off: audit the precise clocks plans (CPU clocks step 3, counters switch)

Written 2026-12-17 by Claude Code (Claude Opus 5.5), at the user's request
("start next step", precise clocks chosen). **First audit: Gemini (Neon 4,
High)** (user, 2026-12-17); Codex may re-audit after the plan answers it. **Audit only: no app code, no commits.** Record findings in
`AUDIT.md`, then hand back.

## What changed

The user decided (2026-12-17):

1. **Precise clocks now** (CPU clocks plan step 3), together with the
   Preferences config file, the Precise clocks checkbox and the
   hardware-counters switch.
2. **The counters switch lasts until restart.** Turn On sets
   `kernel.perf_event_paranoid` to 0 live and writes no `sysctl.d` file;
   Turn Off restores the previous value at once; a restart restores the
   boot value anyway.

Revised:

- `docs/PLAN-PREFERENCES.md` **§4.1, tenth revision**: the counters
  switch as two more actions of the existing root helper (`counters-on`,
  `counters-off`), a boot-scoped record in `/run`, confined reads and
  writes of `/proc/sys/kernel/perf_event_paranoid`, a seven-row state
  table, interruptions, tests. §9's order updated.
- `docs/PLAN-CPU-CLOCKS.md` **third revision**: §3.3 "restarting" CPUs and
  §3.4's fallback for them (#283), §3.6 as exactly one of two texts
  (#283), §3.7 hotplug detection by the group read instead of `POLLHUP`,
  a per-CPU reopen budget separate from the whole-open retry (#285), §6
  and §7.

## Please check

1. Whether #283, #285 (CPU clocks) and #289 plus the sysctl part of #311
   (counters switch) are now fixed in plan, partly, or open, and whether
   the counters part of #292 is closed by the new state table.
2. The counters switch against the helper as built (`privhelper.cpp`,
   `privprotocol.cpp`, `helpermain.cpp`): does it fit the existing
   grammar, statuses and lock without weakening anything; is the `/run`
   record plus "write 0, record first; restore, record last" safe at
   every interruption; is a confined `openat2` from a pinned `/proc`
   correct for `/proc/sys/kernel/perf_event_paranoid`.
3. The clocks plan as a whole against today's code (`cpudata.cpp`,
   `cpupage.cpp`, `aboutwindow.cpp` after step 2 and the Preferences
   work): anything that moved, and the measurement plan (§3.9).
4. §5 of the clocks plan asks to pin **Mission Center** and **KDE System
   Monitor** before step 3: how they get CPU clocks (pinned commits),
   for the reference list.
5. Anything simpler that would be as safe or as accurate.

## Don't

- Don't open perf counters with changed permissions, change
  `perf_event_paranoid`, run pkexec or the helper as root, or write to
  `/etc`, `/run`, `/proc/sys` or `/sys` (AGENTS.md). Counter probes only
  as far as the current permissions allow; scratch work under a private
  directory as the normal user.
- Don't edit the two plans; findings go in `AUDIT.md`.

## Deliver

`AUDIT.md` entry with each finding's status and any new findings,
`CHANGELOG.md` entry, `PLAN.md` status, Claims cleared.

## Re-audit of the clocks fourth and Preferences eleventh revisions (2026-12-17)

Gemini's audit and Codex's re-audit are answered in
`docs/PLAN-CPU-CLOCKS.md` (fourth revision) and `docs/PLAN-PREFERENCES.md`
(eleventh revision); the response is the newest Claude Code entry in
`AUDIT.md`. Same rules: audit only, findings in `AUDIT.md`.

Please mark #283, #285, #292, #306 (perf), #350, #351, #352, #353, #354,
#355 and #356, and check in particular:

1. The single summary rule in clocks §3.4 (any busy CPU without an
   interval clock means sysfs for every summary of that sample), the idle
   group rule in a precise sample, and Codex's separate-inputs example.
2. The three kinds of bad endpoint and the strike counter in §3.7, the
   per-CPU `ENODEV` retry, and the minute access recheck both ways.
3. The stop request as its own task kind on the existing `m_refreshActive`
   gate, ahead of the early returns.
4. Preferences §4.1: the `counters-off` argv with the expected live value,
   the status rules including the explicit status-4 exception for a fully
   reversed Turn On, the `/proc` opening steps and the parser.
5. Preferences §5: the strict reader and the save rules (quit waits at
   most 2 s, the config object never syncs again on destruction).

If nothing blocks, say so in the status line; the build hand-offs come
next.

## Final check: clocks fifth and Preferences twelfth revision, and the build hand-offs (2026-12-17)

**For Gemini (Neon 4, High)**; Codex builds both parts, so Gemini does the
plan checks (user, 2026-12-17). Same rules: audit only, findings in
`AUDIT.md`.

Codex's re-audit is answered in `docs/PLAN-CPU-CLOCKS.md` (fifth revision)
and `docs/PLAN-PREFERENCES.md` (twelfth revision); the response is the
newest Claude Code entry in `AUDIT.md`. The biggest change: the Precise
clocks setting lives in the app's own small INI file instead of KConfig
(#294, #355).

Please check:

1. Whether #283, #285, #294, #306 (perf), #352, #353, #355, #357 and #358
   are closed for this work, and nothing in the two plans contradicts
   itself.
2. `docs/HANDOFF-PRECISE-CLOCKS-PART1.md` (data layer and helper actions)
   and `docs/HANDOFF-PRECISE-CLOCKS-PART2.md` (window side): together
   they cover every requirement of clocks §§2–3, 3.9 and Preferences
   §§3, 4.1, 4.3, 4.4, 5 and 7, nothing falls between them, and part 2
   only uses what part 1 provides.

Keep it focused (Gemini's usage is limited). If nothing blocks, say so in
the status line: Codex then starts part 1.
