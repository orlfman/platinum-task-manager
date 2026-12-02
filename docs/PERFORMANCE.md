# Performance

Measurement log, newest last. Release builds only; machine state with each
entry. A full sampling and painting baseline is still pending (`PLAN.md`).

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
- **Always clean up test instances** (`trap 'kill …' EXIT` in scripts, and
  check `pgrep -af platinum-task-manager` afterwards). On 2026-12-02 a failed
  measurement script left an offscreen instance running under the real
  session's D-Bus name; the user's launches then handed off to that invisible
  window and exited, so the app "didn't load". Never run a test instance
  without a unique `WAYLAND_DISPLAY` unless it is meant to be the user's.


## 2026-12-02, Codex (GPT-6)

The resize audit of `cc976bf` checked window geometry at 100% and 150% scale
in nested KWin. It changed regression tests only. See `AUDIT.md` for the
observed dimensions.

## 2026-12-02, Claude Code (Claude Opus 5.5) — resize drag, closes #2

Machine: Core Ultra 7 270K Plus, pinned to P-core 2, `powersave` governor,
no scx scheduler, Qt 6.12.1, KWin 6.8.3, load ~1.5. Builds: `a5ff2fa` (before
horizontal resizing), `cc976bf` (horizontal resizing as committed), working
tree (fix). Median of 7 runs × 2000 steps offscreen, 5 × 1000 on Wayland;
spread under 1% except where noted.

GUI-thread CPU per 1 px resize step (and as % of one core at 120 steps/s):

| Build | Platform | Vertical | Horizontal | Diagonal |
| --- | --- | --- | --- | --- |
| a5ff2fa | offscreen | 407 µs (4.9%) | width fixed | 406 µs |
| cc976bf | offscreen | 407 µs (4.9%) | 666 µs (8.0%) | 689 µs |
| fix | offscreen | 368 µs (4.4%) | 426 µs (5.1%) | 445 µs |
| a5ff2fa | Wayland | 670 µs (8.0%) | width fixed | 672 µs |
| cc976bf | Wayland | 679 µs (8.2%) | 1283 µs (15.4%) | 1457 µs |
| fix | Wayland | 633 µs (7.6%) | 671 µs (8.1%) | 752 µs |

Cause in `cc976bf`, found with the paint counter and perf: on every width
change the table viewport and header painted twice. `QHeaderView::Stretch`
resizes the stretched section on a 0 ms timer, and `QTreeView::columnResized`
schedules another 0 ms-timer repaint, so the first paint used old column
widths. Separately, `updateLayout()` ran twice per width step and once per
height step, because the event filter also listened to the platform window's
Resize, which arrives after the labels' resize has already triggered the pass.

Fix: the Application column is sized in the viewport's Resize event, before
the queued paint, with the header's signals blocked for that one call (the
viewport repaint covers it; the view recomputes scroll ranges in its own
`resizeEvent` afterwards). The window filter no longer reacts to Resize
(Expose and DPR changes still). Result: one paint per widget per step, one
`updateLayout()` per width step, none per height step.

Remaining per-step cost is ordinary painting: every resize repaints the whole
window (9 labels, group box, header, table), mostly text shaping (HarfBuzz)
and the Share of RAM bars. Not addressed here.

Idle, window open and exposed, 2 s sampling, offscreen, 60 s, the three
builds side by side on P-cores 2, 3 and 5:

| Build | CPU | RSS | PSS | PSS_Anon |
| --- | --- | --- | --- | --- |
| a5ff2fa | 3.25% | 73,708 KiB | 16,315 KiB | 10,964 KiB |
| cc976bf | 3.28% | 73,600 KiB | 17,099 KiB | 10,964 KiB |
| fix | 3.08% | 73,524 KiB | 18,297 KiB | 10,964 KiB |

Same within noise; sampling code is unchanged. PSS differences come from
shared libraries split among the three processes; private memory is
identical. About 3% of a core while idle is high for a task manager and is
the next thing to look at (`PLAN.md`).

Limits: offscreen and nested KWin, not the user's session; synthetic
client-side resizes, not compositor-driven drags; one run of the idle test.

## 2026-12-02, Claude Code (Claude Opus 5.5) — layout split (#3)

Same session, same state for both builds: Core Ultra 7 270K Plus, P-core 2,
`powersave`, no scx scheduler, Qt 6.12.1, KWin 6.8.3. HEAD = `d966de2`, fix =
working tree. Absolute numbers differ from the earlier entry (HEAD vertical
404 µs here vs 368 µs then for the same code): machine state, so compare
within an entry only.

| Build | Platform | Vertical | Horizontal | Diagonal |
| --- | --- | --- | --- | --- |
| d966de2 | offscreen | 403 µs | 465 µs | 483 µs |
| fix | offscreen | 403 µs | 441 µs | 460 µs |
| d966de2 | Wayland | 665 µs | 707 µs | 784 µs |
| fix | Wayland | 667 µs | 681 µs | 761 µs |

(Offscreen: median of 7 × 2000 steps, two rounds; Wayland: 5 × 1000, two
rounds, averaged.) `updateLayout()` at HEAD was 22.2 µs per horizontal step
(metrics 10.7, `activate()` 2.1, banner and elision 9.2); the fix leaves the
text fitting only. Paints per step unchanged: one per widget.

Idle, 60 s, side by side: HEAD 3.22 and 3.30%, fix 3.32 and 3.35%; with
cores swapped, fix 3.77% vs HEAD 3.75%. No difference beyond run-to-run noise
(about ±0.5% between rounds); the saving per 2 s sample (about 11 µs) is
below what this test resolves. Private memory equal (about 10,970 KiB).

## 2026-12-02, Claude Code (Claude Opus 5.5) — where idle CPU goes

`111a88a`, Release, offscreen, 2 s sampling, about 580 processes, the user's
usual apps open. `tools/idle-cpu.sh` (new; per thread, user vs kernel):

| Run | Process | GUI thread | Sampling worker |
| --- | --- | --- | --- |
| 60 s | 5.25% (user 0.08, sys 5.25) | 0.02% | user 0.05, sys 5.23 |
| 30 s | 3.50% (user 0.07, sys 3.43) | 0.03% | user 0.07, sys 3.40 |

Painting and layout are negligible at idle; the cost is kernel time in the
sampler, and it moves with what's open. Under `strace -f -T` (launched under
strace, since `ptrace_scope` is 1): `read` of `/proc/<pid>/smaps_rollup` is
95.3% of traced syscall time, about 97 PIDs and 68 ms per sample under
strace, scaling with each process's memory (Firefox processes and Electron
apps on top at 2–5.5 ms each). Hand-off with directions:
`docs/HANDOFF-IDLE-CPU.md`.

Correction: earlier per-thread attempts read `/proc/<pid>/task/*/stat` with a
plain split, which `Thread (pooled)` (a space in the name) shifts by one field;
`tools/idle-cpu.sh` parses after the last `)`.
