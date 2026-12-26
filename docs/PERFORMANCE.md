# Performance

Measurement guide and current baselines. Daily measurement logs live under
[docs/performance/](performance/) (`YYYY/MM/DD.md`, America/Phoenix dates,
append-only once committed). Release builds only; record machine state with
each entry, write home paths as `~/`, and append new measurements to today's
daily file rather than here.

- **List all entries in date order (bash and fish):**
  `grep -n '^## 20' docs/performance/*/*/*.md`
- **Arrived from an older audit link?** Pre-split audit reports link to
  `docs/PERFORMANCE.md#YYYY-MM-DD-…`; the date at the start of the anchor names
  the daily file `docs/performance/YYYY/MM/DD.md`.
- **Historical `PERFORMANCE.md:<line>` citations (dates are of the audit
  reports, not necessarily the performance entries they cite):**
  - December 9, 10, 12, and 16 audit reports (before `b3b751a` added seven lines
    to the opening on 2026-12-19) match `41e2413`
    (`git show 41e2413:docs/PERFORMANCE.md`).
  - December 24 audit reports (including `docs/audits/2026/12/24.md:713`) match
    `c181e01` (`git show c181e01:docs/PERFORMANCE.md`, the last commit before
    the split).
  - December 6 audit report references (citing the Memory page step 4 entry)
    match no committed version and must be found by their text in
    `docs/performance/2026/12/05.md`.

**Replaying older commands.** The move to `src/` in `b3b751a` follows `41e2413`
(the last pre-move revision). For exact reproduction use the original
entry’s revision and artifacts. For a current probe use `-Isrc` and
qualified includes such as `"app/aboutwindow.h"`. Update explicit source
and object paths too, e.g. `ptm-resize-bench.dir/src/app/aboutwindow.cpp.o`.
See [the layout guide](../AGENTS.md#layout).

## Current baselines

Each row points to the latest valid baseline entry for that area without
copying numbers here. `Commit` names the base commit (with working-tree runs
marked explicitly, or `unknown` when an entry names no commit in Git history).
A row for the whole app can be older than the newest change to that area, as
long as that change was measured on its own and listed in its own row. Areas
with no clear baseline for the current code say so plainly.

| Area | Date | Commit | Entry |
| --- | --- | --- | --- |
| Startup | 2026-12-25 | `463e8d6` (working tree) | [Offscreen first paint and filled Applications page](performance/2026/12/25.md#2026-12-25-codex-gpt-6--libsystemd-session-checks-built-609) |
| Applications (idle & sampling) | 2026-12-24 | `6238099` (working tree) | [app control and memory of hidden apps, all steps together](performance/2026/12/24.md#2026-12-24-claude-code-claude-opus-56--app-control-and-memory-of-hidden-apps-all-steps-together) |
| Applications (window resize) | — | — | No current baseline (last measured on 2026-12-08 in Processes page step 2, before the later pages and menu changes) |
| App control (action checks) | 2026-12-24 | unknown (working tree) | [variants, start scripts and terminal units (#553 to #559)](performance/2026/12/24.md#2026-12-24-claude-code-claude-opus-56--variants-start-scripts-and-terminal-units-553-to-559) |
| App control (Close) | 2026-12-25 | `3f5e502` (working tree) | [Window request and missing list](performance/2026/12/25.md#2026-12-25-codex-gpt-6--close-without-a-usable-window-list), [Plasma dialogs](performance/2026/12/25.md#2026-12-25-codex-gpt-6--cancel-by-default-on-plasma-624) |
| App control (session checks) | 2026-12-25 | `463e8d6` (working tree) | [Graphical count and login scope check](performance/2026/12/25.md#2026-12-25-codex-gpt-6--libsystemd-session-checks-built-609) |
| Processes (whole app) | 2026-12-21 | `8a746b7` (working tree) | [Background graphs part 2, the switches](performance/2026/12/21.md#2026-12-21-claude-code-claude-opus-56--background-graphs-part-2-the-switches) |
| Processes (collector) | 2026-12-23 | `33a36a3` (working tree) | [fresh rows for actions (#537, #543, #548 to #552)](performance/2026/12/23.md#2026-12-23-claude-code-claude-opus-56--fresh-rows-for-actions-537-543-548-to-552) |
| Processes (headings & layout) | 2026-12-24 | `6840f83` (working tree) | [headings on the Processes page](performance/2026/12/24.md#2026-12-24-claude-code-claude-opus-56--headings-on-the-processes-page) |
| CPU (sysfs clocks, whole app) | 2026-12-21 | `8a746b7` (working tree) | [Background graphs part 2, the switches](performance/2026/12/21.md#2026-12-21-claude-code-claude-opus-56--background-graphs-part-2-the-switches) |
| CPU (RAPL power & access) | 2026-12-21 | `5a669d5` (working tree) | [Preferences access check (#439)](performance/2026/12/21.md#2026-12-21-claude-code-claude-opus-56--preferences-access-check-439) |
| CPU (Precise clocks) | 2026-12-18 | unknown | [live precise clocks run](performance/2026/12/18.md#2026-12-18-user-with-claude-code-claude-opus-55--live-precise-clocks-run) |
| Memory | 2026-12-21 | `8a746b7` (working tree) | [Background graphs part 2, the switches](performance/2026/12/21.md#2026-12-21-claude-code-claude-opus-56--background-graphs-part-2-the-switches) |
| Disk (page & resize) | 2026-12-22 | `48f4276` (working tree) | [Disk page after #489 and #490](performance/2026/12/22.md#2026-12-22-claude-code-claude-opus-56--disk-page-after-489-and-490) |
| Disk (scanner & mounts) | 2026-12-23 | `7499795` (working tree) | [Independent recheck of #528 and #529](performance/2026/12/23.md#2026-12-23-gemini-gemini-neon--independent-recheck-of-528-and-529) |
| Network (whole app) | 2026-12-21 | `8a746b7` (working tree) | [Background graphs part 2, the switches](performance/2026/12/21.md#2026-12-21-claude-code-claude-opus-56--background-graphs-part-2-the-switches) |
| Network (shared graph drawing) | 2026-12-22 | `48f4276` (working tree) | [Shared graph code and the Disk page mockup](performance/2026/12/22.md#2026-12-22-claude-code-claude-opus-56--shared-graph-code-and-the-disk-page-mockup) |
| GPU (AMD & Intel i915) | 2026-12-21 | `8a746b7` (working tree) | [Background graphs part 2, the switches](performance/2026/12/21.md#2026-12-21-claude-code-claude-opus-56--background-graphs-part-2-the-switches) |
| GPU (Intel xe) | — | — | No current baseline (live run on `cbe11d6` checked runtime sleep and accuracy only, not app CPU or memory) |
| Background graphs (hidden) | 2026-12-22 | `48f4276` (working tree) | [Disk page after #489 and #490](performance/2026/12/22.md#2026-12-22-claude-code-claude-opus-56--disk-page-after-489-and-490) |
| Preferences window | — | — | No current baseline (last measured on 2026-12-21 before Disk page `e15c588` added the Disk switch and icon) |
| Root helper | 2026-12-17 | `b54afc6` (working tree) | [#364 `openat2` retry in the helper](performance/2026/12/17.md#2026-12-17-claude-code-claude-opus-55--364-openat2-retry-in-the-helper) |
| Screenshots | 2026-12-09 | `9ea62f4` (working tree) | [screenshot decoration against `9ea62f4`](performance/2026/12/09.md#2026-12-09-codex-gpt-6--screenshot-decoration-against-9ea62f4) |
| Audit, performance, changelog & status checker | 2026-12-25 | `f190005` (working tree) | [Status check after #601](performance/2026/12/25.md#2026-12-25-claude-code-claude-opus-56--status-check-after-601) |

## How to measure

- **Resize drag:** `tools/resize-bench.cpp`, built with `-DPTM_BENCHMARKS=ON`.
  `ptm-resize-bench [steps] [runs] [case]` resizes by 1 px per step and
  drains layout and paint work, timing the GUI thread only
  (`CLOCK_THREAD_CPUTIME_ID`), and prints paint events per widget per step.
  Run offscreen (`QT_QPA_PLATFORM=offscreen`) and on real Wayland in a nested
  KWin: `kwin_wayland --virtual --no-lockscreen --width 1600 --height 1000
  --socket ptm-bench-kwin &`, then `WAYLAND_DISPLAY=ptm-bench-kwin
  QT_QPA_PLATFORM=wayland`. Pin to one P-core (`taskset -c 2`).
- **Profiles:** `perf_event_paranoid` is 2 here, so user space only:
  `perf record -e cycles:u --user-callchains --call-graph dwarf,32768 -F 2000`.
  Without `--user-callchains`, call-graph recording fails to open any event.
  Qt libraries are stripped, but exported Qt symbols resolve.
- **Idle and sampling:** run the app offscreen for 60 s after a 5 s warmup and
  read `utime+stime` from `/proc/<pid>/stat` and `smaps_rollup`. To run several
  builds side by side, give each its own `WAYLAND_DISPLAY=<unique>`; the
  single-instance D-Bus name is derived from it, otherwise later launches hand
  off to the first and exit.
- **Private D-Bus sessions leak services.** `dbus-run-session` stops its
  bus daemon when the child exits, but not the services that bus started
  (`xdg-desktop-portal-kde`, `ksecretd`); they keep running on a dead bus
  inside the scope of whatever launched the run, inflating that app's row.
  Run the session in its own process group (`setsid`) and stop the group
  afterwards, as `tools/preview-plasma.sh` does, and check with
  `grep -l DBUS_SESSION_BUS_ADDRESS=unix:path=/tmp/dbus- /proc/*/environ`.
- **Always clean up test instances** (`trap 'kill …' EXIT` in scripts, and
  check `pgrep -af platinum-task-manager` afterwards). On 2026-12-02 a failed
  measurement script left an offscreen instance running under the real
  session's D-Bus name; the user's launches then handed off to that invisible
  window and exited, so the app "didn't load". Never run a test instance
  without a unique `WAYLAND_DISPLAY` unless it is meant to be the user's.
