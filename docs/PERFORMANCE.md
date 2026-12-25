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
marked explicitly, or `unknown` when an older entry names no commit). To be
populated in step 2 of [the performance layout plan](plans/PLAN-PERFORMANCE-LAYOUT.md).

| Area | Date | Commit | Entry |
| --- | --- | --- | --- |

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
