# Performance

Measurement log, newest last. Release builds only; machine state with each
entry. A full sampling and painting baseline is still pending (`PLAN.md`).

**Replaying older commands.** The move to `src/` in `b3b751a` follows `41e2413`
(the last pre-move revision). For exact reproduction use the original
entry’s revision and artifacts. For a current probe use `-Isrc` and
qualified includes such as `"app/aboutwindow.h"`. Update explicit source
and object paths too, e.g. `ptm-resize-bench.dir/src/app/aboutwindow.cpp.o`.
See [the layout guide](../AGENTS.md#layout).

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

## 2026-12-02, Codex (GPT-6) — idle sampler baseline and accuracy tradeoffs

`2e825ec`, Release `-Wall -Wextra`, Qt 6.12.1, kernel 7.3.6-3-cachyos, Core
Ultra 7 270K Plus pinned to P-core 2, `powersave`. Firefox, ChatGPT, Claude,
Antigravity, Steam and FFmpeg Converter were open. Load averages around
0.9–1.2 (one minute), 565 processes in the baseline. All probes had separate
session names. Raw results and commands are under `build/idle-audit/`.

- `tools/idle-cpu.sh "$PWD/build/idle-audit/baseline/platinum-task-manager" 120 2`
  measured **3.47% of one core** offscreen at the default 2 s cadence (0.09%
  user, 3.38% kernel). GUI thread 0.04%, sampler 3.45% (3.37% kernel).
  At 103 s, RSS 68,564 KiB and PSS 19,956 KiB. PSS_Anon at the end was
  10,944 KiB. The `/proc` CPU counters round independently per thread.
- `strace -f -T -yy -s 0 -e trace=openat,read,pread64,close,getdents64` over
  20 s attributed **95.52%** of measured syscall wall time to 948 positive
  reads of `smaps_rollup` (650.7 ms, about 95 PIDs per sample). Open, close
  and EOF handling for those files accounted for another 5.5 ms in total.
- An isolated Release copy logged the existing collector's exact PSS/Pss_File
  plus cheap PID and cgroup counters for 180 s. Over 89 steady 2 s samples,
  the median was 94 PIDs in seven groups. PSS reads averaged 66.22 ms of
  worker CPU per sample (69.13 ms at p95). The probe took 70.97 ms wall time
  on average (75.03 ms at p95), including the extra counter reads and logs.
  This is collector latency. The probe did not time delivery to the screen.
- A read-mode microbenchmark on a sleeping child, pinned to P-core 3, compared
  the same reader with and without Qt buffering. Both returned the same bytes.
  Across 28 alternating pairs of 1,500 reads, the paired median saving was
  72 ns per read, equivalent to about 7 µs per sample at 94 PIDs.

The table replays candidates against the same fresh reference snapshots.
Estimated CPU includes the measured cost of the reads each candidate would
keep, PID or cgroup metadata and remaining sampler work. Error is absolute
against fresh PSS and the existing System formula for the same tick. These
are estimates from an idle workload, with results for the collector only.

| Policy | Estimated CPU (one core) | App error p95 / max | System error p95 / max |
| --- | ---: | ---: | ---: |
| Fresh PSS at 2 s (whole-process baseline measured directly) | 3.47% | 0 | 0 |
| Fresh PSS at 4 s | 2.01% | 1.62 / 14.30 MiB | 6.39 / 14.30 MiB |
| Fresh PSS at 6 s | 1.48% | 2.74 / 34.67 MiB | 15.08 / 34.48 MiB |
| Fresh PSS at 10 s | 1.08% | 4.53 / 33.99 MiB | 22.31 / 35.52 MiB |
| Reuse at unchanged RSS/CPU counters, force refresh at 6 s | 2.30% | 0.01 / 0.64 MiB | 0.00 / 0.01 MiB |
| Reuse at unchanged RSS/CPU counters, force refresh at 10 s | 2.08% | 0.02 / 1.62 MiB | 0.01 / 0.01 MiB |
| Cgroup `anon + file_mapped`, fresh PSS fallback | 0.81% | 289.16 / 290.44 MiB | 1514.54 / 1514.70 MiB |

Cadence and reuse refresh immediately on detected app membership changes and
bypass the cache for incomplete readings in the replay. Meminfo, swap and
app inventory still refresh on each 2 s tick. Fixed cadence cuts average
CPU cost. Ticks with full collection still took about 73–74 ms at p95 in
the estimates. The errors above are observations and can grow under load.

Reuse compared PID start time, user and kernel CPU ticks and RSS. In a
controlled 64 MiB shared mapping, a second process faulted in the same pages
and the first process's PSS dropped from 64 to 32 MiB while all four cache
keys stayed identical. Even apparent process inactivity gives no PSS bound.

Cgroup figures used `anon + shmem` for the System row's non-file subtraction
and fresh PSS for incompletely scoped apps. 534 of 623 app snapshots had
complete scope coverage. `anon + file` was also tested and overcounted Steam
by about 36 GiB. The kernel includes filesystem cache in `file` and accounts
cgroup charges differently from proportional ownership. See the
[kernel cgroup v2 memory documentation](https://docs.kernel.org/admin-guide/cgroup-v2.html#memory-interface-files).

In isolated KWin 6.8.3 on native Wayland, the same baseline used 3.27% of
one core while exposed, 3.33% while fully covered by an opaque fullscreen
window, and 3.40% after uncovering (15 s per phase). A screenshot verified
that the cover filled the output. KWin sent a deactivation configure and
the app kept sampling. Rows outside the viewport also still contribute to
the visible System estimate.

### Unchanged-process reuse on top of the approved 4 s cadence

Replayed the same 89 samples, with the same group checks as the 4 s policy.
On otherwise due ticks, reuse required equal PID start time, separate user
and kernel CPU counters, and resident pages from `statm`. Group members
changing, incomplete data, or the age of the last actual PSS read hitting
8 s or 12 s triggered a fresh read. Estimates use the measured cost of the
skipped calls and charge the full measured PID metadata cost on due ticks.
The 8 s bound skipped 1,487 additional PSS reads and saved an estimated
0.374 percentage points of one core. The 12 s bound skipped 1,982 reads and
saved 0.497 points. These candidates remain measurement-only.

Maximum observed absolute difference in MiB and as a percentage of the
comparison row's size. The first column of differences compares the approved
4 s cadence with the old fresh 2 s result. The other columns isolate the
extra error from process reuse by comparing it with the 4 s result. Largest
MiB and percent differences can come from different ticks.

| Row | 4 s vs fresh 2 s | Extra with 8 s bound | Extra with 12 s bound |
| --- | ---: | ---: | ---: |
| Antigravity | 1.492 MiB / 0.15718% | 0.022 MiB / 0.00236% | 0.027 MiB / 0.00288% |
| ChatGPT | 8.895 MiB / 0.52412% | 0.013 MiB / 0.00075% | 0.013 MiB / 0.00075% |
| Claude | 2.582 MiB / 0.16606% | 0.024 MiB / 0.00157% | 0.039 MiB / 0.00251% |
| Dolphin | 0.024 MiB / 0.03088% | 0.012 MiB / 0.01483% | 0.036 MiB / 0.04570% |
| FFmpeg Converter | 0.099 MiB / 0.03393% | 0.052 MiB / 0.01781% | 0.099 MiB / 0.03393% |
| Firefox | 14.301 MiB / 0.46487% | 0.830 MiB / 0.02504% | 0.571 MiB / 0.01723% |
| Steam | 0.262 MiB / 0.01626% | 0.217 MiB / 0.01346% | 0.217 MiB / 0.01346% |
| System | 14.301 MiB / 0.34428% | 0.005 MiB / 0.00012% | 0.009 MiB / 0.00021% |

The different bounds can take real PSS reads on different ticks, so the
12 s bound can happen to have a smaller observed error than the 8 s bound
for a particular app. The controlled shared mapping above shows that stable
RSS and CPU counters can still miss a 32 MiB change. The forced limit bounds
age, with no corresponding bound on error magnitude. The full replay, with
p95 values and total error against fresh PSS for both candidates, is in
`build/idle-audit/reuse-on-top.txt`.

### Approved 4 s cadence, measured in the running app

Release `2e825ec` versus the working tree, offscreen. The builds ran side by
side with unique session names and swapped P-cores between rounds. One-minute
load averages ranged from 1.01 to 2.65 and about 594–596 processes were open.

| Round | Fresh PSS at 2 s | Fresh PSS at 4 s | Reduction |
| --- | ---: | ---: | ---: |
| 120 s, baseline on CPU 2, change on CPU 3 | 3.76% | 2.18% | 42.0% |
| 60 s, baseline on CPU 3, change on CPU 2 | 3.40% | 2.21% | 35.0% |

At about 110 s in the first round, RSS/PSS were 68,488/17,228 KiB on the
baseline and 68,300/17,139 KiB with the change. The two processes shared Qt
libraries. Their anonymous PSS was 10,960 and 10,976 KiB respectively.
GUI-thread CPU was 0.02% in every run. All percentages are of one core.

In separate paired instrumented Release builds, 22 steady samples per
build averaged 67.35 → 43.13 ms of worker CPU (p95 71.12 → 67.30 ms).
From dispatch to first table viewport paint, mean time was 67.83 → 43.47 ms
and p95 was 71.62 → 67.68 ms. This measures paint beginning offscreen, so it
excludes presentation by the desktop compositor. Full PSS ticks still paid
for the page-table walks. Between those ticks, the collector found updated
app membership and refreshed any affected group immediately.

For the new column heading, the offscreen horizontal resize benchmark at
1,000 steps × 5 runs gave 507.0 and 507.4 µs/step on the baseline versus
507.5 and 507.8 µs/step with the label. The within-run ranges overlapped.
Both versions measured about 6.09% GUI CPU at 120 resize steps/s.

## 2026-12-02, Claude Code (Claude Opus 5.5) — review of the 4 s cadence

`tools/idle-cpu.sh`, 60 s, side by side on P-cores 2 and 3 then swapped,
offscreen, about 590 processes, the user's usual apps open.

| Pair | Round 1 | Round 2 |
| --- | --- | --- |
| `2e825ec` vs Codex's tree | 6.55% vs 3.73% (load 5–8, ffmpeg encode running) | 3.82% vs 2.15% |
| Codex's tree vs #6 fix | 2.07% vs 2.11% (load under 1) | 2.07% vs 2.06% |

The 4 s cadence cuts idle CPU by 43% in both rounds; the #6 exit-race fix
and buffer reuse are neutral. The remaining cost is still kernel time in the
sampler (user time about 0.1%).

## 2026-12-02, Codex (GPT-6) — System Information plan review

CachyOS 7.3.6-3-cachyos, Core Ultra 7 270K Plus, P-core 2 for the read
probes. Each number is the median of 11 timed batches of warm reads, using
Python's thread CPU clock. The probes are cost checks of the proposed data
sources, with no implementation of the collector.

| Probe | Work | Thread CPU per attempt |
| --- | --- | ---: |
| `/proc/cpuinfo`, full read | 43,132 bytes | 114.57 µs |
| `/proc/cpuinfo`, single 16 KiB request | 3,588 bytes returned | 11.66 µs |
| `/proc/cpuinfo`, single 512-byte request | first model matched | 5.51 µs |
| `pci.ids`, one buffered scan | two local IDs plus one miss | 4.36 ms |
| `pci.ids`, separate scans | same IDs | 8.44 ms |

The Release offscreen probe `plannedSystemInfoGeometry` under
`build/system-info-review/qt-probe` inserted mock hardware labels into the
existing grid after the worker's first result. Window and table viewport
heights were 330/88 px before insertion, 348/47 with two GPUs, and 390/47
with five. A table row was 19 px. This is a geometry check. Idle CPU, label
fitting, resize cost and first paint need before/after measurements on the
implementation. The current code paths would refit hardware text and copy
metadata on steady-state ticks if used as written in the plan.

## 2026-12-02, Codex (GPT-6) — favored-core source check

CachyOS 7.3.6-3-cachyos, Core Ultra 7 270K Plus, `intel_pstate`,
`no_turbo=0`. P-core 2, Python thread CPU clock, 15 timed batches of 100
sweeps of all 24 CPUs. Each sweep opened and read the 24 warm files and
closed them. The median sweep was 45.79 µs for `cpuinfo_max_freq` and
100.51 µs for `acpi_cppc/highest_perf`. The sources identify the same
two cores in the verified P-core group, CPUs 1 and 4 (5,500,000 kHz and
CPPC 88). These measurements cover one-time source reads. The plan's
startup and steady-state impact still need measurements of the feature.

## 2026-12-02, Antigravity (Gemini 4 Neon) — System Information (CPU + GPUs) & steady state (#12)

Same session, Release `-Wall -Wextra`, Core Ultra 7 270K Plus, kernel
7.3.6-3-cachyos, Qt 6.12.1, KWin 6.8.3, pinned to P-core 2 (and P-core 3
for paired side-by-side runs). Baseline = `7c6c157`, Change = working tree.

### One-shot collection & startup (P-core 2)

| Measurement | Baseline (`7c6c157`) | Change (working tree) | Notes |
| --- | ---: | ---: | --- |
| `readMachineInfo()` (host, no `plasmashell`, 50 runs) | 22.2 µs (21.3–24.0) | 304.3 µs (292.2–471.6) | +0.28 ms once at launch (CPU, 24-CPU topology, P/E, CPPC favored, 2 GPUs) |
| `/proc/cpuinfo` first-block (2048 B) vs whole-file (200 runs) | 113.3 µs (whole) | 7.9 µs (first block) | 14.3× faster; avoids generating CPUs 1–23 |
| `pci.ids` slow path (real 1.6 MB file, 2 GPUs, 1 pass, 20 runs) | — | 1415.1 µs (1404.4–1456.2) | Used only when udev database is absent |
| Launch to first painted data (offscreen, 5 runs) | 115.65 ms (114.21–116.01) | 115.60 ms (114.83–118.02) | Unchanged within noise; opening size `548×330` → `548×434` |

### Idle CPU & memory (60 s offscreen, paired side by side, ~607–610 processes)

| Round / Metric | Baseline (`7c6c157`) | Change (working tree) |
| --- | ---: | ---: |
| Round 1 (base CPU 2, change CPU 3, 60 s) | 2.32% (0.10 u / 2.22 s) | 2.31% (0.08 u / 2.23 s) |
| Round 2 swapped (base CPU 3, change CPU 2, 60 s) | 2.32% (0.12 u / 2.20 s) | 2.32% (0.10 u / 2.22 s) |
| Memory after 60 s: RSS / PSS / `PSS_Anon` | 74,124 / 17,124 / 10,984 KiB | 74,536 / 17,642 / 11,312 KiB |

Idle CPU is unchanged (`2.32%` vs `2.31%`/`2.32%`, user CPU slightly lower
from #12's one-shot `MachineInfo` transfer and zero steady-state text
refits). Private memory rose +328 KiB from the taller opening backing store
(`548×434` vs `548×330`) and 8 extra `QLabel` widgets.

### Resize drag (`ptm-resize-bench`, P-core 2)

Offscreen `1000 × 5`, nested-KWin Wayland `500 × 5` (`window 548×400`):

| Build | Platform | Vertical | Horizontal | Diagonal |
| --- | --- | ---: | ---: | ---: |
| `7c6c157` | offscreen | 402.3 µs | 440.4 µs | 459.1 µs |
| working tree | offscreen | 451.2 µs | 438.3 µs | 510.0 µs |
| `7c6c157` | Wayland | 661.6 µs | 676.6 µs | 749.3 µs |
| working tree | Wayland | 755.1 µs | 765.8 µs | 859.1 µs |

Explanation of the resize delta: the System Information box now paints 17
`QLabel`s per resize step instead of 9, and because `ptm-resize-bench`
forces a 400 px window height, the taller box brings the vertical scrollbar
into view (`QScrollBar 1.00` horizontal, `0.18–0.35` vertical), which adds
`QScrollBar` painting and a second `QTreeView::viewport` paint inside Qt.
Fitting single-line elided labels synchronously in their `Resize` event
filter (instead of on the 0 ms timer) kept `QGroupBox` and `QWidget` at
`1.00` paints/step and cut Wayland horizontal drag from 814.4 to 765.8 µs
(−48.6 µs/step).

Limits: offscreen and nested KWin, not the regular desktop session;
synthetic client-side resizes, not compositor-driven drags; non-hybrid
Intel and AMD Ryzen favored-core fixtures not verified on real hardware.

## 2026-12-02, Codex (GPT-6) — independent System Information implementation measurements

Release `-Wall -Wextra`, baseline `7c6c157`, working-tree implementation
snapshot with code-and-tests diff SHA-256 beginning `d7cd44b60a2a`.
Core Ultra 7 270K Plus, kernel 7.3.6-3-cachyos, Qt 6.12.1 and KWin 6.8.3.
Scratch probes, fixture roots, traces and outputs are under
`build/system-info-impl-audit/`.

- `probe-base` and `probe-release` ran `readMachineInfo()` 121 times on
  P-core 4, with no plasmashell version subprocess. Median thread CPU was
  **9.19 → 245.62 µs**. An offscreen startup probe pinned to P-core 2
  measured start of main to first table viewport paint with data over
  seven interleaved launches. Median wall time was **96.52 → 98.52 ms**.
  This starts before QApplication construction and ends at paint entry,
  excluding the launcher, loader and compositor presentation.
- Paired `tools/idle-cpu.sh` 60 s rounds, baseline on CPU 2 and then CPU 3,
  gave **1.90% → 1.90%** and **1.93% → 1.90%** of one core. System process
  counts were 623 and 606. At about 57 s in round one, RSS/PSS/PSS_Anon
  was **68,360/16,225/10,976 → 68,612/16,685/11,320 KiB**. The paired
  instances shared libraries. Each instance used an isolated session name.
- Seven seconds of offscreen file tracing returned four `meminfo` opens,
  one `cpuinfo` open and one DRM directory open. The collector-only trace
  used cached PCI identifiers and name databases. The iGPU remained active
  over the probe, so there was no live suspended-device wake check.

GUI-thread CPU in µs per synthetic 1 px step, baseline → change. Fixed
height runs use the existing `ptm-resize-bench`. Opening-size runs use
the same benchmark with its forced 400 px resize removed. Offscreen used
1,000 steps × 5 and nested KWin 600 × 5. P-core 2 except for the offscreen
opening-size run (P-core 4).

| Platform and starting size | Vertical | Horizontal | Diagonal |
| --- | ---: | ---: | ---: |
| Offscreen 548×400, two runs | 422–422 → 468–470 | 497–498 → 431–432 | 482–483 → 525–526 |
| Offscreen opening 548×330 → 548×434 | 419 → 493 | 382 → 493 | 475 → 542 |
| Wayland 548×400 | 694 → 743 | 701 → 692 | 804 → 860 |
| Wayland opening 548×330 → 548×439 | 639 → 783 | 588 → 764 | 740 → 911 |

The new opening geometry and eight added labels contribute to the measured
resize cost. In the opening-size Wayland comparison vertical and diagonal
viewport paints decreased slightly, so extra viewport paints do not explain
that regression. At fixed height they increased for those directions.
The independent preview in isolated KWin showed the expected hardware labels
and six full app-list rows. The benchmarks do not exercise compositor-driven
edge drags or the regular desktop.

## 2026-12-02, Claude Code (Claude Opus 5.5) — System Information resize cost (#20)

HEAD `7c6c157` against the reviewed working tree, same session, P-core 2,
`ptm-resize-bench` at the same 548×400 outer size. Offscreen 5 × 2000
steps, two rounds; nested-KWin Wayland 5 × 1000, two rounds.

| Platform | Direction | HEAD | Tree | Change |
| --- | --- | --- | --- | --- |
| offscreen | vertical | 429 µs | 473 µs | +10% |
| offscreen | horizontal | 507 µs | 437 µs | −14% |
| offscreen | diagonal | 490 µs | 531 µs | +8% |
| Wayland | vertical | 740 µs | 828 µs | +12% |
| Wayland | horizontal | 781 µs | 809 µs | +4% |
| Wayland | diagonal | 859 µs | 962 µs | +12% |

perf (offscreen, vertical): label paints per step 9 → 17; `QLabel::paintEvent`
9.8% of 443 µs (43 µs) → 18.4% of 488 µs (90 µs), which is the whole
difference; text shaping (HarfBuzz) dominates it. Horizontal improves
because #12 stops refitting unchanged text. The tree also opens taller
(four table rows, #8), so comparisons at each build's opening size show
larger numbers (Codex: +23–30%).

## 2026-12-02, Codex (GPT-6) — System Information fix verification

Compared the previously audited Gemini snapshot (`d7cd44b60a2a` code
diff) with `608e4c5` on the Core Ultra 7 270K Plus, pinned to P-core 2.
Both probes used Release builds of `readMachineInfo()` without the
plasmashell version subprocess. The medians of the two 121-call rounds
were **246.89 and 247.06 µs** before the fixes and **239.55 and 240.48 µs**
after them. Each probe returned 24 cores, 24 threads, favored CPUs 1 and
4, and the same GPU names. This measures launch-only collection. Reviewed
the existing idle, paint and resize measurements for #20 and kept the
user's acceptance. Scratch commands and logs are under
`build/system-info-fix-review/`.

## 2026-12-02, Codex (GPT-6) — CPPC and Plasma preview fixes (#22–#24)

Compared Release `608e4c5` against the working tree on the Core Ultra 7 270K
Plus, Qt 6.12.1 and KWin 6.8.3, with the `powersave` governor. The machine
had an active encode during the end-to-end measurements. Scratch probes
and replay logs are under `build/system-info-preview-fixes/`.

| Measurement | Baseline | Working tree |
| --- | ---: | ---: |
| Launch-only `readMachineInfo()`, median thread CPU | 239.3 µs | 239.7 µs |
| First table paint with data, offscreen, round one | 150.47 ms | 155.71 ms |
| First table paint with data, offscreen, reversed order | 177.19 ms | 177.14 ms |
| Preview start to nested socket and app spawn | 121.5 ms | 121.6 ms |
| Paired offscreen idle CPU, percent of one core | 3.33% | 3.30% |
| RSS / PSS / anonymous PSS | 69,172 / 16,725 / 11,360 KiB | 69,216 / 16,681 / 11,324 KiB |

The collector result is the median of four 121-call rounds per build,
pinned to P-core 2 with the version subprocess omitted. On this host the
result still included favored CPUs 1 and 4. The first-data paint probe used
eight alternating launches per build in each round on P-core 2. It timed
from main entry through the first viewport paint containing rows. The
first-round difference did not repeat. The nested Wayland timing used four
launches per script with the same Release app and timed to the preview's
ready message. Ranges were 65.8–129.6 ms before and 67.3–126.6 ms after.

Idle CPU was measured for 120 s after a 5 s warmup in isolated offscreen
instances on P-cores 2 and 3, with the normal 2 s sample and 4 s PSS
cadences. Memory came from `smaps_rollup` at the end of that interval.
System load averages were 41.58 at the beginning and 25.19 at the end.

## 2026-12-02, Codex (GPT-6) — preview teardown review (#25–#27)

Compared `5e8f315` and `b386a67` on P-core 2 using eight interleaved
mock preview launches per variant. Median wall time from command spawn
to normal exit was 31.94 → 32.52 ms. The service survived 8/8 runs before
the fix and 0/8 after. This times script startup and teardown with mock
services. The commits do not change the application binary or sampling
path. Scratch replay and results are in `build/preview-teardown-review/`.

## 2026-12-02, Antigravity (Gemini 4 Neon) — CPU usage column in Running Applications

Machine: Core Ultra 7 270K Plus, kernel `7.3.6-3-cachyos`, `powersave` governor,
`scx` disabled, Qt 6.12.1, KWin 6.8.3, load ~0.5–1.6, 535–537 processes.
Builds: Release `108724c` (before) vs Release working tree (after), built with
`-Wall -Wextra -DPTM_BENCHMARKS=ON`.

Paired 60 s offscreen idle CPU (`tools/idle-cpu.sh`, 5 s warmup, swapped
P-cores 2 and 3):

| Round | Build | Core | User | Sys | Total (1 core) | `PSS_Anon` |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 1 | `108724c` | 2 | 0.13% | 1.48% | 1.61% | 11,284 KiB |
| 1 | working tree | 3 | 0.13% | 1.48% | 1.61% | 11,268 KiB |
| 2 (swapped) | working tree | 2 | 0.13% | 1.47% | 1.60% | 11,280 KiB |
| 2 (swapped) | `108724c` | 3 | 0.13% | 1.47% | 1.60% | 11,248 KiB |

Added idle CPU is 0.00%: CPU ticks are parsed in a single pass from the same
per-PID `/proc/<pid>/stat` read already done for PID start times, `/proc/stat`
uses a kept-open descriptor with a 512-byte `pread` at offset 0 (a small
userspace copy), and the model diffs displayed tenths of a percent so
sub-display jitter emits no `dataChanged`.

Resize drag (`ptm-resize-bench`, pinned to P-core 2; median of 7 × 2000 steps
offscreen, 5 × 1000 steps in nested KWin Wayland):

| Build | Platform | Vertical | Horizontal | Diagonal | None |
| --- | --- | ---: | ---: | ---: | ---: |
| `108724c` | offscreen | 435.3 µs (5.22%) | 448.0 µs (5.38%) | 497.5 µs (5.97%) | 1.3 µs |
| working tree | offscreen | 471.4 µs (5.66%) | 467.7 µs (5.61%) | 559.7 µs (6.72%) | 1.3 µs |
| `108724c` | Wayland | 745.3 µs (8.94%) | 781.8 µs (9.38%) | 860.8 µs (10.33%) | 1.4 µs |
| working tree | Wayland | 803.4 µs (9.64%) | 833.5 µs (10.00%) | 913.3 µs (10.96%) | 1.4 µs |

Paint counts per step are unchanged (`QHeaderView::viewport 1.00`,
`QTreeView::viewport 1.26/2.00` offscreen and `1.07/2.00` Wayland, `QLabel 17.00`).
Caching the formatted CPU and Memory cell strings in `ApplicationMemoryModel`
trimmed offscreen horizontal drag from 476.2 µs (+8.6%) down to 467.7 µs (+4.4%)
by removing per-paint `QLocale` formatting. The remaining cost was +20–62
µs/step (+4.4% to +12.5% offscreen and +6.1% to +7.8% Wayland). Diagonal
offscreen also saw 0.35 vs
0.26 scrollbar paints/step. The fourth column adds cell painting across
visible rows.

## 2026-12-02, Codex (GPT-6) — CPU usage audit

Recomputed Gemini's resize deltas from the reported raw measurements.
The largest recorded offscreen change is diagonal, 497.5 → 559.7
µs/step (+62.2 µs or +12.5%). The reported Wayland range is +6.1–7.8%.
The two paired idle runs each show the same displayed CPU percentage.
The implementation measurements cover anonymous PSS. Full RSS/PSS and
sample-to-paint latency remain unmeasured for this change.

The independent offscreen replay used Release, Qt 6.12.1, P-core 2,
load average 0.99 at the start, and a fixed 548×400 opening size. Two
interleaved rounds of `ptm-resize-bench 1000 5 diagonal` measured baseline
509.3 and 509.1 µs/step and working-tree 547.0 and 547.5 µs/step (+7.5%).
The comparable baseline is the existing `608e4c5` benchmark build, whose
resize and painting code matches `108724c`. The intervening collector
change affects startup CPPC classification. Paint counts matched between
builds in the replay. Raw results and correctness probes are under
`build/cpu-usage-audit/`.

## 2026-12-02, Claude Code (Claude Opus 5.5) — CPU column audit checks

Paired `tools/idle-cpu.sh` 60 s, `108724c` vs working tree (Release),
P-cores 2/3 then swapped, about 581 processes, load 1.0–2.4: 1.98% vs
2.00%, 1.82% vs 1.83%; `PSS_Anon` 11,296–11,324 KiB. No idle cost.

`/proc/stat` (6,445 bytes here): 512-byte `pread` on a kept-open fd 10.6 µs,
open + full read 13.0 µs, best of 5 × 2,000 from Python. The kernel builds
nearly the whole file on any read, so the small `pread` saves little; the
earlier note that it avoids per-CPU output is wrong (#34). `/proc/self/stat`:
2.5 µs.

## 2026-12-02, Codex (GPT-6) — CPU usage fixes and complete measurements

Release `108724c` (pre-column), Gemini's snapshot and the corrected
collector. Core Ultra 7 270K Plus, Qt 6.12.1 and KWin 6.8.3. Logs and
probes are under `build/cpu-usage-fixes/`.

Two 60 s paired offscreen idle runs after a 5 s warmup used rotating
P-cores 3, 4 and 5. At the start and end of the first run the 1-minute
load averages were 1.10 and 1.95. The second went from 1.95 to 1.77.

| Round | Build | CPU (% of one core) | RSS / PSS / PSS_Anon (KiB) |
| --- | --- | ---: | ---: |
| 1 | Pre-column | 1.88 | 69,192 / 16,186 / 11,308 |
| 1 | Gemini | 1.82 | 69,364 / 16,217 / 11,296 |
| 1 | Corrected | 1.90 | 69,132 / 16,209 / 11,316 |
| 2 | Pre-column | 2.08 | 68,900 / 16,475 / 11,284 |
| 2 | Gemini | 2.03 | 69,108 / 16,548 / 11,312 |
| 2 | Corrected | 2.00 | 69,360 / 16,592 / 11,300 |

Instrumented Release runs on offscreen P-cores 6 and 7, swapped in the
second round, timed 26 samples per build after excluding the startup
sample. The baseline to corrected median worker-thread CPU was
**21.09 → 21.17 ms**. Dispatch to first table viewport paint with the
updated sample was **21.36 → 21.71 ms**. The ranges were 2.36–75.32 and
2.39–75.28 ms respectively. This ends at paint, before presentation.
The tested role-lookup experiment changed the code used for paint by
less than the run-to-run spread in its own benchmark and was removed.

Resize values before caching the RAM meters are means of two interleaved per-build
medians, five runs of 650 synthetic 1 px steps at 548×400. Offscreen was
pinned to P-core 3 and nested Wayland to P-core 2. The 1-minute Wayland load
average was 1.09 at the start.

| Platform | Direction | Pre-column | Corrected | Change |
| --- | --- | ---: | ---: | ---: |
| Offscreen | Vertical | 461.7 µs | 491.3 µs | +6.4% |
| Offscreen | Horizontal | 433.1 µs | 460.9 µs | +6.4% |
| Offscreen | Diagonal | 519.9 µs | 546.4 µs | +5.1% |
| Nested Wayland | Vertical | 748.9 µs | 799.4 µs | +6.7% |
| Nested Wayland | Horizontal | 697.4 µs | 716.1 µs | +2.7% |
| Nested Wayland | Diagonal | 862.7 µs | 895.0 µs | +3.8% |

The CPU column still adds 18.7–50.5 µs per step in these runs. The matching
three-way replay, with Gemini's snapshot included, showed comparable
resize costs before and after the collector fixes. The meter cache was
measured separately below.

### Resize after caching the RAM meters

Compared Release `108724c` with the working tree at 548×400. The
rendered-meter cache is bounded to 512 KiB per view and keyed by style,
palette, state, dimensions, fill, scale and pixel phase. Custom styles
outside the tested set, other scales and unsupported transforms use
direct style painting. The 150% replay set the client scale with
`QT_SCALE_FACTOR`. The values below are means of the two interleaved
per-build medians. An individual median represents five runs of
650 one-pixel synthetic steps. Offscreen 100% and Wayland Breeze ran
on P-core 3, Wayland Platinum on P-core 2 and offscreen 150% on P-core 1.

| Platform and style | Scale | Vertical (before → after) | Horizontal (before → after) | Diagonal (before → after) |
| --- | ---: | ---: | ---: | ---: |
| Offscreen Fusion | 100% | 455.6 → 409.4 µs | 435.4 → 402.6 µs | 513.7 → 463.9 µs |
| Wayland Platinum | 100% | 753.5 → 749.5 µs | 706.2 → 706.2 µs | 881.0 → 870.9 µs |
| Wayland Breeze | 100% | 1487.8 → 1466.5 µs | 1377.5 → 1388.3 µs | 1732.2 → 1705.5 µs |
| Offscreen Fusion | 150% | — | — | 961.4 → 703.2 µs |
| Wayland Platinum | 150% | — | — | 1564.9 → 1548.4 µs |

The Platinum 100% diagonal value is the focused replay after adding
the 150% path. The remaining 100% cells are from the full direction
replay. The 150% offscreen replay had wider run-to-run spread, and
both corrected runs were faster than both baseline runs. Breeze's
horizontal median rose 0.8%, while its other two directions improved.
Platinum fixture renders matched direct style painting exactly at both
scales, including after changing the palette and selection. The
maximum absolute channel difference in the equivalent Fusion and
Breeze checks was two levels out of 255.

The final-cache 90 s paired offscreen idle replay measured 1.99%,
2.02% and 2.07% of one core across the pre-column, Gemini and corrected
builds. Their RSS/PSS/PSS_Anon was 68,884/16,545/11,292,
68,764/16,613/11,316 and 68,828/16,642/11,324 KiB respectively. The
repeat paint probe on P-cores 0 and 7 measured 26 steady samples per
build. Median worker CPU was 22.72 → 23.30 ms. Median dispatch to
viewport paint was 22.99 → 23.58 ms, with ranges 2.05–75.47 and
2.38–74.01 ms. This does not time compositor presentation.
The regular desktop and compositor-driven edge drags remain unverified.

## 2026-12-02, Claude Code (Claude Opus 5.5) — RAM meter cache reverted (#31)

The user chose to revert the meter cache and accept the CPU column's resize
cost. Release `108724c` (pre-column) vs the working tree after the revert,
`ptm-resize-bench` at 548×400, P-core 3, two interleaved rounds (offscreen
5 × 1500 steps, nested-KWin Wayland 5 × 800 steps), averaged. Load 1.2 at
the start (3–4 a few minutes earlier from other work).

| Platform | Direction | `108724c` | Reverted tree | Change |
| --- | --- | ---: | ---: | ---: |
| offscreen | vertical | 457.6 µs | 494.1 µs | +7.9% |
| offscreen | horizontal | 437.5 µs | 464.1 µs | +6.1% |
| offscreen | diagonal | 514.5 µs | 552.2 µs | +7.3% |
| Wayland | vertical | 816.2 µs | 864.6 µs | +6.0% |
| Wayland | horizontal | 818.3 µs | 850.6 µs | +4.0% |
| Wayland | diagonal | 947.6 µs | 987.4 µs | +4.2% |

Idle and per-sample costs are unaffected by the revert (the cache only
changed painting); see Codex's entry above for those.

## 2026-12-02, Antigravity (Gemini 4 Neon) — dynamic Share bar (RAM / CPU toggle)

Machine: Core Ultra 7 270K Plus, kernel `7.3.6-3-cachyos`, `powersave` governor,
`scx` disabled, Qt 6.12.1, KWin 6.8.3, load ~1.9–2.6, 596–597 processes.
Builds: Release `1b03680` (before) vs Release working tree (after), built with
`-Wall -Wextra -DPTM_BENCHMARKS=ON`.

Paired 60 s offscreen idle CPU (`tools/idle-cpu.sh`, 5 s warmup, swapped
P-cores 2 and 3):

| Round | Build | Core | User | Sys | Total (1 core) | `PSS_Anon` |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 1 | `1b03680` | 2 | 0.08% | 1.83% | 1.91% | 11,312 KiB |
| 1 | working tree | 3 | 0.10% | 1.82% | 1.92% | 11,308 KiB |
| 2 (swapped) | working tree | 2 | 0.13% | 1.80% | 1.93% | 11,348 KiB |
| 2 (swapped) | `1b03680` | 3 | 0.10% | 1.83% | 1.93% | 11,308 KiB |

Resize drag (`ptm-resize-bench`, pinned to P-core 2; median of 7 × 2000 steps
offscreen, 5 × 1000 steps nested-KWin Wayland):

| Build | Platform | Vertical | Horizontal | Diagonal | None |
| --- | --- | ---: | ---: | ---: | ---: |
| `1b03680` | offscreen | 494.2 µs | 462.6 µs | 561.0 µs | 1.3 µs |
| working tree | offscreen | 494.0 µs | 462.7 µs | 563.0 µs | 1.3 µs |
| `1b03680` | Wayland | 812.8 µs | 828.8 µs | 936.9 µs | 1.4 µs |
| working tree | Wayland | 834.6 µs | 815.9 µs | 925.1 µs | 1.4 µs |

Paint counts per step are unchanged across all directions. No measurable idle
CPU, memory, or resize regression (Wayland deltas −1.6% to +2.7% are within
normal nested-compositor variance).

## 2026-12-02, Codex (GPT-6) — active Share mode audit

Gemini's idle and resize results above cover the default RAM mode. The
startup command and the resize benchmark never trigger the View action.
Independently compared the two modes on the same Release working-tree
build with a 630×700 offscreen window and a proc fixture. All 12 visible
application rows and the System row changed CPU percentages on every
2 s sample. RAM and process membership were fixed. Each mode used a
separate process. Four paired runs swapped P-cores 2 and 3 between
runs. The 1-minute load average was 7.04 before the runs.

| Share mode | Median viewport paint CPU | Median first CPU change notification to viewport paint entry |
| --- | ---: | ---: |
| RAM | 0.32 ms | 0.088 ms |
| CPU | 1.45 ms | 0.145 ms |

The 12 post-warmup paints per mode show an extra 1.13 ms of GUI-thread
paint CPU per changing sample. Repeated every two seconds, that would
use about 0.06 percentage points of one core under this workload.
The measurements time the viewport paint event, without compositor
presentation. The fixture and raw results are under
`build/share-bar-audit/`.

## 2026-12-02, Codex (GPT-6) — Share localization fixes

Compared the Release Share toggle before and after the localization
and tooltip fixes. On P-core 2, five runs of 700 synthetic horizontal
steps per invocation at 548×400 offscreen, interleaved before, after,
after, before. Initial load average was 0.98. The two before medians
were 457.5 and 456.9 µs of GUI CPU per step. The two after medians
were 456.8 and 458.3 µs. Both builds painted twice per step in the
table viewport. The steady-state change is within repeat variation.
The locale fixes run only when locale text or column metrics change.
The localization probe and benchmark output are under
`build/share-bar-fixes/`.

## 2026-12-02, Claude Code (Claude Opus 5.5) — processor count lines hidden

`8865006` vs the working tree (two count labels hidden), offscreen
`ptm-resize-bench` at 548×400, P-core 3. Paint counts per step (reliable):
labels 17.01 → 15.01 in every direction; vertical drag table viewport
1.38 → 1.22 and scroll bar 0.38 → 0.22 (the table has more room).

Timings are **not usable**: load average 14–27 during the runs (the user was
playing a game), and HEAD's own vertical median moved 532 → 500 µs between
rounds. Recorded for completeness: vertical HEAD 532.3 / 500.3 µs vs tree
497.4 / 485.0 µs; horizontal HEAD 493.7 / 468.0 µs vs tree 490.6 /
482.7 µs. No Wayland run. Rerun on a quiet machine.

Rerun on a quiet machine (load 4.3 falling to 1.4, game closed), same
builds, two interleaved rounds each:

| Platform | Direction | `8865006` | Lines hidden | Change |
| --- | --- | ---: | ---: | ---: |
| offscreen | vertical | 435.7 µs | 416.5 µs | −4.4% |
| offscreen | horizontal | 464.6 µs | 483.5 µs | +4.1% |
| offscreen | diagonal | 491.1 µs | 472.7 µs | −3.7% |
| Wayland | vertical | 808.8 µs | 758.2 µs | −6.3% |
| Wayland | horizontal | 848.8 µs | 803.1 µs | −5.4% |
| Wayland | diagonal | 926.0 µs | 881.2 µs | −4.8% |

The offscreen horizontal rise is the bigger table, not per-row cost: at
548×400 the table viewport grew from 500×82 to 500×112 px, 4.3 → 5.9
visible rows (a probe built from each version), and a width change repaints
every visible row. Per visible row it's cheaper. Screenshots in stock
light, dark and Platinum: the processor shows its name only; four or more
table rows at the opening size; no leftover preview files or processes.

## 2026-12-02, Claude Code (Claude Opus 5.5) — table sorting

`d6100d4` vs the working tree; machine freshly rebooted, load 0.4–1.2.

Idle, `tools/idle-cpu.sh` 60 s, three builds side by side, cores rotated
(the CPU-sort build is a scratch copy that starts sorted by CPU, since the
app always starts in Application order):

| Build | Round 1 | Round 2 | `PSS_Anon` |
| --- | ---: | ---: | ---: |
| `d6100d4` | 1.19% | 1.13% | 11,212–11,220 KiB |
| sorting, default (Application) | 1.19% | 1.14% | 11,208–11,216 KiB |
| sorting, CPU sort | 1.17% | 1.19% | 11,220–11,288 KiB |

No idle cost in either mode. (At idle few rows change CPU; under changing
load CPU sort also moves rows each sample, each move repainting like any
changed row.)

Resize, `ptm-resize-bench` at 548×400, P-core 3, two interleaved rounds:
offscreen vertical 379.6 → 382.4 µs (+0.7%), horizontal 416.6 → 417.8 µs
(+0.3%), diagonal 436.3 → 437.5 µs (+0.3%), from the header's sort arrow;
nested-KWin Wayland vertical 1394.6 → 1390.9 µs, horizontal 1552.3 →
1560.7 µs, diagonal 1629.7 → 1635.4 µs (within noise; absolute values are
higher than earlier entries because of the post-reboot state, same for
both builds).

## 2026-12-02, Antigravity (Gemini 4 Neon) — independent audit of table sorting (`3fda26b`)

Machine: Core Ultra 7 270K Plus, kernel `7.3.6-3-cachyos`, `powersave` governor,
`scx` disabled, Qt 6.12.1, KWin 6.8.3, load 0.47–0.86, 533–537 processes.
Builds: Release `d6100d4` vs `3fda26b` (`-Wall -Wextra -DPTM_BENCHMARKS=ON`).

Paired 60 s offscreen idle CPU (`tools/idle-cpu.sh`, 5 s warmup, swapped
P-cores 2 and 3):

| Round | Build | Core | User | Sys | Total (1 core) | `PSS_Anon` |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 1 | `d6100d4` | 2 | 0.10% | 1.08% | 1.18% | 11,192 KiB |
| 1 | `3fda26b` | 3 | 0.10% | 1.08% | 1.18% | 11,196 KiB |
| 2 (swapped) | `3fda26b` | 2 | 0.12% | 1.12% | 1.24% | 11,200 KiB |
| 2 (swapped) | `d6100d4` | 3 | 0.13% | 1.07% | 1.20% | 11,280 KiB |

Resize drag (`ptm-resize-bench`, P-core 2; median of 7 × 2000 steps offscreen,
5 × 1000 steps nested-KWin Wayland):

| Build | Platform | Vertical | Horizontal | Diagonal | None |
| --- | --- | ---: | ---: | ---: | ---: |
| `d6100d4` | offscreen | 381.0 µs | 417.4 µs | 438.6 µs | 1.3 µs |
| `3fda26b` | offscreen | 386.4 µs | 422.2 µs | 443.9 µs | 1.3 µs |
| `d6100d4` | Wayland | 1358.8 µs | 1535.9 µs | 1596.8 µs | 1.4 µs |
| `3fda26b` | Wayland | 1352.0 µs | 1531.0 µs | 1596.5 µs | 1.4 µs |

Confirms Claude's numbers: no idle CPU or memory overhead, small offscreen
resize increase (+1.1% to +1.4%, +4.8–5.4 µs/step) from the header sort arrow,
Wayland resize within noise (−0.5% to 0.0%), and identical paint counts.

## 2026-12-02, Codex (GPT-6) — active table sorting audit

Compared Application and CPU sorts on the same Release `3fda26b`
build. Four paired offscreen runs swapped P-cores 2 and 3. The 630×700
window held 12 application rows plus System, with stable memory and
alternating CPU ranks at the normal 2 s cadence. Share stayed in RAM
mode. App ordering added zero row moves per run, and CPU ordering added
41. Excluding the first paint in each run left 12 viewport paints per
mode. Median GUI-thread CPU spent inside the paint event was 0.254 ms
in Application order and 1.098 ms in CPU order. The extra 0.844 ms
would use about 0.04 percentage points of one core at that cadence.
This paint measurement excludes model updates and compositor
presentation. Scratch fixture and raw results are under
`build/sorting-audit/`.

## 2026-12-02, Claude Code (Claude Opus 5.5) — sorting audit fixes (#41, #43)

`3fda26b` vs the working tree, offscreen `ptm-resize-bench` at 548×400,
P-core 3, two interleaved rounds, load 0.5–0.9: minimum width 548 px both;
vertical 451.9 → 448.6 µs, horizontal 485.0 → 484.7 µs, diagonal 505.4 →
504.7 µs. No change; the width pass runs only on header clicks and
font/style/scale changes.

## 2026-12-03, Antigravity (Gemini 4 Neon) — CPU page plan review probes (`6dca8a3`)

Machine: Core Ultra 7 270K Plus, kernel `7.3.6-3-cachyos`, `powersave` governor,
Qt 6.12.1, pinned to P-core 2 (`taskset -c 2`), load ~0.7–0.8. Cost checks of
the data sources and geometry proposed in `docs/PLAN-CPU-TAB.md` (no
implementation yet).

Data-source reads using kept-open fds and `pread(..., 0)` from Python. Warm
runs are median of 11 batches × 50 tight iterations (reflecting kernel jiffy
caches); spaced runs are median of 15 reads with 50 ms gaps (closer to real
2 s sampling):

| Probe | Warm thread CPU | 50 ms-spaced CPU | 50 ms-spaced wall (max) |
| --- | ---: | ---: | ---: |
| `/proc/stat` `pread(512)` | 11.08 µs | — | — |
| `/proc/stat` `pread(16384)` (5,746 B) | 10.67 µs | 67.5 µs | 66.8 µs (91.4 µs) |
| 24× `scaling_cur_freq` `pread(64)` | 5.48 µs | 46.9 µs | 44.2 µs (73.3 µs) |
| 24× `cpuinfo_avg_freq` `pread(64)` | 5.39 µs | 39.3 µs | 36.7 µs (60.7 µs) |
| 1× `coretemp` `Package id 0` `pread(64)` | 0.19 µs | 9.4 µs | 7.1 µs (15.9 µs) |
| 24× `coretemp` `Core *` `pread(64)` | 5.27 µs | 42.1 µs | 39.5 µs (57.2 µs) |
| 1× `intel-rapl:0/energy_uj` `pread(64)` | 0.91 µs | 19.2 µs | 209.3 µs (320.4 µs) |
| 1× `/proc/loadavg` `pread(128)` | 0.31 µs | 10.0 µs | 7.4 µs (13.3 µs) |

Notes:
- Total CPU-page collector read cost (including all 24 core temperatures) is
  ~185 µs thread CPU (~0.01% of one core at 2 s cadence), ~100× cheaper than
  the Applications page's PSS sampling.
- Verified `pread(fd, ..., 0)` returns fresh values matching fresh opens on
  `/proc/stat`, `intel-rapl:0/energy_uj`, `scaling_cur_freq`, and
  `cpuinfo_avg_freq`. Over a 2 s check, `scaling_cur_freq` and
  `cpuinfo_avg_freq` matched on 24/24 CPUs on kernel 7.3 `intel_pstate`.
- Offscreen Qt probe against Release `6dca8a3` (`Noto Sans` 9.0 pt default):
  `AboutWindow` opened at `548×404`, `minimumSize = 548×315`,
  `layout()->minimumSize() = 396×293` (`QGroupBox` `minimumSizeHint = 364×128`),
  header sections `App=195, Cpu=65, Mem=90, Share=164` (`viewport = 514 px`).
  Glyph advances for C1 column math: base 9.0 pt (`'3.9'=17`, `'41%'=24`,
  `'100%'=31`, `'23'=14`, `'GHz'=23`, `'°C'=13`), secondary 7.5 pt (`'3.9'=14`,
  `'41%'=20`, `'100%'=25`, `'23'=11`, `'GHz'=19`, `'°C'=11`).

Limits: Python syscall probes only (no C++ collector or widget paint timings
yet); offscreen 9.0 pt font (Plasma Breeze defaults to 10 pt).

## 2026-12-03, Codex (GPT-6) — CPU page step 1

Compared a Release build from a local archive of `6abc0a3` with the
working tree. Core Ultra 7 270K Plus, CachyOS 7.3.6-3, Qt 6.12.1, powersave.
All app runs used private display names and a disconnected network namespace.
Offscreen runs saw host procfs. KWin used a virtual output, private D-Bus,
runtime directory and PID namespace. It saw a smaller process list. Compare
within each platform. Load average ranged from about 0.7 to 2.5 over the
session, which included builds and preview captures.

| GUI thread µs per resize | Before, offscreen | Expanded | Folded | Before, Wayland | Expanded | Folded |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Vertical | 365.3 | 424.8 | 394.2 | 1199.1 | 1416.4 | 1306.5 |
| Horizontal | 431.8 | 476.6 | 459.0 | 1252.9 | 1425.0 | 1311.4 |
| Diagonal | 420.3 | 472.7 | 452.1 | 1419.1 | 1618.0 | 1491.7 |
| Horizontal across T | — | 468.3 | | — | 1354.8 | |

`taskset -c 2 <build>/ptm-resize-bench 600 5`, median of five runs per
case. Each sawtooth covers 200 logical pixels. Expanded runs start at
the opening width. Folded runs start at the minimum with manual folding
locked. Crossing starts at the minimum with automatic folding enabled.
The crossing figure includes ordinary steps as well as the changes of
state. These are client-driven resize and paint costs. The benchmark
does not time display scanout or compositor CPU.

Wayland expanded drags cost an extra 172–217 µs per step. At 120 steps/s that adds 2.1–2.6% of one core while
dragging. The paint counters show Qt repaints the two-row list viewport
and button once per step and traverses the new page containers. The wider
expanded window also has more pixels to paint. A scratch trial marking the
rail surfaces as static contents did not eliminate those paints. The
measured regression needs user review before commit (#50).

| Single action, median GUI µs including queued layout and paint | Offscreen | Wayland |
| --- | ---: | ---: |
| Manual fold / unfold | 440 / 477 | 630 / 662 |
| Overlay open / close | 468 / 428 | 499 / 461 |
| Applications → CPU / CPU → Applications | 39 / 356 | 61 / 387 |

Use `ptm-resize-bench 600 5 transitions` for the last table. Each direction
has 51 observations. The median page switch is warm. The baseline has no
navigation actions.

| Offscreen, 195 s after a 5 s warmup | Baseline Applications | New Applications | Empty CPU |
| --- | ---: | ---: | ---: |
| CPU, % of one core | 0.200 | 0.205 | 0.185 |
| RSS, KiB | 65,180 | 66,040 | 65,888 |
| PSS, KiB | 15,250 | 15,236 | 15,267 |
| Anonymous PSS, KiB | 11,152 | 11,372 | 11,352 |

Three simultaneous instrumented launches, pinned to P-cores 2, 3 and 5.
The harness verified the selected page, read process ticks and
`smaps_rollup`, then terminated its children. The Applications CPU
difference amounts to one clock tick over the run. RSS grew by 860 KiB
and anonymous PSS by 220 KiB with the rail and page containers. Total PSS
varied with other processes sharing Qt and theme libraries.

Warm launch to the end of the first window paint, measured from immediately
before spawning the process, was **25.71 → 26.26 ms** (12 alternating launches
per build on core 2, ranges 24.95–30.17 and 25.14–27.03 ms). The extra list,
icons and page containers are constructed at launch. The CPU widget is lazy.
Offscreen client size after the first sample was **548×404 → 645×404**.
Both table viewports measured **514×116**. The new minimum was 572 px and
T was 645 px. In the Wayland bench the corresponding widths were 580 and 660.

An additional scratch build timestamped the worker's finished snapshot and
the end of the next Applications table viewport paint (`latency.py`).
On core 2, at the default interval, the first sample took 6.58 → 6.03 ms
from snapshot to paint. Across the following 13 samples the median was
448 → 546 µs (ranges 307–620 and 227–674 µs). This small run includes
model updates and the new page hierarchy's painting. Worker CPU per sample
was 5.50 → 4.64 ms median (ranges 1.64–6.28 and 1.61–6.28 ms). Both builds
sampled live processes and alternated exact PSS collection. The collector
code is identical.

Local harnesses and raw results are in `build/step1/` (ignored).
`isolated` starts the disconnected offscreen sandbox. `nested` starts the
approved virtual KWin. `off-final.log` and `way-final.log` include the
min/max and paint counts. `measure.py launch`, `idle-run.py` and
`probes.py` use the same production window and entry point with a timed
QApplication subclass in scratch binaries. No probe runs in the shipped app.

## 2026-12-03, Claude Code (Claude Opus 5.5) — step 1 polish (#51–#53)

Release, offscreen, `taskset -c 2`, load 1.2. Codex's step 1 tree
(`build/bench-before`) against it plus #51–#53 (`build/bench-after`),
`ptm-resize-bench 600 5 <case>`, two interleaved rounds:

| µs per step / action | Before r1 / r2 | After r1 / r2 |
| --- | ---: | ---: |
| Expanded horizontal | 401.9 / 400.8 | 403.5 / 402.6 |
| Expanded vertical | 379.8 / 378.0 | 380.8 / 382.9 |
| Folded horizontal | 382.8 / 382.9 | 383.0 / 382.7 |
| Manual fold / unfold | 363.1 / 399.4, 366.0 / 402.8 | 368.4 / 405.0, 368.8 / 405.8 |
| Overlay open / close | 392.8 / 353.7, 395.8 / 357.0 | 394.9 / 356.9, 398.1 / 357.9 |

Within noise (+0.2–1.3%). Sampling is untouched, so idle and memory are
as Codex measured. Profile of the expanded horizontal drag (Codex's
tree): `QTreeView::paintEvent` 20%, `QLabel` 16%, `QMenuBar` 6.4%,
`QHeaderView` 6.3%, `QListView` (the rail) 5.2%, `QGroupBox` 4.8%,
`QToolButton` under 1.5%. The rail's own painting is a small part of #50;
the rest is the wider window.

## 2026-12-03, Claude Code (Claude Opus 5.5) — rail starts collapsed

Release, offscreen, `taskset -c 2`, load 0.8, full
`ptm-resize-bench 600 5` with the bench updated to open the rail itself
(the window now opens collapsed): opening width 580 = minimum width,
threshold 653.

| µs per step | Vertical | Horizontal | Diagonal |
| --- | ---: | ---: | ---: |
| Expanded (at `T`) | 413.8 | 440.1 | 469.0 |
| Collapsed (at the minimum, now the opening state) | 394.1 | 421.9 | 448.2 |

Crossing 432.4; fold/unfold 408.8 / 445.3; overlay open/close 434.9 /
395.0. Absolute numbers are higher than the earlier polish runs on
the same machine (more applications running now: the table had four
rows), so compare within this run: resizing in the opening state is about
4–5% cheaper than with the old expanded opening, and #50's Wayland cost
at the opening size drops to the folded figure Codex measured (+9%
rather than +14–17% over the pre-rail window). Wayland not re-measured.
Startup builds the same widgets; only the fold state and opening width
differ.

## 2026-12-03, Antigravity (Gemini 4 Neon) — audit verification of `e9be321` (#51–#53 + collapsed start)

Machine: Core Ultra 7 270K Plus, kernel `7.3.6-3-cachyos`, `powersave` governor,
Qt 6.12.1, KWin 6.8.3, pinned to P-core 2 (`taskset -c 2`). Compared Release
`build/bench-before` (Codex's step 1 before #51–#53 and collapsed start) against
Release `e9be321` (`build/release`) in two interleaved rounds (`BEFORE R1`,
`AFTER R1`, `AFTER R2`, `BEFORE R2`) of `ptm-resize-bench 600 5`, both offscreen
(load 0.71 → 1.72) and on nested KWin Wayland with stock Breeze (load 0.04 →
1.19). Means of the two round medians:

| Platform | Case | Codex step 1 (`bench-before`) | `e9be321` (polish + collapsed) | Change |
| --- | --- | ---: | ---: | ---: |
| Offscreen | Opening / min / T (px) | 645 / 572 / 645 | 580 / 580 / 653 | +8 px gap, opens collapsed |
| Offscreen | Expanded vertical | 353.5 µs (353.4 / 353.6) | 351.0 µs (350.3 / 351.7) | −0.7% |
| Offscreen | Expanded horizontal | 375.2 µs (374.7 / 375.8) | 378.3 µs (377.4 / 379.2) | +0.8% |
| Offscreen | Expanded diagonal | 404.0 µs (403.2 / 404.7) | 405.6 µs (404.1 / 407.0) | +0.4% |
| Offscreen | Folded vertical | 323.6 µs (323.5 / 323.6) | 333.0 µs (331.3 / 334.6) | +2.9% |
| Offscreen | Folded horizontal | 356.4 µs (356.1 / 356.7) | 359.9 µs (358.1 / 361.7) | +1.0% |
| Offscreen | Folded diagonal | 382.2 µs (382.0 / 382.3) | 385.5 µs (384.0 / 386.9) | +0.9% |
| Offscreen | Crossing | 366.7 µs (366.5 / 366.9) | 368.6 µs (367.1 / 370.1) | +0.5% |
| Offscreen | Manual fold / unfold | 338.9 / 376.2 µs | 343.6 / 381.1 µs | +4.7 / +4.9 µs |
| Offscreen | Overlay open / close | 366.7 / 328.7 µs | 372.3 / 332.8 µs | +5.6 / +4.1 µs |
| Offscreen | CPU / Applications | 37.1 / 253.1 µs | 40.1 / 258.0 µs | +3.0 / +4.9 µs |
| Wayland | Opening / min / T (px) | 659 / 580 / 659 | 588 / 588 / 667 | +8 px gap, opens collapsed |
| Wayland | Expanded vertical | 1596.9 µs (1594.7 / 1599.1) | 1600.3 µs (1594.7 / 1605.8) | +0.2% |
| Wayland | Expanded horizontal | 1586.5 µs (1586.1 / 1586.9) | 1596.3 µs (1592.8 / 1599.8) | +0.6% |
| Wayland | Expanded diagonal | 1812.4 µs (1808.9 / 1815.9) | 1819.4 µs (1820.7 / 1818.0) | +0.4% |
| Wayland | Folded vertical | 1484.1 µs (1482.4 / 1485.8) | 1482.7 µs (1481.3 / 1484.1) | −0.1% |
| Wayland | Folded horizontal | 1485.1 µs (1487.4 / 1482.8) | 1494.7 µs (1496.0 / 1493.3) | +0.6% |
| Wayland | Folded diagonal | 1689.8 µs (1686.5 / 1693.1) | 1695.3 µs (1699.2 / 1691.3) | +0.3% |
| Wayland | Crossing | 1496.3 µs (1491.6 / 1501.0) | 1503.8 µs (1511.9 / 1495.7) | +0.5% |
| Wayland | Manual fold / unfold | 819.8 / 852.5 µs | 823.6 / 861.1 µs | +3.8 / +8.6 µs |
| Wayland | Overlay open / close | 609.1 / 571.4 µs | 610.1 / 572.9 µs | +1.0 / +1.5 µs |
| Wayland | CPU / Applications | 63.7 / 501.3 µs | 68.3 / 506.7 µs | +4.6 / +5.4 µs |

Confirms Claude's 2026-12-03 measurements and closes the unmeasured Wayland gap:
#51–#53 add under 10 µs/step in both offscreen and nested Wayland (making the
rail list viewport transparent adds `QListWidget 1.00` and increases
`QWidget::viewport` from `1.00` to `2.00` paints/step), and starting collapsed
makes opening-state drags **4.1–5.8% cheaper offscreen** and **5.8–7.2% cheaper
on Wayland** (`1596.9 → 1482.7`, `1586.5 → 1494.7`, `1812.4 → 1695.3 µs`) than
the old expanded opening. Sampling code is unchanged; idle CPU and memory were
not re-measured. Limits: synthetic client-side resizes in offscreen and nested
KWin, not compositor-driven drags in the user's live session.

## 2026-12-03, Claude Code (Claude Opus 5.5) — #54–#56 fixes

Release, `taskset -c 2`, offscreen, `ptm-resize-bench 600 5`, interleaved
`e9be321` (B) and the working tree (A) as B1 A1 A2 B2; load 1.26 → 1.99.
The machine ran slower than in Gemini's run (about +35% on every case,
both builds alike), so compare within this table only. Means of the two
medians, µs:

| Case | `e9be321` | fix | Change |
| --- | ---: | ---: | ---: |
| Expanded vertical | 474.4 | 473.4 | −0.2% |
| Expanded horizontal | 533.6 | 531.8 | −0.3% |
| Expanded diagonal | 528.3 | 529.0 | +0.1% |
| Folded vertical | 455.5 | 455.7 | 0.0% |
| Folded horizontal | 515.4 | 513.3 | −0.4% |
| Folded diagonal | 508.0 | 506.8 | −0.2% |
| Crossing | 524.7 | 523.1 | −0.3% |
| Manual fold / unfold | 497.6 / 536.2 | 497.0 / 534.9 | within noise |
| Overlay open / close | 523.7 / 482.7 | 523.4 / 481.0 | within noise |
| CPU / Applications | 42.7 / 408.7 | 42.5 / 408.3 | within noise |

No change: the resize path gains one `isHidden()` compare in `fitRail()`,
the rest runs only on focus changes and metrics passes. Wayland not
re-measured.

## 2026-12-03, Antigravity (Gemini 4 Neon) — #57 destructor fix

Release, `taskset -c 2`, offscreen, `ptm-resize-bench 600 5`, interleaved
`6f269d7` (B) vs working tree (A) as B1 A1 A2 B2; load 1.24 → 1.31. Means of
the two round medians:

| Case | `6f269d7` | `#57` fix | Change |
| --- | ---: | ---: | ---: |
| Expanded horizontal | 531.1 µs (530.2 / 531.9) | 530.0 µs (529.2 / 530.8) | −0.2% |
| Folded horizontal | 512.9 µs (511.6 / 514.2) | 512.8 µs (511.6 / 513.9) | 0.0% |

Paint counts identical. Destructor-only change (`disconnect(m_overlayFocus)` in
`~AboutWindow()`): zero steady-state, sampling, or resize overhead. Wayland not
re-measured.

## 2026-12-03, Codex (GPT-6) — CPU page step 2

Release with `-Wall -Wextra`, compared with a local archive of `d837aa8`.
Core Ultra 7 270K Plus, kernel 7.3.6-3-cachyos, powersave, Qt 6.12.1.
The Applications collector and its default interval were active. Offscreen
runs saw host procfs; virtual KWin used a private PID namespace, D-Bus,
runtime directory and network namespace. No live desktop session was used.
One-minute load averages during the comparison were approximately 1.8–3.7.
Numbers below are client measurements. Nested compositor-driven mouse drags
and live desktop review are outside these measurements.

### Opening geometry

| 24 threads, logical px | Step 1 client width | Step 2 client width | CPU page width | Four-row client height |
| --- | ---: | ---: | ---: | ---: |
| Platinum, SF Pro Text 10/8 | 581 | 649 (+68) | 584 | 385 |
| Breeze, Noto Sans 10/8 | 588 | 631 (+43) | 559 | 413–417 |
| Qt offscreen Fusion, default fonts | 580 | 875 (+295) | 811 | 404 |

The Qt offscreen platform without KDE returned DejaVu LGC Sans 12 pt for
`SmallestReadableFont`. Its width increase is specific to that font. The
initial affinity estimate under `taskset -c 2` is one CPU. The step 2
benchmark checks that the first machine snapshot has arrived and the
window is at its updated floor before timing. The C1 layout caps each row
at 32 logical CPUs. At the opening height the 128- and 256-CPU presets
scroll inside the graph area. The details stay visible.

On Platinum the populated page minimum was 226 px in a 259 px page area.
On stock Breeze it was 270 px, with 279–283 px available. The opening
height rule is still based on the Applications table. At the shortest
permitted offscreen height, a 103 px C1 row keeps all number rows visible.
Screenshots are under `build/step2/screens-final/`.

### Applications and rail

GUI thread µs per resize step or action. Each resize figure averages two
run medians, each from 600 steps × 5 repetitions, pinned to CPU 2.
Transition figures use the same two runs, with 51 pairs per run.

| Action | Offscreen, step 1 → step 2 | Wayland, step 1 → step 2 |
| --- | ---: | ---: |
| Expanded vertical | 420.6 → 456.5 (+8.5%) | 1391.5 → 1453.5 (+4.5%) |
| Expanded horizontal | 479.1 → 499.3 (+4.2%) | 1380.1 → 1449.9 (+5.1%) |
| Expanded diagonal | 474.9 → 500.4 (+5.4%) | 1607.1 → 1679.9 (+4.5%) |
| Folded vertical | 402.6 → 426.2 (+5.9%) | 1267.8 → 1297.5 (+2.3%) |
| Folded horizontal | 461.2 → 481.4 (+4.4%) | 1272.7 → 1338.7 (+5.2%) |
| Folded diagonal | 455.1 → 479.9 (+5.4%) | 1479.2 → 1553.2 (+5.0%) |
| Cross threshold | 470.1 → 489.7 (+4.2%) | 1288.6 → 1352.6 (+5.0%) |
| No resize | 1.3 → 1.3 (+0.0%) | 1.4 → 1.4 (+0.0%) |
| Manual fold | 446.5 → 437.2 (-2.1%) | 578.9 → 589.1 (+1.8%) |
| Manual unfold | 482.6 → 466.3 (-3.4%) | 614.8 → 620.6 (+0.9%) |
| Open overlay | 472.6 → 496.8 (+5.1%) | 451.2 → 462.4 (+2.5%) |
| Close overlay | 431.6 → 457.5 (+6.0%) | 417.4 → 427.5 (+2.4%) |
| Show CPU (warm) | 41.8 → 144.7 (+246.2%) | 64.8 → 208.4 (+221.3%) |
| Return to Applications | 359.4 → 390.3 (+8.6%) | 352.0 → 386.1 (+9.7%) |

The window opens wider and the Applications viewport and table rows span
more pixels on each repaint. Step 2 adds no page construction on the
Applications drag path. The warm CPU switch now shows the real layout.
In a same-width control, folded horizontal drags took 481.7 → 483.5 µs
offscreen at 875 px and 1301.5 → 1321.4 µs on Wayland at 631 px. The
remaining differences were +0.4% and +1.5% in these single matched runs.
This supports the larger viewport as a contributor. The residual cost
was not isolated. The empty step 1 placeholder supplies the comparison
for CPU-page drags.

### CPU-page drags

GUI thread µs/step. Step 1 uses its empty CPU page. Step 2 uses the 24-CPU `this` view.

| Drag | Offscreen step 1 | Total | Per core | Wayland step 1 | Total | Per core |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Expanded vertical | 107.2 | 329.9 | 377.5 | 446.4 | 767.3 | 825.9 |
| Expanded horizontal | 108.2 | 299.4 | 372.6 | 430.2 | 701.7 | 785.5 |
| Expanded diagonal | 129.8 | 370.6 | 418.7 | 533.5 | 852.2 | 906.0 |
| Folded vertical | 88.9 | 306.7 | 352.1 | 419.4 | 680.8 | 732.6 |
| Folded horizontal | 90.5 | 287.9 | 362.2 | 395.5 | 660.9 | 743.5 |
| Folded diagonal | 109.8 | 356.8 | 406.1 | 478.4 | 795.6 | 851.5 |

### Snapshot delivery and paint

Median GUI thread µs across 101 changed snapshots in each run, averaged
across the two run medians. Each cell gives `setView()` through event
delivery and paint, followed by the visible graph widget’s paint alone.
The benchmark observed 101 widget paints for 101 updates in every case.
The 24-CPU preset draws two graph layers. The larger presets draw one.
The Total view defers per-CPU formatting. Per core formats its snapshot
and paints only visible rows.

| Logical CPUs | Offscreen Total | Offscreen Per core | Wayland Total | Wayland Per core |
| --- | ---: | ---: | ---: | ---: |
| 24 | 65.8 / 34.2 | 171.8 / 128.6 | 65.8 / 29.2 | 182.6 / 135.9 |
| 128 | 54.3 / 19.9 | 249.4 / 140.4 | 52.7 / 16.3 | 245.2 / 138.6 |
| 256 | 55.0 / 20.5 | 493.6 / 307.4 | 55.5 / 16.8 | 500.4 / 322.3 |

### Startup, first page show and idle

Offscreen process start to first painted window, 16 alternated launches per
build pinned to CPU 2. Median 26.92 → 29.28 ms (+2.36 ms).
Ranges 25.13–28.97 and 27.42–30.87 ms. A separate
timestamped scratch build measured 1.92 ms in the first small-font lookup
and CPU width calculation, and 0.09 ms in its next metrics pass.
The CPU widgets themselves are built on first show.

First CPU-page activation through paint, median GUI thread µs over three
fresh launches after a 3 s settling period. The last column is the first
Total → Per core switch on the empty production view.

| Platform | Step 1 first show | Step 2 first show | Step 2 switch |
| --- | ---: | ---: | ---: |
| Offscreen | 763.2 | 7867.9 | 76.2 |
| Breeze Wayland | 852.5 | 6300.7 | 193.1 |
| Platinum Wayland | 2565.2 | 5467.6 | 264.8 |

Offscreen, five concurrent instances on separate P-cores, 7 s warm-up and
180 s timed with the default sampler. Each had a unique display name. CPU
is a percentage of one core from user + system ticks. RSS and PSS are KiB
from `smaps_rollup` at the end. Shared-library PSS depends on the other
instances running. All CPU-page values here were empty.

| Window state | CPU | RSS KiB | PSS KiB |
| --- | ---: | ---: | ---: |
| Step 1 Applications | 0.333% | 71,192 | 15,757 |
| Step 1 CPU | 0.317% | 71,108 | 15,723 |
| Step 2 Applications | 0.317% | 72,836 | 16,772 |
| Step 2 CPU | 0.317% | 73,084 | 16,791 |
| Step 2 Per core | 0.317% | 72,952 | 16,767 |

A separate 28 s offscreen sampling check timestamped the end of the worker
snapshot and completion of the next Applications viewport paint. First
sample to paint took 7.85 → 8.57 ms.
Subsequent medians were 591 → 569 µs
(13 and 13 paints). Median worker CPU after the first sample was
5.91 → 5.94 ms.
The two instances sampled live processes on cores 2 and 3. The worker code
is identical in both builds.

Raw logs and scratch probes live in `build/step2/`. Use the existing
disconnected `build/step1/isolated` wrapper for offscreen and
`build/step1/nested build/step2/stock` for stock Wayland. The timed
command was `taskset -c 2 <build>/ptm-resize-bench 600 5`. The scratch
`placeholder` binary selects the CPU page before the original step 1
drag loop. `measure.py launch` and `measure.py idle` use instrumented
copies of the normal entry point. The mockup binary and benchmark are
enabled by `-DPTM_BENCHMARKS=ON`. Example preview:

```sh
tools/preview-plasma.sh --theme current --binary build/release/ptm-cpu-mockup -- this --per-core
```

## 2026-12-03, Antigravity (Gemini 4 Neon) — CPU step 2 fixes (#60–#64) & single-instance RSS/PSS

Release with `-Wall -Wextra`, Core Ultra 7 270K Plus, kernel 7.3.6-3-cachyos,
Qt 6.12.1, pinned to P-core 2 (`taskset -c 2`).

### Pre-fix vs post-fix CPU paint and resize (offscreen)

Paired runs of `taskset -c 2 <bench> -platform offscreen 600 5 cpu` (saved
pre-fix binary `build/step2/ptm-resize-bench-pre60` vs `build/release/ptm-resize-bench`;
opening width 875, min width 875, threshold 948, identical paint counts):

| Case | Pre-fix | Post-fix | Delta |
| --- | ---: | ---: | ---: |
| `cpu-total-expanded-horizontal` (µs/step) | 303.9 | 302.7 | -0.4% |
| `cpu-total-folded-horizontal` (µs/step) | 292.7 | 291.0 | -0.6% |
| `cpu-cores-expanded-horizontal` (µs/step) | 380.5 | 379.5 | -0.3% |
| `cpu-cores-folded-horizontal` (µs/step) | 369.8 | 368.1 | -0.5% |
| `cpu-cores-folded-vertical` (µs/step) | 358.3 | 357.3 | -0.3% |
| `cpu-cores-folded-diagonal` (µs/step) | 414.0 | 412.1 | -0.5% |
| `this` Total `setView` / widget paint (µs) | 67.8 / 34.4 | 67.1 / 34.7 | -0.7 / +0.3 µs |
| `this` Per core `setView` / widget paint (µs) | 179.0 / 132.1 | 179.5 / 132.6 | +0.5 / +0.5 µs |
| `many-128` Per core `setView` / widget paint (µs) | 270.0 / 144.4 | 226.7 / 101.6 | -16.0% / -29.6% |
| `many-256` Per core `setView` / widget paint (µs) | 533.2 / 314.0 | 527.6 / 310.2 | -1.1% / -1.2% |

`many-128` per-core paint dropped because taller wrapped rows (`#64`) show fewer
rows in the viewport at once. All 101 updates produced 101 paints in every case.

### Single-instance Applications RSS/PSS (`d837aa8` vs working tree)

Sequential single-instance runs (one binary at a time, `dbus-run-session`,
`QT_QPA_PLATFORM=offscreen`, `taskset -c 2`, 7 s warm-up + 180 s timed, live
host `/proc`, Applications page shown, CPU page never opened). Load average
1.53 → 0.48 during step 1, 0.48 → 0.43 during step 2.

| Metric (KiB from `/proc/<pid>/smaps_rollup`) | Step 1 (`d837aa8`) | Step 2 (working tree) | Delta |
| --- | ---: | ---: | ---: |
| Idle CPU (180 s, host `/proc`) | 1.861% | 1.794% | -0.067 pp |
| `Rss` | 76,872 | 78,264 | +1,392 |
| `Pss` | 24,371 | 25,546 | +1,175 |
| `Pss_Anon` (`Private_Dirty`) | 11,332 | 12,308 | +976 |
| `Pss_File` | 13,039 | 13,238 | +199 |
| `Private_Clean` | 7,420 | 7,576 | +156 |
| `Shared_Clean` | 58,120 | 58,380 | +260 |

The single-instance comparison confirms Codex's ~1.0–1.2 MiB PSS growth on the
offscreen platform and isolates it to `Private_Dirty` (+976 KiB) plus `Pss_File`
(+199 KiB). Offscreen's fallback `SmallestReadableFont` (DejaVu LGC Sans 12 pt)
widens the opening window by +295 px (580×404 → 875×404, +466 KiB per 32-bit
backing store plus glyph caches), alongside the larger binary (`cpupage.o`). On
Plasma (Platinum +68 px, Breeze +43 px), the backing-store delta is 4–7× smaller.

## 2026-12-03, Codex (GPT-6) — CPU page step 3 data layer

Release with `-Wall -Wextra`, Core Ultra 7 270K Plus, CachyOS
`7.3.6-3-cachyos`, Qt 6.12.1, `powersave`, pinned to CPU 2. The
benchmark saw all 24 clocks and 24 coretemp core sensors, one package
temperature, and readable RAPL. It counted allocator calls on the
sampling thread through glibc interposition, including calls from Qt
and C++. The timed section excludes reporting, discovery, and sleeps.

```bash
cmake -S ~/Files/Archive/projects/platinum-task-manager/platinum-tm \
  -B ~/Files/Archive/projects/platinum-task-manager/platinum-tm/build/release \
  -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS="-Wall -Wextra" -DPTM_BENCHMARKS=ON
cmake --build ~/Files/Archive/projects/platinum-task-manager/platinum-tm/build/release --target ptm-cpu-sample-bench
taskset -c 2 ~/Files/Archive/projects/platinum-task-manager/platinum-tm/build/release/ptm-cpu-sample-bench 50 50
taskset -c 2 ~/Files/Archive/projects/platinum-task-manager/platinum-tm/build/release/ptm-cpu-sample-bench 1000 0
taskset -c 2 ~/Files/Archive/projects/platinum-task-manager/platinum-tm/build/release/ptm-cpu-sample-bench --machine 101
```

### Collector cost

Discovery includes collector construction and the first sample, with
the topology supplied by `MachineInfo` (11 runs per flag set).
Each steady column is the median of 50 samples spaced 50 ms apart. The
warm column is from a second run of 1,000 samples with no deliberate
spacing. File descriptors are the number held by one collector with the
given flags. The everything case produced watts in 50/50 spaced samples
and 1,000/1,000 warm samples.

| Flags | Discovery CPU / wall (µs) | Steady CPU / wall (µs) | Warm CPU (µs) | FDs held | Steady allocations (spaced / warm) |
| --- | ---: | ---: | ---: | ---: | ---: |
| Usage | 21.2 / 21.3 | 71.9 / 74.0 | 12.5 | 1 | 0/50 / 0/1,000 |
| Usage + clocks | 46.2 / 46.3 | 88.6 / 90.0 | 16.8 | 25 | 0/50 / 0/1,000 |
| Usage + clocks + core temperatures | 269.0 / 269.9 | 119.2 / 120.3 | 21.7 | 49 | 0/50 / 0/1,000 |
| Previous flags + power + load | 308.1 / 314.8 | 127.7 / 337.7 | 22.9 | 51 | 0/50 / 0/1,000 |
| Everything (includes package temperature) | 313.7 / 386.4 | 145.0 / 331.6 | 23.5 | 52 | 0/50 / 0/1,000 |

The 50 ms-spaced everything case uses about 0.007% of one core at the
planned 2 s cadence if the per-read cost stays comparable. Gemini's
~185 µs figure was the sum of separate Python probes, so the comparison
does not isolate a speedup. The steady measurements exclude hotplug,
which can rediscover sensors and resize storage.

### Parser cost

Leading CPU section only. Median of 11 batches × 2,000 warm parses per
fixture. The reusable output was primed once. Each size recorded zero
allocations across all 22,000 parses.

| Logical CPUs | Bytes of CPU lines | CPU time per parse |
| --- | ---: | ---: |
| 24 | 1,225 | 0.76 µs |
| 128 | 19,893 | 9.85 µs |
| 256 | 39,861 | 19.60 µs |

### First worker sample

Five alternating pairs of 101 calls to `readMachineInfo()` with the same
timing loop on `81180ae` and the working tree, preceded by a warm-up.
Numbers are the median of the five run medians, on CPU 2.

| Build | Thread CPU (µs) | Wall (µs) |
| --- | ---: | ---: |
| `81180ae` | 257.4 | 299.0 |
| Step 3 working tree | 420.7 | 624.7 |
| Delta | +163.2 | +325.8 |

The extra time is in discovery during the first worker sample. It reads
package and core IDs, maximum and base clocks across the present CPU set,
and retains the ordered topology. Before switching those new numeric
reads to short reads relative to the CPU directory fd, an initial run
measured 511.5 µs thread CPU. The comparison measures the
`readMachineInfo()` portion of the first sample.

### Applications idle and memory

Sequential single-instance Release runs, Applications visible offscreen,
with a 7 s warm-up and 180 s timed on CPU 2. Each run used an isolated
session name with no session bus connection. The one-minute system load
was 0.82 → 1.17 before and 1.64 → 1.18 after. The process counts at the
end of each run were 596 and 563, respectively.

| Metric | `81180ae` | Step 3 working tree | Delta |
| --- | ---: | ---: | ---: |
| Idle CPU (% of one core) | 2.039% | 1.983% | −0.056 pp |
| RSS (KiB) | 72,976 | 72,900 | −76 |
| PSS (KiB) | 24,110 | 24,140 | +30 |
| Anonymous PSS (KiB) | 12,300 | 12,300 | 0 |
| File-backed PSS (KiB) | 11,810 | 11,840 | +30 |

The single pair shows similar idle CPU and anonymous memory. The PSS
increase is entirely file-backed, with differing background process
counts, so this probe cannot assign the 30 KiB to the code change.
The Applications sampler is the same during the timed interval.
Raw results are in `build/step3/`.

## 2026-12-03, Claude Code (Claude Opus 5.5) — step 3 fixes #67–#70

`taskset -c 2 build/release/ptm-cpu-sample-bench`, Release, desktop in
use. Steady CPU per 50 ms-spaced sample:

| Run | Usage | Everything | Allocations | fds |
| --- | ---: | ---: | ---: | ---: |
| Before fixes (Codex's tree, 14:05) | 100.7 µs | 198.8 µs | 0 | 52 |
| After, run 1 | 122.4 µs | 223.2 µs | 0 | 52 |
| After, run 2 | 90.1 µs | 237.2 µs | 0 | 52 |

The fixes add two branches per usage sample and an fd reset on a failed
RAPL read; the spread is run-to-run noise (Usage brackets the earlier
value). App unchanged (the collector isn't wired in yet).


## 2026-12-03, Codex (GPT-6) — CPU page step 4 against `794ff33`

Release with `-Wall -Wextra`, Linux 7.3.6-3-cachyos, Core Ultra 7 270K
Plus, Qt 6.12.1 and Plasma 6.8.3. App and resize benchmark pinned to
P-core 2 with the `powersave` governor. Each comparison launched one
build at a time. Raw results and the scratch launch and timing probes
are in `build/step4/`.

The first offscreen isolation used a private user and network namespace.
It could read PSS for 1 of 119 visible application processes. The
offscreen Applications, CPU and startup results below use the ordinary
process namespace and a seccomp wrapper that denies creating or connecting
sockets. The wrapper preserved PSS access for 112 of 112 visible
application processes at the start of the run. The nested KWin runs used
private Wayland sockets and D-Bus sessions with networking disabled.

### Applications idle and memory

`tools/idle-cpu.sh`, 5 s warmup plus 150 s per build, single instance
offscreen. The one-minute load average was 1.12 → 1.33 before,
1.46 → 0.96 after on Applications and 0.88 → 0.81 on Total. The visible
host process counts reported at completion were 554, 550 and 557.

| Metric | `794ff33` Applications | Step 4 Applications | Step 4 Total |
| --- | ---: | ---: | ---: |
| Idle CPU (% of one core) | 2.29% | 2.36% | 0.04% |
| Sampling thread (% of one core) | 2.28% | 2.35% | 0.01% |
| Sampling thread per 2 s interval (approx. ms) | 45.6 | 47.0 | 0.2 |
| RSS (KiB) | 72,716 | 73,244 | 72,772 |
| PSS (KiB) | 24,035 | 24,282 | 24,043 |
| Anonymous PSS (KiB) | 12,348 | 12,396 | 12,200 |
| File-backed PSS (KiB) | 11,687 | 11,886 | 11,843 |

The 70 s repeat reversed the order. Applications idle was 2.21% →
2.20% and the sampling thread was 2.22% → 2.19%, or about 44.4 →
43.8 ms per tick from the thread counters. Load was 0.80 → 0.86 on
the baseline and 1.15 → 0.78 on step 4. Process counts at the end
were 552 and 553. The sign changed for both whole-process and worker
CPU. The observed differences are within the variation of these
single-instance runs.

Applications measured +236 to +528 KiB RSS and +171 to +247 KiB PSS
across the two pairs, including +48 to +52 KiB anonymous PSS. The
collector keeps topology, the reusable stat buffer and deltas
resident. The graph history occupies 2,888 bytes from startup.

`run-local-cost.sh` exercised the actual fixed ring after warmup. The
median append took 5.4 ns in 31 bursts of 10,000 appends, with zero
allocations across all 310,000 appends. The same probe compared the old
256-byte aggregate `pread` plus its parser with the new shared capture
and Usage completion on live `/proc/stat`. Across 81 alternating-order
pairs at 50 ms spacing, their median thread CPU costs were 93.59 and
106.44 µs. The median of paired differences was +16.40 µs. That is
about 0.0008 percentage points of one core per 2 s tick.

### Worker, paint and startup

Offscreen instrumented builds with the same sampling cadence, live
cgroups, and readable PSS. The worker clock covers collection through
result creation. Paint latency starts at dispatch and ends at the first
resulting Qt widget paint. It measures app delivery through rendering.
The regular-tick sample counts were 11 for each Applications build and
10 for live Total.

| Metric | `794ff33` Applications | Step 4 Applications | Step 4 Total |
| --- | ---: | ---: | ---: |
| Mean worker CPU (ms/tick) | 39.67 | 41.24 | 0.201 |
| Worker CPU range (ms/tick) | 2.13–86.53 | 2.16–90.07 | 0.109–0.322 |
| Median dispatch to first Qt paint (ms) | 16.69 | 11.29 | 0.693 |
| Dispatch to first Qt paint range (ms) | 2.50–87.23 | 2.60–90.83 | 0.383–1.089 |

Applications had five high-cost ticks in each build. Their medians were
82.68 and 84.41 ms CPU. The other six took 2.32 and 3.88 ms at the median.
PSS refreshes and process changes produce a bimodal distribution. The
short runs alone leave the 1.57 ms/tick mean difference unresolved.
The longer repeat in reverse order put the worker below baseline
with noise spanning the measured differences.
Total regular ticks painted the graph once, with a median 24.3 µs of
graph CPU and 45.9 µs for detail-label paints. The median was four label
paints per tick.

Five alternating launches per build gave 21.02 → 21.32 ms from entering
`main` to the first window paint, and 86.62 → 86.43 ms CPU for the first
worker task. The first-paint ranges overlap (20.91–21.38 and 21.11–21.44
ms).

Both aggregate paths produced the same Applications CPU percentages in
PID fixtures, including the test that blocks a PSS read and moves another
process's CPU ticks into the next interval. The live comparison ran the
original and shared aggregate parsers against the same nine kernel
reads. All eight fields matched on each read. The application and system
row formulas and their process/cgroup inputs use the existing code in
both paths.

### Real Total resize

GUI-thread CPU in µs per 1 px update through paint, median of five runs
of 240 updates. Step 3 shows the empty Total page. The step 4 benchmark
waits 8.5 s on Total before resizing and uses the live collector.
Opening width stayed 875 px offscreen and 680 px under the nested theme.

| Rail and axis | Offscreen step 3 → step 4 | Nested Wayland step 3 → step 4 |
| --- | ---: | ---: |
| Expanded vertical | 202.4 → 259.9 | 645.8 → 763.9 |
| Expanded horizontal | 199.2 → 257.8 | 614.9 → 721.0 |
| Expanded diagonal | 229.9 → 290.6 | 750.5 → 834.2 |
| Folded vertical | 177.6 → 229.2 | 593.4 → 671.1 |
| Folded horizontal | 188.7 → 244.8 | 599.2 → 672.7 |
| Folded diagonal | 215.2 → 275.9 | 695.4 → 779.7 |

Live Total adds 52–61 µs per step offscreen and 74–118 µs on nested
Wayland. The extra work is the populated graph and detail contents.
The folded horizontal Wayland cost rises by 0.88 percentage points of
one core at 120 resize updates per second. The user accepted #71 on
2026-12-03.

### Page switches with a selected application

Nested Wayland, eleven switches each way in each build, the live table
with one row selected, and the task model already loaded before the first
switch. Wall time is from invoking the page action to returning from it.
This includes the synchronous task-model reload on Applications return.

| Action | Step 3 first / warm median (µs) | Step 4 first / warm median (µs) |
| --- | ---: | ---: |
| Applications → CPU | 1,200 / 351 | 2,708 / 361 |
| CPU → Applications | 609 / 261 | 2,055 / 2,151 |

Cold CPU entry in step 4 builds the page and applies its first live view.
The warm return costs about 1.89 ms more because it creates a new
LibTaskManager model. All eleven step 4 entries to CPU released and
deleted the model, disabled the two actions, and preserved the selected
row. All eleven returns recreated it. The step 3 build kept its model
on CPU. Native Wayland connection and model lifetime were exercised on
the private session. The selected application's own window was outside
that session.

### Reproduction and screenshots

Use the saved exact baseline from `git archive 794ff33`. The profile
scripts build scratch binaries with worker and first-paint timers. The
idle trial uses the ordinary Release binaries and the same startup
driver for all three cases. Reproduce from the project directory.

```bash
cd ~/Files/Archive/projects/platinum-task-manager/platinum-tm
./build/step4/measure-full.sh
./build/step4/reverse-idle.sh
./build/step4/run-local-cost.sh
./build/step4/switch-real-rows.sh
./build/step1/isolated taskset -c 2 "$PWD/build/release/ptm-resize-bench" 240 5 cpu-live
./build/step4/nested-host-proc taskset -c 2 "$PWD/build/release/ptm-resize-bench" 240 5 cpu-live
```

The 36 real-app images are in `build/step4/screens/`. Each theme and
scale includes Total after at least 65 s, Speed, Temperature, Power and
Max clock tooltips, and Applications during its measuring interval
after switching back. The preview driver triggered the normal page
actions and captured the real app through the light, dark and current
preview scripts. These captures were taken under nested KWin. Desktop
review by the user is pending.

```bash
cd ~/Files/Archive/projects/platinum-task-manager/platinum-tm
for theme in light dark current; do
  for scale in 1 1.5; do
    ./build/step4/nested-host-proc "$PWD/build/step4/shots.sh" "$theme" "$scale"
  done
done
```

## 2026-12-03, Codex (GPT-6) — CPU step 4 audit fixes #72–#74

The baseline is the saved uncommitted step 4 tree on `997dc63` from
before these fixes. Release builds used `-Wall -Wextra` on the same
Core Ultra 7 270K Plus, pinned to CPU 2. Each run used one app instance.
The offscreen socket-denying wrapper retained access to PSS for 112 of
112 visible application processes. The Wayland switch runs used a
private KWin and D-Bus session with networking disabled. Raw logs are
in `build/step4-fixes/`.

### Page switches

A live Applications row was selected. Values are synchronous action
wall time, including task-model teardown and reload. Each warm median
uses ten switches per direction, with a separate first switch. The
switch cadence of 400 ms exercises the immediate path repeatedly.
The baseline and fixed builds both preserved the selected row.

| Switch | Before first / warm median (µs) | Fixed first / warm median (µs) |
| --- | ---: | ---: |
| Applications → CPU | 2,771 / 464 | 1,229 / 312 |
| CPU → Applications | 2,801 / 2,265 | 2,462 / 2,204 |

Warm ranges overlap. They were 313–828 → 266–727 µs to CPU and
961–2,845 → 487–2,484 µs to Applications. Each first-switch figure
is a single observation.

### Worker and paint

The scratch timing builds measured ten regular Applications ticks
each on the live offscreen workload. The worker time covers collection
through creation of the result. Paint latency runs from dispatch
through the first resulting Qt widget paint.

| Metric | Before | Fixed |
| --- | ---: | ---: |
| Mean worker CPU (ms per sample) | 43.77 | 43.40 |
| Worker CPU range (ms per sample) | 2.24–83.64 | 2.21–85.45 |
| Mean dispatch to first Qt paint (ms) | 44.49 | 44.03 |
| Dispatch to first Qt paint range (ms) | 2.59–84.34 | 2.78–86.15 |

Each run had five high-cost ticks, consistent with fresh PSS. Their
median worker CPU was 82.66 → 83.53 ms. For the remaining five it was
4.79 → 3.67 ms. The single startup observations were 21.06 → 21.08 ms
to first Qt paint and 85.58 → 85.13 ms CPU for the first worker task.

### Applications idle and memory

`tools/idle-cpu.sh` used a 5 s warmup for each process. The first
pair ran for 90 s per build. The repeat reversed the order and ran
for 45 s per build.

| Metric | 90 s before → fixed | 45 s before → fixed |
| --- | ---: | ---: |
| Idle CPU (% of one core) | 2.20 → 2.21 | 2.27 → 2.22 |
| Worker CPU (% of one core) | 2.19 → 2.19 | 2.20 → 2.22 |
| RSS (KiB) | 72,984 → 72,788 | 72,772 → 72,804 |
| PSS (KiB) | 23,632 → 23,537 | 23,607 → 23,553 |

The one-minute load average changed from 1.23 to 1.10 before and
1.33 to 1.30 after in the first pair. It changed from 1.85 to 1.33
before and 1.27 to 1.57 after in the reverse pair. End-of-run process
counts were 563 → 558 and 549 → 557. Idle and sampling differences
were within the observed run-to-run variation.

```bash
cd ~/Files/Archive/projects/platinum-task-manager/platinum-tm
./build/step4-fixes/measure.sh
```

## 2026-12-03, Codex (GPT-6) — CPU page step 5 against `a2bef04`

The baseline is a local `git archive a2bef04` build with Release and
`-Wall -Wextra`. The offscreen idle trials ran one instance at a time on
P-core 2 of the Core Ultra 7 270K Plus (powersave, Linux 7.3.6-3-cachyos,
Qt 6.12.1), with sockets blocked but 78 of 78 visible app-cgroup processes
readable for PSS. Raw logs are in `build/step5/`.

### Single-instance idle CPU and memory

Five seconds of warmup plus 140 s per view, with the normal Release app
and the sampling thread pinned to CPU 2. The idle baseline Per core
view is the visible placeholder. CPU percentages are of one core.
RSS and PSS are from `smaps_rollup` at the end of each run.

| View | Process CPU `a2bef04` → step 5 | Worker CPU `a2bef04` → step 5 | RSS (KiB) `a2bef04` → step 5 | PSS (KiB) `a2bef04` → step 5 |
| --- | ---: | ---: | ---: | ---: |
| Applications | 1.95% → 2.12% | 1.93% → 2.10% | 74,904 → 74,640 | 26,387 → 26,318 |
| Total | 0.05% → 0.05% | 0.01% → 0.01% | 74,756 → 74,840 | 26,341 → 26,287 |
| Per core | 0.05% → 0.11% | 0.01% → 0.06% | 74,672 → 74,788 | 26,246 → 26,295 |

The six process counts at the end were 543, 524 and 539 on the
baseline, and 523, 520 and 527 on step 5. End-to-end load averages
at the start and end of the baseline runs were 1.61 → 1.16,
1.07 → 0.99 and 0.84 → 0.91. Step 5 was 0.96 → 0.96, 1.12 → 1.49
and 1.37 → 0.65. The wrapper could read PSS for all 78 visible
application-cgroup processes before both sets of runs.

The 95 s Applications repeat reversed the order. In baseline → step 5
notation, process CPU was 1.94% → 1.86% and worker CPU was 1.94% →
1.84%, reversing the differences in the 140 s pair. RSS was
74,572 → 75,064 KiB and PSS was 26,258 → 26,441 KiB. Load was
1.07 → 0.88 on the baseline and 0.82 → 0.99 on step 5. Both runs ended
with 521 visible processes, and all 79/78 visible app-cgroup processes
were PSS-readable before the corresponding run. Applications idle and
worker differences fall within the run-to-run variation. Total matched
the baseline at the resolution of the idle counters.

### Worker time and live painting

Scratch Release timing builds of the same sources recorded thread CPU from
worker entry through construction of the result, and from the start to
the end of the visible widget's paint. Dispatch-to-paint is wall time
through the first Qt paint of the result. Every profile ran one instance
at a time on CPU 2, at the ordinary 2 s cadence. Startup and immediate
samples are excluded. The initial after run was 45 s, the final was 31 s,
and the baseline was 45 s. The nested Wayland profiles were 25 s each.

| Metric | `a2bef04` | Step 5 final |
| --- | ---: | ---: |
| Applications worker mean (ms/tick) | 38.45 | 34.66 |
| Applications high-cost tick median (ms/tick) | 71.22 | 69.92 |
| Applications remaining tick median (ms/tick) | 3.94 | 3.38 |
| Total worker mean (µs/tick) | 257.9 | 240.9 |
| Total graph paint median (µs/tick) | 38.3 | 38.8 |
| Total dispatch to first paint median (ms) | 1.02 | 0.92 |
| Per core worker mean, offscreen (µs/tick) | 273.2 | 853.1 |
| Per core worker mean, Wayland (µs/tick) | 273.7 | 643.2 |
| Per core widget paint median, offscreen (µs/tick) | 25.6 | 603.2 |
| Per core widget paint median, Wayland (µs/tick) | 36.4 | 671.5 |
| Per core dispatch to first paint median, offscreen (ms) | 1.03 | 3.93 |
| Per core dispatch to first paint median, Wayland (ms) | 0.98 | 3.85 |

The initial after run had 11 high-cost ticks out of 22 and the final
run had 7 out of 15. Its Applications mean was 37.40 ms, with high-cost
and other medians of 71.70 and 3.48 ms. Its Total worker mean was
243.8 µs. Its Per core worker mean and widget paint median were
654.6 µs and 417.3 µs. The Per core comparison adds real sensor
reads in the worker and paints 24 populated columns. The baseline
Per core view only paints the placeholder. In all populated runs,
each regular tick painted the visible column widget once.

### Incremental sensor work

A separate collector probe used the same masks as the regular Total and
Per core ticks, each with its own warmed collector. It alternated their
order in 121 pairs spaced 50 ms apart and 19 pairs spaced 2 s apart,
pinned to CPU 2. Each pair also included a sensor-only read immediately
after the regular reads. Figures are median thread CPU in µs.

| Spacing | Total | Per core | Paired difference | Immediate warm sensor-only |
| --- | ---: | ---: | ---: | ---: |
| 50 ms | 155.4 | 192.4 | +33.8 | 35.8 |
| 2 s | 213.4 | 1,150.9 | +856.2 | 28.0 |

The 50 ms result matches the warm readings in step 3. At the actual
2 s cadence, the paired difference was 511–1,767 µs over the middle
half of the runs. The immediately repeated sensor-only reads were
still about 28 µs. The longer-spaced reads account for the larger
worker cost in the live view. Total's single-package read is included
in both sides of the probe.

### Click to temperature and resize

Wall time from clicking Per core to the first Qt paint with populated
temperatures, over 20 switches per backend, with the real app.

| Backend | Median (ms) | Range (ms) |
| --- | ---: | ---: |
| Offscreen | 1.14 | 0.24–4.83 |
| Nested KWin Wayland | 1.04 | 0.26–2.59 |

The fixture tests independently cover an in-flight regular tick. The
wall-clock probe ends at the start of the Qt paint containing real
temperatures. It excludes compositor presentation.

Resize cost is median GUI thread CPU in µs per 1 px update through paint,
five runs of 240 updates per case. The live view settled for 8.5 s
before measurement. Both builds opened at 875 px offscreen and 680 px
on Wayland. The baseline bench source has the same step 5 case so it
resizes the old Per core placeholder in the same geometry.

| Rail and axis | Offscreen `a2bef04` → step 5 | Nested Wayland `a2bef04` → step 5 |
| --- | ---: | ---: |
| Expanded vertical | 231.4 → 375.6 | 675.3 → 920.5 |
| Expanded horizontal | 228.8 → 365.8 | 650.6 → 890.3 |
| Expanded diagonal | 260.6 → 409.5 | 754.1 → 1,007.0 |
| Folded vertical | 201.3 → 344.7 | 603.0 → 843.5 |
| Folded horizontal | 217.8 → 354.1 | 618.2 → 853.3 |
| Folded diagonal | 245.5 → 397.2 | 710.6 → 953.6 |

Painting the populated columns adds 136–152 µs per resize update
offscreen and 235–253 µs on Wayland. At 120 resize updates per second
this is about 1.63–1.82 percentage points of one GUI core offscreen or
2.82–3.03 on Wayland.

### Reproduction and captures

The 24 real-app captures in `build/step5/screens/` cover stock Plasma
light, stock dark and the current theme, each at 100% and 150%. Each
shows Per core after at least 65 s, favored P-core and E-core tooltips,
and the folded minimum-width window. Six additional mockup captures
cover `smt-hybrid`, `amd-32` and `many-256` at both scales. The preview
scripts ran on private D-Bus and Wayland sockets with networking disabled.
The user's desktop review is pending.

```bash
cd ~/Files/Archive/projects/platinum-task-manager/platinum-tm
./build/step5/measure.sh baseline after
./build/step5/reverse-apps.sh
./build/step5/profile.sh baseline after
PTM_RERUN_PROFILE=0 ./build/step5/native.sh
./build/step1/isolated taskset -c 2 "$PWD/build/step5/paired-sensors" 50 121
./build/step1/isolated taskset -c 2 "$PWD/build/step5/paired-sensors" 2000 19
for theme in light dark current; do
  for scale in 1 1.5; do
    ./build/step4/nested-host-proc "$PWD/build/step5/shots.sh" "$theme" "$scale"
  done
done
for preset in smt-hybrid amd-32 many-256; do
  for scale in 1 1.5; do
    ./build/step4/nested-host-proc "$PWD/build/step5/shots.sh" light "$scale" "$preset"
  done
done
```

## 2026-12-03, Codex (GPT-6) — CPU decision 23 against `abfcb9c`

Intel Core Ultra 7 270K Plus, CachyOS 7.3.6-3-cachyos, Qt 6.12.1, KWin
6.8.3. Release builds used `-Wall -Wextra`. Paint and resize were pinned
to P-core 2 (`powersave`), in three paired trials with alternating build
order. The one-minute load average at run boundaries was 1.31–1.63
offscreen and 0.98–1.43 on nested Wayland. The runs used isolated
networking and private sockets. Opening and minimum widths stayed at
875 logical px offscreen and 680 px on Wayland.

### Per core sample delivery and paint

GUI-thread µs per synthetic update. Each entry is the median of the
three run medians. Each run sent 101 snapshots and got 101 widget paints.
Delivery starts at `setView()` and ends after paint and event delivery.
Compositor presentation is outside that interval.

| Logical CPUs and number visibility | Offscreen delivery | Offscreen paint | Nested Wayland delivery | Nested Wayland paint |
| --- | ---: | ---: | ---: | ---: |
| 24, visible | 171.6 → 173.5 | 128.9 → 130.4 | 247.1 → 248.8 | 197.9 → 198.7 |
| 128, hidden by the standard bench width | 203.0 → 204.7 | 98.7 → 100.5 | 306.1 → 312.1 | 192.7 → 197.5 |
| 128, visible with a wider viewport | 413.5 → 412.4 | 306.8 → 306.7 | 570.7 → 584.8 | 454.1 → 467.7 |
| 256, visible | 479.1 → 482.1 | 302.4 → 304.8 | 643.3 → 658.1 | 454.2 → 470.2 |

For the extra 128-CPU run the bench adds 100 logical px to its target
width and verifies the numbers are visible before timing. The resulting
viewport was 1,094×138 offscreen and 980×135 on Wayland in both builds.

On Wayland the 128-CPU visible runs added 13.1–17.4 µs of paint CPU per
paired tick. The 256-CPU runs added 15.3–18.8 µs. The 24-CPU Wayland
pairs varied from −0.7 to +2.7 µs. Offscreen 24-CPU pairs added
1.0–1.6 µs and 256-CPU pairs added 0.7–4.8 µs. A geometry trace of the
256-CPU Wayland case put 47 px of its second row inside the viewport
after the change, up from 34 px. That exposes more of the second row's
tracks and labels in the same paint. The large-preset paint cost awaits
user acceptance (#76).

### Live Per core resize

Median GUI-thread µs per 1 px programmatic drag update through paint.
Three pairs, each with five runs of 240 updates per axis, after 8.5 s of
live Per core sampling. The expanded and folded views each start at
400 px outer height.

| Rail and axis | Offscreen | Nested Wayland |
| --- | ---: | ---: |
| Expanded vertical | 378.0 → 378.4 | 920.4 → 917.3 |
| Expanded horizontal | 367.5 → 368.6 | 896.9 → 885.1 |
| Expanded diagonal | 411.0 → 411.8 | 1010.3 → 1012.9 |
| Folded vertical | 344.2 → 345.6 | 850.5 → 845.0 |
| Folded horizontal | 356.9 → 356.5 | 855.8 → 854.2 |
| Folded diagonal | 395.6 → 396.5 | 958.3 → 960.0 |

Paired steps varied from −2.7 to +2.1 µs offscreen and −14.6 to
+23.3 µs on Wayland. There was no consistent resize slowdown across
axes and repeats.

### Idle and memory

One live Per core app at a time offscreen, pinned to P-core 3, at the
default 2 s interval. 150 s per build after a 5 s warmup. Both reported
0.09% of one CPU. RSS was 74,996 → 74,832 KiB and PSS was
19,693 → 19,713 KiB. The process count was 535 → 538. Load went
1.11 → 1.94 in the baseline and 1.79 → 1.67 in the working-tree run.

### Geometry and screenshots

With numbers visible, the one-row minimum is two normal font heights
plus two small font heights, the bar minimum and 2 px of spacing. The
bar minimum is the greater of 10 px and two small font heights plus
1 px. This leaves a full line above the tallest fill that still needs
its label above. Wrapped bars also retain the minimum of two normal
font heights (#64). The intrinsic one-row minimum went from 81 to 85
logical px with the current theme's 15 px normal and 13 px small font
heights. The page's six-line floor kept its actual graph minimum at
90 px. The offscreen fallback used 17/19 px fonts and its one-row
minimum went from 103 to 113 px.

The 24 screenshots are
`build/decision23/screens/{light,dark,current}-{1,1.5}/{live,this,missing,many-256}.png`.
The contact sheet is `build/decision23/screens/contact-sheet.png`.
The 150% cases use Qt scaling in the nested compositor. E-core
inside text was light in all captured palettes and had about 5:1
contrast. The requested P-core palette pair of HighlightedText over
Highlight was about 2.5:1. The pixel test also switched between
synthetic pale and dark Highlights and checked dark and light E-core
labels respectively. The user's regular desktop review is pending.

### Reproduction

Raw logs and the scratch 128-CPU benchmark live under `build/decision23/`.
The source baseline is an archive of `abfcb9c`. The normal benchmark
uses `ptm-resize-bench 240 5 cpu` for delivery and widget painting and
`ptm-resize-bench 240 5 cpu-cores-live` for resize. The captured preview
and benchmark commands ran without network access.

```bash
cd ~/Files/Archive/projects/platinum-task-manager/platinum-tm
./build/decision23/bench.sh offscreen
./build/decision23/bench.sh wayland
./build/decision23/wide-bench.sh
./build/decision23/idle.sh baseline after
./build/decision23/capture-matrix.sh
```

## 2026-12-03, Codex (GPT-6) — decision 23 self-audit

Recomputed the prior Release medians from the saved three pairs against
`abfcb9c` for 24, 128 and 256 CPUs, including the wide 128-CPU runs,
and checked the six resize cases and idle logs. The reported medians
agree, including the +13.6/+16.0 µs GUI paint medians at 128/256 CPUs
with labels visible on Wayland. The benchmark uses
`CLOCK_THREAD_CPUTIME_ID`. It covers GUI CPU through Qt paint.
Sample-to-screen wall time and compositor presentation are unverified.

A separate Release probe reused the allocator interposition from
`tools/cpu-sample-bench.cpp` during 101 warmed viewport paint events per
case. Both variants painted to a raster image using matching session
settings. Counts include allocator calls inside Qt. The probe used
synthetic CPU presets, Qt 6.12.1, KWin 6.8.3 and CPU 17 affinity.

| Preset | Offscreen allocations per paint | Nested Wayland fonts, raster allocations per paint |
| --- | ---: | ---: |
| 24, visible numbers | 939 → 926 | 1,443 → 1,426 |
| 24, hidden numbers | 240 → 236 | 369 → 366 |
| 128, visible numbers | 2,442 → 2,424 | 3,504 → 3,606 |
| 256, visible numbers | 2,442 → 2,424 | 3,504 → 3,606 |

The wrapped Wayland case allocates more in the exercised Qt paint path
even though the feature creates no display strings or font metrics
there. The probe includes the extra portion of the second row visible
after shortening each row. It measures the aggregate result and does
not identify which Qt calls account for the extra allocations. This is
additional evidence for #76.

The minimum-height probe on the real window with the Total tab active
measured 875×379 → 875×389 with the offscreen fonts. A separate nested
probe found a 90 px graph stack minimum in both builds with the current
Platinum fonts. See #78. The audit logs and source are in
`build/decision23/audit/`.

```bash
cd ~/Files/Archive/projects/platinum-task-manager/platinum-tm
./build/step1/isolated python3 build/decision23/audit/compile-probe.py
for variant in baseline after; do
    ./build/step1/isolated taskset -c 17 "$PWD/build/decision23/audit/probe-$variant" window
    ./build/step1/isolated taskset -c 17 "$PWD/build/decision23/audit/probe-$variant" allocations
    ./build/step4/nested-host-proc taskset -c 17 "$PWD/build/decision23/audit/probe-$variant" allocations
done
```

## 2026-12-03, Codex (GPT-6) — decision 23 contrast fix (#77)

Release against the uncommitted decision 23 tree on `dd45b1f` before
#77. Intel Core Ultra 7 270K Plus, Qt 6.12.1, KWin 6.8.3. The app ran
on P-core 2 (`powersave`). One-minute load at the start of each run was
1.58–1.97 offscreen and 1.51–1.60 on nested Wayland.

Five before/after pairs ran in alternating order. Each used the
`ptm-resize-bench` delivery path and 101 changed snapshots with 60–75%
usage, so the labels sat inside the fill. The scratch bench selected
the `this` and `many-256` presets and widened the 256-CPU viewport to
keep the labels visible. Both variants painted once per snapshot at
the same viewport dimensions.

| Logical CPUs | Offscreen paint, µs | Nested Wayland paint, µs |
| --- | ---: | ---: |
| 24 | 136.4 → 134.2 | 199.4 → 199.0 |
| 256 | 321.1 → 307.2 | 474.9 → 471.6 |

Values are medians of the run medians for GUI-thread CPU per widget
paint. Paired deltas ranged from −3.3 to −0.5 µs at 24 CPUs and −14.9
to −11.4 µs at 256 CPUs offscreen. On nested Wayland they ranged from
−3.7 to +1.7 µs at 24 CPUs and −14.7 to +4.9 µs at 256 CPUs. The
offscreen paint was faster in this workload. The nested deltas varied
in both directions. These runs compare the contrast fix alone. #76
retains its separate comparison against the pre-decision-23 app.

Palette selection runs at construction and when the palette changes.
Paint still uses its cached pens. The captured Breeze Light and
Platinum palette pairs improved from 2.49:1 to 6.11:1. Breeze Dark
improved from 2.43:1 to 7.28:1. The six captures are under
`build/decision23-contrast/screens/{light,dark,current}-{1,1.5}/this.png`
with a `contact-sheet.png` in the screens directory.

Reproduction with the local before and after benchmark executables.
The raw logs and scratch benchmark source are in
`build/decision23-contrast/`. The runs used private sockets and
disabled networking.

```bash
cd ~/Files/Archive/projects/platinum-task-manager/platinum-tm
./build/decision23-contrast/bench.sh
python3 build/decision23-contrast/summarize.py
./build/decision23-contrast/capture.sh
```

## 2026-12-03, Codex (GPT-6) — cached Per core text (#79) against `ca59d5f`

Intel Core Ultra 7 270K Plus, CachyOS, Qt 6.12.1, KWin 6.8.3, Release
with `-Wall -Wextra`. Three paired runs on each backend alternated
build order. The two backends ran on separate P-cores (2 offscreen, 3
nested Wayland) with the powersave governor. One-minute load at run
boundaries was 1.33–2.04 offscreen and 1.11–2.04 on Wayland. Network
access was disabled and Wayland used private sockets.

### Per core snapshots

Medians of the three run medians, in µs per update. The scratch
`ptm-resize-bench` case changed 101 snapshots per run at 20–35%
usage and observed 101 viewport paints. It added 100 logical px to the
128/256 presets' target widths and confirmed the numeric labels were
visible. Both builds used identical viewport dimensions. Delivery wall
time includes snapshot application and event delivery through Qt paint.
Compositor presentation remains outside the measurement.

| Logical CPUs | Offscreen paint CPU | Offscreen delivery wall time | Nested Wayland paint CPU | Nested Wayland delivery wall time |
| --- | ---: | ---: | ---: | ---: |
| 24 | 129.8 → 40.3 | 175.6 → 87.7 | 197.8 → 71.6 | 259.0 → 131.2 |
| 128 | 308.6 → 80.1 | 416.4 → 191.8 | 470.0 → 149.6 | 594.4 → 278.7 |
| 256 | 308.8 → 80.3 | 489.9 → 270.0 | 469.3 → 149.9 | 668.5 → 357.0 |

The 128- and 256-CPU views paint the same number of visible columns
in this geometry. Their differing snapshot preparation costs remain
visible in delivery time. Paint CPU fell 69–74% offscreen and 64–68%
on Wayland. Sample delivery wall time fell by 45–54% offscreen and
47–53% on Wayland.

### Live Per core resize

Medians of the three paired runs, in GUI-thread µs per 1 px update
through paint. Each run used five repetitions of 160 updates on the
24-CPU live view after 8.5 s for sampling to settle.

| Rail and axis | Offscreen | Nested Wayland |
| --- | ---: | ---: |
| Expanded vertical | 392.0 → 296.6 | 901.3 → 765.9 |
| Expanded horizontal | 368.0 → 274.4 | 865.1 → 742.5 |
| Expanded diagonal | 417.1 → 322.7 | 962.8 → 857.5 |
| Folded vertical | 344.0 → 249.6 | 810.4 → 703.6 |
| Folded horizontal | 355.3 → 263.0 | 827.9 → 707.8 |
| Folded diagonal | 395.3 → 302.1 | 933.5 → 809.6 |

Every matched axis improved in every pair. The paired differences
were −100.9 to −88.3 µs offscreen and −162.7 to −66.5 µs on Wayland.

### Paint allocations, memory and idle

The warmed offscreen probe rendered 101 viewport paints per process
after warming 101 changed snapshots. It counted calls to the glibc
allocator during the viewport paint event. Retained heap is the median
`mallinfo2().uordblks` over five separate processes per case.

| Preset | Allocator calls per paint | Retained heap, bytes | Added heap |
| --- | ---: | ---: | ---: |
| 24 CPUs | 926 → 2 | 3,185,872 → 3,240,144 | 53 KiB |
| 256 CPUs | 3,635 → 2 | 3,324,064 → 3,521,600 | 193 KiB |

A widget that only constructed a `QPainter` reproduced the two
fixed calls. Prepared glyph drawing added zero calls in these warmed
cases. The cache allocates during snapshot sync or when the view's
font, scale or layout direction changes. The probe covers a fixed
viewport and warmed glyphs.

In a separate live offscreen pair pinned to P-core 4, each build
sampled at the default 2 s interval for 120 s after a 5 s warmup. Both
used 0.06% of one CPU. RSS was 74,956 → 75,192 KiB and anonymous PSS
was 12,160 → 12,176 KiB. Total PSS was 19,599 → 25,650 KiB, driven
by different file-backed sharing (7,439 → 13,474 KiB). Machine load
was 2.05 → 2.48 then 2.44 → 1.13. The matched heap probe above is
the cache-size comparison.

### Visual verification and reproduction

All 22 pixel comparisons matched exactly. The required six cases
were `this`, `missing` and `many-256` at 1× and 1.5×. For each case
both the full window and Per core viewport were compared. Extra cases
covered the scrolled bottom of the 256-CPU view at both scales, a narrow
viewport, a font change and a right-to-left layout. Offscreen pairs
and the comparison log live under `build/per-core-paint/grabs/` and
`build/per-core-paint/compare-final.log`.

The six nested `this` captures are
`build/per-core-paint/screens/{light,dark,current}-{1,1.5}/this.png`.
The contact sheet is `build/per-core-paint/screens/contact-sheet.png`.
Regular desktop review is pending.

Raw logs, probes, the archived baseline and the paired benchmark are
under `build/per-core-paint/`.

```bash
cd ~/Files/Archive/projects/platinum-task-manager/platinum-tm
PTM_BENCH_OUT="$PWD/build/per-core-paint/final" ./build/per-core-paint/bench.sh offscreen
PTM_BENCH_OUT="$PWD/build/per-core-paint/final" ./build/per-core-paint/bench.sh wayland
python3 build/per-core-paint/summarize.py
./build/per-core-paint/grab-matrix.sh before
./build/per-core-paint/grab-matrix.sh after
python3 build/per-core-paint/compare.py
./build/per-core-paint/capture.sh
```

## 2026-12-03, Codex (GPT-6) — application menu step 1 against `1064f6d`

Release, `-Wall -Wextra`, Intel Core Ultra 7 270K Plus, CachyOS
7.3.6, Qt 6.12.1, KWin 6.8.3. Offscreen runs used Fusion at 1×
and socket isolation. Native readiness used stock Breeze Light at 1×
in virtual KWin, a private network and PID namespace, and a private bus.
The collector saw two probe-owned processes with private desktop entries.
One had a real Wayland window. The other ran without a window for the
no-match case. Native input came through KWin's test input protocol.
The probes opened and dismissed menus.

### Startup, sampling, and idle with the menu closed

Sixteen alternating launches per build on P-core 4. Times are medians
with ranges in parentheses. The startup probe measured through the
first Qt paint. The populated view used launcher-to-first-paint after
the first snapshot.

| Measure | Baseline | Step 1 |
| --- | ---: | ---: |
| Main to first paint, ms | 21.26 (20.63–21.88) | 21.19 (20.77–22.01) |
| GUI CPU to first paint, ms | 20.68 (20.48–21.26) | 20.66 (20.23–20.89) |
| Launch to first populated paint, ms | 91.81 (87.80–94.07) | 91.96 (89.44–94.83) |

Live offscreen runs with the menu unopened used the default 2 s
sampling interval. The final pair warmed for 5 s, then ran for 150 s
on P-cores 1 and 2 for Applications and 5 and 6 for CPU. One-minute
load moved from 2.31 to 1.36. CPU is percent of one core. Memory is
from `smaps_rollup` at the end of the run.

| Page | CPU, baseline → step 1 | RSS KiB | PSS KiB | Anonymous PSS KiB |
| --- | ---: | ---: | ---: | ---: |
| Applications | 1.320 → 1.333% | 74,668 → 74,276 | 18,324 → 18,341 | 12,340 → 12,364 |
| CPU | 0.040 → 0.040% | 74,400 → 74,096 | 18,393 → 18,263 | 12,220 → 12,200 |

Context switches per second were 7.87 → 3.07 for Applications and
3.46 → 2.66 for CPU. In two earlier 150 s pairs that swapped cores,
the Applications CPU difference was −0.013 to −0.020 percentage
points and the context-switch differences moved in both directions.
Those pairs used the initial popup code with the same unopened path.
The switch counts are a proxy for wakeups. Both builds used the
existing sampler and paint callbacks.

In a paired 29 s sampling trace on cores 4 and 7, each build delivered
13 regular snapshots per page after excluding the first two samples.

| Page | Median worker CPU, ms | Worker finish to first paint, ms |
| --- | ---: | ---: |
| Applications | 39.26 → 40.66 | 0.353 → 0.311 |
| CPU | 0.148 → 0.158 | 0.387 → 0.371 |

The worker and collectors are identical in both binaries. Applications
worker ranges overlapped at 2.38–44.29 and 2.38–45.14 ms, with
changing host inventory and PSS reads. Treat these sample medians as
run variation. Offscreen startup load was 2.33–2.21.

### KWin popup and task readiness

Five fresh pairs per input path, alternating build order on P-core 4.
Each pair included a first plugin load, then five opens with the warm
model, clearing selection and creating a fresh model with the plugin
already loaded, and a no-match case with another fresh model.
Input is right-button press in the table or the Shift+F10 key press.
The paint timestamp is the first client popup paint. Baseline readiness
uses the same row selected in the table and observes the Edit actions.

All values are median milliseconds. For keyboard cases, row selection
begins before Shift+F10, so a ready action can precede that key press.

| Step 1 case | Mouse to paint | Mouse to Close / End ready | Keyboard to paint | Keyboard to Close / End ready |
| --- | ---: | ---: | ---: | ---: |
| First plugin load | 5.500 | 4.268 / 4.269 | 1.534 | Ready by key at median, up to 2.525 / 2.534 |
| Loaded plugin, new model | 4.314 | 4.013 / 4.015 | 0.320 | Ready by key in 5/5 |
| Warm model | 0.582 | Already ready | 0.496 | Already ready |
| No matching window | 1.575 | Disabled | 0.495 | Disabled |

| Case and input | Plugin load, baseline → step 1, ms | Model create, ms | Creation finish to Close / End ready, ms |
| --- | ---: | ---: | ---: |
| First load, mouse | 1.936 → 1.062 | 0.886 → 0.532 | 4.670 / 4.672 → 2.580 / 2.582 |
| First load, keyboard | 2.008 → 1.039 | 0.687 → 0.430 | 2.753 / 2.755 → 4.336 / 4.337 |
| New model, mouse | <0.010 in both | 0.318 → 0.526 | 2.561 / 2.563 → 3.423 / 3.425 |
| New model, keyboard | <0.010 in both | 0.543 → 0.652 | 2.654 / 2.656 → 5.202 / 5.204 |
| No match, mouse | <0.010 in both | 0.464 → 0.525 | Disabled in both |
| No match, keyboard | <0.010 in both | 0.687 → 0.609 | Disabled in both |

For the keyboard path, selection request to Close / End ready was
5.820 / 5.822 → 5.621 / 5.623 ms first load and
3.035 / 3.037 → 6.278 / 6.280 ms on model recreation. On recreation, synchronous
creation rose by 0.208 ms for mouse and 0.109 ms for keyboard.
The asynchronous medians rose by 0.862 and 2.548 ms respectively.
The Qt event loop can paint the popup while it also handles enumeration.
The cause of the asynchronous increase remains unisolated in these
five-pair measurements. Both actions stayed disabled throughout the
200 ms no-match observation. Offscreen warm dispatch CPU, measured
through input-handler return, was 94 µs (mouse) and 106 µs (keyboard,
including the selection call).

### Memory on first use and after dismissal

Median KiB over the ten native runs per build across mouse and keyboard.
The baseline selected the same window and brought the task model to the
same ready state through the Edit actions. Memory after clearing selection
was taken after five warm opens and a 60 ms settle with deferred
model deletion processed.

| State | Baseline RSS / PSS / anon PSS | Step 1 RSS / PSS / anon PSS |
| --- | ---: | ---: |
| Before selection | 88,840 / 20,037 / 13,748 | 89,122 / 20,239 / 13,758 |
| First use | 91,592 / 20,950 / 13,832 | 92,738 / 21,242 / 14,176 |
| Dismissed and cleared | 92,872 / 21,503 / 14,418 | 93,692 / 21,797 / 14,474 |

Within-process median anonymous PSS growth through first use was
84 → 416 KiB. After clearing it was 672 → 716 KiB (+44 KiB).
The extra objects and drawing allocations are first-use costs. File-backed
sharing and Wayland resources vary across runs. The dismissed and cleared
case retained an 820 KiB higher median RSS and a 294 KiB higher median PSS.
The popup is cached for reuse.

### Reproduction and screenshots

Raw logs, the archived baseline, the Release probes and commands are in
`build/menu-step1/`. The source diff from `24b2167` to `1064f6d`
was documentation only. These commands run from the existing checkout.

```bash
cd ~/Files/Archive/projects/platinum-task-manager/platinum-tm
PTM_MENU_OUT=offscreen-final python3 build/menu-step1/offscreen.py startup
PTM_MENU_OUT=offscreen-final PTM_MENU_SAMPLE_CPUS=4,7 python3 build/menu-step1/offscreen.py samples
PTM_MENU_OUT=offscreen-final PTM_MENU_IDLE_ROUNDS=1 PTM_MENU_IDLE_CPUS=1,2,5,6 python3 build/menu-step1/offscreen.py idle
bash build/menu-step1/offscreen-menu.sh
bash build/menu-step1/native.sh all
PTM_MENU_REPEAT_POINT=1 bash build/menu-step1/native.sh readiness light 1
python3 build/menu-step1/summarize.py
```

The 18 native captures are
`build/menu-step1/screenshots/{light,dark,current}-{1,1.5}/{application,system,keyboard}.png`.
The 1.5 runs use Qt's 150% client scale. The current theme was copied
into the isolated preview config. The captures showed enabled application
actions, grey System actions, and anchoring on the selected row for
Shift+F10. Regular desktop review and acceptance of the measured
first-use costs and recreation delay are pending.

## 2026-12-03, Codex (GPT-6) — menu step 1 audit follow-up (#89–#91)

Paired against the uncommitted step 1 implementation on `b3f9387`.
Release on the Core Ultra 7 270K Plus, Qt 6.12.1, virtual KWin 6.8.3
and Breeze Light at 100%. The harness used its own Wayland window,
private bus, and network and PID namespaces. Input and timing ran on
P-core 4. Build and input order rotated within 16 sets per path.
The probe recorded monotonic and GUI-thread CPU timestamps in memory
and printed them after each attempt.

### Readiness isolation

Each set compared the original step 1 popup, the fixed popup, the same
native input and selection with popup creation bypassed in the probe,
and programmatic selection that observes the Edit actions. The bypass
runs through the same native input path and stops immediately before
popup setup. Model creation, popup entry, show call entry and return,
first popup paint, popup update events, task-model notification entry and
return, and both action enables have separate timestamps. Signal traces
include rowsInserted and relevant dataChanged. In these new-model runs
rowsInserted enabled both actions in every case.

| From model creation to End Task enabled | Mouse wall / GUI CPU, ms | Keyboard wall / GUI CPU, ms |
| --- | ---: | ---: |
| Edit selection | 1.988 / 1.609 | 1.804 / 1.650 |
| Native input, popup bypassed | 1.661 / 1.505 | 2.705 / 1.779 |
| Native input, popup shown | 1.870 / 1.789 | 2.527 / 1.785 |
| Original step 1 popup | 2.612 / 2.362 | 3.303 / 2.015 |

The table gives medians for each mode. The median of the **paired**
shown-minus-bypassed differences was **−0.003 ms mouse** and
**−0.143 ms keyboard** for wall time, and −0.006 and −0.017 ms for
GUI CPU. Paired wall ranges were −2.325 to +3.329 ms and −3.988 to
+1.338 ms respectively. Close Application had the same ordering and
paired differences within 0.002 ms of End Task against the bypass.
Compared with Edit selection, paired wall was −0.005 ms mouse and
+1.000 ms keyboard. The latter included +1.066 ms to the first
enabling rowsInserted, +0.381 ms GUI CPU and +0.628 ms wall time
outside GUI CPU, each measured separately as a paired median.

In all 16 keyboard trials on each popup build, the enabling notification
and both action enables preceded popup show. On the fixed mouse path
the enabling notification preceded show in 12 of 16 runs, followed show
but preceded first paint in one, and followed first paint in three.
The portion of measured popup setup, show, and paint or update spans
that overlapped model creation to readiness used a median **0 ms GUI
CPU** for both paths, with a maximum of **0.520 ms** for mouse. The
original mouse path's corresponding median and maximum were 0.075 and
0.621 ms. A fresh-model show call itself used median GUI CPU of 0.114 ms
for mouse and 0.080 ms for keyboard. This is real popup work. When it
preceded the enabling notification it could occupy part of the readiness
interval. It does not account for the earlier 0.86 and 2.55 ms medians.

A further 16 keyboard pairs isolated the input helper. Both paths selected
the row directly and used the Edit actions. Starting the helper immediately
after selection, with a sleep command and no injected keys, shifted the
paired creation-to-ready median by +3.862 ms wall and +1.799 ms GUI CPU.
First insertion alone shifted by +3.545 ms wall. That control runs a
different command from the key injector, so it estimates the harness
effect without assigning its exact cost to the earlier runs. The
equal-input suppression control removes this asymmetry. It found no
repeatable popup-induced median increase or evidence for an application
optimization. A persistent, prestarted injector would avoid repeating
process startup in a future comparison that uses direct selection.
The production popup opens on its existing input path.

### Popup latency and unopened idle

Input to first client paint in milliseconds. Each build ran 16 cold and
48 warm opens per path. The original/fixed warm-to-cold comparison uses
the same native input and instrumentation.

| Path | Cold original → fixed | Warm original → fixed |
| --- | ---: | ---: |
| Mouse | 4.872 → 4.903 | 0.566 → 0.460 |
| Keyboard | 0.692 → 0.703 | 0.317 → 0.212 |

Cold ranges overlapped for both inputs. The original step 1 measurement
recorded 5.500 ms cold and 0.582 ms warm for mouse. The matched comparison
above shows the cost of the fixes without comparing across sessions.

Uninstrumented Release pairs, offscreen Fusion at 100%, 5 s warm-up and
150 s timed with the popup unopened. The default 2 s sampler used P-cores
1/2 for Applications and 5/6 for CPU. One-minute load moved from 1.38
to 0.88. CPU is percentage of one core. Memory is in KiB.

| Page | CPU original → fixed | RSS | PSS | Anonymous PSS |
| --- | ---: | ---: | ---: | ---: |
| Applications | 1.5466 → 1.5599% | 74,700 → 74,392 | 17,197 → 17,187 | 12,312 → 12,304 |
| CPU | 0.0467 → 0.0533% | 74,388 → 74,500 | 17,089 → 17,053 | 12,172 → 12,168 |

CPU differed by 0.0133 and 0.0066 percentage points. The latter is
one 10 ms accounting tick over 150 s. The former is two ticks. The
fixed connections are installed only when the popup opens.

### Regression checks and reproduction

The popup test failed against the original menu dismissal and passed
with the fix. It exercises a layout sort, a CPU-sorted sample moving
another row ahead of the pin, a sample moving the pinned row itself,
and Close dispatch to the pinned child's PID through the fake task
source. Removal and selection-change checks still run, including
changes during popup dispatch.

The original binary passed 30 short ASan replays of `perCoreSampling`.
An intermediate test with manual tick control alone reproduced the
2-versus-1 read at resume under both Release and ASan. Exposure tracing
showed that re-show could begin while the platform still reported the
old exposure, followed by the queued unexposed and exposed events.
The final test waits for the hidden window to become unexposed before
showing it, and for the resumed worker to finish before counting reads.
A separate injected timeout at the resume checkpoint demonstrated
2 reads with the original test and 1 with test-controlled ticks.
The exact read, CPU history, power and timer assertions remain.
Both data rows passed 25 consecutive runs in each build.

Raw logs, source copies, and probes are under `build/menu-followup/`.
`prepare.py` generated the initial probe source and driver from the earlier
harness. The prepared binaries and these commands reproduce the final
timings in the existing checkout.

```bash
cd ~/Files/Archive/projects/platinum-task-manager/platinum-tm
PTM_MENU_PAIRS=16 build/menu-followup/native.sh readiness light 1
PTM_MENU_RUN_TAG=helper PTM_MENU_HELPER_CONTROL=1 PTM_MENU_PAIRS=16 build/menu-followup/native.sh readiness light 1
python3 build/menu-followup/summarize.py
PTM_MENU_OUT=idle PTM_MENU_IDLE_ROUNDS=1 PTM_MENU_IDLE_CPUS=1,2,5,6 python3 build/menu-followup/idle.py idle
```

## 2026-12-03, Codex (GPT-6) — menu plan step 2 against `5cf7363`

Release builds with `-Wall -Wextra` on the Core Ultra 7 270K Plus,
CachyOS 7.3.6-3, Qt 6.12.1 and the `powersave` governor. The main
measurements used Fusion at 100%. Each launch and idle observation ran
one Task Manager process at a time. Startup, idle and sample timing used
a private D-Bus session with no service activation, a separate session
identifier and a network namespace without routes. The collectors could
read host procfs. Both builds used the default 2 s timer and unchanged
PSS collection. Raw logs and Release probes are in `build/menu-step2/`.

### Startup

32 alternating launches per build on P-core 4. The instrumented binaries
use the normal single-instance entry point and record the end of the
first Qt paint and first client paint after the hardware snapshot.
Launcher-to-paint includes the same runner overhead on both sides. The
one-minute host load was 0.25–0.39. Median and range in ms:

| Metric | `5cf7363` | Step 2 |
| --- | ---: | ---: |
| Launch to first paint | 34.762 (30.502–36.113) | 34.733 (30.190–36.036) |
| Main to first paint | 20.500 (20.169–22.496) | 20.610 (20.128–21.960) |
| GUI CPU through first paint | 19.520 (19.133–20.310) | 19.423 (19.295–20.396) |
| Launch to first populated paint | 50.319 (46.513–51.773) | 50.226 (45.729–51.882) |

The launcher medians moved by under 0.1 ms and the ranges overlapped.
The baseline built the bar and four menus before showing the window.
Step 2 builds the Settings menu on demand.

### Idle and worker sampling

The idle probe ran sequentially on P-core 4 in Applications
baseline → candidate order and CPU candidate → baseline order, with
5 s warmup and 125 s observed per launch. CPU is a percentage of one
core. RSS and PSS are in KiB from the final `smaps_rollup`. Context
switches from all live threads serve as a wakeup proxy. One-minute
load at the endpoints was 0.11–1.39.

| Page | CPU | Switches / s | RSS | PSS | Anonymous PSS |
| --- | ---: | ---: | ---: | ---: | ---: |
| Applications | 0.312 → 0.264% | 1.952 → 1.904 | 74,972 → 74,904 | 22,025 → 21,803 | 12,244 → 12,124 |
| CPU | 0.096 → 0.072% | 2.680 → 2.672 | 74,684 → 74,576 | 27,085 → 21,648 | 12,140 → 11,996 |

Other measurement and test processes exited before the last
observation. Most of the CPU page's total PSS difference was in
shared mappings. The anonymous PSS difference was 144 KiB.

The 29 s sample traces ran sequentially on P-core 6 at one-minute
load 0.34–1.39. These are medians after excluding the first two sample
IDs and using only snapshots with an observed paint. Applications had
13 baseline and 12 candidate samples. CPU had 13 each.

| Page | Median worker CPU (ms) | Worker finish to first paint (ms) |
| --- | ---: | ---: |
| Applications | 5.466 → 5.542 | 0.402 → 0.402 |
| CPU | 0.362 → 0.302 | 0.689 → 0.719 |

Worker values depend on the host inventory and whether the tick reads
fresh PSS. CPU paint latency ranged from 0.210–0.944 ms before and
0.173–1.205 ms after.

### Rail heights and resize

The opening dimensions below are logical pixels after the first
populated paint at a 12 px Qt font. Platinum used the locally built
style plugin from the theme checkout. The 42 px replay changed the
font after startup and measured each rail and window minimum. The dock
and overlay both fit their two page rows and Settings at all measured
sizes. The overlay panel stays one pixel wider than the docked panel
for its edge.

| Style | Opening client before → after | Applications viewport height / row height | Rail minimum at 12 px before → after | Rail minimum at 42 px before → after | Window minimum height at 42 px before → after |
| --- | ---: | ---: | ---: | ---: | ---: |
| Fusion | 875×404 → 875×382 | 116 / 19 | 61 → 85 | 143 → 208 | 621 → 558 |
| Breeze | 883×406 → 883×377 | 108 / 25 | 83 → 112 | 165 → 235 | 638 → 568 |
| Platinum | 876×397 → 876×377 | 115 / 19 | 63 → 89 | 145 → 212 | 569 → 549 |

The resize bench drove 1 px Application-window updates in two
interleaved rounds on P-core 3, each with 5 runs of 1,000 steps. The
bench copies also measured elapsed time over the update and paint
drain. For threshold crossing each sweep started at the width floor,
passed the expansion hysteresis and returned to the floor. One-minute
load moved from 1.58 to 1.06. The table gives the mean of the two
round medians in µs per step.

| Rail | GUI CPU baseline → step 2 | Client elapsed baseline → step 2 | GUI CPU at 120 updates/s |
| --- | ---: | ---: | ---: |
| Folded | 405.8 → 351.2 | 458.9 → 403.6 | 4.87% → 4.21% |
| Docked | 424.4 → 373.4 | 478.3 → 425.9 | 5.09% → 4.48% |
| Across threshold | 415.7 → 362.5 | 466.6 → 412.8 | 4.99% → 4.35% |

The table viewport and header each painted once per step. The extra
tool button replaced one menu-bar paint. The manual overlay open and
close medians were 424.2/385.4 → 390.8/346.5 µs of GUI CPU.

### Settings first open and warm reopen

Eight fresh Fusion launches per position and opener on P-core 5,
each with one cold and five warm opens. Time starts at mouse press for
the baseline View menu, gear release for the candidate and Qt's
shortcut override for F10. Client paint and GUI CPU up to popup Show are
reported separately. The covered baseline menu bar had no equivalent
mouse opener while the rail floated as an overlay.

| Menu and input | Cold paint (ms) | Warm paint (ms) | Cold GUI CPU (ms) | Warm GUI CPU (ms) |
| --- | ---: | ---: | ---: | ---: |
| View, folded click | 2.638 | 0.560 | 0.713 | 0.120 |
| View, docked click | 2.620 | 0.565 | 0.716 | 0.131 |
| Settings, folded click | 0.524 | 0.279 | 0.415 | 0.134 |
| Settings, docked click | 0.558 | 0.345 | 0.439 | 0.165 |
| Settings, overlay click | 0.623 | 0.347 | 0.481 | 0.168 |
| Settings, folded F10 | 2.982 | 1.545 | 0.759 | 0.124 |
| Settings, docked F10 | 3.107 | 1.598 | 0.750 | 0.126 |
| Settings, overlay F10 | 2.044 | 1.758 | 0.754 | 0.125 |

Warm Settings clicks took 14 µs more GUI CPU folded and 34 µs more
docked. The explicit opener measures and maps the upward anchor before
showing the popup. Offscreen paint arrived earlier in both mouse cases.
First-use PSS within the process rose by a median 100–124 KiB for
Settings and 120–124 KiB for View. The memory stayed allocated after
dismissal and median anonymous PSS growth was 0 KiB in all modes.

### Previews and remaining Wayland checks

The 24 offscreen previews are in
`build/menu-step2/screens-offscreen/{light,dark,current}-{1,1.5}/{folded,docked,docked-menu,overlay-menu}.png`.
They show Qt's client and popup renders. The popup image is composited
at Qt's reported anchor. The current theme was copied into the isolated
configuration. The preview's private PID namespace exposes the System
row and the geometry tests use populated fixtures.

**Not measured: sandbox.** Nested KWin was awaiting the command approval
required by the handoff. Native resize, popup placement and latency,
input grabs and focus, application context-menu readiness, and the
Global Menu export check remain pending. Native screenshots at 100% and
150% also remained pending at that handoff. The audit below records the
approved KWin runs. The checked offscreen binary has no
`QMenuBar` imports.

The following commands use the prepared Release builds and probes in the
local checkout. The last command runs the Wayland checks in a private
network, PID and D-Bus session. It writes native captures to
`build/menu-step2/screenshots/{light,dark,current}-{1,1.5}/{folded,docked,docked-menu,overlay-menu}.png`.
Verify placement near an output edge in the regular desktop review.

```bash
cd ~/Files/Archive/projects/platinum-task-manager/platinum-tm
bash build/menu-step2/offscreen.sh startup
bash build/menu-step2/offscreen.sh idle
PTM_STEP2_CORE=6 bash build/menu-step2/offscreen.sh samples
PTM_STEP2_CORE=3 bash build/menu-step2/resize.sh "$PWD/build/menu-step2/profile-before" "$PWD/build/menu-step2/profile-after"
PTM_STEP2_CORE=5 bash build/menu-step2/popup-offscreen.sh
bash build/menu-step2/screens-offscreen.sh
bash ~/Files/Archive/projects/platinum-task-manager/platinum-tm/build/menu-step2/native.sh all
```

## 2026-12-03, Codex (GPT-6) — menu step 2 audit under KWin

The approved KWin 6.8.3 virtual output used a private network namespace
without routes, PID namespace, session bus and runtime directory.
The Wayland test programs sent input only to that output. The Releases
used Qt 6.12.1. KWin resize and Settings popup measurements used
Breeze Light at 100% and P-core 4 unless noted. The main-to-first-paint
and idle measurements remain those in the preceding entry. The
dismissal event filter is attached to the Settings popup on first open.

### Platform popup dismissal

The previous Step 2 build closed the Settings menu on a native click
outside it and left the overlay open. The updated build dismissed both.
The replay opens Settings with F10 and uses the compositor's test input
protocol for the outside click. Raw logs are in
`build/menu-step2/audit-dismissal/light-1/`.

For the dispatch cost, a separate Fusion offscreen run delivered a
spontaneous close event to the popup window and timed GUI CPU through
the close call. Eight alternating launches per build on P-core 2
yielded 408 warm events per build. The one-minute load moved from
2.57 to 2.69. Dispatch was 5.8 → 28.1 µs median. The old build only
closed the popup in all 408 events. The new build also reparented and
hid the overlay in all 408. Escape and the Share action preserve the
overlay.

### Wayland geometry and resize

| Style at 13 px | Opening width × height before → after | List viewport / row height | Rail minimum height before → after |
| --- | ---: | ---: | ---: |
| Fusion | 623×415 → 623×392 | 119 / 20 | 63 → 88 |
| Breeze | 631×417 → 631×387 | 111 / 26 | 85 → 115 |
| Platinum | 624×407 → 624×387 | 118 / 20 | 65 → 92 |

The opening viewport kept four full rows. The separate 42 px replay
also covered folded, docked and overlay geometry.

The resize probe used the same two alternating rounds of five
1,000-step sweeps per position as the offscreen comparison. In the
final run one-minute load moved from 1.26 to 0.96. Values are the mean
of the round medians in µs per update.

| Rail | GUI CPU before → after | Client elapsed before → after |
| --- | ---: | ---: |
| Folded | 1,236.2 → 1,185.7 | 1,392.8 → 1,475.1 |
| Docked | 1,279.9 → 1,261.8 | 1,580.3 → 1,561.4 |
| Across threshold | 1,177.8 → 1,205.6 | 1,463.7 → 1,448.5 |

The first KWin run gave GUI CPU of 1,198.6 → 1,245.9 µs folded,
1,307.1 → 1,319.0 µs docked and 1,215.2 → 1,201.1 µs across the
threshold. The direction changed on replay. Breeze/Wayland delivered
two viewport and header paints per horizontal update in both builds.
The gear added a tool-button paint and the previous menu-bar paint
disappeared.

### Wayland popup latency and memory

Five fresh Settings launches per state and opener, with five warm
opens each. The cold View controls below came from paired launches
on P-core 4. The warm View controls were rerun on P-core 6 after the
harness began clicking outside the menu bar between samples. Without
that reset, moving the pointer back could open View on hover before
the measured press. All results are medians in ms. GUI CPU is through
popup Show. Anchor position and dismissal were also checked from the
native screenshots and real grab replays.

| Menu and input | Cold paint | Warm paint | Cold GUI CPU | Warm GUI CPU |
| --- | ---: | ---: | ---: | ---: |
| View, folded click | 1.857 | 0.556 | 1.404 | 0.058 |
| View, docked click | 1.963 | 2.150 | 1.483 | 0.157 |
| Settings, folded click | 1.916 | 0.680 | 1.201 | 0.214 |
| Settings, docked click | 1.500 | 0.762 | 1.104 | 0.276 |
| Settings, overlay click | 1.346 | 1.383 | 1.035 | 0.110 |
| Settings, folded F10 | 1.207 | 0.870 | 0.787 | 0.088 |
| Settings, docked F10 | 1.000 | 1.446 | 0.646 | 0.113 |
| Settings, overlay F10 | 0.971 | 1.249 | 0.685 | 0.115 |

Some warm Wayland paints took about 100 ms despite sub-millisecond
Show CPU timings. First Settings use retained a median of 32–36 KiB
of anonymous PSS immediately after opening and 44–48 KiB after repeated
opens and dismissal. View used 32 KiB immediately and 36–40 KiB after
dismissal in its paired cold-control runs. Total PSS moved in both
directions across states because of file-backed sharing.

The Applications context-menu replay used eight alternating launches
per build and input method, with a probe-owned Wayland window and a
no-match process. It preserved both actions' readiness behavior and
disabled actions for the no-match case. Times are medians in ms. Paint
is relative to the native input event. Mouse readiness starts at the
context event, while keyboard readiness starts at the selection request
because it can complete before Shift+F10 arrives.

| Input | Cold paint | Warm paint | New-model paint | Cold ready | New-model ready |
| --- | ---: | ---: | ---: | ---: | ---: |
| Mouse | 4.572 → 4.922 | 0.629 → 0.745 | 5.232 → 5.407 | 2.069 → 1.974 | 3.669 → 3.960 |
| Shift+F10 | 0.791 → 1.432 | 0.591 → 0.575 | 0.295 → 0.252 | 5.606 → 5.900 | 6.267 → 5.962 |

The context-menu and task-model code paths are unchanged. These
measurements include Qt event scheduling and the private compositor.
Readiness moved in both directions.

### Native verification and screenshots

Qt announced the Global Menu protocol in both runs. With the private
registrar present, `5cf7363` sent an app-menu address and Step 2 sent
none. The keyboard and mouse replays exercised both pages, all three
rail modes, Escape, Shift+F10 and outside dismissal. The 24 compositor
captures are in
`build/menu-step2/screenshots/{light,dark,current}-{1,1.5}/{folded,docked,docked-menu,overlay-menu}.png`.
The user's regular desktop review and approval of measured costs are
pending.

```bash
cd ~/Files/Archive/projects/platinum-task-manager/platinum-tm
bash build/menu-step2/native.sh audit-dismissal light 1
bash build/menu-step2/audit/dismiss-bench.sh
PTM_STEP2_POPUP_PAIRS=5 bash build/menu-step2/native.sh popup light 1
bash build/menu-step2/native.sh exports light 1
QT_NO_XDG_DESKTOP_PORTAL=1 bash build/menu-step2/native.sh resize light 1
```

## 2026-12-04, Codex (GPT-6) — update interval step 1 against `f17b494`

The pre-change baseline is a local `git archive f17b494` Release build
with `-Wall -Wextra` and benchmarks enabled. Build logs and raw data
are in `build/interval/logs/`. All offscreen runs use a network namespace
with no host display or session bus; the collections can read host procfs.

### Paired idle CPU and memory at 2 s

One instance per 150 s observation after 6 s warmup. Qt 6.12.1,
Core Ultra 7 270K Plus, P-core 4, powersave, CachyOS 7.3.7-2-cachyos,
offscreen Fusion at 100%. The one-minute host load at the endpoints
was 0.16–1.22. CPU percentages are of one core. RSS and PSS are
in KiB. Read each result as baseline → step 1.

| Visible page | Process CPU | GUI CPU | Worker CPU | Voluntary switches/s | RSS | PSS |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Applications | 0.280 → 0.220% | 0.0249 → 0.0223% | 0.2556 → 0.1934% | 1.800 → 1.787 | 67,808 → 67,732 | 21,431 → 21,552 |
| Total | 0.0667 → 0.0667% | 0.0476 → 0.0431% | 0.0208 → 0.0200% | 2.747 → 2.680 | 67,912 → 68,020 | 21,640 → 21,660 |
| Per core | 0.1667 → 0.1200% | 0.0554 → 0.0501% | 0.1069 → 0.0640% | 14.220 → 14.040 | 67,916 → 67,712 | 21,695 → 21,612 |

The ring adds 8,688 bytes of inline storage and the polygon reserve
adds 5,792 bytes after opening CPU, before allocator overhead. Anonymous
PSS moved +12 KiB in Applications, +20 KiB in Total and −12 KiB in Per
core. Applications process inventory and scheduler load vary across
launches. Its lower idle time is an observation, with the timer
and memory collector policy unchanged.

### Live sampling and GUI update times

Medians from the offscreen traces. Worker wall and CPU are in ms,
capture-to-paint is in ms, GUI columns are thread CPU in µs. Each row
uses 6–46 regular ticks. No regular-to-regular gap exceeded 1.1 times
nominal in these traces. Clock alignment affects the first interval:
the observed seed-to-first ranges across the CPU views were
475.2–475.7 ms at 0.5 s, 1050.7–1051.6 ms at 1 s, 1900.3–2094.9 ms
at 2 s and 5024.3–5100.4 ms at 5 s.

| CPU view | Nominal | Capture spacing | Worker wall / CPU | Capture to paint | Details | Graph or core sync | Widget paint |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Total | 0.5 s | 500.021 | 0.318 / 0.114 | 0.541 | 18.9 | 9.8 | 27.8 |
| Total | 1 s | 1,000.160 | 0.369 / 0.128 | 0.606 | 19.6 | 9.7 | 23.2 |
| Total | 2 s | 2,000.073 → 1,999.893 | 0.664 / 0.439 → 0.640 / 0.387 | 1.425 → 1.398 | 129.9 → 64.6 | 23.9 → 28.7 | 88.9 → 85.1 |
| Total | 5 s | 5,000.077 | 0.727 / 0.488 | 1.758 | 91.7 | 41.4 | 134.4 |
| Per core | 0.5 s | 499.955 | 0.571 / 0.373 | 1.412 | 43.2 | 47.0 | 277.0 |
| Per core | 1 s | 1,000.034 | 3.345 / 0.974 | 4.285 | 47.3 | 85.7 | 293.5 |
| Per core | 2 s | 1,999.992 → 2,000.025 | 3.625 / 1.085 → 4.756 / 1.632 | 4.595 → 5.653 | 175.5 → 53.1 | 114.4 → 136.4 | 95.6 → 273.2 |
| Per core | 5 s | 4,999.894 | 4.983 / 1.991 | 6.361 | 70.4 | 171.0 | 354.2 |

The first Per core pair moved the other way on GUI work. Sync fell
from 184.2 to 86.8 µs, paint fell from 298.0 to 224.1 µs, and
capture-to-paint fell from 5.464 to 5.190 ms. In the reverse pair the
worker wall moved by 1.131 ms and accounts for most of the median
paint-latency movement. Variable coretemp waits, samples with different
CPU usage and host activity limit these short-run comparisons. The
paired 150 s Per core CPU time fell on both threads. Total capture to
paint was 1.349 → 1.483 ms in the first pair and 1.425 → 1.398 ms on
the reversed run.

Applications regular spacing was 2,000.024 → 2,000.618 ms in the first
pair and 1,999.636 → 2,000.236 ms in the reverse pair. Its worker CPU
moved from 5.261 to 5.606 ms in the first pair and from 5.688 to
4.668 ms in the reverse pair. The latter recorded 1.551 → 1.564 ms
from stat capture to a corresponding paint. Live app groups in that
trace had incomplete or changing identities, so both builds refreshed
them each tick. The stable-group fixture isolates the 4 s reuse policy.
The same trace runner confirmed no further stat captures after Pause
or hide on either view.

### Applications PSS and cold startup

With one stable, cacheable fixture app, both executables read the exact
PSS on every other 2 s tick. Fresh PSS spacing was 4,000.193 →
4,000.423 ms median, and the steady stat spacing was 1,999.688 →
1,999.908 ms. Switching from a 500 ms CPU view to Applications in the
same candidate process restored 1,999.859 ms regular stat spacing and
4,000.108 ms fresh PSS spacing. See `logs/tuned-pss-*.log` under
`build/interval/` for the fresh/reused counts and capture times.

Twenty-five alternating cold launches on the real application entry
point after moving CPU seeding before the page is shown. Median
and range, in ms:

| Metric | `f17b494` | Step 1 |
| --- | ---: | ---: |
| Launch to first paint | 28.785 (27.372–30.160) | 28.982 (27.273–29.904) |
| GUI CPU through first paint | 19.830 (19.622–20.179) | 19.851 (19.584–20.554) |
| First CPU open to populated paint | 9.305 (4.950–13.527) | 8.426 (4.418–10.705) |
| First CPU open, GUI CPU in the selection | 7.177 (3.118–11.953) | 5.879 (2.629–8.165) |

The initial implementation measured 8.304 → 9.234 ms to populated
CPU paint. The final selection dispatches the seed before Qt lays
out the visible page. No new data read enters the GUI path.
`logs/tuned-startup.txt` records the final pair and
`logs/final-startup.txt` the earlier comparison. The long idle
pairs and steady traces precede the final cold-open ordering change.

### Full histories, resize and sensors

The dense 500 ms preview used 241 points. The paired 2 s resize
preview kept its existing gap and used 58 in-span points on the
baseline and 57 with the half-open cutoff. Full 2 s hover probes
used 60. On the 24-thread preview, median Total `setView()` through
paint took 72.8 → 69.2 µs and the widget paint took 39.9 → 40.0 µs.
Per core `setView()` fell from 88.1 to 72.7 µs, with paint at
42.3 → 42.1 µs. In the dense candidate, Total delivery and paint
took 197.8 and 163.4 µs. Per core took 73.8 and 42.4 µs.

| Folded view | Vertical resize | Horizontal resize | Diagonal resize |
| --- | ---: | ---: | ---: |
| Applications | 310.2 → 318.8 | 325.4 → 327.7 | — |
| Total at 2 s | 258.8 → 256.9 | 239.1 → 240.5 | 286.2 → 284.0 |
| Per core at 2 s | 216.4 → 220.1 | 216.1 → 216.3 | 245.8 → 245.0 |
| Total at 500 ms, 241 points | 456.0 | 385.4 | 478.1 |
| Per core at 500 ms | 220.6 | 219.9 | 251.0 |

Resize entries are median GUI CPU µs/step across seven 100-step
runs. The dense Total vertical cost is 199.1 µs above the candidate's
2 s view. More points lengthen the hybrid polygons and increase
raster paint work. At 2 s, the Total and Per core resize medians
moved by at most 5 µs in the offscreen benchmark. Three reverse-order
Applications repetitions gave vertical medians of 309.3 → 308.6
and horizontal medians of 320.6 → 319.5 µs/step. Paint counts matched
in both orders.

Five alternating hover runs each exercised 201 positions. The median
of run medians at 2 s was 4.014 → 4.612 µs of graph tooltip CPU.
The run medians overlapped (3.565–5.886 and 3.333–5.743 µs).
The new 241-point 500 ms case was 3.116 µs (1.957–3.726 µs).
The Qt tooltip's own surface/layout work is outside these times.

The interval-change probe requested 500 ms from a live 2 s view.
Dispatch and timer work took 34.7 µs of GUI CPU. The immediate seed
captured stat 88 µs after the request and the first regular capture
followed 498.4 ms later.

A sensor-only benchmark ran 101 new-collector and kept-open pairs per
sensor type. Discovery and warm CPU medians are below, in µs. These
warm runs are back-to-back and measure cached access. The
50 ms-spaced sample bench took 31 reads at each nominal cadence.
It observed 0 collector allocations in every measured batch. Its
default all-source worker CPU was 262.8 → 100.0 µs and wall was
406.6 → 290.9 µs in this single pair. The other nominal cadences
gave 191.1–215.5 µs CPU, illustrating per-run variation with sensor
and kernel state.

| Sensors | Discovery CPU | Warm CPU | Warm wall |
| --- | ---: | ---: | ---: |
| Package temperature | 173.0 → 177.5 | 0.55 → 0.56 | 0.67 → 0.68 |
| Core temperatures (24) | 197.2 → 204.0 | 4.94 → 5.37 | 5.07 → 5.52 |

Two additional alternating core-temperature runs put the cached
CPU medians at 4.95–4.97 µs on both builds and discovery at
196.5–197.7 → 196.9–198.0 µs. See `sensors-repeat-*.txt`.

The probes also checked 100% and 150% screenshots in Breeze Light,
Breeze Dark and the current Plasma config. `build/interval/screens/offscreen/{light,dark,current}-{1,1.5}/`
contains `total-2000.png`, `total-500.png` and `total-500-tip.png`
for each combination. `build/interval/screens/contact-sheet.png`
shows the default graph and dense hover together. Prefilled histories
provided the full two-minute span, and real ticks supplied the right
edge and live details. The capture logs report 60–61 default points
and 241 dense points, with tenths of a second in each 500 ms tooltip.
The tooltip surface was composited onto each offscreen client grab.

### Candidate idle at other rates, Paused and hidden

CPU and voluntary switches come from separate 30 s idle observations
after 6 s warmup, using scheduler CPU time for resolution below one
process tick. The RSS/PSS columns come from one candidate with a
150 s warmup and sequential seven-second view and rate changes.
Values are KiB. The warmed 2 s memory samples matched the respective
Total and Per core rows. Hidden baseline runs on both pages used zero
worker CPU time and 0.033 voluntary switches/s, matching the candidate.

| View | Cadence | Process CPU | GUI CPU | Worker CPU | Voluntary switches/s | Warm RSS | Warm PSS |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Total | 0.5 s | 0.2218% | 0.1567% | 0.0651% | 8.700 | 68,000 | 21,699 |
| Per core | 0.5 s | 0.3505% | 0.2129% | 0.1376% | 23.998 | 68,064 | 21,763 |
| Total | 1 s | 0.1286% | 0.0904% | 0.0382% | 4.500 | 68,000 | 21,699 |
| Per core | 1 s | 0.1832% | 0.1056% | 0.0776% | 16.165 | 68,064 | 21,763 |
| Total | 5 s | 0.0217% | 0.0152% | 0.0065% | 1.033 | 68,000 | 21,699 |
| Per core | 5 s | 0.0573% | 0.0261% | 0.0312% | 5.633 | 68,064 | 21,763 |
| Total | Paused | 0.0001% | 0.0001% | 0.0000% | 0.033 | 68,000 | 21,699 |
| Per core | Paused | 0.0001% | 0.0001% | 0.0000% | 0.033 | 68,064 | 21,763 |
| Total | Hidden | 0.0001% | 0.0001% | 0.0000% | 0.033 | 68,000 | 21,699 |
| Per core | Hidden | 0.0001% | 0.0001% | 0.0000% | 0.033 | 68,064 | 21,763 |

The resident graph ring size is stable across rates. Opening Per
core in the warmed process added 64 KiB of RSS and PSS. The memory
timeline logs the load and counters at each measurement.

### Short-interval accuracy

The package exports a range of 262,143.329 J and 250 W constraints.
Even at 250 W, a 15 s window uses 3,750 J. The 5 s cadence's 15 s
valid window therefore fits within one wrap by a wide margin.
The fixtures exercise an actual wrap, insufficient range, failed
and unavailable reads, suspend and all limit boundaries.

The 500 ms live reference read the same package energy counter via
a separate fd immediately before each collector call. Each scenario
used 24 consecutive windows. Baseline used a 500 ms observed interval
with its fixed 2 s nominal limit. Candidate used 500 ms both ways.
Idle, one continuously busy core and 30 ms bursts each held the same
workload pattern for baseline and candidate. No 2 ms reference read
had an unchanged energy counter in the 75-read sequences.

| Workload | Baseline median / max absolute error | Step 1 median / max absolute error |
| --- | ---: | ---: |
| Idle | 0.0163 / 0.0256 W | 0.0171 / 0.0242 W |
| Fixed | 0.0044 / 0.0561 W | 0.0415 / 0.0563 W |
| Burst | 0.0167 / 0.0261 W | 0.0089 / 0.0304 W |

The collector reads usage and clocks between the reference access
and its own energy access. That offset accounts for small differences
on short windows. The machine has 100 kernel time ticks per second.
The nominal 500 ms resolution is two percentage points per CPU, or
about 0.083 across 24 valid CPUs. Speed weights recent clock readings
by the busy ticks seen in the actual interval.

### Reproduction and display limits

The probe builds retain the normal executable and its single-instance
entry point. Only the scratch builds accept a rate from the probe.
The runners use a private D-Bus socket and a network namespace, run
one instance at a time, and pin the window and collector to P-core 4.
The idle results use per-thread `schedstat` CPU time and process tick
counts. Voluntary switches are a wakeup proxy. The host denied reads
of the `sched:sched_wakeup` tracepoint. The timing builds record
monotonic stat capture time, worker CPU and wall time, and Qt paint
completion. Work after a capture can be timed only if the snapshot
caused a paint. A skipped tick is inferred from a spacing over 1.5
times nominal. The counts of ticks over 1.1 times nominal are shown
separately.

```bash
cd ~/Files/Archive/projects/platinum-task-manager/platinum-tm
bash build/interval/isolated.sh bash build/interval/prepare.sh before after
bash build/interval/isolated.sh bash build/interval/build-traces.sh
bash build/interval/isolated.sh bash build/interval/build-tuned.sh
bash build/interval/isolated.sh env PTM_PROBE_PREFIX=tuned python -u build/interval/run.py startup
bash build/interval/isolated.sh env PTM_PROBE_PREFIX=tuned python -u build/interval/run.py pss
bash build/interval/isolated.sh env PTM_IDLE_SECONDS=150 python -u build/interval/run.py idle
bash build/interval/isolated.sh env PTM_PROBE_PREFIX=traces python -u build/interval/run.py trace
bash build/interval/isolated.sh env PTM_PROBE_PREFIX=tuned PTM_HOVER_REPEATS=5 python -u build/interval/run.py hover
bash build/interval/isolated.sh env PTM_PROBE_PREFIX=traces python -u build/interval/run.py change
bash build/interval/isolated.sh env PTM_PROBE_PREFIX=traces python -u build/interval/run.py warm-memory
bash build/interval/isolated.sh env PTM_PROBE_PREFIX=traces PTM_EXTRA_SECONDS=30 python -u build/interval/run.py extra
bash build/interval/isolated.sh bash build/interval/benchmarks.sh
bash build/interval/isolated.sh bash build/interval/rapl.sh
bash build/interval/isolated.sh bash build/interval/asan-launch.sh
for theme in light dark current; do
  for scale in 1 1.5; do
    for rate in 2000 500; do
      bash build/interval/isolated.sh bash build/interval/screens.sh offscreen "$theme" "$scale" "$rate"
    done
  done
done
```

Native Wayland screenshots, resize and presentation timing: **not
measured: sandbox**. The hand-off requires an approved nested-KWin command.
The following runs use only the private preview instances. From a
Plasma Wayland terminal:

```bash
cd ~/Files/Archive/projects/platinum-task-manager/platinum-tm
for theme in light dark current; do
  for scale in 1 1.5; do
    for rate in 2000 500; do
      bwrap --die-with-parent --unshare-net --bind / / --dev-bind /dev /dev -- \
        bash build/interval/screens.sh wayland "$theme" "$scale" "$rate"
    done
  done
done
PTM_PROBE_PREFIX=traces PTM_LOG_PREFIX=wayland- \
  build/step4/nested-host-proc python -u "$PWD/build/interval/run.py" trace
for build_dir in build/interval/baseline build/release; do
  for case in folded-vertical folded-horizontal cpu; do
    build/step4/nested-host-proc taskset -c 4 "$PWD/$build_dir/ptm-resize-bench" 100 7 "$case"
  done
done
build/step4/nested-host-proc taskset -c 4 "$PWD/build/release/ptm-resize-bench" 100 7 cpu-dense
```

A host account with tracefs access can record scheduler wakeup events
during a paired run. The idle logs include the TIDs for filtering:

```bash
perf sched record -o build/interval/logs/wakeups-apps.data -- \
  bash build/interval/isolated.sh env PTM_LOG_PREFIX=wakeups- PTM_IDLE_SECONDS=150 \
  python -u build/interval/run.py idle apps 2000
perf sched timehist -i build/interval/logs/wakeups-apps.data --summary -C 4
```

## 2026-12-04, Antigravity (Gemini 4 Neon) — native Wayland verification of update interval step 1

Ran the nested-KWin native Wayland screenshots, paired resize benchmarks, and
sampling traces on the working tree on `8dbed5e` versus `build/interval/baseline`
(`f17b494`), using the commands above with user permission. Machine: Core Ultra 7
270K Plus, kernel `7.3.7-2-cachyos`, Qt 6.12.1, KWin 6.8.3, pinned to P-core 4,
load averages `0.23–1.16`.

### Native Wayland resize (`ptm-resize-bench 100 7`, P-core 4)

Median GUI-thread CPU in µs/step (`f17b494` → step 1):

| View | Vertical | Horizontal | Diagonal |
| --- | ---: | ---: | ---: |
| Applications (folded) | 1,224.5 → 1,212.5 | 1,285.5 → 1,275.4 | — |
| Total 2 s (folded) | 689.0 → 683.1 | 667.0 → 657.0 | 754.0 → 742.0 |
| Per core 2 s (folded) | 671.0 → 670.8 | 670.6 → 662.3 | 735.5 → 733.3 |
| Total 2 s (expanded) | 783.1 → 763.4 | 722.9 → 716.8 | 812.7 → 785.2 |
| Per core 2 s (expanded) | 764.3 → 759.3 | 725.8 → 726.0 | 792.9 → 792.1 |
| Total 500 ms, 241 pts (folded) | 890.0 | 825.3 | 939.5 |
| Per core 500 ms (folded) | 673.0 | 673.9 | 734.2 |

Delivery (`setView()` through paint, native Wayland): `this` Total
`88.3 → 80.2 µs` (widget paint `41.1 → 40.4 µs`), `this` Per core
`134.3 → 109.7 µs` (`73.9 → 72.3 µs`), `many-128` Per core `246.1 → 154.3 µs`,
`many-256` Per core `444.1 → 267.5 µs`; `dense` Total `210.1 µs` (widget paint
`164.1 µs`), `dense` Per core `109.7 µs` (`72.0 µs`). No 2 s regression; the
dense 500 ms folded-vertical delta (`+206.9 µs/step`) matches the offscreen
hybrid polygon raster cost (`+199 µs/step`).

### Native Wayland live traces (`build/interval/logs/wayland-trace-*.log`)

Medians across 6–46 regular ticks per run; 0 late (`> 1.1×`) and 0 skipped
(`> 1.5×`) regular ticks in every run. Worker wall/CPU and capture-to-paint in
ms; GUI columns in µs:

| View | Nominal | Capture spacing | Worker wall / CPU | Capture to paint | Details | Graph or core sync | Widget paint |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Applications | 2 s | 2,000.016 → 1,999.994 | 2.498 / 2.434 → 2.653 / 2.598 | 1.081 → 1.143 | — | — | — |
| Total | 0.5 s | 500.001 | 0.463 / 0.248 | 1.015 | 36.0 | 26.4 | 60.3 |
| Total | 1 s | 1,000.030 | 0.514 / 0.278 | 1.032 | 36.6 | 23.3 | 54.3 |
| Total | 2 s | 2,000.001 → 2,000.039 | 0.589 / 0.369 → 0.682 / 0.329 | 1.326 → 1.255 | 119.9 → 47.4 | 22.7 → 28.2 | 63.8 → 61.3 |
| Total | 5 s | 4,999.794 | 0.499 / 0.328 | 1.164 | 50.0 | 22.8 | 52.6 |
| Per core | 0.5 s | 499.880 | 0.570 / 0.383 | 1.640 | 38.6 | 46.1 | 348.1 |
| Per core | 1 s | 999.971 | 1.315 / 0.400 | 2.211 | 34.1 | 80.1 | 280.6 |
| Per core | 2 s | 1,999.981 → 2,000.016 | 3.969 / 1.268 → 3.420 / 0.941 | 4.770 → 4.471 | 274.5 → 49.0 | 198.7 → 108.8 | 353.9 → 321.5 |
| Per core | 5 s | 4,999.990 | 3.168 / 0.811 | 3.654 | 42.3 | 157.5 | 379.8 |

Paused and hidden traces (`wayland-trace-{total,cores}-{paused,hidden}-500-after-0.log`)
recorded 0 stat captures after pausing or hiding.

### Native Wayland screenshots

All 30 compositor and client captures are in
`build/interval/screens/wayland/{light,dark,current}-{1,1.5}/{compositor-2000,compositor-500,total-2000,total-500,total-500-tip}.png`.
Visually verified Breeze Light 100%, Breeze Dark 150%, and current Plasma 150%:
sharp hybrid P/E polygons, live right edge, and tenths-of-a-second hover
tooltips (`37.1–37.2 s ago`). Regular desktop review and `perf sched` tracefs
wakeup counts remain pending.

## 2026-12-04, Codex (GPT-6) — Per core locale invalidation (#105)

The baseline is a copy of the update interval step 1 working tree on
`8dbed5e` taken before this fix. The paired Release probes differ by
the new `LocaleChange` invalidation. Both ran `ptm-resize-bench 100 7 cpu`
offscreen with Fusion at 100%, pinned to P-core 4 of the Core Ultra 7
270K Plus (powersave, Qt 6.12.1, Linux 7.3.7-2-cachyos). Host
one-minute load at the run boundaries was 0.59–2.24.

Seven pairs alternated launch order. Each measured 101 snapshot
deliveries with 2 s-spaced preview histories. An identical scratch
probe timed `CpuCoresView::sync()` within each delivery. The table gives
the median of run medians and the range of run medians, in GUI CPU µs.

| Per core case | Delivery through paint before → after | Sync before → after |
| --- | ---: | ---: |
| 24 CPUs | 73.3 (72.1–73.8) → 73.0 (72.1–74.3) | 3.196 (3.094–3.253) → 3.155 (3.110–3.216) |
| 128 CPUs | 106.0 (105.1–106.5) → 105.8 (105.2–106.5) | 14.241 (13.976–14.489) → 14.131 (14.045–14.246) |
| 256 CPUs | 148.9 (147.9–151.9) → 149.5 (148.4–151.8) | 27.857 (27.624–28.328) → 27.832 (27.622–28.330) |

Steady delivery and sync were within run-to-run variation. The same
probe alternated English and German 31 times on the visible 24-CPU
view. A locale change through paint took 372.5 → 485.5 µs median.
The additional 113.0 µs is on the locale event, where the widget now
reformats and reshapes the cached digits. Regular samples do not set
the locale invalidation flag.

Raw samples and the source snapshots are in `build/interval-locale/`.
To rerun with the saved sources:

```bash
cd ~/Files/Archive/projects/platinum-task-manager/platinum-tm
bash build/interval/isolated.sh python build/interval-locale/prepare.py before after
bash build/interval/isolated.sh bash build/interval-locale/measure.sh
```

## 2026-12-04, Codex (GPT-6) — Update Interval Settings submenu against `4414181`

Both Release binaries used `-Wall -Wextra`. The baseline came from
`git archive 4414181`. Native runs used isolated virtual KWin 6.8.3,
Qt 6.12.1, Linux 7.3.7-2-cachyos and the Core Ultra 7 270K Plus
(powersave). The runs used a private D-Bus session and Wayland
socket, a private PID namespace and disabled networking. Only the
private compositor received test input.

### Startup and popup timing

Sixteen pairs per page alternated launch order with Breeze Light,
100%, the folded rail, application affinity to P-core 4 and KWin
affinity to P-cores 3 and 5. Host one-minute load was 0.16 → 0.24 at
the run boundaries. Each process opened Settings once for the cold
measurement and five more times for the warm median. The CPU candidate
opened the submenu on each cycle. Times are medians in ms. Paint
means the first Qt paint under native Wayland, measured from the
real key event, or from process launch for startup.

| Event | Paint, baseline → step 2 | Paired paint delta | GUI CPU to Show, baseline → step 2 |
| --- | ---: | ---: | ---: |
| Startup, Applications cohort | 40.099 → 41.099 | +0.926 | |
| Startup, CPU cohort | 37.273 → 38.011 | −0.140 | |
| First CPU page | 6.140 → 6.001 | −0.078 | 4.465 → 4.396 |
| First Settings on Applications | 1.788 → 1.986 | +0.112 | 1.159 → 1.159 |
| Warm Settings on Applications | 1.970 → 1.974 | −0.002 | 0.173 → 0.162 |
| First Settings on CPU | 1.734 → 1.761 | −0.003 | 1.132 → 1.161 |
| Warm Settings on CPU | 1.728 → 1.671 | −0.040 | 0.167 → 0.161 |
| First Update Interval submenu | — → 0.871 | | — → 0.439 |
| Warm Update Interval submenu | — → 0.754 | | — → 0.290 |

Startup and root popup changes varied across pairs. For example,
the first Applications popup's paired paint delta ranged from
−0.764 to +1.001 ms and the CPU popup delta ranged from −0.765 to
+0.386 ms. The unopened startup paint deltas also varied in sign.

Choosing 0.5 s from 2 s took a median 476.1 ms to the first paint
with the new regular graph point (475.2–513.0 ms). The baseline
probe called its existing setter directly because the menu choice
first appears in step 2 (526.1 ms median, 474.9–526.8 ms). The ranges
reflect the phase of the coarse 500 ms Qt timer. The probe waits
for the graph paint with a genuine 500 ms history point after the seed.

### Idle at 2 s and memory

Settings stayed unopened for all 120 s idle runs, after 5 s to settle.
Each page had two concurrent matched pairs with binaries swapped between
rounds. Applications used P-cores 1 and 7 and CPU Total used P-cores 4
and 6. The one-minute host load at the run boundaries was 0.16–0.68.
Applications saw the process list of its private PID namespace, so its
absolute CPU percentage reflects the isolated workload. CPU time is a
percentage of one core. Memory is in KiB.

| Page | CPU, baseline → step 2 | RSS, baseline → step 2 | PSS, baseline → step 2 | Anonymous PSS, baseline → step 2 |
| --- | ---: | ---: | ---: | ---: |
| Applications | 0.1223% → 0.1219% | 88,626 → 88,694 | 19,647 → 19,678 | 13,550 → 13,560 |
| CPU Total | 0.0753% → 0.0738% | 89,036 → 89,306 | 19,648 → 19,652 | 13,558 → 13,560 |

The unopened RSS difference varied by run. In the sixteen fresh CPU
launch pairs the median paired RSS delta was −118 KiB, with a
−1,116 to +1,196 KiB range. In two additional 15 s idle pairs, the
CPU RSS deltas were −176 and −156 KiB, mostly from file residency.
The idle CPU and anonymous PSS measurements are close across
builds.

Opening Settings on Applications added a median 32 KiB of anonymous
PSS on both builds. One CPU Settings open and dismissal at 2 s in
four additional pairs, with the submenu opened in the candidate,
added a paired median 324 KiB RSS and 216 KiB PSS relative to the
baseline's change from unopened. Anonymous RSS differed by 4 KiB
median and file RSS by 0 KiB. All four pairs added 320 KiB of shared
RSS in the candidate. The taller CPU root accounts for 32 KiB of
shared RSS and its child popup accounts for a further 288 KiB.
The Wayland trace shows the native shared-memory buffers for both
menus. This first-use display cost needs user acceptance (#106).

### Native placement and captures

The KWin smoke runs at 100% and 150% covered F10, the gear click,
Shift+F10 on the Applications table, Ctrl+1/Ctrl+2 with the menu
grabbed, both Escape levels, activation, outside dismissal and a
second process raising the original window with its interval preserved.
On a native rail click while a popup held the grab, KWin dismissed
the popup on the first click in both builds. The next click selected
the page. That matched in the folded, floating and docked rails with
the candidate root or submenu open.

The compositor reported both popups within each output's edge
(within one logical pixel of rounding). The submenu opened to the
right at both left edges and to the left at both right edges at
100% and 150%. Edge captures and protocol logs are in
`build/interval-step2/edges/light-{1,1.5}/`.

The 24 captures are in
`build/interval-step2/screenshots/{light,dark,current}-{1,1.5}/{apps-folded,apps-floating,cpu-folded,cpu-floating}.png`.
The overview is `build/interval-step2/screenshot-review.jpg`.
The user's regular desktop review is pending.

Reproduce with the saved baseline, probes and capture scripts:

```bash
cd ~/Files/Archive/projects/platinum-task-manager/platinum-tm
bash build/interval-step2/build-native.sh
PTM_INTERVAL_PAIRS=16 bash build/interval-step2/native.sh timing light 1
bash build/interval-step2/idle-pairs.sh
PTM_INTERVAL_RSS_DETAIL=1 PTM_INTERVAL_IDLE_TAG_SUFFIX=-rss PTM_INTERVAL_IDLE_SECONDS=15 bash build/interval-step2/idle-pairs.sh
bash build/interval-step2/native.sh mem-menu light 1
bash build/interval-step2/native.sh rail light 1
for scale in 1 1.5; do
    bash build/interval-step2/native.sh smoke light "$scale"
    bash build/interval-step2/native.sh edges light "$scale"
    for theme in light dark current; do
        bash build/interval-step2/native.sh screenshots "$theme" "$scale"
    done
done
python3 build/interval-step2/check-edges.py
python3 build/interval-step2/summarize.py
```

## 2026-12-05, Codex (GPT-6) — Memory step 1 against `5535e9c`

Release `-Wall -Wextra`, Core Ultra 7 270K Plus, Linux 7.3.7-2-cachyos,
Qt 6.12.1 and KWin 6.8.3. The short reader probes ran on P-core 2 in a
network namespace with no network route. The GUI probes used virtual
KWin with Breeze Light at 100%, private D-Bus, temporary config and a
private PID namespace. No screenshots were taken for this data step.
Raw logs and scratch probes are in `build/memory-step1/`.

### Applications sample and data parity

Twelve alternating pairs sampled live procfs with 4,000 steady calls
per binary in each pair. One-minute load stayed at 1.27. Times are
medians of the per-run medians in microseconds. Cold means the first
sample in a fresh process with the host's existing filesystem caches.

| Applications readers | CPU, baseline → step 1 | Wall, baseline → step 1 | Allocations, baseline → step 1 |
| --- | ---: | ---: | ---: |
| First call | 28.248 → 16.750 | 28.782 → 17.388 | 55 → 11 |
| Steady | 5.400 → 1.642 | 5.526 → 1.752 | 54 → 0 per call |

The short probe calls the same functions as the Applications worker
for meminfo and swaps. The baseline probe includes `systemdata.cpp`
from the archived commit and runs its original open/read/close paths.
Both binaries returned the same total, available and two swap paths,
types and capacities against the same fixture. The candidate also
returns Used from the swap table. The fixture suite exercises missing
and excessive `MemAvailable` and the full reader's separate fallback.
The production PSS schedule and System Information rendering code were
untouched. The two retained descriptors close with the reader.

### Applications idle CPU, memory and sample-to-paint

Two 150 s matched pairs, each after a 5 s warmup. A baseline and
candidate ran concurrently on each of P-cores 1 and 7. One-minute
load went from 0.81 to 0.35. CPU is percent of one core. Memory is
KiB at the end of each run. Each process saw its own PID namespace.

| P-core | Idle CPU, baseline → step 1 | RSS | PSS | Anonymous PSS | Executable RSS |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1 | 0.11762% → 0.11767% | 88,736 → 88,616 | 19,249 → 19,253 | 13,532 → 13,532 | 1,032 → 972 |
| 7 | 0.12234% → 0.12090% | 88,684 → 88,376 | 19,343 → 19,370 | 13,576 → 13,568 | 1,028 → 980 |

PSS rose 4–27 KiB across the pairs. File PSS rose 16–35 KiB,
anonymous PSS was flat or lower, and shared-buffer PSS was flat or
lower. Total RSS fell 120–308 KiB.

The first implementation put the two collectors in one object file.
Its executable mappings added 60 KiB of RSS in one 35 s pair and
36 KiB in the other. Splitting the shared readers out of the full
collector removed the latter's symbols from the Applications binary
(`nm -C`). The text segment grew 3,497 bytes over `5535e9c` after the
split. The baseline already mapped libudev through KF6CoreAddons.

Seventeen regular ticks per instrumented Release build on P-core 4
gave 1.643 → 1.637 ms worker CPU and 1.670 → 1.666 ms worker wall at
the median. Dispatch to the first resulting Qt paint was
2.691 → 2.743 ms (ranges 0.733–3.181 and 0.631–2.908 ms). The
instrumented paint includes event delivery and rendering under
virtual KWin. A separate twelve-pair launch run on the same core
put first paint at 38.332 → 38.512 ms (median paired change +0.109 ms).

### Memory collector, DIMM and descriptors

Final live collection on P-core 2, one call per 2 s, one-minute
load 0.41 at start. The fixture comparison uses two regular files
in place of SPD hubs and advances an injected clock. Times are
medians in microseconds apart from single first calls.

| Source and mode | Calls | CPU µs | Wall µs | Allocations across calls |
| --- | ---: | ---: | ---: | ---: |
| Live first call, including module/sensor/zram discovery and DIMM reads | 1 | 560.198 | 2,174.230 | 1,570 |
| Live, between DIMM reads | 28 | 68.148 | 70.155 | 0 |
| Live, with two DIMM reads | 6 | 187.366 | 1,924.390 | 0 |
| Fixture, between DIMM reads | 4,000 | 2.255 | 2.368 | 0 |
| Fixture, with two DIMM reads | 2,000 | 2.459 | 2.572 | 0 |

The full collector held seven descriptors live (meminfo, swaps, PSI,
overcommit, one zram, and two DIMM temperatures) and eight in the
fixture, which includes a second zram device.

The sampled DIMM ticks include both live spd5118 transfers. The 10 s
clock starts after a batch completes, so a 2 s caller services a
due batch roughly every sixth tick. The collector releases its
descriptors on destruction. Discovery, swap-table mutations and an
externally retained snapshot that needs to preserve old list values
can allocate. The fixture suite also forces `EIO`, `ENXIO` and
`ETIMEDOUT` without touching SMBus.

### Side-by-side with installed tools

Recorded 2026-12-05 at 20:05 Arizona time. The four tools take their
own samples, so close values can differ slightly. Mission Center
was read through the accessibility tree in nested KWin. htop ran
with `--readonly` and temporary meter settings. The KDE numbers came
from `kstatsviewer` on the private bus. Values use KiB unless marked.

| Metric | PTM collector | free 4.0.7 | htop 3.5.3 | ksystemstats 6.8.3 | Mission Center 1.2.0 |
| --- | ---: | ---: | --- | ---: | --- |
| Total usable | 65,065,664 | 65,065,664 | 62.1 GiB | 65,065,664 | 62.1 GiB |
| In use | 10,545,480 | 10,546,692 | 8.58 GiB used + 802 MiB shared | 10,553,168 | 10.3 GiB |
| Available | 54,520,184 | 54,518,972 | — | 54,512,496 (Free) | 51.8 GiB |
| Free | 4,213,516 | 4,212,304 | — | — | Composition bar |
| Modified / Standby | 23,888 / 50,282,780 | — | — | — | Composition bar |
| Cached | 51,855,044 | 51,855,044 (buffers + cache) | 1.50 GiB buffers + 47.2 GiB cache | 1,576,684 buffers + 50,655,940 cache | 46.4 GiB |
| Committed / kernel limit | 34,853,148 / 114,375,000, mode 0 | 34,853,980 / 114,375,000 | — | — | 33.4 GiB |
| Reclaimable / unreclaimable | 1,658,568 / 532,668 | — | — | — | — |
| Swap used / total | 3,528 / 81,842,168 | 3,528 / 81,842,168 | 3.45 MiB / 78.1 GiB | 3,528 / 81,842,168 | 3.45 MiB / 78.1 GiB |
| Compression | 1,765,376 B RAM, 830,945 B payload, 3,616,768 B stored, 2.05:1 effective | — | 811 KiB payload, 3.45 MiB original | — | 811 KiB payload, 2.66 MiB savings |
| Installed / Reserved | 67,108,864 / 2,043,200 | — | — | — | — |
| Slots, speed, type, form | 2 of 4, 6000 MT/s, DDR5, DIMM | — | — | — | 2 of 4, 6000 MT/s, DDR5, DIMM |
| PSI some / full avg10 | 0.00% / 0.00% | — | 0.00% some | — | — |
| DIMM temperatures | 36.25 °C at 24-0051, 34.75 °C at 24-0053 | — | — | — | — |

On this sample, the cached total exactly matches free's buffers plus
cache. htop accounts for shared pages separately in its cache and uses
a different definition of used. KDE adds all slab and reports
`MemAvailable` as Free. Mission Center displays raw `Cached`.
The zram tools' 811 KiB agrees with PTM's payload. For the older-kernel
fallback fixture, PTM uses MemFree when MemAvailable is missing or too
large. A reported zero remains valid under the plan, while the pinned
free implementation also falls back on zero. PTM's compressed
figure includes the allocator overhead, as decided in the plan.
The first comparison exposed the slot-count difference. The user
clarified that the firmware's placeholders are missing metadata. The
rerun shows 2 of 4 on both monitors. Source links and the formula
cross-check are in `AUDIT.md` #107–#114.

### Reproduction

Run from the project checkout. The baseline and other scratch sources
under `build/memory-step1/` stay untracked.

```bash
cd ~/Files/Archive/projects/platinum-task-manager/platinum-tm
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS="-Wall -Wextra" -DPTM_BENCHMARKS=ON
cmake --build build/release
mkdir -p build/memory-step1/baseline
git archive 5535e9c | tar -x -C build/memory-step1/baseline
cmake -S build/memory-step1/baseline -B build/memory-step1/baseline-build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS="-Wall -Wextra" -DPTM_BENCHMARKS=ON
cmake --build build/memory-step1/baseline-build
c++ -std=c++20 -O3 -DNDEBUG -Wall -Wextra -mno-direct-extern-access -Itools \
    -isystem /usr/include/KF6/KCoreAddons -isystem /usr/include/KF6/KConfig -isystem /usr/include/KF6/KConfigCore \
    $(pkg-config --cflags Qt6Core) build/memory-step1/baseline-bench.cpp -o build/memory-step1/baseline-bench \
    $(pkg-config --libs Qt6Core) -lKF6CoreAddons -lKF6ConfigCore
bwrap --die-with-parent --unshare-net --bind / / --dev-bind /dev /dev -- bash build/memory-step1/short.sh
bwrap --die-with-parent --unshare-net --bind / / --dev-bind /dev /dev -- \
    taskset -c 2 build/release/ptm-memory-sample-bench full "$PWD/build/memory-step1/timing-fixture" 6001 0
bwrap --die-with-parent --unshare-net --bind / / --dev-bind /dev /dev -- \
    taskset -c 2 build/release/ptm-memory-sample-bench full / 35 2000
# Give the two live collector invocations a gap of at least 10 s.
bash build/memory-step1/references.sh
for core in 1 7; do
    for variant in baseline candidate; do
        PTM_PROBE_PREFIX=detail- PTM_INTERVAL_RSS_DETAIL=1 PTM_INTERVAL_IDLE_PAGE=apps PTM_INTERVAL_IDLE_SECONDS=150 \
        PTM_INTERVAL_TAG="final-core$core-$variant" PTM_INTERVAL_CORE="$core" PTM_INTERVAL_IDLE_ORDER="$variant" \
            bash build/memory-step1/native.sh idle light 1 &
    done
done
wait
PTM_INTERVAL_TAG=final-core4 PTM_INTERVAL_CORE=4 PTM_INTERVAL_IDLE_ORDER='baseline candidate' \
    bash build/memory-step1/native.sh profile light 1
PTM_PROBE_PREFIX=start- PTM_INTERVAL_TAG=final-core4 PTM_INTERVAL_CORE=4 \
    bash build/memory-step1/native.sh startup light 1
```

The CTest runs and the ASan launch also used private namespaces with
networking disabled. The release and sanitizer test commands use
`--dev-bind` because the preview test redirects into `/dev/null`
from its own session.

```bash
for build_dir in release asan; do
    bwrap --die-with-parent --unshare-net --unshare-pid --bind / / --dev-bind /dev /dev --proc /proc -- \
        env ASAN_OPTIONS=detect_leaks=1 ctest --test-dir "build/$build_dir" --output-on-failure
done
PTM_INTERVAL_TAG=split-launch PTM_INTERVAL_CORE=4 bash build/memory-step1/native.sh asan light 1
```

For the optional build, use a pkg-config directory containing the system
metadata except libudev's .pc file:

```bash
mkdir -p build/memory-step1/pkg-no-udev
for pc in /usr/lib/pkgconfig/*.pc /usr/share/pkgconfig/*.pc; do
    if [[ -f "$pc" && ${pc##*/} != libudev.pc ]]; then
        ln -sf "$pc" build/memory-step1/pkg-no-udev/
    fi
done
export PKG_CONFIG_LIBDIR="$PWD/build/memory-step1/pkg-no-udev" PKG_CONFIG_PATH=
! pkg-config --exists libudev
cmake -S . -B build/memory-step1/no-udev -G Ninja -DCMAKE_BUILD_TYPE=Release     -DCMAKE_CXX_FLAGS="-Wall -Wextra" -DPTM_BENCHMARKS=ON -DPKG_CONFIG_USE_CMAKE_PREFIX_PATH=FALSE
cmake --build build/memory-step1/no-udev --target memory-data-test ptm-memory-sample-bench
bwrap --die-with-parent --unshare-net --unshare-pid --bind / / --dev-bind /dev /dev --proc /proc --     ctest --test-dir build/memory-step1/no-udev -R '^memory-data$' --output-on-failure
```

## 2026-12-05, Codex (GPT-6) — Memory data audits #115–#116

The baseline is the Memory step 1 working tree as captured before these
fixes, including its uncommitted data files. Both builds used Release
with `-Wall -Wextra`. `ptm-memory-sample-bench` ran on P-core 2 in
private PID and network namespaces. One-minute load was 0.76 at both
ends of the final run. Twelve pairs per scenario alternated build
order. Each full run made 4,000 steady calls between fixture DIMM
reads and 2,000 steady calls with a fixture DIMM read. The fixture has
one swap zram, one non-swap zram, a disk swap entry, and one synthetic
DIMM. No hardware data was sampled.

| Fixture scenario | Steady CPU µs, before → after | Steady wall µs, before → after | Allocations per call, before → after |
| --- | ---: | ---: | ---: |
| Full, unchanged swaps | 1.721 → 1.716 | 1.833 → 1.828 | 0 → 0 |
| Full, Used changes every call | 17.378 → 1.807 | 17.522 → 1.918 | 105 → 0 |
| Full, Used changes, with DIMM read | 17.530 → 1.925 | 17.674 → 2.036 | 105 → 0 |
| Full, PSI and overcommit absent | 2.092 → 1.427 | 2.207 → 1.538 | 0 → 0 |
| Full, PSI and overcommit absent, with DIMM read | 2.208 → 1.537 | 2.321 → 1.649 | 0 → 0 |
| Applications short, unchanged swaps | 0.368 → 0.359 | 0.473 → 0.465 | 0 → 0 |

Values are medians of the 12 run medians. Each full scenario's first
call made 215 allocations before and after. With both optional proc
files present the full collector held seven descriptors in each build.
Missing both reduced this to five. Both builds released the descriptors
at collector destruction. The open-count test distinguishes reusing an
existing descriptor from ending a sample with the same number of open
descriptors.

The benchmark's fixture-only pread interposer alternates the zram Used
digit on every matching read. It forwards pread first and leaves the
path, type, size and priority fields intact. The Release regression
test separately writes real fixture contents between calls and checks
zero allocations across a numeric width change that crosses the initial
512-byte read buffer. It verifies one open per zram file until a
topology change. The optional-file regression cases count real open
attempts and use a directory fixture to produce EISDIR from pread.

### Reproduction

The saved baseline source and binaries, fixture trees, and interposer
are under `build/memory-audit-115-116/`. The pre-fix implementation is
uncommitted, so the saved source tree is the benchmark baseline. The
test overlay in that tree only supplies the new regression tests and
their linker wrapper.

```bash
cd ~/Files/Archive/projects/platinum-task-manager/platinum-tm
cc -std=c11 -O2 -Wall -Wextra -fPIC -shared \
    build/memory-audit-115-116/vary-swap-used.c \
    -o build/memory-audit-115-116/vary-swap-used.so -ldl
bwrap --die-with-parent --unshare-net --unshare-pid --bind / / --dev-bind /dev /dev --proc /proc -- \
    bash build/memory-audit-115-116/bench-pairs.sh
```

## 2026-12-05, Codex (GPT-6) — Memory page step 2 against `f9b2ba2`

Both builds used Release `-Wall -Wextra` on the Core Ultra 7 270K Plus
with Qt 6.12.1 and KWin 6.8.3. Native pairs used Breeze Light at 100%,
a private D-Bus and Wayland session, a private PID namespace and no
network route. The baseline source came from `git archive f9b2ba2`.
Logs, fixtures and reproduction probes are in `build/memory-step2/`.

### Idle CPU and memory

The 150 s idle runs started after a 5 s warm-up. Matching variants ran
together on P-core 1 (Applications) or 4 (CPU Total). Memory used core
7 with both DIMMs and core 6 with hwmon masked. One-minute load at the
start of the paired idle windows was 0.62. CPU is percent of one core.
The last two rows are 35 s Memory runs with hwmon masked. Non-GUI is
process CPU minus the GUI thread, including any Qt helper threads.

| Case | Process CPU | GUI CPU | Non-GUI CPU | RSS KiB | PSS KiB | Anonymous PSS KiB |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Applications baseline | 0.10673% | 0.04467% | 0.06206% | 88,728 | 18,668 | 13,532 |
| Applications step 2 | 0.10583% | 0.04340% | 0.06243% | 88,656 | 18,473 | 13,556 |
| CPU Total baseline | 0.06217% | 0.04519% | 0.01698% | 88,956 | 18,540 | 13,524 |
| CPU Total step 2 | 0.06259% | 0.04411% | 0.01848% | 89,032 | 18,444 | 13,576 |
| Memory with DIMM reads | 0.04271% | 0.02351% | 0.01920% | 89,028 | 18,530 | 13,580 |
| Memory with hwmon masked | 0.04319% | 0.02379% | 0.01940% | 89,052 | 18,524 | 13,580 |
| Memory hidden | 0.00176% | 0.00059% | 0.00117% | 89,216 | 18,625 | 13,544 |
| Memory minimized | 0.00106% | 0.00078% | 0.00028% | 89,132 | 21,567 | 13,540 |

Hidden and minimized each stopped the worker. The minimized PSS run was
later with fewer processes sharing file pages. Compare anonymous PSS
and RSS across those two runs. The fixed Memory history adds 7,712 bytes
of point storage. Linked executable text grew by 99,723 bytes, and
initialized data grew by 2,648 bytes. The collector is instantiated
only when Memory is first visited.

### Worker collection and delivery

Twenty regular 2 s calls per main profile. CPU and wall are medians
from the worker's collection function, including the serialization
into the result. First paint is the first Qt paint of the window or
its descendants after applying a sample, measured from dispatch.

| Page | Worker CPU µs | Worker wall µs | Dispatch to paint µs | Spacing ms, min–max |
| --- | ---: | ---: | ---: | ---: |
| Applications baseline | 1,490.6 | 1,529.2 | 4,358.3 | 1,995–2,004 |
| Applications step 2 | 1,527.3 | 1,779.5 | 4,323.2 | 1,998–2,003 |
| CPU Total baseline | 264.6 | 581.9 | 1,671.1 | 1,999–2,001 |
| CPU Total step 2 | 281.0 | 556.8 | 1,477.9 | 1,999–2,002 |
| Memory, both DIMMs available | 309.1 | 311.4 | 674.6 | 1,999–2,001 |
| Memory, hwmon masked | 322.1 | 325.1 | 697.6 | 1,999–2,001 |

For the live Memory profile, the 17 regular non-DIMM ticks took
306.5 µs CPU / 309.1 µs wall at the median. The three regular ticks
with DIMM transfers took 577.5 µs CPU / 2,490.4 µs wall. The first
Memory seed with both transfers, udev and discovery took 607.8 µs
CPU / 2,545.4 µs wall, versus 395.5 / 398.9 µs with hwmon masked.
No regular Memory calls were skipped and the allocation counter
observed zero allocations in the worker on all 40 regular Memory
calls across the two profiles.

A repeat using identical fixture inputs reduced host I/O variation.
The Applications worker was 125.2 → 124.1 µs CPU and 128.4 → 125.7 µs
wall. The CPU worker was 30.6 → 34.0 µs CPU and 31.9 → 35.6 µs wall.
The latter includes the newly required short meminfo read and the
history result. Applications keeps one meminfo read per sample.

A native mixed-cadence probe selected the CPU's 0.5 s preference
through Settings, then switched to Memory. CPU capture spacing was
474–501 ms across 20 points. Memory seeded at 2 s and its five
regular captures were 2,000–2,100 ms apart. The seeds produced no
history points.

### Startup and page switching

First paint from process launch was 38.125 → 37.897 ms in twelve
alternating pairs. Six native shortcut cycles measured key delivery to
the first paint on the destination page. The Memory switch timing
masked hwmon to keep repeated cold trials from polling real SPD hubs.
The live Memory collector seed above includes real transfers.

| Transition | Baseline ms | Step 2 ms |
| --- | ---: | ---: |
| Applications to CPU, cold | 5.532 | 5.527 |
| Applications to CPU, warm | 0.686 | 0.709 |
| CPU to Applications | 1.324 | 1.296 |
| Applications to Memory, cold | | 2.213 |
| Applications to Memory, warm | | 0.400 |
| Memory to Applications | | 2.000 |
| Memory to CPU, cold | | 5.100 |
| Memory to CPU, warm | | 0.692 |
| CPU to Memory, warm | | 0.419 |
| CPU submenu to Memory | | 0.846 |

The Settings and Update Interval popups closed on Ctrl+3 from the
CPU submenu. Offscreen tests also cover the folded, floating and
docked rail modes and ignored late CPU interval activations.

### Graph, resize and rail

Native resize used five runs of 120 delivered resize steps per case.
Both builds opened at 631 px with the rail folded and unfolded at
the same 710 px threshold in Breeze. Times are median GUI µs per
step, including event delivery and paint.

| Native horizontal resize | Baseline | Step 2 |
| --- | ---: | ---: |
| Applications, folded | 1,247.6 | 1,245.1 |
| Applications, expanded | 1,375.7 | 1,364.0 |
| Crossing the auto-fold threshold | 1,290.2 | 1,245.9 |
| Dense CPU Total, folded | 760.9 | 731.7 |
| Dense CPU Total, expanded | 821.3 | 794.4 |
| Dense Per core, folded | 596.7 | 574.4 |
| Dense Per core, expanded | 651.3 | 643.2 |

Dense CPU Total sample sync through paint was 181.7 → 181.4 µs on
Wayland, with 142.7 → 142.2 µs in the graph paint. Per core was
74.7 → 73.6 µs through paint and 41.9 → 41.3 µs in the viewport.
Both produced 101 paints from 101 updates. Offscreen counterparts
and vertical/diagonal drags are in the raw logs.

| Memory graph on Wayland | Sync µs | Sync through first paint µs | Widget paint µs | Hover dispatch µs | Folded horizontal resize µs | Expanded horizontal resize µs |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 60 points at 2 s | 2.4 | 31.7 | 12.9 | 1.0 | 515.1 | 570.8 |
| 241 points at nominal 0.5 s | 2.6 | 38.1 | 17.5 | 2.2 | 498.5 | 565.0 |

The dense preview adds 1 ms of nominal cadence jitter to fill the
241-slot ring. Memory itself uses a 2 s timer in this step. The
offscreen Memory graph paint was 15.6 µs for 60 points and 20.4 µs
for 241 points. Both Wayland cases delivered 101 paints for 101
updates.

### DIMM cancellation

The instrumented build was tested under Wayland with two fixture
DIMMs. A pread wrapper blocked the first fixture transfer for
180 ms and emitted a timestamp before the delay. A real nested
Wayland shortcut switched pages or closed the window during that
transfer. The Memory-to-Applications selection took 0.223 ms.
The replacement seed began after the first transfer returned.
Closing during the transfer waited 113.858 ms in the destructor
from a transfer of 180.068 ms. The endpoint was less than 0.1 ms
after the read returned. Neither test started the second transfer.
The simulated hardware delay isolates cancellation timing from SMBus
jitter. The ordinary live DIMM costs are listed above.

### Screenshots and reproduction

Full fixture histories and both rail states are in
`build/memory-step2/screenshots/{light,dark,current}-{1,1.5}/memory-{folded,expanded}.png`.
These are window captures from virtual KWin. Theme and scaling were
applied inside the isolated sessions. The icon fallback test also
verifies the 16 px lookup order with synthetic theme entries.
The user's desktop review is pending.

```bash
cd ~/Files/Archive/projects/platinum-task-manager/platinum-tm
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS="-Wall -Wextra" -DPTM_BENCHMARKS=ON
cmake --build build/release
bash build/memory-step2/idle-pairs.sh
bash build/memory-step2/profile-pairs.sh
PTM_NO_DIMM=1 PTM_INTERVAL_CORE=4 PTM_PROFILE_MIXED=1 PTM_PROFILE_PAGE=cpu PTM_INTERVAL_TAG=mixed \
    bash build/memory-step2/native.sh profile light 1
PTM_INTERVAL_CORE=4 PTM_INTERVAL_PAIRS=12 bash build/memory-step2/native.sh startup light 1
PTM_NO_DIMM=1 PTM_INTERVAL_CORE=4 PTM_INTERVAL_PAIRS=6 bash build/memory-step2/native.sh switches light 1
for state in hidden minimized; do
    PTM_INTERVAL_TAG="$state" PTM_IDLE_VISIBILITY="$state" PTM_NO_DIMM=1 PTM_INTERVAL_CORE=6 \
        PTM_INTERVAL_IDLE_SECONDS=35 PTM_INTERVAL_IDLE_PAGE=memory PTM_INTERVAL_IDLE_ORDER=candidate \
        bash build/memory-step2/native.sh idle light 1
done
for variant in baseline candidate; do
    cases='folded-horizontal expanded-horizontal crossing cpu-dense'
    if [[ $variant == candidate ]]; then cases="$cases memory memory-dense"; fi
    PTM_INTERVAL_CORE=2 PTM_VARIANT="$variant" PTM_INTERVAL_TAG="$variant" PTM_RESIZE_CASES="$cases" \
        bash build/memory-step2/native.sh resize light 1
done
for action in switch close; do
    PTM_NO_DIMM=1 PTM_INTERVAL_CORE=2 PTM_DIMM_ACTION="$action" PTM_INTERVAL_TAG="last-$action" \
        bash build/memory-step2/native.sh dimm light 1
done
for theme in light dark current; do
    for scale in 1 1.5; do
        bash build/memory-step2/native.sh screenshots "$theme" "$scale"
    done
done
for build_dir in release asan; do
    bwrap --die-with-parent --unshare-net --unshare-pid --bind / / --dev-bind /dev /dev --proc /proc -- \
        env ASAN_OPTIONS=detect_leaks=1 ctest --test-dir "build/$build_dir" --output-on-failure
done
PTM_NO_DIMM=1 PTM_INTERVAL_TAG=final-memory-launch bash build/memory-step2/native.sh asan light 1
```

## 2026-12-05, Codex (GPT-6) — Memory step 2 audit fixes #117–#119

The baseline is the saved **pre-fix Memory step 2 working tree** on
`3fde337` in `build/memory-audit-117-119/baseline-src`. Both sides
used Release `-Wall -Wextra`, Qt 6.12.1 and the Core Ultra 7 270K
Plus in powersave. Native runs used virtual KWin 6.8.3 with Breeze
Light at 100% and pinned the benchmark to P-core 2. One-minute load
was 0.92 at both ends. Fixtures used the same inputs on both builds.
Native sessions used private PID, D-Bus and Wayland sessions. The
measurement and test runs used isolated network namespaces.

### Native graph paint and resize

Each resize pair used 120 steps, five runs per launch and three
alternating launch pairs. Times are medians in GUI µs. The graph
paint rows use 101 delivered paints for 101 updates in each launch.

| Operation | Pre-fix µs | Fixed µs |
| --- | ---: | ---: |
| Memory graph paint, 60 points | 12.9 | 10.5 |
| Memory sync through first paint, 60 points | 31.7 | 29.3 |
| Memory graph paint, 241 points | 17.5 | 15.2 |
| Memory sync through first paint, 241 points | 38.6 | 37.9 |
| Memory horizontal resize, 60 points, folded | 491.3 | 476.5 |
| Memory horizontal resize, 60 points, expanded | 558.9 | 540.3 |
| Memory horizontal resize, 241 points, folded | 501.5 | 497.4 |
| Memory horizontal resize, 241 points, expanded | 565.8 | 563.3 |
| Applications horizontal resize, folded | 1,239.4 | 1,254.6 |
| Applications horizontal resize, expanded | 1,378.9 | 1,366.1 |
| Applications crossing the auto-fold threshold | 1,277.3 | 1,279.5 |

Removing the graph rectangle saves about 2.3–2.4 µs per graph
paint. Applications resize varied in both directions across rail
states. Folded runs spanned 1,237.6–1,253.0 µs before and
1,237.5–1,257.0 µs after. Vertical and diagonal resize runs are
in the raw logs.

### Selected rail paint and sample delivery

These fixed-input pairs used offscreen Qt Widgets with KDE's
platform theme and Breeze on P-core 6. One-minute load went from
1.03 to 0.92. Each rail median used 1,200 selected-row repaints per
launch, with four alternating pairs. Timing covers the list viewport
paint. Normal mode uses the same icon renderer and the engine maps the
mode before forwarding the request. The differences were at most
0.06 µs per row.

| Selected row | Folded pre-fix → fixed, µs | Expanded pre-fix → fixed, µs |
| --- | ---: | ---: |
| Applications | 6.18 → 6.20 | 14.87 → 14.93 |
| CPU | 6.14 → 6.15 | 11.51 → 11.47 |
| Memory | 6.12 → 6.17 | 12.67 → 12.71 |

The median warm Memory → Applications seed took 590.8 → 592.2 µs
of GUI CPU and 1,735.2 → 1,736.0 µs elapsed over four alternating
pairs of 120 switches. The elapsed timing includes scheduling and
polling for completion. In the fixture's forced regular ticks, all
120 dispatches per page and launch delivered a paint. Median dispatch
to first Qt paint was 245.3 → 230.3 µs on Applications, 101.1 →
99.9 µs on CPU, and 90.9 → 104.0 µs on Memory. Memory's per-launch
medians ranged 75.6–115.2 µs before and 72.3–137.4 µs after.
The direction varied between pairs. Native Memory graph sync and
paint got faster in the isolated measurement above.

### Idle at the default 2 s cadence

The offscreen Breeze/KDE fixture pairs ran concurrently by page on
P-cores 1, 3 and 5, with both variants in each pair on the same core.
Each used a 5 s warm-up and a measured 150 s idle window. One-minute
load went from 1.03 to 0.28. CPU is percent of one core. PSS and RSS
were taken at the end of the window.

| Page | Process CPU pre-fix → fixed | GUI CPU pre-fix → fixed | RSS KiB pre-fix → fixed | PSS KiB pre-fix → fixed | Anonymous PSS KiB pre-fix → fixed |
| --- | ---: | ---: | ---: | ---: | ---: |
| Applications | 0.03177% → 0.03212% | 0.00899% → 0.00918% | 84,268 → 84,200 | 18,805 → 18,753 | 14,372 → 14,372 |
| CPU Total | 0.02020% → 0.01969% | 0.01627% → 0.01587% | 84,388 → 84,208 | 18,944 → 18,856 | 14,316 → 14,316 |
| Memory | 0.02639% → 0.02588% | 0.02131% → 0.02074% | 84,272 → 84,392 | 18,810 → 18,838 | 14,404 → 14,408 |

Process CPU moved by at most 0.00051 percentage points and anonymous
PSS by at most 4 KiB in these pairs. The seed changes only the
interval baseline at an existing dispatch, the rail uses the same
paint schedule and the graph draws one fewer primitive.

### Screenshots and reproduction

The capture directory is `build/memory-audit-117-119/screenshots/`.
Each theme and scale directory contains `apps-folded.png`,
`apps-expanded.png`, `memory-folded.png`, and `memory-expanded.png`.

| Theme | 100% directory | 150% directory |
| --- | --- | --- |
| Breeze Light | `light-1/` | `light-1.5/` |
| Breeze Dark | `dark-1/` | `dark-1.5/` |
| Current | `current-1/` | `current-1.5/` |

The captures use the actual window and repository fixture data. Pixel
checks confirmed the Memory graph's clean top edge and three quarter
lines in all twelve Memory captures. Both selected icons used the text
color in all 24 captures. Breeze Light and current showed
`#232629` on `#C2E0F5`. Breeze Dark showed `#FCFCFC` on `#1B4155`.
The user's regular desktop review is pending.

```bash
cd ~/Files/Archive/projects/platinum-task-manager/platinum-tm
work=build/memory-audit-117-119
isolate=(bwrap --die-with-parent --unshare-net --unshare-pid --bind / / --dev-bind /dev /dev --proc /proc --)
"${isolate[@]}" cmake --build "$work/baseline" --target about-window-test ptm-resize-bench
"${isolate[@]}" "$work/baseline/about-window-test" -platform offscreen memoryHistoryAcrossPageSwitch selectedRailIcons
"${isolate[@]}" build/release/about-window-test -platform offscreen \
    memoryHistoryAcrossPageSwitch selectedRailIcons memoryCadenceAndStops memoryHistoryGapBoundaries memoryIconFallback
"${isolate[@]}" ctest --test-dir build/release --output-on-failure
"${isolate[@]}" env ASAN_OPTIONS=detect_leaks=1 ctest --test-dir build/asan --output-on-failure
"${isolate[@]}" python3 "$work/build-probe.py"
for mode in short idle; do
    bwrap --die-with-parent --unshare-net --unshare-pid --bind / / --dev-bind /dev /dev --proc /proc \
        --unsetenv DBUS_SESSION_BUS_ADDRESS --unsetenv DISPLAY --unsetenv WAYLAND_DISPLAY \
        -- bash "$work/offscreen-kde.sh" "$mode"
done
bash "$work/native.sh" resize light 1
for theme in light dark current; do
    for scale in 1 1.5; do
        bash "$work/native.sh" screenshots "$theme" "$scale"
    done
done
PTM_NO_DIMM=1 bash "$work/native.sh" asan light 1
```

The baseline test command exits 5. Its four history rows and
selected-icon comparison fail as expected. The candidate targeted
run passed all ten rows including suite setup and teardown. Both
full test suites passed 7/7. The logs are in
`build/memory-audit-117-119/`.

## 2026-12-05, Codex (GPT-6) — Memory page step 3 against `3d97b0f`

Both builds used Release `-Wall -Wextra` with Qt 6.12.1 and virtual
KWin 6.8.3. The host was the Core Ultra 7 270K Plus in powersave.
The paired runs used Breeze Light at 100%, private PID, Wayland and
D-Bus sessions, and isolated network namespaces. The baseline came
from `git archive 3d97b0f`.

### Idle at the default 2 s cadence

The 180 s live pairs ran after a 5 s warm-up on P-cores 1
(Applications), 4 (CPU Total), 7 (Memory with DIMMs), and 6 (Memory
with hwmon masked). The two variants for each page ran at the same
time on the same core. CPU is percent of one core. Worker CPU uses
the Qt pool threads' scheduler runtime. RSS and PSS were taken at
the end. One-minute load was 0.94 → 0.51 for the live group and
0.85 → 0.24 for the masked pair.

| Page | Process CPU baseline → step 3 | GUI CPU baseline → step 3 | Worker CPU baseline → step 3 | RSS KiB baseline → step 3 | PSS KiB baseline → step 3 | Anonymous PSS KiB baseline → step 3 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Applications | 0.10622% → 0.10687% | 0.04265% → 0.04304% | 0.05875% → 0.05896% | 88,736 → 88,808 | 17,792 → 17,774 | 13,592 → 13,584 |
| CPU Total | 0.07288% → 0.07407% | 0.05201% → 0.05227% | 0.01544% → 0.01632% | 89,400 → 89,388 | 17,672 → 17,696 | 13,588 → 13,560 |
| Memory with DIMMs | 0.04245% → 0.05935% | 0.02332% → 0.04104% | 0.01256% → 0.01229% | 89,168 → 89,440 | 17,673 → 17,708 | 13,544 → 13,544 |
| Memory with hwmon masked | 0.05066% → 0.06941% | 0.02820% → 0.04812% | 0.01429% → 0.01306% | 89,364 → 89,784 | 21,492 → 21,586 | 13,576 → 13,580 |

Memory met the CPU Total idle target. Its increase is on the GUI
thread as live values cause the additional detail paint and layout
work. An earlier live pair at a different load gave 0.03638% →
0.04479% for Memory and 0.04745% → 0.04829% for CPU Total. Applications
and CPU instantiate no Memory details and use the same sampling paths.
Their small differences include host workload and shared-library
variation. Absolute PSS differs between the two idle groups because
file-backed pages were shared with different sessions. Within the
matched Memory pairs, anonymous PSS moved by 0–4 KiB. The linked
executable gained 65,976 bytes of text and 1,744 bytes of initialized
data.

### GUI time per tick and bar paint

The fixture alternated complete snapshots for changing ticks and reused
one snapshot for steady ticks. Both cases advanced the graph. The
changing case moved five readings, including enough RAM to move a
composition boundary. Each side ran 151 events per launch across three
alternating pairs on P-core 2. A separate test counted zero detail
paints and layout requests after an unchanged tick.

| Operation | Baseline µs | Step 3 µs |
| --- | ---: | ---: |
| Steady tick, synchronous widget apply CPU | 1.36 | 1.40 |
| Steady tick, GUI CPU through paint | 36.86 | 31.50 |
| Steady tick, wall time from apply through graph paint | 35.32 | 29.21 |
| Changing tick, synchronous widget apply CPU | 1.29 | 5.21 |
| Changing tick, GUI CPU through paint | 34.36 | 91.88 |
| Changing tick, wall time from apply through graph paint | 33.13 | 56.50 |
| Composition bar paint alone | | 1.72 |
| Font and relayout through paint | 85.25 | 666.66 |
| Locale and repaint | 18.29 | 154.93 |
| Language and repaint with a doubled kernel caption | 61.78 | 454.53 |

The bar paint timed 1,000 repaints per launch. Font, locale and
language each ran 121 changes per launch. The new labels account for
the display and layout cost on changed ticks and for the one-time
cost of formatting a newly selected locale or language. Graph-only
paint was 10.6 → 9.2 µs at 60 points and 15.3 → 13.6 µs at 241
points. The details use some of the graph's former vertical space.

### Cold and warm switches

Ten alternating pairs on P-core 4. These timings run from delivery
of the native Wayland shortcut to first Qt paint on the destination.
The switch runs masked hwmon to remove repeated DIMM reads from the
timed sequence. The load average at the start and end was 1.05 → 1.20.

| Switch | Baseline ms | Step 3 ms |
| --- | ---: | ---: |
| Applications → Memory, first open | 1.535 | 2.505 |
| Applications → Memory, warm | 0.605 | 0.463 |
| Memory → Applications, first return | 1.565 | 0.947 |
| CPU → Memory, first open | 2.011 | 2.067 |
| CPU → Memory, warm | 0.355 | 0.433 |
| Memory → CPU, first CPU open | 4.540 | 3.983 |
| Memory → CPU, warm | 0.655 | 0.437 |
| CPU submenu → Memory, warm | 0.645 | 0.578 |

Applications → Memory first-show latency also rose from 0.748 to
1.502 ms. The first open constructs, lays out and paints the new widgets.

### Native resize

Median GUI CPU in µs per step, using 120 steps, five iterations per
launch and three alternating pairs on P-core 2. The folded opening
width and expanded threshold stayed at 631 and 710 logical px in both
builds. One-minute load was 1.05 → 0.76.

| Operation | Baseline µs | Step 3 µs |
| --- | ---: | ---: |
| 60 points, folded horizontal | 481.6 | 647.1 |
| 60 points, expanded horizontal | 542.0 | 714.6 |
| 241 points, folded horizontal | 484.0 | 648.3 |
| 241 points, expanded horizontal | 555.7 | 716.5 |
| 60 points, folded vertical | 481.1 | 610.6 |
| 60 points, expanded vertical | 580.7 | 717.7 |
| 60 points, folded diagonal | 550.1 | 713.6 |
| 60 points, expanded diagonal | 621.8 | 796.6 |

The native Memory page now lays out and renders the details and the
bar during a resize. At 120 horizontal steps per second the 60-point
case adds 1.99 percentage points of one core folded and 2.07 expanded.
This cost and the first-open cost await the user's acceptance (#120).

### Screenshots and commands

The 16 captures are in `build/memory-step3/screenshots/`. Each of
`light-1/`, `light-1.5/`, `dark-1/`, `dark-1.5/`, `current-1/`,
and `current-1.5/` contains `memory-folded.png` and
`memory-expanded.png` with real data. Folded captures used the window's
minimum width. `light-1/` also contains `memory-minimal.png`,
`tip-composition.png`, `tip-slots.png`, and `tip-in-use.png`.
The minimum-width and pseudo-translation tests also ran offscreen
at DPR 1.5.

```bash
cd ~/Files/Archive/projects/platinum-task-manager/platinum-tm
work=build/memory-step3
mkdir -p "$work/baseline-src"
git archive 3d97b0f | tar -x -C "$work/baseline-src"
isolate=(bwrap --die-with-parent --unshare-net --unshare-pid --bind / / --dev-bind /dev /dev --proc /proc --)
"${isolate[@]}" cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release '-DCMAKE_CXX_FLAGS=-Wall -Wextra' -DPTM_BENCHMARKS=ON
"${isolate[@]}" cmake --build build/release
"${isolate[@]}" cmake -S "$work/baseline-src" -B "$work/baseline" -G Ninja -DCMAKE_BUILD_TYPE=Release '-DCMAKE_CXX_FLAGS=-Wall -Wextra' -DPTM_BENCHMARKS=ON
"${isolate[@]}" cmake --build "$work/baseline" --target platinum-task-manager ptm-resize-bench
"${isolate[@]}" python3 "$work/build-page.py"
"${isolate[@]}" bash -c 'c++ -std=c++20 -Wall -Wextra -O3 -fPIC -shared -I. build/memory-step3/native.cpp -o build/memory-step3/native-probe.so $(pkg-config --cflags --libs Qt6Widgets Qt6Test Qt6DBus Qt6Concurrent) -ldl'
PTM_INTERVAL_TAG=final bash "$work/native.sh" resize light 1
PTM_INTERVAL_TAG=final PTM_NO_DIMM=1 bash "$work/native.sh" switches light 1
for spec in 'apps 1' 'cpu 4' 'memory 7'; do
    read -r page core <<< "$spec"
    for variant in baseline candidate; do
        PTM_INTERVAL_IDLE_PAGE="$page" PTM_INTERVAL_CORE="$core" PTM_VARIANT="$variant" \
            PTM_INTERVAL_TAG="final-$page-$variant" bash "$work/native.sh" idle light 1 &
    done
done
for variant in baseline candidate; do
    PTM_NO_DIMM=1 PTM_INTERVAL_IDLE_PAGE=memory PTM_INTERVAL_CORE=6 PTM_VARIANT="$variant" \
        PTM_INTERVAL_TAG="final-memory-no-dimm-$variant" bash "$work/native.sh" idle light 1 &
done
wait
for theme in light dark current; do
    for scale in 1 1.5; do
        bash "$work/native.sh" screenshots "$theme" "$scale"
    done
done
PTM_CAPTURE_EXTRAS=1 bash "$work/native.sh" screenshots light 1
"${isolate[@]}" ctest --test-dir build/release --output-on-failure
"${isolate[@]}" cmake -S . -B build/asan -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    '-DCMAKE_CXX_FLAGS=-fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra' -DPTM_BENCHMARKS=OFF
"${isolate[@]}" cmake --build build/asan
"${isolate[@]}" env ASAN_OPTIONS=detect_leaks=1 ctest --test-dir build/asan --output-on-failure
PTM_NO_DIMM=1 bash "$work/native.sh" asan light 1
"${isolate[@]}" env QT_SCALE_FACTOR=1.5 build/release/memory-page-test -platform offscreen compositionPixels cachedLanguagesAndLocale
python3 "$work/summarize.py"
```

## 2026-12-05, Gemini (Gemini 4 Neon) — Memory page step 4 against `9e1ea2b`

Both builds used Release `-Wall -Wextra` with Qt 6.12.1 and virtual
KWin 6.8.3 on Linux 7.3.7-2-cachyos, Core Ultra 7 270K Plus (powersave).
The baseline came from `git archive 9e1ea2b` built under
`build/memory-step4/baseline`. Native runs used Breeze Light at 100%
inside `bwrap` (`--unshare-net --unshare-pid --tmpfs /sys/fs/cgroup`),
private D-Bus and Wayland sessions, and ABI-matched `LD_PRELOAD` probes
(`probe-baseline.so` and `probe-candidate.so`). After `#121–#124`
(2026-12-06), the linked executable gained 328 bytes of text
(`1,202,544 → 1,202,872`), 0 bytes of data (`21,784`) and 0 bytes of
bss (`424`).

### Default 2 s idle (180 s paired)

Each 180 s live pair ran concurrently after a 5 s warm-up on P-cores 1
(Applications), 4 (CPU Total), 7 (Memory with DIMMs) and 6 (Memory with
hwmon masked). Settings stayed unopened. Host one-minute load was
`0.54 → 0.42`. CPU is percent of one core; context switches are
voluntary plus nonvoluntary switches from `/proc/self/task/*/status`;
RSS/PSS were taken at the end of the 180 s window. Source logs:
`build/memory-step4/idle/light-1-grpA-*/`.

| Page | Process CPU `9e1ea2b` → step 4 | GUI CPU `9e1ea2b` → step 4 | Worker CPU `9e1ea2b` → step 4 | Context switches/s (GUI / worker) | Ticks (DIMM, late, breaks) | Spacing med [min–max] ms | RSS KiB `9e1ea2b` → step 4 | PSS KiB `9e1ea2b` → step 4 | Anon PSS KiB `9e1ea2b` → step 4 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Applications (2 s) | 0.10371% → 0.10660% | 0.04047% → 0.04151% | 0.05713% → 0.05862% | 9.56 → 9.50 (3.79 / 0.75) | 90 → 90 (0, 0, 0) | 2000.0 [1998–2033] → 2000.0 [1991–2002] | 94,928 → 94,528 | 18,721 → 18,673 | 13,556 → 13,548 |
| CPU Total (2 s) | 0.06407% → 0.06444% | 0.04513% → 0.04513% | 0.01411% → 0.01452% | 12.46 → 12.35 (4.34 / 2.10) | 90 → 90 (0, 0, 0) | 2000.0 [1994–2002] → 2000.0 [1996–2002] | 95,176 → 95,148 | 18,611 → 18,584 | 13,580 → 13,624 |
| Memory (2 s, DIMMs) | 0.05084% → 0.05103% | 0.02965% → 0.02990% | 0.01380% → 0.01423% | 9.72 → 9.94 (3.92 / 0.87) | 90 → 90 (15, 0, 0) | 2000.0 [1998–2001] → 2000.0 [1953–2002] | 95,496 → 95,512 | 18,726 → 18,734 | 13,580 → 13,592 |
| Memory (2 s, no DIMM) | 0.04106% → 0.04113% | 0.02537% → 0.02571% | 0.01047% → 0.01030% | 10.92 → 10.86 (4.19 / 1.04) | 90 → 90 (0, 0, 0) | 2000.0 [1993–2001] → 2000.0 [1993–2002] | 95,448 → 95,640 | 18,777 → 18,774 | 13,612 → 13,592 |

Applications, CPU Total and Memory at 2 s are unchanged within run
noise. Memory at 2 s with DIMMs (`0.05103%`) stays 0.0134 percentage
points below CPU Total at 2 s (`0.06444%`).

### CPU Total intervals (60 s paired)

Concurrent `9e1ea2b` vs step 4 pairs on P-cores 1 (0.5 s), 4 (1 s),
6 (5 s) and 7 (Paused). Running rows ran after a 5 s warm-up (host load
`0.83 → 0.28`, `build/memory-step4/idle/light-1-grpB-cpu-*/`); the
Paused row ran after a 35 s settle so `QThreadPool`'s worker thread had
already exited at both endpoints (host load `0.44 → 0.53`,
`build/memory-step4/idle/light-1-settled-cpu-paused-*/`, `#124`).
Non-default intervals were selected through the native Settings → Update
Interval submenu.

| CPU Total interval | Process CPU `9e1ea2b` → step 4 | GUI CPU `9e1ea2b` → step 4 | Worker CPU `9e1ea2b` → step 4 | Context switches `9e1ea2b` → step 4 | Ticks (late, breaks) | Spacing med [min–max] ms | RSS KiB `9e1ea2b` → step 4 | PSS KiB `9e1ea2b` → step 4 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 0.5 s | 0.30506% → 0.30734% | 0.20896% → 0.21166% | 0.06699% → 0.06448% | 50.17 → 50.14/s | 119 → 119 (0, 0) | 500.0 [499–501] → 500.0 [499–501] | 96,064 → 95,856 | 18,871 → 18,864 |
| 1 s | 0.19244% → 0.19405% | 0.12997% → 0.13433% | 0.04453% → 0.04228% | 25.65 → 26.58/s | 60 → 60 (0, 0) | 1000.0 [999–1002] → 1000.0 [998–1002] | 95,820 → 95,704 | 18,808 → 18,796 |
| 5 s | 0.03181% → 0.03126% | 0.02175% → 0.02254% | 0.00658% → 0.00518% | 4.24 → 4.61/s | 11 → 11 (0, 0) | 5000.0 [4955–5004] → 5001.0 [4909–5005] | 96,704 → 95,828 | 19,688 → 18,812 |
| Paused (settled) | 0.00044% → 0.00034% | 0.00044% → 0.00034% | 0.00000% → 0.00000% | 4 (4 GUI, 0 wrk) → 4 (4 GUI, 0 wrk) | 0 → 0 (0, 0) | — | 95,724 → 96,848 | 20,350 → 20,663 |

### CPU Per core intervals (60 s paired, #123)

Matched-core 60 s concurrent `9e1ea2b` vs step 4 Per core replays from
Codex's step 4 audit (`AUDIT.md`, 2026-12-06; source logs under
`build/memory-step4-audit/idle/light-1-percore-*/`). The 0.5 s pair was
repeated once; the sign reversed between runs (`+0.00782` points /
`+64.6 µs/tick` on the initial run vs `−0.00109` points / `−11.8 µs/tick`
on repeat), confirming no reproducible Per core regression.

| Per core interval | P-core | Process CPU `9e1ea2b` → step 4 | GUI CPU `9e1ea2b` → step 4 | Worker CPU `9e1ea2b` → step 4 | Context switches `9e1ea2b` → step 4 | Ticks (late, breaks) | Spacing med [min–max] ms | Worker µs/tick `9e1ea2b` → step 4 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 0.5 s (initial) | 7 | 0.26814% → 0.27596% | 0.17002% → 0.16595% | 0.07883% → 0.09174% | 67.71 → 67.87/s | 119 → 119 (0, 0) | 500.0 [492–502] → 500.0 [493–501] | 395.0 → 459.6 |
| 0.5 s (repeat) | 7 | 0.30041% → 0.29932% | 0.18941% → 0.19064% | 0.09059% → 0.08818% | 62.35 → 61.46/s | 119 → 119 (0, 0) | 500.0 [498–502] → 500.0 [498–501] | 455.9 → 444.1 |
| 1 s | 4 | 0.15436% → 0.14885% | 0.10189% → 0.09969% | 0.04207% → 0.03927% | 30.28 → 30.04/s | 60 → 59 (0, 0) | 1000.0 [997–1001] → 1000.0 [993–1001] | 420.7 → 398.9 |
| 2 s | 6 | 0.07523% → 0.07652% | 0.05000% → 0.05193% | 0.02038% → 0.01986% | 12.32 → 11.36/s | 30 → 30 (0, 0) | 2000.0 [1991–2001] → 2000.0 [1998–2001] | 409.2 → 398.0 |
| 5 s | 1 | 0.03138% → 0.03039% | 0.01916% → 0.01985% | 0.01010% → 0.00848% | 6.41 → 6.45/s | 11 → 12 (0, 0) | 5000.0 [4996–5001] → 5000.0 [4999–5005] | 550.3 → 424.4 |
| Paused (settled) | 2 | 0.00041% → 0.00067% | 0.00041% → 0.00067% | 0.00000% → 0.00000% | 4 (4 GUI, 0 wrk) → 4 (4 GUI, 0 wrk) | 0 → 0 (0, 0) | — | 0.0 → 0.0 |

CPU behaviour and cost at every interval (Total and Per core) are
unchanged.

### Memory intervals, Paused and hidden (#124)

Regenerated directly from the raw logs: running candidate rows from
`build/memory-step4/idle/light-1-grpC-mem-*/` (host load `0.22 → 0.01`,
5 s warm-up), the 2 s row from
`build/memory-step4/idle/light-1-grpA-memory-candidate/candidate-memory-default.log`
(host load `0.54 → 0.42`), and settled Paused and paired hidden rows
from `build/memory-step4/idle/light-1-settled-mem-*/` (60 s after a
35 s settle so `QThreadPool`'s worker thread had exited at both
endpoints). Host load was `0.44 → 0.53` for Paused and
`0.57 → 0.53` for the hidden pair. Context switches are voluntary plus
nonvoluntary switches from `/proc/self/task/*/status`.

| Memory mode | Duration | Process CPU | GUI CPU | Worker CPU | Context switches (GUI / worker) | Ticks (DIMM, late, breaks) | Spacing med [min–max] ms | DIMM-tick spacing med [max] ms | Worker µs/tick | RSS KiB | PSS KiB | Anon PSS KiB |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 0.5 s (DIMMs, P-core 1) | 180 s | 0.24674% | 0.13631% | 0.07400% | 35.88/s (14.10 / 2.35) | 360 (17, 0, 0) | 500.0 [494–502] | 500.0 [501] | 370.5 | 96,264 | 23,101 | 13,656 |
| 0.5 s (no DIMM, P-core 4) | 180 s | 0.27786% | 0.15399% | 0.08272% | 36.52/s (14.26 / 2.20) | 360 (0, 0, 0) | 500.0 [497–501] | — | 414.2 | 96,028 | 22,989 | 13,636 |
| 1 s (DIMMs, P-core 6) | 60 s | 0.11823% | 0.06797% | 0.03201% | 18.35/s (7.21 / 1.18) | 60 (5, 0, 0) | 1000.0 [995–1002] | 1000.0 [1001] | 321.3 | 96,280 | 19,191 | 13,656 |
| 2 s (DIMMs, P-core 7) | 180 s | 0.05103% | 0.02990% | 0.01423% | 9.94/s (3.92 / 0.87) | 90 (15, 0, 0) | 2000.0 [1953–2002] | 2000.0 [2001] | 285.0 | 95,512 | 18,734 | 13,592 |
| 5 s (DIMMs, P-core 7) | 60 s | 0.03397% | 0.02102% | 0.00816% | 4.20/s (1.61 / 0.38) | 12 (4, 0, 0) | 5000.0 [4996–5071] | 5000.0 [5071] | 410.0 | 97,332 | 20,326 | 13,652 |
| Paused (settled, P-core 2) | 60 s | 0.00040% | 0.00040% | 0.00000% | 4 (4 GUI / 0 wrk) | 0 (0, 0, 0) | — | — | 0.0 | 96,136 | 20,256 | 13,612 |
| Hidden (`9e1ea2b` → step 4, settled, P-core 0) | 60 s | 0.00053% → 0.00048% | 0.00053% → 0.00048% | 0.00000% → 0.00000% | 4 (4 GUI / 0 wrk) → 4 (4 GUI / 0 wrk) | 0 → 0 (0, 0, 0) | — | — | 0.0 | 95,436 → 95,356 | 20,616 → 20,374 | 13,568 → 13,560 |

At 0.5 s over 180 s, Memory ran 360 regular ticks and 17 DIMM reads
(at most once every 10 s), with 0 late ticks and 0 breaks; DIMM ticks
kept 500.0 ms median spacing (max 501 ms). Memory at 0.5 s (`0.24674%`)
and 1 s (`0.11823%`) also stayed below CPU Total at the same intervals
(`0.30734%` and `0.19405%`). In settled Paused and Hidden, worker CPU
is `0.00000%`, worker context switches are `0`, regular ticks and DIMM
transfers are `0`, and GUI context switches are `4` in 60 s (probe
timer and housekeeping). Note that the 0.5 s DIMM and no-DIMM rows ran
on different P-cores (1 vs 4) and are not a matched DIMM-cost pair.

### Worker CPU, wall and allocations per tick (#123)

First, a **direct `AboutWindow::collect()` measurement** at 0.5 s.
The offscreen harness calls the collector synchronously on its main
thread with real system data. It keeps the previous `MemoryPageSnapshot`
alive for each call. Each build ran two alternating repetitions of 45
calls spaced 500 ms apart on P-core 2 (host load `1.13 → 0.59`).
Both builds use `Page::Memory` and `cadence = 500 ms` to measure
`/proc/stat` capture, full `MemoryPageCollector::sample()` and
`finishCapturedUsage()`. The raw log is
`build/memory-step4/worker-bench.log`.

| Direct collector call at 0.5 s | `9e1ea2b` CPU µs (rep 1 / rep 2) | Step 4 CPU µs (rep 1 / rep 2) | `9e1ea2b` wall µs (rep 1 / rep 2) | Step 4 wall µs (rep 1 / rep 2) | Allocations (`9e1ea2b` / step 4) |
| --- | ---: | ---: | ---: | ---: | ---: |
| Ordinary tick, no due DIMM (`n=43` per rep) | 179.4 / 178.6 | 166.2 / 201.6 | 181.1 / 180.3 | 167.7 / 203.5 | 2, 0 / **0, 0** |
| Tick with due DIMM read (`n=2` per rep) | 352.3 / 260.6 | 314.6 / 383.0 | 2,162.6 / 2,009.3 | 2,146.3 / 2,335.9 | **0, 0** / **0, 0** |

The paired direction reversed between repetitions on both ordinary and
DIMM ticks (`179.4 → 166.2` then `178.6 → 201.6 µs` CPU;
`2,162.6 → 2,146.3` then `2,009.3 → 2,335.9 µs` DIMM wall).
The zero allocation counts in these step 4 runs cover stable DIMM
readings. Changing readings while a snapshot was retained could
detach the sensor list. See [#125](#2026-12-06-codex-gpt-6--memory-snapshot-storage-125)
for the changing-value replay and fix.

Second, the standalone `ptm-memory-sample-bench` runs (two alternating
repetitions on P-core 2, `full / 25 500` and `short / 501 0`, host load
`0.20 → 0.14`, raw log `build/memory-step4/sample-bench.log`):

| Benchmark | Sample class | `9e1ea2b` CPU µs (rep 1 / rep 2) | Step 4 CPU µs (rep 1 / rep 2) | `9e1ea2b` wall µs (rep 1 / rep 2) | Step 4 wall µs (rep 1 / rep 2) | Steady allocations |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| `full / 25 500` | First sample | 582.4 / 591.1 | 548.7 / 554.6 | 2,725.1 / 2,629.4 | 2,442.6 / 2,403.2 | 1,570 (cold discovery) |
| `full / 25 500` | Steady ordinary (`n=23`) | 69.7 / 72.7 | 76.1 / 77.8 | 73.1 / 74.4 | 78.1 / 79.5 | **0** |
| `full / 25 500` | Steady with DIMM (`n=1`) | 141.6 / 262.6 | 309.7 / 261.5 | 2,037.8 / 2,106.6 | 2,087.1 / 2,058.7 | **0** |
| `short / 501 0` | Steady (`n=500`) | 1.635 / 1.934 | 1.646 / 1.641 | 1.744 / 2.062 | 1.758 / 1.753 | **0** |

`memdata.cpp` was not modified in step 4; descriptor counts stayed
`73 → 80 → 73` (`full`) and `73 → 75 → 73` (`short`) with 0 steady
allocations in both builds.

### Generalized Settings submenu on native Wayland (#99, #106)

Twelve alternating pairs (`9e1ea2b` vs step 4) on P-core 4 with Breeze
Light, 100% scale and the folded rail (host load `0.59 → 0.55`, raw
logs `build/memory-step4/menu-timing/light-1/`). Each launch opened
Settings once cold and five times warm (`n=12` cold, `n=60` warm). Paint
is key-to-first-Qt-paint median in ms; GUI is key-to-Show GUI thread
CPU median in ms.

| Page and event | `9e1ea2b` paint ms [min–max] | Step 4 paint ms [min–max] | `9e1ea2b` → step 4 GUI-show ms |
| --- | ---: | ---: | ---: |
| Applications, first root | 3.107 [2.021–3.647] | 3.127 [2.179–4.048] | 1.812 → 1.888 |
| Applications, warm root | 1.633 [0.439–2.564] | 1.628 [0.451–2.710] | 0.120 → 0.121 |
| CPU, first root | 3.152 [2.095–4.638] | 2.867 [1.833–3.674] | 2.039 → 1.976 |
| CPU, warm root | 1.455 [0.388–2.701] | 1.350 [0.690–2.356] | 0.125 → 0.125 |
| CPU, first submenu | 0.838 [0.556–1.158] | 0.756 [0.241–1.101] | 0.362 → 0.367 |
| CPU, warm submenu | 0.663 [0.172–1.482] | 0.628 [0.169–1.079] | 0.285 → 0.256 |
| Memory, first root | 2.893 [1.732–3.619] | 2.918 [1.080–3.612] | 1.874 → 1.843 |
| Memory, warm root | 1.469 [0.379–2.443] | 1.431 [0.378–2.172] | 0.127 → 0.128 |
| Memory, first submenu | — | 0.875 [0.778–1.173] | — → 0.416 |
| Memory, warm submenu | — | 0.661 [0.172–1.320] | — → 0.269 |

First-use popup memory delta (`after-first-menu` minus `before-menu`,
median KiB across the 12 launches):

| Page | `9e1ea2b` dRSS / dPss_Anon / dRssShmem | Step 4 dRSS / dPss_Anon / dRssShmem |
| --- | ---: | ---: |
| Applications (root only) | +546 / +32 / +136 | +548 / +36 / +136 |
| CPU (root + submenu) | +692 / +36 / +456 | +696 / +36 / +456 |
| Memory | +356 / +32 / +136 (root only) | +696 / +38 / +456 (root + submenu) |

Opening the submenu on Memory matches CPU's timing (`0.875` vs
`0.756 ms` cold; `0.661` vs `0.628 ms` warm) and incurs the exact same
`+456 KiB` `RssShmem` (`+320 KiB` over root-only) already accepted in
`#106`, shared between CPU and Memory by the single `SettingsMenu`
instance. Applications and CPU popup costs are unchanged.

### Screenshots and commands

Thirteen native Wayland captures are in
`build/memory-step4/screenshots/`:
- `{light,dark,current}-{1,1.5}/memory-menu-{folded,expanded}.png` (12
  captures of Settings + Update Interval submenu open on Memory)
- `light-1/memory-paused.png` (Memory page Paused with frozen live data)

Native smoke tests passed at 100% and 150% (F10, submenu open, `Ctrl+2`
from open submenu, `Ctrl+3`, selecting `0.5 seconds` and verifying a
500 ms point, selecting `Paused` and verifying the timer stops).

```bash
cd ~/Files/Archive/projects/platinum-task-manager/platinum-tm
work=build/memory-step4
mkdir -p "$work/baseline-src"
git archive 9e1ea2b | tar -x -C "$work/baseline-src"
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release '-DCMAKE_CXX_FLAGS=-Wall -Wextra' -DPTM_BENCHMARKS=ON
cmake --build build/release
cmake -S "$work/baseline-src" -B "$work/baseline" -G Ninja -DCMAKE_BUILD_TYPE=Release '-DCMAKE_CXX_FLAGS=-Wall -Wextra' -DPTM_BENCHMARKS=ON
cmake --build "$work/baseline" --target platinum-task-manager ptm-resize-bench ptm-memory-sample-bench ptm-cpu-sample-bench about-window-test
c++ -std=c++20 -Wall -Wextra -O3 -fPIC -shared -DPTM_PROBE_BASELINE -I"$work/baseline-src" "$work/probe.cpp" -o "$work/probe-baseline.so" $(pkg-config --cflags --libs Qt6Widgets Qt6Test Qt6DBus Qt6Concurrent) -ldl
c++ -std=c++20 -Wall -Wextra -O3 -fPIC -shared -I. "$work/probe.cpp" -o "$work/probe-candidate.so" $(pkg-config --cflags --libs Qt6Widgets Qt6Test Qt6DBus Qt6Concurrent) -ldl
# Direct 0.5 s collector benchmark (paired against 9e1ea2b, #123)
tux_b=$(find "$work/baseline/CMakeFiles/ptm-resize-bench.dir" -name 'qrc_tux*.o' | head -n 1)
tux_c=$(find build/release/CMakeFiles/ptm-resize-bench.dir -name 'qrc_tux*.o' | head -n 1)
c++ -std=c++20 -Wall -Wextra -O3 -I"$work/baseline-src" "$work/worker-bench.cpp" \
    "$work/baseline/CMakeFiles/ptm-resize-bench.dir"/{aboutwindow,cpupage,mempage,appcontrol}.cpp.o \
    "$work/baseline/CMakeFiles/ptm-resize-bench.dir/ptm-resize-bench_autogen/mocs_compilation.cpp.o" \
    "$tux_b" "$work/baseline/libabout-system-data.a" \
    $(pkg-config --cflags --libs Qt6Widgets Qt6Concurrent Qt6Core libudev) \
    -lKF6IconThemes -lKF6ConfigCore -lKF6CoreAddons -o "$work/worker-bench-baseline"
c++ -std=c++20 -Wall -Wextra -O3 -I. "$work/worker-bench.cpp" \
    build/release/CMakeFiles/ptm-resize-bench.dir/{aboutwindow,cpupage,mempage,appcontrol}.cpp.o \
    build/release/CMakeFiles/ptm-resize-bench.dir/ptm-resize-bench_autogen/mocs_compilation.cpp.o \
    "$tux_c" build/release/libabout-system-data.a \
    $(pkg-config --cflags --libs Qt6Widgets Qt6Concurrent Qt6Core libudev) \
    -lKF6IconThemes -lKF6ConfigCore -lKF6CoreAddons -o "$work/worker-bench-candidate"
for rep in 1 2; do
    order=$([ "$rep" -eq 1 ] && echo "baseline candidate" || echo "candidate baseline")
    for v in $order; do
        taskset -c 2 "$work/worker-bench-$v" 45 500 -platform offscreen
    done
done
# Standalone Memory collector benchmark
for rep in 1 2; do
    for v in baseline candidate; do
        bin=$([ "$v" = baseline ] && echo "$work/baseline/ptm-memory-sample-bench" || echo build/release/ptm-memory-sample-bench)
        taskset -c 2 "$bin" full / 25 500
        taskset -c 2 "$bin" short / 501 0
    done
done
PTM_MENU_PAIRS=12 bash "$work/native.sh" menu-timing light 1
bash "$work/native.sh" smoke light 1
bash "$work/native.sh" smoke light 1.5
# Group A (180 s paired default 2 s)
for spec in 'apps 1' 'cpu 4' 'memory 7'; do
    read -r page core <<< "$spec"
    for variant in baseline candidate; do
        PTM_INTERVAL_IDLE=180 PTM_INTERVAL_IDLE_PAGE="$page" PTM_INTERVAL_RATE=default \
            PTM_INTERVAL_CORE="$core" PTM_VARIANT="$variant" PTM_INTERVAL_TAG="grpA-$page-$variant" \
            bash "$work/native.sh" idle light 1 &
    done
done
for variant in baseline candidate; do
    PTM_NO_DIMM=1 PTM_INTERVAL_IDLE=180 PTM_INTERVAL_IDLE_PAGE=memory PTM_INTERVAL_RATE=default \
        PTM_INTERVAL_CORE=6 PTM_VARIANT="$variant" PTM_INTERVAL_TAG="grpA-memory-nodimm-$variant" \
        bash "$work/native.sh" idle light 1 &
done
wait
# Group B (60 s paired CPU Total intervals)
for spec in '500 1' '1000 4' '5000 6'; do
    read -r rate core <<< "$spec"
    for variant in baseline candidate; do
        PTM_INTERVAL_IDLE=60 PTM_INTERVAL_IDLE_PAGE=cpu PTM_INTERVAL_RATE="$rate" \
            PTM_INTERVAL_CORE="$core" PTM_VARIANT="$variant" PTM_INTERVAL_TAG="grpB-cpu-$rate-$variant" \
            bash "$work/native.sh" idle light 1 &
    done
done
wait
# Group C (running Memory intervals)
PTM_INTERVAL_IDLE=180 PTM_INTERVAL_IDLE_PAGE=memory PTM_INTERVAL_RATE=500 PTM_INTERVAL_CORE=1 PTM_VARIANT=candidate PTM_INTERVAL_TAG=grpC-mem-500-dimm bash "$work/native.sh" idle light 1 &
PTM_NO_DIMM=1 PTM_INTERVAL_IDLE=180 PTM_INTERVAL_IDLE_PAGE=memory PTM_INTERVAL_RATE=500 PTM_INTERVAL_CORE=4 PTM_VARIANT=candidate PTM_INTERVAL_TAG=grpC-mem-500-nodimm bash "$work/native.sh" idle light 1 &
PTM_INTERVAL_IDLE=60 PTM_INTERVAL_IDLE_PAGE=memory PTM_INTERVAL_RATE=1000 PTM_INTERVAL_CORE=6 PTM_VARIANT=candidate PTM_INTERVAL_TAG=grpC-mem-1000-dimm bash "$work/native.sh" idle light 1 &
PTM_INTERVAL_IDLE=60 PTM_INTERVAL_IDLE_PAGE=memory PTM_INTERVAL_RATE=5000 PTM_INTERVAL_CORE=7 PTM_VARIANT=candidate PTM_INTERVAL_TAG=grpC-mem-5000-dimm bash "$work/native.sh" idle light 1 &
wait
# Settled 60 s Paused and Hidden runs (35 s settle after stop, #124)
for variant in baseline candidate; do
    PTM_IDLE_WARMUP_MS=35000 PTM_INTERVAL_IDLE=60 PTM_INTERVAL_IDLE_PAGE=cpu PTM_INTERVAL_RATE=paused \
        PTM_INTERVAL_CORE=7 PTM_VARIANT="$variant" PTM_INTERVAL_TAG="settled-cpu-paused-$variant" \
        bash "$work/native.sh" idle light 1 &
done
PTM_IDLE_WARMUP_MS=35000 PTM_INTERVAL_IDLE=60 PTM_INTERVAL_IDLE_PAGE=memory PTM_INTERVAL_RATE=paused \
    PTM_INTERVAL_CORE=2 PTM_VARIANT=candidate PTM_INTERVAL_TAG=settled-mem-paused \
    bash "$work/native.sh" idle light 1 &
for variant in baseline candidate; do
    PTM_IDLE_WARMUP_MS=35000 PTM_IDLE_VISIBILITY=hidden PTM_INTERVAL_IDLE=60 PTM_INTERVAL_IDLE_PAGE=memory \
        PTM_INTERVAL_RATE=default PTM_INTERVAL_CORE=0 PTM_VARIANT="$variant" PTM_INTERVAL_TAG="settled-mem-hidden-$variant" \
        bash "$work/native.sh" idle light 1 &
done
wait
# Screenshots (13 captures)
for theme in light dark current; do
    for scale in 1 1.5; do
        if [ "$theme" = light ] && [ "$scale" = 1 ]; then
            PTM_CAPTURE_PAUSED=1 bash "$work/native.sh" screenshots "$theme" "$scale"
        else
            bash "$work/native.sh" screenshots "$theme" "$scale"
        fi
    done
done
# Verification suites and ASan Wayland launch
desktop-file-validate build/release/io.github.orlfman.PlatinumTaskManager.desktop
isolate=(bwrap --die-with-parent --unshare-net --unshare-pid --bind / / --dev-bind /dev /dev --proc /proc --)
"${isolate[@]}" ctest --test-dir build/release --output-on-failure
cmake -S . -B build/asan -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo '-DCMAKE_CXX_FLAGS=-fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra' -DPTM_BENCHMARKS=OFF
cmake --build build/asan
"${isolate[@]}" env ASAN_OPTIONS=detect_leaks=1 ctest --test-dir build/asan --output-on-failure
PTM_NO_DIMM=1 PTM_INTERVAL_TAG=clean bash "$work/native.sh" asan light 1
```

## 2026-12-06, Codex (GPT-6) — Memory snapshot storage (#125)

The pre-fix baseline is the uncommitted Memory step 4 working tree on
`bdf9a65` with Gemini's #121–#124 fixes, saved in
`build/memory-audit-125/pre.diff` before #125. Both Release builds use
`-Wall -Wextra` and the same benchmark source. Runs used Qt 6.12.1 on
the Core Ultra 7 270K Plus in powersave, pinned to P-core 2. Host
one-minute load was 3.47 at both endpoints while builds and idle
tests ran on the machine.

### Retained snapshots with changing values

Seven paired repetitions alternate which build runs first. Each
invocation has one cold call and 30,000 steady calls with the previous
snapshot retained. The full path changes swap Used and zram `mm_stat`
on every call. It changes the synthetic DIMM temperature every third
call using the injected ten-second clock. The short path changes swap
Used on every call and exercises the same `readApplications()` used by
the Applications page. Fixture writes run outside the timing window.
The DIMM numbers measure collector work with injected readings, so
they exclude physical SMBus latency. Times are the median of the
seven run medians. Brackets give the range of run medians.

| Collector and input | CPU µs/call pre-fix → #125 | Wall µs/call pre-fix → #125 | Allocations/call pre-fix → #125 |
| --- | ---: | ---: | ---: |
| Memory, swap and zram change (20,000/rep) | 0.687 [0.684–0.700] → 0.676 [0.672–0.685] | 0.796 [0.791–0.809] → 0.783 [0.779–0.793] | 2 → 0 |
| Memory, swap, zram and DIMM change (10,000/rep) | 0.721 [0.718–0.733] → 0.698 [0.694–0.708] | 0.830 [0.825–0.842] → 0.805 [0.801–0.817] | 3 → 0 |
| Applications short, swap changes (30,000/rep) | 0.449 [0.445–0.455] → 0.447 [0.446–0.454] | 0.560 [0.554–0.566] → 0.560 [0.555–0.564] | 1 → 0 |

Value copies increase `sizeof(MemoryPageSnapshot)` from 912 to
4,048 bytes and `sizeof(MemorySnapshot)` from 104 to 680 bytes on
this build. `QVarLengthArray` keeps 32 DIMM sensors, eight zram
devices and eight swap entries inline. Copies beyond those limits
allocate independent backing storage and retain every entry. A
scratch overflow run with 33 DIMM sensors, nine zram devices and nine
swap entries kept all 501 snapshots. With unchanged readings its
full path went from 1.470 to 3.378 µs CPU and 1.577 to 3.504 µs wall
at the median (0 → 3 allocations per copied snapshot). The short
path went from 0.351 to 0.450 µs CPU and 0.456 to 0.556 µs wall
(0 → 1 allocation per snapshot). These costs are from copying the
oversized arrays. The collector reuses its own overflow storage.
The fixture and probe are under `build/memory-audit-125/` and the
raw results are in `paired-collectors.log` and `spill.log`.

### Default 2 s idle

Concurrent 180 s pairs in private virtual KWin with Breeze Light
at 100%, with a five-second warm-up and Settings unopened. Memory ran
with live DIMMs on P-core 7 and Applications on P-core 4. One-minute
load fell from 3.77 to 0.86 as the builds settled. Each side recorded
90 points with 2,000 ms median spacing, zero late points and zero
breaks. Both Memory runs recorded 15 DIMM ticks. RSS and PSS were
read after the 180 s window.

| Page | Process CPU pre-fix → #125 | GUI CPU pre-fix → #125 | Worker CPU pre-fix → #125 | RSS KiB pre-fix → #125 | PSS KiB pre-fix → #125 | Anon PSS KiB pre-fix → #125 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Memory | 0.07254% → 0.07037% | 0.04741% → 0.04591% | 0.01711% → 0.01641% | 89,724 → 89,548 | 19,462 → 19,381 | 13,544 → 13,604 |
| Applications | 0.12595% → 0.12902% | 0.04780% → 0.04928% | 0.07239% → 0.07425% | 88,876 → 88,768 | 19,417 → 19,361 | 13,604 → 13,556 |

The initial Applications difference of +0.00307 percentage points
reversed to −0.00085 points in a 120 s repeat on the same core
(0.08549% → 0.08464%). The repeat load was 0.96 → 0.58. Worker
time was 934 → 915 µs/tick in the repeat. Its 60 points per build
had the same 2,000 ms median and 1,972–2,004 ms range. The short
collector benchmark had the same wall median before and after,
and the idle difference varied with the run.

Raw logs are under `build/memory-audit-125/idle/light-1-post125-*/`
and `light-1-repeat-apps-*/` in the same directory.

### Reproduction

The pre-fix source under `pre-src` is `git archive bdf9a65` with
`pre.diff` applied. Both sides build the same fixture driver.

```bash
cd ~/Files/Archive/projects/platinum-task-manager/platinum-tm
work="$PWD/build/memory-audit-125"
cp tools/memory-sample-bench.cpp "$work/pre-src/tools/"
cmake -S "$work/pre-src" -B "$work/pre-release" -G Ninja -DCMAKE_BUILD_TYPE=Release '-DCMAKE_CXX_FLAGS=-Wall -Wextra' -DPTM_BENCHMARKS=ON
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release '-DCMAKE_CXX_FLAGS=-Wall -Wextra' -DPTM_BENCHMARKS=ON
cmake --build "$work/pre-release" --target ptm-memory-sample-bench
cmake --build build/release --target ptm-memory-sample-bench
mkdir -p "$work/fixtures"
isolate=(bwrap --die-with-parent --unshare-net --unshare-pid --bind / / --dev-bind /dev /dev --proc /proc --)
for rep in {1..7}; do
    order=(pre fixed)
    if (( rep % 2 == 0 )); then order=(fixed pre); fi
    for mode in full-changing short-changing; do
        for variant in "${order[@]}"; do
            bin=build/release/ptm-memory-sample-bench
            [[ "$variant" != pre ]] || bin="$work/pre-release/ptm-memory-sample-bench"
            "${isolate[@]}" taskset -c 2 "$bin" "$mode" "$work/fixtures" 30001
        done
    done
done
for variant in pre fixed; do
    src="$PWD"
    bin="$PWD/build/release"
    if [[ "$variant" == pre ]]; then src="$work/pre-src"; bin="$work/pre-release"; fi
    c++ -std=c++20 -O3 -Wall -Wextra -I"$src" "$work/spill-probe.cpp" "$bin/libabout-system-data.a" \
        $(pkg-config --cflags --libs Qt6Core libudev) -lKF6ConfigCore -lKF6CoreAddons -o "$work/spill-probe-$variant"
    "${isolate[@]}" taskset -c 2 "$work/spill-probe-$variant" "$work/overflow-fixture"
done
```

The default-rate replay uses the step 4 KWin driver with a scratch
output directory and the saved pre-fix binary. Rebuild the probes
against their matching headers because the snapshot layout changed.

```bash
cd ~/Files/Archive/projects/platinum-task-manager/platinum-tm
work="$PWD/build/memory-audit-125"
cmake --build "$work/pre-release" --target platinum-task-manager
cmake --build build/release --target platinum-task-manager
cp build/memory-step4/{native.sh,native.py,probe.cpp} "$work/"
sed -i 's@work="\$PWD/build/memory-step4"@work="$PWD/build/memory-audit-125"@' "$work/native.sh"
sed -i 's@work / "baseline/platinum-task-manager"@work / "pre-release/platinum-task-manager"@' "$work/native.py"
for variant in baseline candidate; do
    flags=(-I.)
    [[ "$variant" != baseline ]] || flags=(-DPTM_PROBE_BASELINE -I"$work/pre-src")
    c++ -std=c++20 -Wall -Wextra -O3 -fPIC -shared "${flags[@]}" "$work/probe.cpp" \
        -o "$work/probe-$variant.so" $(pkg-config --cflags --libs Qt6Widgets Qt6Test Qt6DBus Qt6Concurrent) -ldl
done
for spec in 'memory 7' 'apps 4'; do
    read -r page core <<< "$spec"
    for variant in baseline candidate; do
        PTM_INTERVAL_IDLE=180 PTM_INTERVAL_IDLE_PAGE="$page" PTM_INTERVAL_RATE=default PTM_INTERVAL_CORE="$core" \
            PTM_VARIANT="$variant" PTM_INTERVAL_TAG="post125-$page-$variant" bash "$work/native.sh" idle light 1 &
    done
done
wait
for variant in candidate baseline; do
    PTM_INTERVAL_IDLE=120 PTM_INTERVAL_IDLE_PAGE=apps PTM_INTERVAL_RATE=default PTM_INTERVAL_CORE=4 \
        PTM_VARIANT="$variant" PTM_INTERVAL_TAG="repeat-apps-$variant" bash "$work/native.sh" idle light 1 &
done
wait
```

## 2026-12-06, Codex (GPT-6) — Settings submenu dismissal (#126)

### Close dispatch CPU

Paired against `0c4c9c3` with Release `-Wall -Wextra`, Qt 6.12.1,
Fusion offscreen and P-core 2. Eight alternating launches per build
measured 52 events of each kind per launch. The first of each kind was
discarded, leaving 408 warm events per row per build. The harness
times GUI thread CPU across delivery of the popup window's
`QEvent::Close`, as in #92. The outside cases deliver a spontaneous
Close to the root or child. The hover case moves onto Take Screenshot
and times the child close from Qt's sloppy-menu timer. The harness
uses a 40 ms timer and excludes the wait from the timed region.
One-minute load was 1.28 → 1.14.

| Close event on floating Memory rail | GUI CPU µs median pre-fix → #126 | Range µs pre-fix → #126 |
| --- | ---: | ---: |
| Outside, root alone | 24.311 → 24.439 | 22.964–38.307 → 22.954–43.503 |
| Outside, submenu open | 32.034 → 32.141 | 30.257–36.933 → 30.566–35.154 |
| Hover back, submenu close | 158.468 → 52.439 | 56.351–660.627 → 17.671–206.966 |

The hover path saves the root teardown and floating-rail reparent.
It kept both visible for all 408 warm events. The outside paths still
dismissed both the popup family and overlay for all events. Their
sub-microsecond median differences changed sign across repetitions.
The guard scopes the existing flag to the current event and posts
no deferred work. Raw data is in `build/menu-audit-126/bench-*.log`.

### Native KWin replay

In private virtual KWin with Breeze Light at 100%, the replay exercised
CPU and Memory on the collapsed, expanded and floating rail, with
`WAYLAND_DEBUG=client`. The baseline hover case sends a spontaneous
child Close without `popup_done`. The fix leaves the root, hovered
item and floating rail in place. Moving off both popups without a
click keeps the root open. In the tested Breeze style the child can
remain visible there. The offscreen timer case also keeps the root
open when Qt chooses to close that child.

A click on the blank desktop sends `xdg_popup.popup_done` to both
the child and root, child first. A click inside the main window away
from the popup delivers a client pointer press and no protocol
`popup_done`, with Qt dispatching the child Close first. The fix keeps
the child-only fallback, so the existing #92 tests still cover that
delivery independently of the compositor. F10, the Settings row,
Left, Escape and focus return, interval and Share activation, route
shortcuts and stale interval actions passed on both pages and all
three rail states. Native logs are in
`build/menu-audit-126/dismiss126/light-1-{baseline,verified}/`.

### Commands

The benchmark source and the test-input driver are under
`build/menu-audit-126/`. The driver runs the apps inside a network and
PID namespace with a private D-Bus session, temporary XDG config and
its own KWin socket.

```bash
cd ~/Files/Archive/projects/platinum-task-manager/platinum-tm
work=build/menu-audit-126
mkdir -p "$work/baseline-src"
git archive 0c4c9c3 | tar -x -C "$work/baseline-src"
cmake -S "$work/baseline-src" -B "$work/baseline" -G Ninja -DCMAKE_BUILD_TYPE=Release '-DCMAKE_CXX_FLAGS=-Wall -Wextra'
cmake --build "$work/baseline" --target platinum-task-manager
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release '-DCMAKE_CXX_FLAGS=-Wall -Wextra'
cmake --build build/release --target platinum-task-manager
bash "$work/bench.sh"
for variant in baseline candidate; do
    c++ -std=c++20 -Wall -Wextra -O3 -fPIC -shared -I. "$work/probe.cpp" \
        -o "$work/probe-$variant.so" $(pkg-config --cflags --libs Qt6Widgets Qt6Test Qt6DBus Qt6Concurrent) -ldl
done
PTM_VARIANT=baseline PTM_RAILS=floating PTM_PAGES='cpu memory' \
    PTM_SCENARIOS='hover leave outside-child outside-root outside-app' PTM_INTERVAL_TAG=baseline \
    bash "$work/native.sh" dismiss126 light 1
PTM_VERIFY=1 PTM_SCENARIOS='hover leave outside-child outside-root outside-app keys' PTM_INTERVAL_TAG=verified \
    bash "$work/native.sh" dismiss126 light 1
PTM_NO_DIMM=1 PTM_INTERVAL_TAG=plain bash "$work/native.sh" asan light 1
```

## 2026-12-07, Codex (GPT-6) — Applications attribution and login apps

Paired Release measurements compare `1ab9b11` with the step 1 working
tree on `05b2f4e`. The runs used the same CachyOS desktop, CPU 2
(P-core), private D-Bus sessions, temporary configuration and cache,
offscreen Breeze, and scale 1. Both pairs reversed order. The test
processes used the live desktop entries and cgroups read-only. The
logged load is the host's one-minute load average. The GUI worker probe
measures CPU and wall time inside `AboutWindow::collect()` and the wall
interval from dispatch through delivery to the Applications model.
The idle script measures the stock Release executables. CPU percentages
are fractions of one logical CPU.

### Fixture worker and launcher index

Both orders used 500 samples per case at load 1.13–1.20. Figures are
the range of the two run medians in microseconds. The raw log has the
paired p95s.

| Fixture case | Baseline CPU | Step 1 CPU | Baseline wall | Step 1 wall |
| --- | ---: | ---: | ---: | ---: |
| Cold matched multi-app unit | 158.72–160.21 | 891.81–893.04 | 158.74–160.18 | 893.96–895.27 |
| Steady matched multi-app unit | 51.26–51.56 | 55.67–56.07 | 51.14–51.43 | 55.54–55.93 |
| Desktop file added or removed, including launcher rebuild | 217.15–218.21 | 222.68–223.65 | 217.21–218.30 | 222.78–223.95 |
| Same indexed fixture with no desktop change | 86.31–86.41 | 67.18–67.76 | 86.18–86.31 | 67.05–67.64 |

The cold matched unit adds 0.732–0.734 ms CPU. The baseline resolves
the unit label and reads one entry. Step 1 indexes all 82 entries on
first use and reads the executable set to identify the second app.
Subsequent ticks add 4.4–4.5 µs CPU for the mixed unit's cached identity
and parentage checks. The paired rebuild ticks add 5.4–5.6 µs CPU,
including attribution and watch maintenance. The unchanged indexed
case saves 18.6–19.2 µs CPU by skipping the per-entry metadata scan.
Keeping directory watches across rebuilds removed the watch teardown
seen in a preliminary run. Its rebuild median wall time was
0.79–0.82 ms, compared with 0.22 ms in the final run. The measured
increases await the user's acceptance.

### Live Applications worker and delivery

Each run timed 12 regular ticks at the default 2 s interval. Means
include cached and exact PSS work. Delivery ends after the model update
in the offscreen window. The probe records the startup sample separately.

| Order and build | Load | Worker CPU mean (ms) | Worker wall mean (ms) | Dispatch to model mean (ms) |
| --- | ---: | ---: | ---: | ---: |
| 1 baseline | 1.20 → 0.79 | 47.156 | 47.306 | 47.503 |
| 1 step 1 | 1.22 → 1.06 | 47.634 | 47.748 | 47.924 |
| 2 step 1 | 0.90 → 0.85 | 49.395 | 49.519 | 49.781 |
| 2 baseline | 1.06 → 0.91 | 51.060 | 51.227 | 51.443 |

Mean worker CPU changed by +0.478 ms in the first pair and −1.665 ms
in the reverse pair. Individual live ticks ranged from 2.237 to
96.904 ms CPU as the worker reused PSS or walked page tables.

### Applications idle

Each run used `tools/idle-cpu.sh` with a five-second settle and a
60-second measurement. The switch counts cover those 60 seconds.
The CPU totals sum the individually rounded user and kernel readings.

| Order and build | Load | Process CPU | GUI CPU | Worker CPU | Switches GUI / worker | RSS KiB | PSS KiB |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 baseline | 0.73 → 1.22 | 2.40% | 0.02% | 2.39% | 85 / 90 | 82,112 | 21,005 |
| 1 step 1 | 1.13 → 0.90 | 2.48% | 0.02% | 2.47% | 68 / 88 | 82,264 | 21,106 |
| 2 step 1 | 0.78 → 1.06 | 2.58% | 0.02% | 2.57% | 75 / 68 | 82,248 | 21,140 |
| 2 baseline | 0.84 → 0.31 | 2.57% | 0.02% | 2.55% | 88 / 87 | 82,168 | 21,009 |

Whole-process idle CPU was higher by 0.08 and 0.01 percentage points.
The second difference is near the 0.017-point resolution of one proc
CPU tick over 60 seconds. The larger difference occurred in worker
kernel time. The paired per-tick worker means moved in opposite
directions, and the fixture attributes only 4.4–4.5 µs per steady
mixed-unit tick to the new checks. The live runs do not isolate the
kernel-time difference from variable PSS sampling. RSS rose by 80–152
KiB and PSS by 101–131 KiB. The collector now retains PID identity
and desktop watch state, and the live measurements cover the entire app.

### Reproduction

The measurement source, private-session probe build, runner and raw logs
are in `build/app-control-step1/`. The runner links the collector probe
to each Release build, compiles a temporary Qt timing probe with the
existing Applications window, and runs the fixture and live pairs.
`measure.cpp` constructs the fixture fresh for each process. It uses
82 desktop entries and an 11-process unit with three distinct executable
paths. Rebuild runs add an unmatched unit so both builds use the
launcher index, then add or remove one desktop file before each rebuild
sample.

```bash
cd /home/pieman/Files/Archive/projects/platinum-task-manager/platinum-tm
work="$PWD/build/app-control-step1"
mkdir -p "$work/baseline-src"
git archive 1ab9b11 | tar -x -C "$work/baseline-src"
cmake -S "$work/baseline-src" -B "$work/baseline" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release '-DCMAKE_CXX_FLAGS=-Wall -Wextra'
cmake --build "$work/baseline" --target platinum-task-manager
cmake -S . -B build/release -G Ninja \
    -DCMAKE_BUILD_TYPE=Release '-DCMAKE_CXX_FLAGS=-Wall -Wextra'
cmake --build build/release
bash "$work/run-final-measurements.sh"
```

**Scheduler wakeups — not measured: sandbox.** The kernel denied
access to `sched:sched_wakeup`, and `kernel.sched_schedstats` was 0.
The idle log records voluntary plus involuntary context switches from
`/proc/<pid>/task/<tid>/status`. Those counts measure switches. To
capture scheduler wakeups when tracepoint access is available, run the
following from the same project directory after building the probes.
The filter uses only thread IDs from the instance that the command
launches.

```bash
perf stat -e sched:sched_wakeup -- true
work="$PWD/build/app-control-step1"
scratch=$(mktemp -d "$work/scheduler.XXXXXX")
for variant in baseline candidate; do
    XDG_CONFIG_HOME="$scratch/config" XDG_CACHE_HOME="$scratch/cache" \
        XDG_CURRENT_DESKTOP=KDE QT_QPA_PLATFORM=offscreen QT_STYLE_OVERRIDE=Breeze \
        QT_SCALE_FACTOR=1 dbus-run-session -- bash -c '
            PTM_PROBE_MS=76000 taskset -c 2 "$1" &
            child=$!
            sleep 6
            filter=
            for thread in /proc/"$child"/task/*; do
                tid=${thread##*/}
                filter="${filter:+$filter || }pid == $tid"
            done
            perf record -a -e sched:sched_wakeup --filter "$filter" \
                -e sched:sched_wakeup_new --filter "$filter" -o "$2" -- sleep 60
            perf script -i "$2" -F event,trace
            wait "$child"
        ' bash "$work/window-probe-$variant" "$work/wakeups-$variant.data"
done
```

## 2026-12-07, Codex (GPT-6) — Single-executable scope attribution (#135)

The baseline is the uncommitted step 1 tree on `05b2f4e` immediately
before #135. The saved baseline includes step 1's collector, index
watch and idle script. Both Release builds use `-Wall -Wextra`.
The runs alternate baseline/fix and fix/baseline on CPU 2, with
offscreen Breeze, scale 1, and private D-Bus sessions and config for
the GUI runs.

### Fixtures and index

Ranges cover two run medians in microseconds, each with 500 samples at
one-minute load 1.02–1.17. The same 82 desktop entries were used in
every case. The homogeneous and singleton scopes contain another app's
executable. The mixed scope is the same 11-PID fixture used for step 1.

| Fixture | Baseline CPU | #135 CPU | Baseline wall | #135 wall |
| --- | ---: | ---: | ---: | ---: |
| Mixed, cold | 890.59–894.19 | 890.57–890.58 | 892.93–896.20 | 892.69–892.76 |
| Mixed, steady | 55.84–55.91 | 53.30–53.67 | 55.69–55.78 | 53.17–53.54 |
| Homogeneous, cold | 840.35–844.50 | 846.05–849.59 | 842.66–846.84 | 848.29–852.18 |
| Homogeneous, steady | 23.14–23.28 | 23.47–23.51 | 23.01–23.16 | 23.33–23.38 |
| Singleton, cold | 205.78–209.80 | 834.95–842.91 | 206.26–209.25 | 837.26–845.38 |
| Singleton, steady | 15.57–15.58 | 15.46–15.53 | 15.43–15.45 | 15.33–15.41 |
| Mixed, desktop file added or removed | 221.95–224.92 | 220.11–220.42 | 222.31–225.08 | 220.11–220.57 |
| Same indexed fixture, no desktop change | 66.59–68.11 | 64.57–64.67 | 66.46–68.01 | 64.46–64.53 |

The singleton adds about 0.63 ms CPU on first use. It now builds the
index of all 82 entries to establish that the observed executable
has one owner. The baseline only resolved that unit's named entry.
A cold homogeneous tick adds 5.1–5.7 µs CPU with an index that both
versions already built. That case now checks launcher ownership and
namespaces for the three foreign matches. Its steady tick adds
0.19–0.37 µs CPU for attribution from cached identities. The mixed
steady tick saves 2.2–2.5 µs CPU by dropping the separate pass to
discover distinct executables. The steady singleton remains around
15.5 µs. The required extra work is concentrated in cold attribution.
The former separate discovery pass was avoidable.

The syscall-counted fixtures read no executable or namespace links on
unchanged ticks. One new PID matching its own app used one executable
link read. The inotify shortcut still returns before the full desktop
scan. In separate `strace` runs, the candidate made 80 stat calls
against the 80 example desktop files both with one steady singleton
tick and with 20. Each run started with a cold collector and an index
build.

### Live Applications worker and delivery

Each run timed 12 regular ticks at the default 2 s interval. Mean
per-tick times include cached PSS updates and fresh page walks.
Delivery ends after the offscreen Applications model update.

| Order and build | Load | Worker CPU (ms) | Worker wall (ms) | Dispatch to model (ms) |
| --- | ---: | ---: | ---: | ---: |
| 1 baseline | 1.17 → 0.93 | 49.375 | 49.511 | 49.706 |
| 1 #135 | 0.36 → 0.31 | 49.902 | 50.047 | 50.266 |
| 2 #135 | 0.35 → 0.31 | 49.363 | 49.496 | 49.706 |
| 2 baseline | 0.37 → 0.32 | 56.757 | 56.918 | 57.201 |

### Applications idle

Each run used `tools/idle-cpu.sh` with a five-second settle and a
60-second window. CPU percentages are for one logical CPU, and the
switch counts cover the full window. Totals sum the script's separately
rounded user and kernel values.

| Order and build | Load | Process CPU | GUI CPU | Worker CPU | Switches GUI / worker | RSS KiB | PSS KiB |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 baseline | 0.85 → 0.36 | 2.53% | 0.02% | 2.52% | 60 / 42 | 91,232 | 30,248 |
| 1 #135 | 0.29 → 0.35 | 2.54% | 0.03% | 2.50% | 60 / 429 | 91,392 | 30,310 |
| 2 #135 | 0.28 → 0.37 | 2.50% | 0.02% | 2.50% | 62 / 47 | 91,420 | 30,257 |
| 2 baseline | 0.29 → 0.58 | 2.85% | 0.02% | 2.85% | 72 / 51 | 91,528 | 30,323 |

The first live pair began at different host loads. The reverse pair
started at 0.28–0.29 for idle and 0.35–0.37 for worker timing. Idle
process CPU, RSS and PSS changed direction across the two pairs. The
fixture isolates the added cold index and ownership work from the
much larger live PSS page walks.

The 429 worker switches in the first candidate run were isolated.
The reverse pair measured 51 → 47. A third 60-second pair used a
scratch copy of the idle helper that also reports the worker switch
breakdown and CPU 2 utilization.

| Repeat build | Load | Process / GUI / worker CPU | Switches GUI / worker | Worker voluntary / involuntary | RSS KiB | PSS KiB |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Baseline | 0.53 → 0.41 | 2.53% / 0.02% / 2.51% | 82 / 58 | 36 / 22 | 91,520 | 30,343 |
| #135 | 0.38 → 0.40 | 2.48% / 0.02% / 2.43% | 63 / 54 | 31 / 23 | 91,284 | 30,225 |

CPU 2 was busy for 4.73% and 4.28% of the repeat windows,
respectively. Total worker switches stayed near the baseline in both
repeats. The detailed repeat shows similar voluntary and involuntary
counts. The cold fixture costs await the user's acceptance.

### Reproduction

The pre-fix working tree, its diff from `05b2f4e`, the probes, and
the raw runs are in `build/app-control-135/`. The runner compiles
the Release probes for both variants, samples the fixtures and live
inventory, and runs the worker and idle pairs.

```bash
cd /home/pieman/Files/Archive/projects/platinum-task-manager/platinum-tm
work="$PWD/build/app-control-135"
cmake -S "$work/baseline-src" -B "$work/baseline" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release '-DCMAKE_CXX_FLAGS=-Wall -Wextra'
cmake --build "$work/baseline" --target platinum-task-manager
cmake -S . -B build/release -G Ninja \
    -DCMAKE_BUILD_TYPE=Release '-DCMAKE_CXX_FLAGS=-Wall -Wextra'
cmake --build build/release
bash "$work/run-measurements.sh"
```

```bash
bash "$work/run-idle-repeat.sh"
for n in 1 20; do
    taskset -c 2 strace -qq -e trace=newfstatat,statx,stat \
        -o "$work/desktop-stat-$n.log" "$work/measure-candidate" steady "$n" 0 singleton
    rg -c 'applications/example-[0-9]+\.desktop' "$work/desktop-stat-$n.log"
done
```

## 2026-12-07, Codex (GPT-6) — App control step 2

Paired Release builds use `-Wall -Wextra` and `f8a7aab` as the baseline.
Runs use the same host, CPU 2, offscreen Qt, Breeze, scale 1 and private
D-Bus sessions with throwaway configuration. The checked-in application
and collector are used for idle. The interaction probe feeds one
test-owned subprocess row into the regular Applications view and drives
its context menu and Delete. The same fake Close window model holds a
matching window for the windowed comparison and stays empty for the
windowless comparison. Each confirmation is cancelled. Menu and Delete timing run in separate
loops. Each loop measures wall time and main-thread CPU through menu
visibility or confirmation visibility after five warmups. Preparation timing uses live row snapshots
and the production process source, with a sender that aborts if called.
It measures wall time and preparation-thread CPU, with an initial
untimed Applications sample to warm the existing launcher and identity
cache. The live probe only prepares targets.


### Menu and confirmation

Numbers are ranges of medians across the two orders, in µs. Each
median uses 200 observations. One-minute load was 1.10 in all sessions.

| Path | Baseline wall | Working tree wall | Baseline GUI CPU | Working tree GUI CPU |
| --- | ---: | ---: | ---: | ---: |
| Windowed right-click | 16.83–16.96 | 16.86–16.87 | 16.64–16.77 | 16.65–16.67 |
| Windowless right-click | 7.97–8.10 | 15.43–16.17 | 7.78–7.90 | 15.23–15.96 |
| Windowed Delete to confirmation | 771.7–773.7 | 763.5–771.1 | 735.7–737.5 | 734.7–742.5 |
| Windowless Delete to confirmation | disabled | 761.0–783.5 | disabled | 731.8–754.0 |

The initial menu loop interleaved the candidate's confirmation dialogs
with its menu opens. The baseline skipped those dialogs for the
windowless row. Separating the loops removed about 13 µs of the
apparent 21 µs menu gap. Enabling End Task in the baseline with a
probe-only hook moved median windowless menu wall time from 7.99 to
15.60 µs. The enabled QAction accounts for the remaining roughly 8 µs.
Paired windowed menu medians differed by at most 0.1 µs.

### Preparation

| Row | Verified | Working tree wall median | Working tree worker CPU median | Working tree wall p95 |
| --- | ---: | ---: | ---: | ---: |
| Steam service | 17 | 261–262 µs | 261 µs | 307–315 µs |
| Antigravity, scope and service | 13 | 313–314 µs | 312–314 µs | 342–345 µs |
| Split fixture, one scope and one service | 24 | 230.3 µs | 229.8 µs | 235.9 µs |
| logind session count | one graphical session | 5.50–5.63 µs | 5.38–5.52 µs | 5.60–5.74 µs |

Steam and Antigravity each use 31 calls per run. With no window anchors,
`f8a7aab` produced zero targets and returned in 0.25–0.29 µs. The
24-PID fixture uses 200 measured preparations and injected descriptors.
The logind row times 1,000 direct runtime-state reads. The baseline
made no logind query.

The first implementation reread the full collector and cost about
44 ms per preparation. The final implementation revisits only the
selected units' membership, relevant PID identities and same-unit
ancestry. In the read-only diagnostic with this scoped membership
pass disabled, Steam and Antigravity preparation took 128.5 µs and
169.6 µs wall, respectively. The membership check adds about 133 µs
and 144 µs. The remainder is pidfd acquisition and per-process checks.
The fixture watches PSS, system CPU, unit CPU, and files from an
unrelated unit with inotify and sees no opens. Preparation shares the
collector's lock and may wait for a sampling pass already in progress.
The table measures preparation with the collector available.

**Accepted by the user, 2026-12-07.** The 0.23–0.31 ms preparation
cost and roughly 8 µs enabled-item menu cost were accepted after the
remeasurement.

### Applications idle

The existing idle script samples the Applications view for 60 s
after a 5 s warmup, with the ordinary 2 s interval. CPU is user plus
kernel as a percentage of one logical CPU. Switches are per-run
voluntary plus involuntary counts. The D-Bus thread recorded zero CPU
and switches in all four runs.

| Run | Process CPU | GUI CPU | Worker CPU | GUI switches | Worker switches | RSS KiB | PSS KiB | One-minute load |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| A baseline | 1.30% | 0.05% | 1.27% | 79 | 61 | 91,556 | 31,030 | 0.81 to 0.56 |
| A working tree | 1.30% | 0.02% | 1.28% | 62 | 37 | 91,156 | 30,828 | 0.60 to 0.56 |
| B working tree | 1.25% | 0.02% | 1.25% | 69 | 45 | 91,412 | 30,922 | 0.51 to 0.71 |
| B baseline | 1.37% | 0.02% | 1.34% | 80 | 55 | 91,408 | 30,991 | 0.65 to 0.44 |

Process CPU was flat in one order and lower in the other. RSS varied
by −400 to +4 KiB and PSS by −202 to −69 KiB. The measurements show no
consistent idle increase.

An instrumented Release launch recorded 12 regular worker ticks per
variant, with six cached PSS ticks and six fresh PSS ticks. It measures
from worker entry to return and from dispatch to the GUI's application
of the sample. One-minute load started at 0.62 for both. Median times
are in ms.

| Tick | Baseline worker CPU | Working tree worker CPU | Baseline worker wall | Working tree worker wall | Baseline GUI delivery | Working tree GUI delivery |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Cached PSS | 5.005 | 4.688 | 5.033 | 4.706 | 5.284 | 4.965 |
| Fresh PSS | 45.487 | 43.854 | 45.623 | 43.973 | 45.836 | 44.162 |

### Reproduction

Probe sources, scripts and raw logs are in `build/app-control-step2/`.
The baseline source is an archive of `f8a7aab`. Build and run from the
project folder:

```bash
cd /home/pieman/Files/Archive/projects/platinum-task-manager/platinum-tm
work="$PWD/build/app-control-step2"
mkdir -p "$work/baseline-src"
git archive f8a7aab | tar -x -C "$work/baseline-src"
cmake -S "$work/baseline-src" -B "$work/baseline" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release '-DCMAKE_CXX_FLAGS=-Wall -Wextra'
cmake --build "$work/baseline" --target platinum-task-manager
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release '-DCMAKE_CXX_FLAGS=-Wall -Wextra'
cmake --build build/release
python3 "$work/build-probes.py" baseline candidate
bash "$work/run-benchmarks.sh"
bash "$work/run-cost-diagnostics.sh"
scratch=$(mktemp -d "$work/split-fixture.XXXXXX")
XDG_CONFIG_HOME="$scratch/config" XDG_CACHE_HOME="$scratch/cache" \
    QT_QPA_PLATFORM=offscreen QT_STYLE_OVERRIDE=Breeze QT_SCALE_FACTOR=1 \
    dbus-run-session -- taskset -c 2 "$work/probe-candidate" split-fixture
bash "$work/run-idle-pair.sh" narrow-a baseline candidate
bash "$work/run-idle-pair.sh" narrow-b candidate baseline
python3 "$work/build-idle-traces.py" baseline candidate
bash "$work/run-idle-traces.sh"
bash "$work/run-live.sh"
```

**Scheduler wakeups — not measured: sandbox.** Access to the kernel
tracepoint was denied. The idle table gives voluntary plus involuntary
context switches. Tracepoint preflight and a reproduction command for
counting wakeups of the test-started app's threads are below.

```bash
cd /home/pieman/Files/Archive/projects/platinum-task-manager/platinum-tm
perf stat -e sched:sched_wakeup -- true
work="$PWD/build/app-control-step2"
for variant in baseline candidate; do
    scratch=$(mktemp -d "$work/wakeups.XXXXXX")
    XDG_CONFIG_HOME="$scratch/config" XDG_CACHE_HOME="$scratch/cache" \
        QT_QPA_PLATFORM=offscreen QT_STYLE_OVERRIDE=Breeze QT_SCALE_FACTOR=1 \
        dbus-run-session -- bash -c '
            taskset -c 2 "$1" smoke-long &
            child=$!
            sleep 5
            filter=
            for thread in /proc/"$child"/task/*; do
                tid=${thread##*/}
                filter="${filter:+$filter || }pid == $tid"
            done
            perf record -a -e sched:sched_wakeup --filter "$filter" -o "$2" -- sleep 60
            perf script -i "$2" -F event,trace
            wait "$child"
        ' bash "$work/probe-$variant" "$scratch/wakeups.data"
done
```

## 2026-12-08, Codex (GPT-6) — App control step 3

Paired warning-clean Release builds use `b625e57` and the working tree.
Runs use CPU 2, Breeze at 100% scale, and private D-Bus sessions with
throwaway configuration. The interaction and idle runs use offscreen Qt
6.12.1. The production window model was also measured on the live Wayland
desktop read-only and in an isolated native KWin compositor. All Close
requests and real signals in tests targeted helpers started by the test.

### Selection, menu and Delete

Ranges of medians across two run orders in µs, except where noted. Each
median uses 200 observations after five warmups. The pair used the same
test-owned subprocess row and the same injected window model. The
one-minute load was 0.99 in all four sessions. A cold selection clears the previous
selection so the baseline must create the model again. The already-selected
menu leaves the selection in place. The confirmation is cancelled in
every Delete trial.

| Path | Baseline wall | Working tree wall | Baseline GUI CPU | Working tree GUI CPU |
| --- | ---: | ---: | ---: | ---: |
| Select, matching window | 2.302–2.327 | 1.073–1.080 | 2.182–2.197 | 0.956–0.966 |
| Select, windowless | 1.727–1.746 | 1.067–1.071 | 1.601–1.621 | 0.951–0.958 |
| Right-click unselected, matching window | 16.52–16.74 | 14.32–14.34 | 16.35–16.55 | 14.13–14.14 |
| Right-click unselected, windowless | 15.52–15.52 | 14.19–14.38 | 15.32–15.34 | 14.00–14.19 |
| Right-click already selected, matching window | 5.00–5.06 | 5.01–5.04 | 4.84–4.90 | 4.85–4.87 |
| Right-click already selected, windowless | 4.96–4.98 | 4.98–5.06 | 4.80–4.82 | 4.83–4.90 |
| Delete to confirmation, matching window | 763.33–764.02 | 758.59–764.05 | 734.30–735.13 | 729.47–734.69 |
| Delete to confirmation, windowless | 761.96–762.46 | 759.52–762.92 | 732.63–732.86 | 730.38–734.02 |

Selection saves 0.66–1.25 µs and opening the menu on an unselected row
saves 1.13–2.42 µs wall in the fixture. On an already-selected row the
paths differ by about 0.1 µs or less. The production model's cold
construction and enumeration costs below now occur on a Close request.

### Preparation and sampling

The baseline column times the existing End Task preparation. The working
tree shares that preparation between Close and End Task. Preparation
timings run directly on the probe thread with the same affinity as the
worker. They use an untimed collector sample to warm the attribution
cache, 31 preparations on the live row, 200 on each fixture and 1,000
logind runtime-state reads. The probes abort if a sender is called. Steam
had no live row, so a 30-target service fixture supplies the Steam-size
measurement. The split fixture isolates a matched service plus a second
app's processes from a foreign scope.

| Path | Baseline wall p50 (µs) | Working tree wall p50 (µs) | Baseline CPU p50 (µs) | Working tree CPU p50 (µs) |
| --- | ---: | ---: | ---: | ---: |
| Antigravity, 9 targets | 233.73–233.85 | 233.08–234.66 | 233.34–233.54 | 232.64–233.75 |
| Steam-size service, 30 targets | 301.65–301.79 | 302.90–303.31 | 301.22–301.32 | 302.51–302.82 |
| Split app, 24 targets | 235.27–235.46 | 234.93–235.47 | 234.96–235.13 | 234.63–235.02 |
| logind session count | 5.52–5.60 | 5.54–5.56 | 5.41–5.49 | 5.43–5.45 |
| Collector tick, multi-app unit fixture | 114.10–114.40 | 113.60–113.67 | 113.93–114.19 | 113.40–113.40 |

The 30-target fixture's median rose 1.1–1.7 µs wall (about 0.5%).
Preparation checks the cancellation token between target acquisitions and
verifications so a cancelled Close can release its descriptors during
teardown. The absolute difference is small enough that the timing cannot
isolate the cancellation checks from variation between builds. This
measured increase and the intentional Close delay below await the user's
acceptance.

A separate instrumented launch used the normal Applications sampler
for 12 regular ticks per variant. Each variant alternated six cached
PSS ticks with six fresh PSS ticks. The one-minute load was
0.16–0.30 for baseline and 0.30–0.26 for the working tree. Medians in
ms cover worker entry to return and dispatch through GUI application
of the sample.

| Tick | Baseline worker CPU | Working tree worker CPU | Baseline worker wall | Working tree worker wall | Baseline delivery | Working tree delivery |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Cached PSS | 4.770 | 4.733 | 4.822 | 4.763 | 5.064 | 5.134 |
| Fresh PSS | 28.498 | 27.546 | 28.586 | 27.665 | 28.817 | 27.875 |

The single trace saw 0.070 ms longer cached delivery alongside
0.059 ms shorter worker wall time. This difference was outside the
worker's sampling path. Fresh delivery was 0.942 ms shorter.

### Applications idle with a row selected

Each run uses the ordinary 2 s interval. `tools/idle-cpu.sh` records
60 s after a 5 s warmup. Selection is driven by the benchmark probe and
the regular collector supplies the Applications rows. The baseline
loads the real model for selection. The working tree starts without
the task plugin or model. The D-Bus thread had 0% measured CPU and zero
switches. CPU is the percentage of one logical CPU, user plus kernel.
Switches are voluntary plus involuntary.

| Run | Process CPU | GUI CPU | Worker CPU | GUI switches | Worker switches | RSS KiB | PSS KiB | One-minute load |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| A baseline | 0.88% | 0.03% | 0.85% | 62 | 62 | 96,060 | 33,275 | 0.73 to 0.66 |
| A working tree | 1.08% | 0.03% | 1.05% | 77 | 65 | 87,612 | 22,659 | 0.60 to 1.50 |
| B working tree | 1.14% | 0.02% | 1.10% | 87 | 140 | 87,932 | 22,736 | 1.38 to 0.92 |
| B baseline | 0.95% | 0.02% | 0.92% | 123 | 273 | 96,088 | 33,182 | 0.93 to 0.45 |
| Quiet baseline | 0.90% | 0.04% | 0.88% | 61 | 39 | 95,912 | 33,366 | 0.41 to 0.15 |
| Quiet working tree | 0.90% | 0.02% | 0.88% | 70 | 46 | 87,948 | 32,066 | 0.14 to 0.16 |

Builds and checks overlapped the first pair and the start of the
reverse pair, changing the load and set of visible processes. Worker
CPU was 0.18–0.20 percentage points higher across those runs. On the
quiet rerun after the suites, whole-process and worker CPU were flat.
GUI CPU was 0.02 points lower. GUI and worker switch counts were
higher by 9 and 7 over 60 s in that pair, respectively, and the
reverse pair moved in the other direction. RSS fell by 7,964 KiB and
PSS by 1,300 KiB on the quiet rerun. Removing the window model from
selection avoids loading its libraries on a fresh launch.

Scheduler wakeups were **not measured: sandbox**. The kernel denied
access to `sched:sched_wakeup`. The table records observed context
switches. The tracepoint command below checks this limit and can
sample only the test-started app's threads where access is available.

### Close phases and model lifetime

Ten fresh Wayland subprocesses created the model in 0.791–0.907 ms.
The first and last count change was 1.310–2.213 ms after creation
started. Each run reached one window with a known PID and saw no
later PID changes during the 1.2 s observation. The quiet period is
100 ms to allow for dispatch pauses beyond the observed maximum.
For continuous changes, the cap is 1 s. The churn probe changed the
row count every 25 ms and requested the matching window close
1,004.0 ms after model construction, including event dispatch. The
offscreen regression test independently requires the cap to expire
during continuing row changes.

The paired offscreen phase replay times from QAction activation. The
matching fake window goes away 25 ms after the request in the
windowed case. A second case keeps the window open. The baseline had
already constructed the model before activation, requested a window
close in 0.002 ms, and retained the model with the row selected. Its
windowless action was disabled. The working tree's artificial sender
only records the signal number. The real tests use the native plugin
and test-owned processes.

| Replay | First window request | SIGTERM | Model destroyed |
| --- | ---: | ---: | ---: |
| Working tree, window closes | 112.0 ms | 2143.8 ms | 2154.2 ms |
| Working tree, windowless | — | 2116.5 ms | 2126.9 ms |
| Working tree, window stays open | 113.3 ms | — | 3121.0 ms |

The cold window request moves from about 2 µs after activation with
a model already created to about 112 ms with preparation and the
100 ms quiet period. It lets Plasma populate the model before the app
can enter the 2 s grace. The 3 s deadline bounds the wait when a
window stays open.

Native KWin time from activation, in ms. The windowless and tray
helpers each received one SIGTERM. The prompt helper was still
running when checked, and the test sent it no application signal.
Model-observation, request and exit times include dispatch to the
probe's Qt event loop.

| Native helper | Window request observed | SIGTERM sent | Helper exit observed | Model destroyed |
| --- | ---: | ---: | ---: | ---: |
| Windowless | — | 2128.5 | 2138.6 | 2138.6 |
| Window closes to tray | 154.1 | 2159.7 | 2169.8 | 2170.0 |
| Save prompt stays open | 144.2 | — | — | 3134.9 |

All three native cases ended with no pending Close, live task model,
Close timer or notifier. The plugin library can stay loaded after
its first use. The idle memory table applies to a launch before its
first Close.

### Reproduction

Probe sources, scripts, build logs and raw results are in
`build/app-control-step3/`. Run from the project folder.

```bash
work="$PWD/build/app-control-step3"
mkdir -p "$work/baseline-src"
git archive b625e57 | tar -x -C "$work/baseline-src"
cmake -S "$work/baseline-src" -B "$work/baseline" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release '-DCMAKE_CXX_FLAGS=-Wall -Wextra'
cmake --build "$work/baseline" --target platinum-task-manager platinum-task-manager-tasks
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release '-DCMAKE_CXX_FLAGS=-Wall -Wextra'
cmake --build build/release
python3 "$work/build-probe.py" probe baseline candidate
bash "$work/run-probes.sh"
QT_QPA_PLATFORM=offscreen bash "$work/run-private.sh" taskset -c 4 \
    "$work/probe-candidate" sequence-churn
bash "$work/run-idle-pair.sh"
bash "$work/run-idle-pair.sh" 'baseline candidate'
python3 "$work/build-idle-traces.py" baseline candidate
bash "$work/run-traces.sh"
g++ -std=c++20 -fPIC -O3 -Wall -Wextra -I. "$work/settle.cpp" \
    -o "$work/settle" $(pkg-config --cflags --libs Qt6Widgets)
bash "$work/run-live.sh"
python3 "$work/build-probe.py" native candidate
bash "$work/run-private.sh" bash "$work/run-native.sh"
```

These commands check access to the wakeup tracepoint and record it for the probe threads.

```bash
perf stat -e sched:sched_wakeup -- true
work="$PWD/build/app-control-step3"
for variant in baseline candidate; do
    bash "$work/run-private.sh" bash -c '
        WAYLAND_DISPLAY="ptm-close-wakeup-$1-$$" QT_QPA_PLATFORM=offscreen \
            taskset -c 2 "$2/idle-$1" &
        child=$!
        trap "wait $child" EXIT
        sleep 5
        filter=
        for thread in /proc/"$child"/task/*; do
            tid=${thread##*/}
            filter="${filter:+$filter || }pid == $tid"
        done
        perf record -a -e sched:sched_wakeup --filter "$filter" \
            -o "$2/wakeups-$1.data" -- sleep 60
        perf script -i "$2/wakeups-$1.data" -F event,trace
    ' bash "$variant" "$work"
done
```

## 2026-12-08, Codex (GPT-6) — Network page step 1 data layer

Paired Release builds use `-Wall -Wextra`, CPU 2, and `da6568a` as the
baseline. The live runs used kernel 7.3.7, Qt 6.12.1, both adapters
connected, and the default 2 s interval for the application. The baseline
has no network collector or benchmark. The app comparison below measures
startup and Applications idle, and the incremental data-layer costs are
measured in the working tree.

### Live data-layer costs

`ptm-network-sample-bench` reports thread CPU and wall time. Allocation
counts cover glibc, C++ and Qt allocations on the calling thread.
Inventory cold is the first read in a fresh collector and includes
opening the route socket and looking up adapter metadata. Warm inventory
reuses the socket and udev context. The interval sampler can leave
inventory work on the event-driven path. Wi-Fi query rows time the
transport from send through the final receive, while the Wi-Fi details
row includes both queries, parsing and the adapter power checks.

| Path | Samples | CPU µs | Wall µs | Allocations across samples |
| --- | ---: | ---: | ---: | ---: |
| Inventory cold | 1 | 499.489 | 501.716 | 725 |
| Inventory warm | 200 | 132.775 | 133.141 | 132,000 |
| Ethernet counter | 201 | 93.241 | 93.360 | 0 |
| Wi-Fi counter | 201 | 2.052 | 2.163 | 0 |
| Wi-Fi details | 201 | 13.328 | 58.090 | 0 |
| Wi-Fi interface query | 201 | 1.281 | 1.393 | 0 (included in details) |
| Wi-Fi station dump | 201 | 10.994 | 55.825 | 0 (included in details) |
| Watcher open | 201 | 1.117 | 1.227 | 0 |
| Watcher drain, empty | 201 | 0.216 | 0.320 | 0 |
| Watcher close | 201 | 0.404 | 0.511 | 0 |

No sample failed. Ethernet was the default, with one private IPv4 and
one link-local IPv6 address. The Wi-Fi adapter had the same address
counts and reported Wi-Fi 7, 6 GHz and one link. No relevant watcher
batches occurred in the live runs. Fixtures cover changed batches,
resync and several MLO links. The Ethernet read matches the plan's
about 93 µs of driver cost. The Wi-Fi read includes current admin and
runtime state checks and the complete validated request and reply,
while the roughly 1 µs planning estimate timed the query.

### Startup and Applications idle

Twenty-five alternating offscreen launches of each build used the
ordinary application entry point with a first-paint probe in ignored
source copies. Each probe exited through Qt after the first top-level
paint. Times are median (minimum–maximum), in ms.

| Startup metric | `da6568a` | Working tree |
| --- | ---: | ---: |
| Launch through first paint | 28.189 (26.799–34.296) | 27.929 (26.971–28.630) |
| GUI-thread CPU through first paint | 27.304 (26.073–33.698) | 27.142 (26.365–27.706) |

The ordinary Release binaries ran offscreen for 120 s each after a
5 s settle on core 2. The sequential pair saw 543 and 555 processes at
the end of the baseline and candidate runs, respectively.

| Sequential, core 2 | Process CPU | GUI CPU | Worker CPU | GUI / worker switches | RSS KiB | PSS KiB | Load, start → end |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| `da6568a` | 1.74% | 0.02% | 1.70% | 161 / 113 | 77,060 | 27,605 | 1.29 → 0.82 |
| Working tree | 1.94% | 0.03% | 1.91% | 199 / 160 | 77,252 | 27,651 | 0.83 → 0.37 |

The two application executables have identical `.text`, `.data` and
`.dynamic` sections. The four changed bytes in `.rodata` are part
of the Tux resource's archived modification time. The application
executable contains no Network collector or watcher symbols. The
sequential difference was followed up with two simultaneous pairs on
cores 2 and 4, swapping cores.

Each simultaneous trial collected 65 s at the default interval after a
5 s settle. Other existing test processes were active on the host and
both builds sampled the same process population during each trial.

| Trial | Build | Core | Process CPU | GUI CPU | Worker CPU | GUI / worker switches | RSS KiB | PSS KiB |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| A | `da6568a` | 2 | 1.77% | 0.02% | 1.76% | 81 / 65 | 76,812 | 18,078 |
| A | Working tree | 4 | 1.74% | 0.02% | 1.72% | 95 / 868 | 76,920 | 18,125 |
| B | `da6568a` | 4 | 1.76% | 0.03% | 1.74% | 115 / 963 | 76,676 | 21,931 |
| B | Working tree | 2 | 1.74% | 0.04% | 1.69% | 98 / 79 | 76,540 | 21,853 |

Paired process CPU stayed within 0.03 percentage points. The larger
worker switch count followed core 4 in both trials. The simultaneous
PSS differences were +47 KiB and −78 KiB.

### Reproduction

The baseline source is a local archive. The first-paint scripts and raw
logs are in `build/network-step1/`. The idle script starts and reaps its
own instance, with a distinct D-Bus session key. Run the two idle commands
in sequence when the system is quiet.

```bash
cd /home/pieman/Files/Archive/projects/platinum-task-manager/platinum-tm
mkdir -p build/network-step1/baseline-src
git archive da6568a | tar -x -C build/network-step1/baseline-src
cmake -S build/network-step1/baseline-src -B build/network-step1/baseline -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS='-Wall -Wextra'
cmake --build build/network-step1/baseline --target platinum-task-manager
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_CXX_FLAGS='-Wall -Wextra' -DPTM_BENCHMARKS=ON
cmake --build build/release --target platinum-task-manager ptm-network-sample-bench
taskset -c 2 build/release/ptm-network-sample-bench 201
bash tools/idle-cpu.sh build/network-step1/baseline/platinum-task-manager 120 2
bash tools/idle-cpu.sh build/release/platinum-task-manager 120 2
```

Scheduler tracepoint wakeups were **not measured: sandbox**. The kernel
denied reads of the `sched:sched_wakeup` event in tracefs. The table uses
context switch counts from `/proc`. With tracefs access, the following
repeats the wakeup measurement for the GUI and existing worker threads
of one test-owned instance. Run once with each paired binary.

```bash
cd /home/pieman/Files/Archive/projects/platinum-task-manager/platinum-tm
ptm_probe_bin="$PWD/build/release/platinum-task-manager"
(
    WAYLAND_DISPLAY=ptm-network-wakeup-$$ QT_QPA_PLATFORM=offscreen \
        taskset -c 2 "$ptm_probe_bin" >/dev/null 2>&1 &
    ptm_probe_pid=$!
    trap 'kill "$ptm_probe_pid" 2>/dev/null; wait "$ptm_probe_pid" 2>/dev/null' EXIT
    sleep 5
    ptm_wakeup_filter="pid == $ptm_probe_pid"
    for ptm_task in /proc/"$ptm_probe_pid"/task/*; do
        ptm_task_id=${ptm_task##*/}
        if [[ $ptm_task_id != "$ptm_probe_pid" && -r $ptm_task/comm ]] &&
           [[ $(<"$ptm_task/comm") == 'Thread (pooled)' ]]; then
            ptm_wakeup_filter+=" || pid == $ptm_task_id"
        fi
    done
    perf stat -a -e sched:sched_wakeup --filter "$ptm_wakeup_filter" -- sleep 120
)
```

## 2026-12-08, Codex (GPT-6) — Network page step 2 against `de72b8a`

Paired Release `-Wall -Wextra` builds on the Core Ultra 7 270K Plus
with Qt 6.12.1. Both builds use the default fixed 2 s sampling interval.
The baseline is a local `git archive de72b8a`. Reference pages
and test instances use private D-Bus sessions and temporary config.
The live probes report counts and timings only.

### Idle at the default 2 s cadence

The final run took 150 s after a 35 s warm-up, offscreen in Breeze at
100%, with each candidate profile paired on the same core with its
baseline comparison. Load average went from 2.21 to
0.63. CPU values are percent of one core measured from
`/proc` CPU ticks. The process switch column sums observed threads.
Hidden workers had passed Qt's idle thread timeout by the warm-up.

| Profile | Core | Process CPU | GUI CPU | Worker CPU | Process / GUI / worker switches | RSS KiB | PSS KiB | Anonymous PSS KiB |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Applications baseline | 2 | 1.6999% | 0.0267% | 1.6733% | 2422 / 362 / 2060 | 88,044 | 18,060 | 14,488 |
| Applications step 2 | 2 | 1.6999% | 0.0200% | 1.6733% | 2491 / 386 / 2105 | 88,284 | 18,068 | 14,552 |
| CPU Total baseline | 3 | 0.0600% | 0.0400% | 0.0133% | 685 / 308 / 377 | 87,380 | 17,412 | 13,820 |
| CPU Total step 2 | 3 | 0.0533% | 0.0400% | 0.0133% | 569 / 242 / 327 | 87,600 | 17,337 | 13,816 |
| Network Ethernet | 3 | 0.0533% | 0.0333% | 0.0200% | 385 / 232 / 153 | 88,008 | 17,494 | 13,956 |
| Network Wi-Fi | 3 | 0.0400% | 0.0267% | 0.0200% | 382 / 192 / 190 | 87,900 | 17,469 | 13,932 |
| Memory baseline | 5 | 0.0467% | 0.0333% | 0.0133% | 481 / 264 / 217 | 87,492 | 17,459 | 13,828 |
| Memory step 2 | 5 | 0.0467% | 0.0267% | 0.0133% | 470 / 260 / 210 | 87,908 | 17,412 | 13,852 |
| Memory hidden baseline | 6 | 0.0000% | 0.0000% | — | 3 / 3 / — | 87,792 | 17,430 | 13,792 |
| Network hidden | 6 | 0.0000% | 0.0000% | — | 3 / 3 / — | 88,152 | 17,491 | 13,928 |

Raw runs are in `idle-border-final.log`, `idle-thin-final.log` and
`idle-final.log`. The previous repeat measured 0.04% process CPU for
CPU Total and both Network views. The run before that measured
0.0467% for CPU Total, 0.0667% with Ethernet shown and 0.0467% with
Wi-Fi shown. Hidden workload rounded to 0.0000% process CPU in both
previous runs, too.

### Startup, open and adapter switches

Twenty-five alternating offscreen launches per build used the normal
entry point with a first-paint timer in scratch source. Fifteen
alternating opens used Breeze at 100% on CPU 7. Open timings start at
page selection and end after the seed is delivered and GUI events
are processed. The warm adapter median is GUI-thread CPU time over
101 switches per launch. Times are median (minimum–maximum), in ms.

| Operation | `de72b8a` | Step 2 |
| --- | ---: | ---: |
| Launch to first paint, wall time | 35.568 (32.975–37.924) | 35.656 (33.424–37.155) |
| Launch to first paint, GUI CPU | 33.822 (32.035–35.989) | 33.811 (32.545–35.126) |
| Cold Memory open | 6.038 (5.975–6.277) | 6.024 (5.961–6.174) |
| Cold Network open | — | 5.736 (5.621–5.884) |
| Warm Network reopen | — | 1.330 (1.308–1.374) |
| First adapter switch, wall | — | 0.376 (0.371–0.383) |
| Warm adapter switch, GUI CPU | — | 0.342 (0.326–0.351) |

The first switch times the visible switch. Wi-Fi rows that have yet to
be sampled fill on the next regular tick. Network reopen includes a
fresh inventory and counter seed.

### Worker collection

The paired Ethernet and Wi-Fi runs each made 201 steady calls to
`AboutWindow::collect()` after the seed and a warm call. This measures
the synchronous collection body, including CPU and Memory history data,
with the GUI applying results between calls. The allocation counter
covers glibc, C++ and Qt allocations on the calling thread.
`QtConcurrent` task dispatch and event delivery are included in the idle
runs. Inventory discovery is event-driven and outside these steady calls.

| Shown adapter | Thread CPU µs, two runs | Wall µs, two runs | Allocations across the two runs |
| --- | ---: | ---: | ---: |
| Ethernet | 115.873 / 115.187 | 116.073 / 115.367 | 0 / 0 |
| Wi-Fi | 128.104 / 128.798 | 178.586 / 180.246 | 0 / 0 |

Both paths read both connected adapters. The extra 12–14 µs CPU with
Wi-Fi shown is its interface and station query. The targeted Ethernet
read accounts for about 93 µs, measured in step 1. In transport
fixtures, Applications, CPU and Memory issued zero Network requests
before and after Network use. The GUI notifier had no descriptor on
those pages or during hide or minimize. Multiple watcher events
coalesced into one inventory read at the next tick. This verifies zero
possible activations of the Network watcher while it is closed.

### Graph and resize

Native Wayland in nested KWin, stock Breeze Light at 100%, CPU 2. Each
resize case is the median of seven runs of 150 one-pixel steps. The
Network preset shows Wi-Fi with 241 points in each of its two series.
Dense Memory supplies a 241-point comparison from both builds.

| Native case | `de72b8a` Memory | Step 2 Memory | Step 2 Network |
| --- | ---: | ---: | ---: |
| Expanded vertical, µs/step | 731.7 | 746.9 | 761.7 |
| Expanded horizontal, µs/step | 723.8 | 738.6 | 711.0 |
| Expanded diagonal, µs/step | 816.6 | 823.8 | 792.0 |
| Folded vertical, µs/step | 631.0 | 620.3 | 613.0 |
| Folded horizontal, µs/step | 661.7 | 665.0 | 636.1 |
| Folded diagonal, µs/step | 734.3 | 747.4 | 721.7 |
| Graph sync, µs | 2.6 | 2.6 | 2.3 |
| Graph sync through paint, µs | 31.2 | 31.7 | 34.9 |
| Graph paint, µs | 13.6 | 13.4 | 14.9 |
| Graph hover, µs | 2.0 | 2.1 | 2.9 |

The first native Network run with 1.5-pixel pens measured 175.2 µs
per graph paint. One-pixel pens dropped this to 16.3 µs. The final
14.9 µs run also includes the in-bounds borders that keep the top edge
visible at fractional scaling. It delivered 101 paints for 101
syncs. The earlier offscreen one-pixel run measured 1.9 µs sync,
34.3 µs through paint, 18.6 µs paint and 1.6 µs hover. Final native
Network diagonal resize used 9.50% of one GUI core at 120 steps/s
with the rail expanded and 8.66% folded. Raw native runs are in
`native-final-*.log` and `native-edge-release-network.log`.

Memory's expanded horizontal resize was 717.3 → 740.3 µs/step in
the first pair and 723.8 → 738.6 µs/step in reverse order. The four
alternating in-process measurements with only the fourth rail row
toggled measured 19.4 → 22.5 µs per rail paint and 706.8 → 712.2 µs
per horizontal step (medians). Painting the extra row accounts for
the reproducible part, about 0.07 percentage points of one GUI core
at 120 steps/s. The paired totals include run-to-run variation
outside the rail. The user accepted the measured rail cost on
2026-12-08. See `attribution-direct-memory-dense.log`.

### Reproduction

Raw logs, paired probes, temporary config wrappers and the mockup
captures are under `build/network-step2/`. Run native preview commands
only in an approved nested KWin session.

```bash
cd /home/pieman/Files/Archive/projects/platinum-task-manager/platinum-tm
mkdir -p build/network-step2/base-src
git archive de72b8a | tar -x -C build/network-step2/base-src
cmake -S build/network-step2/base-src -B build/network-step2/base -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS='-Wall -Wextra' \
    -DPTM_BENCHMARKS=ON -DBUILD_TESTING=OFF
cmake --build build/network-step2/base
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_CXX_FLAGS='-Wall -Wextra' -DPTM_BENCHMARKS=ON
cmake --build build/release
python3 build/network-step2/build-probe.py
python3 build/network-step2/idle.py
python3 build/network-step2/build-first-paint.py
python3 build/network-step2/private.py python3 build/network-step2/timings.py
python3 build/network-step2/native-resize.py
python3 build/network-step2/native-resize-edge.py
python3 build/network-step2/screenshots.py
```

Kernel scheduler wakeup counts were **not measured: sandbox**. Tracefs
denied access to `sched:sched_wakeup`. The idle table reports context
switches read from `/proc`. To retry the scheduler measurement with
tracefs access, run the command below once for each paired probe and
mode. The script owns the launched instance and scopes the filter
to its GUI thread and live worker threads.

```bash
cd /home/pieman/Files/Archive/projects/platinum-task-manager/platinum-tm
python3 build/network-step2/wakeups.py candidate ethernet 3
```

## 2026-12-08, Codex (GPT-6) — Network page step 3 against `660f986`

Both binaries are warning-clean Release builds, using Qt 6.12.1 on the
Core Ultra 7 270K Plus. The baseline is from a local archive. Live probes
used read-only local kernel queries and recorded only timings and counts.
GUI measurements used private D-Bus sessions and temporary config.

### Idle, switches and memory

The idle matrix used Breeze at 100% offscreen, a 40 s warm-up and a
150 s measurement on the listed cores. Each comparable baseline and
candidate ran concurrently on the same core. Load average was
1.19 → 1.90. CPU is percent of one core and uses `/proc` clock ticks,
with about 0.0067 percentage points of resolution over 150 s.
Switches are voluntary plus involuntary. Memory is in KiB after about
three minutes. A dash in the worker column means the pool thread had
already expired. The baseline Network page offered the fixed 2 s
interval, and those baseline rows are the reference for the new
Network-only intervals.

| Profile | Core | Build | Process / GUI / worker CPU % | Process / GUI / worker switches | RSS / PSS KiB |
| --- | ---: | --- | ---: | ---: | ---: |
| Applications, 2 s | 6 | baseline | 2.4199 / 0.0267 / 2.4066 | 401 / 213 / 188 | 88,088 / 16,060 |
| Applications, 2 s | 6 | candidate | 2.4466 / 0.0267 / 2.4266 | 272 / 162 / 110 | 88,376 / 16,038 |
| CPU Total, 0.5 s | 9 | baseline | 0.3467 / 0.2800 / 0.0733 | 2499 / 1281 / 1218 | 87,504 / 15,216 |
| CPU Total, 0.5 s | 9 | candidate | 0.3467 / 0.2733 / 0.0667 | 2513 / 1302 / 1211 | 87,508 / 15,174 |
| CPU Total, 1 s | 10 | baseline | 0.1600 / 0.1200 / 0.0267 | 720 / 353 / 367 | 87,528 / 15,246 |
| CPU Total, 1 s | 10 | candidate | 0.1533 / 0.1200 / 0.0400 | 703 / 343 / 360 | 87,612 / 15,213 |
| CPU Total, 2 s | 2 | baseline | 0.0400 / 0.0333 / 0.0067 | 417 / 213 / 204 | 87,624 / 15,214 |
| CPU Total, 2 s | 2 | candidate | 0.0467 / 0.0400 / 0.0133 | 421 / 212 / 209 | 87,476 / 15,185 |
| CPU Total, 5 s | 11 | baseline | 0.0267 / 0.0200 / 0.0000 | 248 / 127 / 121 | 87,548 / 15,232 |
| CPU Total, 5 s | 11 | candidate | 0.0267 / 0.0200 / 0.0067 | 243 / 123 / 120 | 87,580 / 15,193 |
| CPU Total, Paused | 12 | baseline | 0.0000 / 0.0000 / — | 4 / 4 / — | 87,300 / 15,157 |
| CPU Total, Paused | 12 | candidate | 0.0000 / 0.0000 / — | 4 / 4 / — | 87,356 / 15,137 |
| Memory, 0.5 s | 13 | baseline | 0.2200 / 0.1533 / 0.0600 | 2151 / 1282 / 869 | 87,684 / 15,232 |
| Memory, 0.5 s | 13 | candidate | 0.2133 / 0.1600 / 0.0600 | 1984 / 1182 / 802 | 87,860 / 15,194 |
| Memory, 1 s | 14 | baseline | 0.1200 / 0.0867 / 0.0267 | 614 / 371 / 243 | 87,860 / 15,224 |
| Memory, 1 s | 14 | candidate | 0.1133 / 0.0800 / 0.0267 | 540 / 331 / 209 | 87,988 / 15,221 |
| Memory, 2 s | 5 | baseline | 0.0467 / 0.0333 / 0.0133 | 335 / 192 / 143 | 87,908 / 15,236 |
| Memory, 2 s | 5 | candidate | 0.0333 / 0.0400 / 0.0133 | 330 / 186 / 144 | 87,876 / 15,209 |
| Memory, 5 s | 15 | baseline | 0.0267 / 0.0200 / 0.0067 | 115 / 63 / 52 | 87,696 / 15,259 |
| Memory, 5 s | 15 | candidate | 0.0200 / 0.0200 / 0.0000 | 132 / 72 / 60 | 87,784 / 15,206 |
| Memory, Paused | 16 | baseline | 0.0000 / 0.0000 / — | 3 / 3 / — | 87,380 / 15,214 |
| Memory, Paused | 16 | candidate | 0.0000 / 0.0000 / — | 3 / 3 / — | 87,648 / 15,175 |
| Network Ethernet, 2 s | 2 | baseline | 0.0467 / 0.0267 / 0.0067 | 328 / 184 / 144 | 88,192 / 15,420 |
| Network Ethernet, 2 s | 2 | candidate | 0.0533 / 0.0267 / 0.0133 | 588 / 285 / 303 | 88,216 / 15,390 |
| Network Ethernet, hidden | 2 | baseline | 0.0000 / 0.0000 / — | 3 / 3 / — | 87,868 / 15,340 |
| Network Ethernet, hidden | 2 | candidate | 0.0000 / 0.0000 / — | 3 / 3 / — | 87,924 / 15,331 |
| Network Wi-Fi, 2 s | 3 | baseline | 0.0333 / 0.0200 / 0.0200 | 804 / 281 / 523 | 87,828 / 15,384 |
| Network Wi-Fi, 2 s | 3 | candidate | 0.0467 / 0.0200 / 0.0267 | 682 / 266 / 416 | 87,988 / 15,355 |
| Network Wi-Fi, hidden | 3 | baseline | 0.0000 / 0.0000 / — | 3 / 3 / — | 88,048 / 15,378 |
| Network Wi-Fi, hidden | 3 | candidate | 0.0000 / 0.0000 / — | 3 / 3 / — | 88,232 / 15,340 |
| Network Ethernet, 0.5 s | 2 | candidate | 0.2067 / 0.1333 / 0.0733 | 1640 / 959 / 681 | 87,928 / 15,310 |
| Network Ethernet, 1 s | 2 | candidate | 0.0933 / 0.0667 / 0.0267 | 778 / 457 / 321 | 88,004 / 15,427 |
| Network Ethernet, 5 s | 2 | candidate | 0.0133 / 0.0133 / 0.0067 | 139 / 82 / 57 | 87,908 / 15,317 |
| Network Ethernet, Paused | 2 | candidate | 0.0000 / 0.0000 / — | 3 / 3 / — | 87,860 / 15,330 |
| Network Wi-Fi, 0.5 s | 3 | candidate | 0.1867 / 0.0867 / 0.1067 | 2908 / 1200 / 1708 | 87,984 / 15,408 |
| Network Wi-Fi, 1 s | 3 | candidate | 0.0800 / 0.0333 / 0.0533 | 1339 / 492 / 847 | 88,028 / 15,386 |
| Network Wi-Fi, 5 s | 3 | candidate | 0.0200 / 0.0067 / 0.0067 | 195 / 84 / 111 | 88,080 / 15,418 |
| Network Wi-Fi, Paused | 3 | candidate | 0.0000 / 0.0000 / — | 3 / 3 / — | 88,272 / 15,785 |

The same-core repeat used the Linux process CPU clock and per-thread
`schedstat` runtime, with the same 40 s warm-up and 150 s window. Load was
1.85 → 0.63. Both Network 2 s profiles and CPU Total ran on core 2.

| Profile | Core | Build | Process / GUI / worker CPU % | Process / GUI / worker switches | RSS / PSS KiB |
| --- | ---: | --- | ---: | ---: | ---: |
| Applications, 2 s | 6 | candidate | 2.39695 / 0.02689 / 2.37006 | 309 / 168 / 141 | 88,136 / 18,565 |
| Applications, 2 s | 6 | baseline | 2.36130 / 0.02698 / 2.33432 | 314 / 181 / 133 | 88,408 / 18,631 |
| CPU Total, 2 s | 2 | candidate | 0.04694 / 0.03425 / 0.01269 | 583 / 275 / 308 | 87,624 / 17,954 |
| CPU Total, 2 s | 2 | baseline | 0.04426 / 0.03396 / 0.01030 | 506 / 261 / 245 | 87,488 / 17,940 |
| Network Ethernet, 2 s | 2 | candidate | 0.03898 / 0.02514 / 0.01384 | 315 / 194 / 121 | 87,804 / 18,078 |
| Network Ethernet, 2 s | 2 | baseline | 0.03478 / 0.02315 / 0.01163 | 385 / 224 / 161 | 87,988 / 18,163 |
| Network Wi-Fi, 2 s | 2 | candidate | 0.03078 / 0.01346 / 0.01732 | 617 / 281 / 336 | 88,036 / 18,062 |
| Network Wi-Fi, 2 s | 2 | baseline | 0.03292 / 0.01427 / 0.01865 | 569 / 258 / 311 | 88,088 / 18,092 |

The higher-resolution comparison put Network Ethernet at 0.03898% and
Network Wi-Fi at 0.03078% against 0.04694% for CPU Total at 2 s. The
Ethernet repeat's release-to-release difference was +0.00420 percentage
points of one core. The worker replay isolates steady Ethernet
collection within 0.2 µs at 2 s. The process-level difference includes
Qt delivery, display updates and live traffic. At 0.5 s, Network idle was
0.2067% on Ethernet and 0.1867% on Wi-Fi. Each Paused and hidden Network
profile rounded to 0.0000%, with three GUI context switches total and
no live worker. Network's watcher had no descriptor while Paused,
hidden, minimized or off-page, so it had zero activations there. The
fixture also checked that pausing stopped the timer and outstanding
work, and made zero transport requests before resume.

The Applications crossover used the finer clock, 40 s warm-up and 120 s
windows, with launch order swapped on cores 6 and 7.

| Profile | Core | Build | Process / GUI / worker CPU % | Process / GUI / worker switches | RSS / PSS KiB |
| --- | ---: | --- | ---: | ---: | ---: |
| Applications, 2 s | 6 | baseline | 2.09508 / 0.03037 / 2.06471 | 233 / 140 / 93 | 88,196 / 18,455 |
| Applications, 2 s | 6 | candidate | 2.17615 / 0.02761 / 2.14854 | 283 / 151 / 132 | 88,004 / 18,399 |
| Applications, 2 s | 7 | candidate | 1.95864 / 0.02448 / 1.93416 | 2115 / 269 / 1846 | 88,124 / 18,415 |
| Applications, 2 s | 7 | baseline | 1.95658 / 0.02289 / 1.93368 | 2185 / 299 / 1886 | 88,144 / 18,393 |

Load was 1.08 → 0.41. The observed Applications increase was
+0.08107 percentage points on core 6 and +0.00206 on core 7. An
alternating worker replay checked both the scheduled and forced exact
PSS paths with 61 calls per launch and four launch pairs per core.
Median baseline → candidate CPU was 1.956 → 1.959 ms scheduled and
69.504 → 69.462 ms exact on core 6. Core 7 measured
1.973 → 1.990 ms scheduled and 69.837 → 71.040 ms exact, with the
individual exact medians spanning 69.689–73.128 ms across both
builds. The idle increase followed core 6, and the larger replay
difference followed core 7. The idle worker contains the live
process walk and PSS reads, whose costs varied by core and run.
The cadence and collection code in the Applications branch is
unchanged. These measurements do not isolate a product regression.


A separate 150 s repeat used the finer clock and populated the selected
adapter's details before pausing or hiding. Load was 0.48 → 0.54.

| Profile | Core | Build | Process / GUI / worker CPU % | Process / GUI / worker switches | RSS / PSS KiB |
| --- | ---: | --- | ---: | ---: | ---: |
| Network Ethernet, hidden | 2 | baseline | 0.00008 / 0.00008 / — | 3 / 3 / — | 87,912 / 19,071 |
| Network Ethernet, hidden | 2 | candidate | 0.00007 / 0.00007 / — | 3 / 3 / — | 88,028 / 18,745 |
| Network Ethernet, Paused | 2 | candidate | 0.00010 / 0.00010 / — | 3 / 3 / — | 87,832 / 18,737 |
| Network Wi-Fi, hidden | 3 | baseline | 0.00008 / 0.00008 / — | 3 / 3 / — | 87,892 / 19,104 |
| Network Wi-Fi, hidden | 3 | candidate | 0.00013 / 0.00013 / — | 3 / 3 / — | 87,864 / 18,726 |
| Network Wi-Fi, Paused | 3 | candidate | 0.00011 / 0.00011 / — | 3 / 3 / — | 88,172 / 18,752 |

### Worker collection and cadence

Three alternating pairs of 201 synchronous steady calls for each
adapter and cadence on core 5. The replay includes the CPU and Memory
data used for those histories. Times are medians in µs. The 0.5 s
baseline measurement passes 500 ms to the worker directly. Its running
Network page samples at 2 s. Allocation counts cover glibc, C++ and Qt
allocations in the collection body. QtConcurrent dispatch and delivery
are included in the idle measurements.

| Adapter shown / cadence | CPU, baseline → step 3 | Wall, baseline → step 3 | Allocations, baseline / step 3 |
| --- | ---: | ---: | ---: |
| Ethernet / 0.5 s | 114.825 → 114.622 | 114.988 → 114.880 | 0 / 0 |
| Ethernet / 2 s | 114.542 → 114.726 | 114.732 → 114.979 | 0 / 0 |
| Wi-Fi / 0.5 s | 132.942 → 127.918 | 193.664 → 183.454 | 0 / 0 |
| Wi-Fi / 2 s | 133.808 → 133.641 | 200.767 → 198.512 | 0 / 0 |

For the 60 s trace, load was 1.50 → 0.75. Each baseline and candidate
used the same core for a shown adapter. Spacing uses captured
`/proc/stat` boottime. Late is above 110% of the nominal interval and
a long gap is above 150%. The delivery column measures capture to the
first graph paint on the offscreen platform. All recorded ticks painted.

| Adapter and build | Ticks | First spacing, ms | Min / median / max, ms | Late / long gaps | Capture to paint, µs |
| --- | ---: | ---: | ---: | ---: | ---: |
| Ethernet baseline, 2 s | 30 | 1900.719 | 1900.395 / 1999.985 / 2002.816 | 0 / 0 | 1027.229 |
| Ethernet step 3, 0.5 s | 120 | 476.006 | 474.686 / 500.002 / 500.877 | 0 / 0 | 651.776 |
| Wi-Fi baseline, 2 s | 29 | 2102.341 | 1998.821 / 2000.005 / 2102.341 | 0 / 0 | 2420.093 |
| Wi-Fi step 3, 0.5 s | 119 | 523.125 | 499.049 / 500.006 / 525.897 | 0 / 0 | 2475.283 |

Both live adapters reported zero watcher activations in the 60 s traces.
Fixtures cover active watcher events and show that 0.5 s ticks read
counters, `/proc/stat`, `/proc/meminfo` and selected Wi-Fi details,
with inventory, speed and routes unchanged until resync. Sleeping or
admin-down adapters generated no counter or Wi-Fi requests.

### Startup, page opens, adapter switches and graph

Startup used 25 alternating launches at 100% in Breeze on core 5. Median
elapsed first paint was 69.303 → 68.277 ms, with wide ranges
32.532–71.858 → 32.413–72.949 ms. GUI CPU was 33.275 → 33.243 ms.
Fifteen alternating pairs on the same core measured page opens through
seed delivery and event processing. The warm adapter column is GUI CPU
over 101 switches per launch. Values are median µs.

| Operation | Baseline | Step 3 |
| --- | ---: | ---: |
| Cold Memory open | 5,997 | 5,965 |
| Cold Network open | 5,596 | 5,627 |
| Warm Network reopen | 1,374 | 1,352 |
| First adapter switch | 376 | 378 |
| Warm adapter switch, GUI CPU | 339 | 338 |

The paired offscreen Network preset uses 241 points in each series.
Resize values are median µs per one-pixel step across three alternating
pairs of seven 150-step runs on core 5. Rows below resize are in µs per
operation. One candidate repeat was slower for several resize
directions together. The other repeats stayed close to baseline.

| Operation | Baseline | Step 3 |
| --- | ---: | ---: |
| Expanded vertical | 323.2 | 323.4 |
| Expanded horizontal | 298.3 | 299.2 |
| Expanded diagonal | 339.6 | 340.3 |
| Folded vertical | 265.6 | 265.3 |
| Folded horizontal | 272.4 | 272.6 |
| Folded diagonal | 305.7 | 305.3 |
| Graph sync | 1.9 | 1.9 |
| Graph sync through paint | 32.4 | 32.4 |
| Graph paint | 16.7 | 16.7 |
| Graph hover | 1.5 | 1.5 |

### Native Wayland Settings

Paired launches in nested KWin on core 2, Breeze Light at 100%, rail
folded. Each launch measured one first open and five warm opens. The
Qt paint and show timings start at Settings button activation or
submenu key dispatch. Times are median milliseconds. Native popup
buffers and compositor presentation are outside the paint timestamp.

First run used nine launch pairs per page, with load 1.65 → 2.23.

| Popup | First paint, baseline → step 3 | Warm paint, baseline → step 3 | First GUI CPU to Show, baseline → step 3 |
| --- | ---: | ---: | ---: |
| CPU root | 2.493 → 2.509 | 1.425 → 1.381 | 0.667 → 0.666 |
| CPU submenu | 1.397 → 1.352 | 1.592 → 1.512 | 0.151 → 0.111 |
| Memory root | 2.706 → 2.762 | 1.412 → 1.402 | 0.663 → 0.696 |
| Memory submenu | 1.368 → 1.381 | 1.447 → 1.601 | 0.111 → 0.134 |
| Network root | 2.337 → 2.291 | 1.447 → 1.384 | 0.689 → 0.670 |
| Network submenu | — → 1.385 | — → 1.582 | — → 0.116 |

Repeat used nine launch pairs per page, with load 0.57 → 1.00.

| Popup | First paint, baseline → step 3 | Warm paint, baseline → step 3 | First GUI CPU to Show, baseline → step 3 |
| --- | ---: | ---: | ---: |
| CPU root | 2.518 → 2.581 | 1.448 → 1.441 | 0.671 → 0.646 |
| CPU submenu | 1.384 → 1.369 | 1.661 → 1.757 | 0.150 → 0.122 |
| Memory root | 2.717 → 2.755 | 1.429 → 1.446 | 0.648 → 0.659 |
| Memory submenu | 1.348 → 1.374 | 1.638 → 1.681 | 0.132 → 0.104 |
| Network root | 2.293 → 2.408 | 1.466 → 1.446 | 0.653 → 0.667 |
| Network submenu | — → 1.375 | — → 1.690 | — → 0.115 |

The Memory submenu warm-paint increase was 0.154 ms in the first
run and 0.043 ms in the repeat. First-show Memory GUI CPU changed
by +0.023 ms and −0.028 ms in the two runs. These are Qt popup
and event-delivery timings. The Memory submenu takes the same
actions and popup path in both builds.

A native geometry check used `QT_SCALE_FACTOR=1.5`. The CPU and
Memory parent menus measured 193 logical pixels wide and the
submenu opened 126 pixels to the right of them in both builds.
Network measured the same. A native compositor capture of the
synthetic mockup confirmed this partial overlap also occurs on
screen at that scale.


### Reproduction

Logs and probe sources are under `build/network-step3/`. The baseline
and candidate Network traces use live data without emitting reading
values. The 13 screenshots are exclusively from the synthetic mockup.
The two native commands run in approved nested KWin sessions.

```bash
cd /home/pieman/Files/Archive/projects/platinum-task-manager/platinum-tm
mkdir -p build/network-step3/base-src
git archive 660f986 | tar -x -C build/network-step3/base-src
cmake -S build/network-step3/base-src -B build/network-step3/base -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS='-Wall -Wextra' \
    -DPTM_BENCHMARKS=ON -DBUILD_TESTING=OFF
cmake --build build/network-step3/base --target platinum-task-manager ptm-resize-bench
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_CXX_FLAGS='-Wall -Wextra' -DPTM_BENCHMARKS=ON
cmake --build build/release
python3 build/network-step3/build-probe.py
python3 build/network-step3/build-timing.py
python3 build/network-step3/build-stops.py
python3 build/network-step3/build-first-paint.py
python3 build/network-step3/build-apps-worker.py
python3 build/network-step3/idle.py
python3 build/network-step3/idle.py repeat
python3 build/network-step3/idle.py apps-crossover
python3 build/network-step3/idle.py stops
python3 build/network-step3/private.py python3 build/network-step3/timings.py
python3 build/network-step3/private.py python3 build/network-step3/timings.py trace
python3 build/network-step3/private.py python3 build/network-step3/startup.py
python3 build/network-step3/private.py python3 build/network-step3/apps-worker.py
python3 build/network-step3/native-menu.py
PTM_NETWORK_MENU_GEOMETRY=1 python3 build/network-step3/native-menu.py
python3 build/network-step3/screenshots.py
```

Kernel scheduler wakeups were **not measured: sandbox**. Tracefs denied
access to `sched:sched_wakeup`. With tracefs access, run this command
from any directory, once per desired profile and build. The probe's
arguments are build, page, CPU core, interval in milliseconds and
visibility. The script owns the launched process and counts only its
existing GUI and worker threads.

```bash
python3 /home/pieman/Files/Archive/projects/platinum-task-manager/platinum-tm/build/network-step3/wakeups.py \
    candidate wifi 3 500 shown
```

Use `paused` with interval `0`, `hidden` with interval `2000`, and
`baseline` with `2000` for the baseline Network runs. The baseline
offers shown and hidden Network profiles. Use `cpu`, `memory` or
`apps` to measure off-page scheduler wakeups.


## 2026-12-08, Codex (GPT-6) — Processes step 1

Release with `-Wall -Wextra`, on the Core Ultra 7 270K Plus and
CachyOS kernel 7.3.7-2. The paired data run used P-core 1 with the
`powersave` governor and 1-minute load 1.39 at entry. The base
is `d0812bf`. The candidate is the working tree on `76c16d9`, whose
two intervening commits are documentation and README images.

### Process walk, PSS and attribution

Each cell shows the medians of two 21-sample runs in base/candidate and
candidate/base order. Cold means new collector caches with the kernel
cache in its normal state. The process walk ends after the initial PID
directory, ownership and `stat` pass. The sweep timings include the
walk, PSS access checks and the published snapshot. The baseline PSS
phase includes Applications' per-app row bookkeeping. Direct
instrumentation brackets the baseline's existing inventory and
attribution work around its CPU capture. The new standalone entry's
time includes forming the PID-to-application result.

| Operation | CPU ms, first / second | Wall ms, first / second |
| --- | ---: | ---: |
| Cold process walk through stat | 1.33 / 1.34 | 1.36 / 1.38 |
| Steady process walk through stat | 1.33 / 1.33 | 1.36 / 1.34 |
| Cold Processes full sweep | 98.64 / 99.60 | 102.37 / 103.28 |
| Steady Processes full sweep | 98.53 / 98.64 | 102.34 / 101.80 |
| Steady Processes half 0 | 31.31 / 31.27 | 32.22 / 32.38 |
| Steady Processes half 1 | 71.30 / 71.39 | 73.74 / 73.41 |
| Steady half 0 with attribution | 32.83 / 32.73 | 34.12 / 33.82 |
| Steady half 1 with attribution | 72.77 / 72.76 | 76.05 / 75.76 |
| Applications full PSS phase at d0812bf | 90.97 / 91.01 | 94.65 / 94.49 |
| Applications cold attribution at d0812bf | 5.48 / 5.51 | 5.59 / 5.64 |
| Attribution-only cold | 5.51 / 5.52 | 5.67 / 5.65 |
| Applications steady attribution at d0812bf | 1.61 / 1.61 | 1.65 / 1.64 |
| Attribution-only steady | 1.21 / 1.20 | 1.22 / 1.21 |

The half-to-half median wall spread was 41.5 / 41.0 ms. The larger
half took 73.7 / 73.4 ms wall at the median against 102.3 / 101.8 ms
for a full sweep. The largest staggered ticks were 78.6 / 77.1 ms
against full-sweep maxima of 107.9 / 103.6 ms, a reduction of
27.2 / 25.6%. The split follows PID parity, with the read counts
and per-process page-table work determining each half's cost.

| Sweep | Successful rollup opens followed by reads, total per run | Allocations per tick |
| --- | ---: | ---: |
| Full | 2771 / 2770 | 3 / 3 |
| Half 0 | 1125 / 1122 | 3 / 3 |
| Half 1 | 1646 / 1649 | 3 / 3 |
| Half 0 with attribution | 1123 / 1113 | 10319 / 10320 |
| Half 1 with attribution | 1649 / 1659 | 10319 / 10320 |

Standalone attribution used 10990 / 10992
allocations per tick, including the existing Qt cgroup and desktop
inventory work. The fixture counters verify zero executable and
command-line reads for unchanged rows and one refresh when the comm
changes. The live runs include process arrivals and exits. These are
the total executable and command-line read counts over 21 ticks.

| Sweep | Executable reads, first / second | Command-line reads, first / second |
| --- | ---: | ---: |
| Full | 1 / 1 | 1 / 1 |
| Half 0 | 1 / 1 | 1 / 1 |
| Half 1 | 0 / 0 | 0 / 0 |
| Half 0 with attribution | 0 / 0 | 0 / 0 |
| Half 1 with attribution | 1 / 1 | 1 / 1 |
| Attribution only | 2 / 3 | 0 / 0 |

The final live snapshot had 136 processes. It counted 132 with PSS,
4 with marked RSS and 0 with hidden memory. State counts were 1 running
and 135 sleeping, with zero in every other state. There were 99 rows
with an application owner.
The earlier network-namespace pilot hit permission fallback for 143 of
144 rows. The reported pair ran with the normal desktop credentials and
read-only inputs.

### Existing startup and Applications idle

Offscreen Breeze, private configuration and an isolated D-Bus address.
The first-paint harness uses each build's main code and exits through
the event loop. P-core 4, 21 alternating launches per build. Startup
medians moved from 39.73 to 39.33 ms from launch to first paint
and from 36.70 to 36.66 ms of GUI CPU.

The idle crossover ran the two builds together and swapped P-cores 1
and 4. Entry load was 1.59. Each sample covered 30 seconds after
a 5-second warmup with Applications visible at its 2-second update
interval. CPU is percent of one core from the task `schedstat`
counters. Switches sum the task status counters.

| Core | Process CPU % | GUI CPU % | Other threads CPU % | RSS KiB | PSS KiB | Switches |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 2.376 → 2.421 | 0.025 → 0.030 | 2.350 → 2.391 | 91200 → 90964 | 24797 → 24714 | 1465 → 1437 |
| 4 | 2.388 → 2.382 | 0.032 → 0.025 | 2.357 → 2.357 | 90812 → 91180 | 24752 → 24847 | 1625 → 1646 |

Process CPU varied by +0.045 and −0.006 percentage points on cores
1 and 4. PSS shifts were −83 and +95 KiB, respectively. The
crossover and startup timings show no consistent increase. The
production executable links zero Processes collector symbols.
The data collection path starts when a caller constructs and samples
the collector. The process-page measurement matrix belongs to step 2.

Raw count-only data and probe scripts are in
`build/processes-step1/` (`quiet-*.log`, `final-startup.jsonl`
and `idle-crossover.jsonl`). Reproduction from the project directory

```bash
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_CXX_FLAGS="-Wall -Wextra" -DPTM_BENCHMARKS=ON
cmake --build build/release --target ptm-process-sample-bench
taskset -c 1 build/release/ptm-process-sample-bench 21
taskset -c 1 build/processes-step1/base-attribution
python build/processes-step1/startup-idle.py startup 4
taskset -c 1,4 python build/processes-step1/startup-idle.py crossover 4
```

## 2026-12-08, Codex (GPT-6) — Balance Processes PSS sweeps (#155)

Paired Release builds with `-Wall -Wextra`, pinned to P-core 1 on
the Core Ultra 7 270K Plus. Kernel 7.3.7-2-cachyos, `powersave` governor,
one-minute load 1.32 at entry. The baseline was copied
from the uncommitted step 1 parity sources on `76c16d9` before the
fix. The same benchmark ran parity/balanced and balanced/parity,
with 21 samples per mode per run. Timings cover each complete
collector tick.

| Run | Processes (PSS / RSS / hidden) | First half CPU / wall ms | Second half CPU / wall ms | Full CPU / wall ms | Median wall spread ms | Largest half / full wall ms |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Parity 1 | 135 (131 / 4 / 0) | 31.29 / 32.47 | 72.48 / 75.30 | 100.17 / 103.93 | 42.83 | 78.13 / 107.11 |
| Balanced 1 | 135 (131 / 4 / 0) | 51.68 / 53.09 | 52.31 / 53.75 | 100.11 / 102.88 | 0.67 | 58.23 / 107.40 |
| Parity 2 | 135 (131 / 4 / 0) | 31.19 / 32.09 | 72.71 / 75.39 | 99.90 / 103.08 | 43.30 | 76.46 / 105.59 |
| Balanced 2 | 135 (131 / 4 / 0) | 51.55 / 53.42 | 52.03 / 54.27 | 99.87 / 103.63 | 0.85 | 56.89 / 106.44 |

The median spread fell from 42.8 / 43.3 ms to 0.7 / 0.9 ms.
The heavier balanced half cut median wall time by 47.8 / 47.6%,
close to the 50% goal. The largest observed balanced ticks were
45.8 / 46.5% shorter than the largest full tick in each run. Each half pays the PID walk
and cached-access checks. A single rollup stays whole, so the
greedy assignment balances estimated totals and actual tick time
still varies with page-table and scheduler activity.

| Run | Allocations in 21 first halves | Allocations in 21 second halves | Allocations in 21 full sweeps |
| --- | ---: | ---: | ---: |
| Parity 1 | 63 | 63 | 63 |
| Balanced 1 | 63 | 63 | 63 |
| Parity 2 | 63 | 63 | 63 |
| Balanced 2 | 63 | 63 | 63 |

For a stable inventory, steady sweeps keep the existing three
allocations per tick. The balancing scratch array is reserved on
a full sweep and reused on later cycles. Capture-set growth
can grow its capacity. On each half tick with fresh reads, the
first read seeds a monotonic timestamp. Each rollup then takes
one completion timestamp, shared as the next read's starting
boundary. These service-time estimates include intervening
bookkeeping. The separate `strace -c -e clock_gettime` run counted
22 kernel clock calls for each version with one sample per mode. The fixture counts one userspace clock read per
actual read plus one seed per half.

The `Full`, `Even` and `Odd` API is retained. The half selectors
now mean first and second tick of the cycle. A full sweep resets
the order. Each member is assigned once per cycle. If a process
changes halves across cycles, successive reads can be 2 or 6
seconds apart at the planned 2-second tick.

Raw timings and counts are in `build/pss-155/` (`parity-*.log`,
`balanced-*.log`). The baseline uses the preserved source in
`build/pss-155/parity-src`. Run from the project directory.

```bash
taskset -c 1 build/pss-155/parity/ptm-process-sample-bench 21
taskset -c 1 build/release/ptm-process-sample-bench 21
strace -c -e trace=clock_gettime -- taskset -c 1 build/release/ptm-process-sample-bench 1
```

## 2026-12-08, Codex (GPT-6) — Processes page step 2

Comparison base is `9c3e7f2`, built from a local Git archive in
`build/processes-step2/base-src` with Release, `-Wall -Wextra` and
`PTM_BENCHMARKS=ON`. Paired run results follow below.

Machine was the Core Ultra 7 270K Plus on the `powersave` governor, Qt
6.12.1, offscreen Breeze at 100%, private D-Bus and temporary config.
The load average during the work was roughly 1.5–2.5. Each pair used
the same theme and scale. The idle crossover swapped P-cores 2 and 3
for Applications and kept Processes on P-core 5. Raw results, launch
probes and private-session wrapper are in `build/processes-step2/`.

### Idle at 2 seconds

Process and GUI CPU percentages use per-thread `schedstat` elapsed CPU
time, as a share of one core. Switches are voluntary plus involuntary,
summed over the app's threads. The first 60-second interval followed
125 seconds of warmup. The second followed a 15-second warmup and
separated the sampling worker from the housekeeping thread.

| Run | Build and page | Process CPU | GUI CPU | Worker CPU | Switches | RSS KiB | PSS KiB |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Sustained | 9c3e7f2 Applications | 2.044% | 0.024% | 2.019% with housekeeping | 108 | 91,560 | 22,056 |
| Sustained | Step 2 Applications | 2.084% | 0.022% | 2.062% with housekeeping | 103 | 91,776 | 21,382 |
| Sustained | Step 2 Processes | 2.229% | 0.041% | 2.188% with housekeeping | 203 | 92,032 | 21,721 |
| Crossover | 9c3e7f2 Applications | 2.170% | 0.023% | 2.147% | 155 | 91,160 | 20,667 |
| Crossover | Step 2 Applications | 2.131% | 0.024% | 2.108% | 199 | 91,220 | 19,965 |
| Crossover | Step 2 Processes | 2.294% | 0.033% | 2.261% | 165 | 91,796 | 20,419 |

The two Applications comparisons were +0.040 and −0.038 percentage
points. Processes was +0.146 and +0.163 points relative to Applications
in the same build (7.0% and 7.6%). The additional worker time measures
PSS for all owned processes, including those outside Applications.
The table adds 0.009–0.019 percentage points of GUI CPU. Processes
RSS was 256–576 KiB higher. PSS includes shared pages from the three
concurrent probes. The switch count varied between runs.

### Worker collection and #156

Medians in milliseconds, worker CPU / wall, 17 rounds pinned to
P-core 6, candidate followed by base. Both count snapshots had 143
processes and 4 RSS fallbacks. The candidate's cached-owner half
sweeps read no executable links or argument data in these 34 ticks.

| Sample | 9c3e7f2 | Step 2 |
| --- | ---: | ---: |
| Full sweep | 80.35 / 80.97 | 81.99 / 82.64 |
| Half 1, plain at base / cached owners at step 2 | 42.14 / 42.60 | 42.10 / 42.43 |
| Half 2, plain at base / cached owners at step 2 | 41.78 / 42.11 | 41.51 / 41.81 |
| Half 1 with ownership read | 42.02 / 42.32 | 43.04 / 43.39 |
| Half 2 with ownership read | 42.92 / 43.27 | 42.95 / 43.26 |

Worst cached half was 44.70 ms wall versus 84.90 ms for a full sweep
in Step 2. The two cached half medians differed by 0.63 ms. A cached
tick had three worker allocations in the scoped collector benchmark.
Refreshing owners added about 10,223 allocations and 0.95–1.45 ms
median wall per half. The standalone ownership path and captured path
have separate I/O tests. The captured path uses the walk's identity,
executable and namespace data without opening more per-process files.
The off-page fixture counted zero Processes reads on the four other
pages, including startup.

### Table and resize

Synthetic data from the Processes preset. Each row count used 61
Release samples on P-core 7. Changed samples alternated CPU data on a
quarter of the rows with formatting caches warm. Switching pages
was measured separately from tick updates. Times are GUI CPU in µs.

| Rows | Changed model / allocations | Unchanged model / allocations | Viewport paint | Through paint | Sort | Filter |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 140 | 17.3 / 11 | 2.7 / 0 | 145.2 | 171.7 | 10.7 | 16.6 |
| 1,000 | 98.1 / 13 | 17.7 / 0 | 774.5 | 901.4 | 68.8 | 86.8 |

In `ptm-resize-bench 500 5 processes`, vertical, horizontal and
diagonal steps cost 335.8 / 372.2 / 412.2 µs expanded and 265.4 /
340.6 / 377.9 µs folded. Expanded diagonal Applications cost 819.6
µs at the base and 821.3 µs in Step 2, with matching counts in the
Applications table and rail paint paths. Both opened at the same
883 px minimum under the benchmark theme. The standalone page layout
tests fit the seven columns and sort marker at 548 px in German and
Russian at 100% and 150%.

### First paint and page switches

P-core 4, 21 alternating launch pairs. Process launch to first
Applications paint had medians 34.11 → 34.60 ms wall and 32.56 →
32.86 ms GUI CPU. The median *within-pair* changes were +0.339 ms
wall and +0.266 ms GUI CPU. The 95% paired bootstrap intervals were
−0.148 to +0.591 ms wall and +0.125 to +0.522 ms GUI CPU. The
earlier run showed +0.271 ms wall and +0.228 ms GUI CPU within pairs.
The additional startup work is on the rail and shortcut paths.
Processes collection and model creation remain lazy. The graphics
startup increase is pending the user's acceptance.

Each page received one cold switch followed by eight warm switches
from Applications. Each cell gives milliseconds to publish its
sample / through the following GUI repaint. The first Processes
open with a populated table includes a full live PSS sweep. A
preloaded synthetic Processes view cost 3.93 ms GUI CPU to open and
1.07 / 1.13 ms on warm switches at 140 / 1,000 rows.

| Page | 9c3e7f2 cold | Step 2 cold | 9c3e7f2 warm | Step 2 warm |
| --- | ---: | ---: | ---: | ---: |
| CPU | 4.86 / 5.17 | 4.03 / 4.37 | 0.98 / 1.24 | 1.00 / 1.26 |
| Memory | 3.95 / 4.41 | 3.52 / 3.98 | 0.85 / 1.10 | 0.86 / 1.12 |
| Network | 2.23 / 3.28 | 2.25 / 3.33 | 1.28 / 1.56 | 1.28 / 1.54 |
| Processes | — | 87.30 / 87.69 | — | 84.71 / 85.14 |

The comparison uses offscreen window timings. The synthetic captures
use a private virtual KWin session. Suspend was exercised with a
fixture clock offset, and the user's desktop review remains pending.

## 2026-12-08, Antigravity (Gemini 4 Neon) — #158 rail icons and lazy fallbacks

Paired Release run on P-core 4, 21 alternating launch pairs, comparing
the pre-#158 step 2 working tree (`build/issue-158/probe-base`) against
the #158 fix (`build/issue-158/probe-candidate`, lazy rail icon
fallbacks + Applications `view-list-icons` / Processes
`view-list-details`), offscreen Breeze at 100%, private D-Bus and
throwaway config (`build/processes-step2/private.sh python3
build/issue-158/measure.py startup`). Raw data in
`build/issue-158/startup.jsonl`.

- First-paint wall: `34.98 → 34.62 ms`, within-pair median `−0.023 ms`
  (95% paired bootstrap interval `−0.612` to `+0.128 ms`).
- First-paint GUI CPU: `33.08 → 32.90 ms`, within-pair median
  `−0.185 ms` (95% paired bootstrap interval `−0.457` to `+0.162 ms`).

Same to slightly lower as expected after removing the eager fallback
`QIcon::fromTheme()` calls in `NavigationRail::reloadIcons()`.

## 2026-12-09, Codex (GPT-6) — Processes step 3 actions vs c67e406

Release with `-Wall -Wextra`, Qt 6.12.1, CachyOS on the Core Ultra 7
270K Plus in powersave. Both builds used offscreen Breeze at 100%,
a private D-Bus session and temporary config. The interactive replay
ran on P-core 6 in base/candidate/candidate/base order with 140 made-up
rows. The baseline has no action surfaces. Its right-click and Delete
numbers below measure input dispatch only. Candidate wall time is input
to first paint of the surface. Show Command Line starts with an open menu.

| Path | Baseline median wall | Step 3 median wall | Step 3 median GUI CPU | Step 3 p95 wall |
| --- | ---: | ---: | ---: | ---: |
| Right-click menu | 0.57 µs (dispatch) | 1.918 ms | 1.900 ms | 1.946 ms |
| Delete to ordinary confirmation | 0.78 µs (dispatch) | 1.541 ms | 1.509 ms | 1.565 ms |
| Show Command Line | No dialog | 1.110 ms | 1.093 ms | 1.147 ms |
| Bounded command-line reader alone | 2.64 µs | 2.60 µs | 2.60 µs | 2.67 µs |

Each menu/dialog median uses 120 warm opens. The two first-open pairs
took 1.44–1.46 ms for the menu, 1.99–2.01 ms for Delete, and
1.73–1.75 ms for Show Command Line. The 200 warm reader calls measure
the bounded read and sanitization API present in both builds. Opening
the menu only probes access. The dialog reads once on its worker and
clears its text on closure.

Preparation used synthetic procfs entries and an eventfd pidfd seam.
Locked mode injects `EACCES` at the executable link. Critical mode puts
the target in a synthetic `plasma-*` background service. Each median
uses 200 warm preparations. No baseline action preparation exists.

| Preparation | Median wall | Median CPU | p95 wall | First call per run |
| --- | ---: | ---: | ---: | ---: |
| Ordinary app | 5.84 µs | 5.85 µs | 6.25 µs | 30.63–33.45 µs |
| Locked executable | 6.31 µs | 6.33 µs | 6.96 µs | 416.88–437.52 µs |
| Critical background service | 5.76 µs | 5.77 µs | 5.99 µs | 7.65–7.79 µs |

These costs apply on demand. The first locked preparation includes the
first fingerprint hash. Fixture timings exclude live procfs and socket
latency. The test-owned non-dumpable child separately exercises the
real procfs and pidfd path.

The live Processes page ran with its normal 2 s cadence in both builds.
The first pair warmed for 125 s before measuring for 44 s. The second
pair swapped cores, warmed for 32 s and measured for 44 s. CPU is percent
of one core, sampled with per-thread `schedstat`. Switches are summed
from each thread's status and memory is from `smaps_rollup`.

| Pair | Build | Core | Total CPU | GUI CPU | Worker CPU | Switches | RSS KiB | PSS KiB | Threads |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | c67e406 | 2 | 1.5168% | 0.0298% | 1.4871% | 127 | 83,444 | 21,166 | 3 |
| 1 | Step 3 | 3 | 1.5206% | 0.0294% | 1.4912% | 133 | 83,652 | 21,214 | 3 |
| 2 | c67e406 | 3 | 1.5193% | 0.0304% | 1.4890% | 219 | 83,260 | 21,049 | 3 |
| 2 | Step 3 | 2 | 1.5121% | 0.0296% | 1.4825% | 121 | 83,004 | 21,028 | 3 |

Paired idle CPU differences were +0.0037 and −0.0073 percentage points.
RSS differences were +208 and −256 KiB. PSS differences were +48 and
−21 KiB. The crossover found no repeatable idle regression. There is
no action timer, worker or procfs read until interaction. The immediate
post-action refresh preserves displayed CPU rates, refreshes the
inventory using cached PSS for existing rows and leaves the staggered
PSS phase and graph histories in place.

From the repository root, rebuild the local probes and repeat the runs:

```bash
python3 build/processes-step3/build-timing.py
build/processes-step2/private.sh bash -c '
    for variant in base candidate candidate base; do
        taskset -c 6 "build/processes-step3/timing-$variant"
    done'
python3 build/processes-step3/build-probes.py
build/processes-step2/private.sh python3 build/processes-step3/idle.py idle
```

Raw records are `build/processes-step3/timing-{base,candidate}-final.tsv`
and `build/processes-step3/idle.jsonl`. Kernel scheduler wakeups were
**not measured: sandbox**. Tracefs denied access to `sched:sched_wakeup`.
With tracepoint access already available, count only wakeups whose
target TID belongs to a local probe:

```bash
build/processes-step2/private.sh bash -c '
    set -eu
    for variant in base candidate; do
        PTM_MODE=proc PTM_DURATION=178000 taskset -c 2 "build/processes-step3/probe-$variant" &
        probe=$!
        sleep 125
        filter=
        for task in /proc/"$probe"/task/*; do
            filter="${filter:+$filter || }pid == ${task##*/}"
        done
        perf stat -a -e sched:sched_wakeup --filter "$filter" -- sleep 44
        wait "$probe"
    done'
```

## 2026-12-09, Codex (GPT-6) — screenshot decoration against `9ea62f4`

Release, `-Wall -Wextra`, Qt 6.12.1, Core Ultra 7 270K Plus,
`powersave`, Breeze, host load about 1.1–2.2, offscreen on a private
D-Bus session with a throwaway config. Start and screenshot runs used P-core 4. Idle used
P-cores 2 and 3 with the builds swapping cores. The paired runs
used the same probe and alternated startup order or rotated the
screenshot order. Baseline and candidate probes use each build's
normal `main.cpp` startup and app window.

### Startup and idle

21 paired launches at 100% scale. Wall time runs from the parent's
launch timestamp to the first completed top-level paint. GUI and
process CPU time run through that paint.

| Metric | `9ea62f4` median | Candidate median | Paired candidate − base median (range) |
| --- | ---: | ---: | ---: |
| First paint wall | 35.727 ms | 35.781 ms | −0.045 ms (−1.644 to +1.709) |
| First paint GUI CPU | 33.273 ms | 33.481 ms | +0.073 ms (−1.368 to +0.829) |
| Launch process CPU | 33.838 ms | 33.829 ms | +0.101 ms (−1.746 to +0.857) |

The paired startup differences are small relative to the run-to-run
spread. Private-bus monitoring counted zero calls to ScreenShot2 or
`getWindowInfo`, and zero screenshot name-owner lookups, in both the
startup and idle runs. The same monitor saw all 11 synthetic capture
calls, 11 identity calls and 22 name-owner lookups in the action runs.

Two 30-second Applications idle windows at the default 2 s update
interval followed a 125-second warmup per pair. CPU is a percentage
of one core from summed thread `schedstat` clocks. RSS and PSS are
from `smaps_rollup` at the end of each window.

| Pair | Base / candidate cores | Base / candidate CPU | Base / candidate RSS, KiB | Base / candidate PSS, KiB |
| ---: | --- | ---: | ---: | ---: |
| 1 | 2 / 3 | 1.560% / 1.577% | 91,564 / 91,384 | 23,363 / 23,227 |
| 2 | 3 / 2 | 1.291% / 1.270% | 91,088 / 91,284 | 26,857 / 26,881 |

CPU differences reversed with the core assignment (+0.0175 and
−0.0207 percentage points). RSS differences were −180 and +196 KiB,
and PSS differences were −136 and +24 KiB. There was no repeatable
idle increase.

### Take Screenshot

11 paired runs per path at 150% scale. Trigger-to-save wall and GUI
thread CPU end at the PNG's `IN_CLOSE_WRITE` notification. Peak RSS is
`VmHWM` and after-save RSS is `smaps_rollup` sampled 180 ms after the
notification. The probe takes one screenshot per fresh process. The
client contents are synthetic and the fake KWin fixture runs in a
separate process on the same private bus. The contents-only PNG was
882 × 566, and the simulated decorated PNG was 906 × 620.

| Path | Wall median (range), ms | GUI CPU median (range), ms | Before RSS, KiB | Peak RSS, KiB | After RSS, KiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| `9ea62f4` contents-only | 7.566 (5.322–8.545) | 1.914 (1.148–2.540) | 89,872 | 94,624 | 94,624 |
| Candidate fallback | 6.850 (5.293–8.944) | 1.707 (1.147–2.699) | 89,912 | 94,688 | 94,688 |
| Candidate fake KWin | 43.230 (40.137–49.812) | 3.317 (2.092–6.471) | 89,880 | 94,672 | 94,672 |

Within pairs, fallback was −0.730 ms wall, −0.044 ms GUI CPU and
+84 KiB peak and after-save RSS. Decorated capture was +36.994 ms
wall, +1.373 ms GUI CPU and +20 KiB peak and after-save RSS against
the base. The offscreen fixture uses the 32 ms repaint wait. The
additional GUI CPU includes the requested repaint and the asynchronous
dispatch. The unused image is released before encoding, and the
selected image is released when encoding ends. The RSS numbers
include the save dialog and allocator pages.

Native Plasma capture and compositor timing (not measured: sandbox)
are pending desktop review. After installing, select
Settings > Take Screenshot on Applications. Switch to Network, narrow
the window until the rail folds, open it with the navigation toggle
and select Settings > Take Screenshot while the rail is floating.
Open both PNGs from the paths in the saved-file messages. Check for
the title bar, border, shadow and the correct uncovered page.

`build/screenshot-decoration/` holds the generated probes, paired
JSONL files, D-Bus profile logs and `summarize.py`. From the checkout,
with the baseline archive and candidate Release already built:

```bash
python3 build/screenshot-decoration/build-probes.py base candidate
bash tests/private-gui-session.sh taskset -c 5 python3 build/screenshot-decoration/monitor.py startup
bash tests/private-gui-session.sh taskset -c 5 python3 build/screenshot-decoration/monitor.py idle
bash tests/private-gui-session.sh taskset -c 5 python3 build/screenshot-decoration/monitor.py shot
```

## 2026-12-09, Codex (GPT-6) — Processes cgroup ownership watches (#168–#172)

Paired Release builds (`-O3 -DNDEBUG -Wall -Wextra`) compared
`d356572` with the working tree. Both ran the same collector harness
on P-core 6 of the Core Ultra 7 270K Plus, with kernel
`7.3.8-1-cachyos`, Qt 6.12.1 and the existing `powersave` governor.
The one-minute load was 1.00 before and 1.14 after on the 24-CPU host.
Builds and test suites had finished before timing.

Eight pairs alternated which binary ran first. Each run warmed up with
a full sweep and 20 ticks per workload, then timed 200 back-to-back
ticks per workload. A worker thread ran alternating PSS half sweeps
with the ownership cache enabled. The fixture used 140 synthetic
processes and 16 cgroups under a temporary root, including
`app.slice`. On churn ticks one synthetic PID directory alternated
between present and absent. On cgroup-change ticks one empty scope
with both cgroup files alternated between created and removed.
Fixture changes happened before the timed sample. No live cgroups or
processes were changed.

Wall percentiles and median thread CPU are pooled over 1,600 ticks for
each row. Allocation counts are means per tick using the collector
benchmark's glibc allocator counter. Successful rebuilds were counted
at `inotify_init1()`. Descriptor and watch counts are for the cgroup
watch set, with the warmed desktop-file watcher subtracted. The two
cgroup-change counts correspond to the two tree sizes.

| Tick | Build | Wall p50 / p90 / p95 (µs) | Worker CPU p50 (µs) | Allocations/tick | Rebuilds / 1,600 | Active inotify fds / watches |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Unchanged | `d356572` | 312.6 / 318.9 / 322.2 | 311.8 | 3 | 0 | 1 / 33 |
| Unchanged | Working tree | 313.2 / 319.8 / 322.2 | 312.6 | 3 | 0 | 1 / 49 |
| Churn | `d356572` | 982.4 / 4,374.7 / 4,942.5 | 544.1 | 2,531.5 | 1,600 | 1 / 33 |
| Churn | Working tree | 467.7 / 475.7 / 480.8 | 466.5 | 2,028.5 | 0 | 1 / 49 |
| Cgroup change | `d356572` | 991.6 / 4,636.2 / 5,010.3 | 557.5 | 2,574 | 1,600 | 1 / 33–35 |
| Cgroup change | Working tree | 1,002.3 / 4,670.8 / 4,973.6 | 567.1 | 2,115 | 1,600 | 1 / 49–52 |

Median differences within pairs (wall / worker CPU) were +0.16 /
+0.23 µs on unchanged ticks, −513.35 / −75.45 µs on churn, and
+8.97 / +5.25 µs on cgroup changes. Unchanged differences reversed
across pairs. A cgroup rebuild now installs 16–17 additional
`cgroup.procs` watches for moves into populated groups. That work
runs on rebuilds. Worker allocations on cgroup changes fell by
459 per tick with the explicit directory walk. Both builds returned
to their pre-collector inotify fd and watch counts at destruction.

The private-bus `AboutWindowTest::processSampling()` fixture passed
against both builds. It counted zero Processes walks on the four
other pages and verified that the walk count stayed fixed when
leaving Processes for CPU. The collector benchmark measures the
worker sample only. The timing does not include GUI delivery.

A move out of an occupied scope to a group outside `app.slice`
can leave the old owner visible until the next process change,
cgroup event or page re-entry. The populated-to-populated migration
event was tested using the mirror.

`build/cgroup-watch/` contains the harness (`measure.cpp`), paired
CSV files, and `paired-results.log`. With the baseline and candidate
Release data libraries built, rerun from the project root.

```bash
bash build/cgroup-watch/build-measure.sh
python3 build/cgroup-watch/run-pairs.py
```

## 2026-12-09, Codex (GPT-6) — descriptor ownership (#173–#176)

Paired `ptm-process-sample-bench` Release builds compared `43d7ac6`
with the working tree. Both used GCC 16.2.1, Qt 6.12.1 and
`-O3 -DNDEBUG -Wall -Wextra -DPTM_BENCHMARKS=ON`. Every run
was pinned to CPU 6, a P-core on the Core Ultra 7 270K Plus, under
kernel `7.3.8-1-cachyos` with the existing `powersave` governor.
Builds and tests had finished before timing. One-minute load was
1.04 before and 1.69 after on the 24-CPU host. Each run reported
111 owned processes, with 107 PSS rows and four RSS rows.

Eight pairs alternated which binary ran first. Each invocation measured
21 samples per workload. The table gives milliseconds per sample.
The first two numbers in each timing column are medians of the eight
run medians, baseline → working tree. The paired delta is the median
of the eight within-pair differences, with their minimum and maximum
in brackets. Thread CPU uses `CLOCK_THREAD_CPUTIME_ID` for the
collector work that runs on the worker in the app.

| Sweep | Thread CPU | Paired CPU delta [min, max] | Wall | Paired wall delta [min, max] |
| --- | ---: | ---: | ---: | ---: |
| Cold full | 59.347 → 59.459 | +0.058 [−0.160, +0.218] | 59.762 → 59.841 | +0.030 [−0.198, +0.224] |
| Steady full | 59.103 → 59.031 | +0.005 [−0.196, +0.513] | 59.481 → 59.420 | +0.025 [−0.210, +0.502] |
| Steady half 0 | 31.472 → 31.466 | +0.012 [−0.344, +0.452] | 31.685 → 31.670 | −0.012 [−0.366, +0.484] |
| Steady half 1 | 31.245 → 31.247 | 0.000 [−0.324, +0.139] | 31.456 → 31.453 | +0.016 [−0.340, +0.110] |
| Half 0, cached owners | 31.456 → 31.447 | −0.047 [−0.628, +0.768] | 31.659 → 31.650 | −0.035 [−0.629, +0.775] |
| Half 1, cached owners | 31.689 → 31.338 | −0.109 [−0.768, +1.159] | 31.911 → 31.533 | −0.122 [−0.847, +1.207] |
| Half 0, forced owner refresh | 32.175 → 32.367 | −0.092 [−0.532, +0.948] | 32.374 → 32.567 | −0.101 [−0.531, +0.938] |
| Half 1, forced owner refresh | 32.454 → 32.295 | −0.172 [−0.965, +0.971] | 32.657 → 32.535 | −0.191 [−0.917, +0.981] |

Every workload changed direction across pairs for CPU and wall time.
The largest absolute median paired shift was 0.172 ms CPU and
0.191 ms wall, both on half 1 with forced owner refresh. These
runs show no repeatable sweep-cost change.

The 16 individual summaries and paired results are in `build/fd-173/`.
From the project root, rebuild the two binaries and alternate the
last two commands for eight pairs.

```bash
mkdir -p build/fd-173/baseline-src
git archive 43d7ac6 | tar -x -C build/fd-173/baseline-src
cmake -S build/fd-173/baseline-src -B build/fd-173/baseline -G Ninja \
    -DCMAKE_BUILD_TYPE=Release '-DCMAKE_CXX_FLAGS=-Wall -Wextra' \
    -DPTM_BENCHMARKS=ON -DBUILD_TESTING=OFF
cmake --build build/fd-173/baseline --target ptm-process-sample-bench
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release \
    '-DCMAKE_CXX_FLAGS=-Wall -Wextra' -DPTM_BENCHMARKS=ON -DBUILD_TESTING=ON
cmake --build build/release --target ptm-process-sample-bench
taskset -c 6 build/fd-173/baseline/ptm-process-sample-bench 21
taskset -c 6 build/release/ptm-process-sample-bench 21
```

## 2026-12-09, Codex (GPT-6) — cgroup watch cooldown and classification (#177–#181)

Paired Release builds compared `04eee36` with the working tree.
Both used GCC 16.2.1, Qt 6.12.1 and
`-O3 -DNDEBUG -Wall -Wextra -DPTM_BENCHMARKS=ON`. Runs were pinned
to CPU 6, a P-core on the Core Ultra 7 270K Plus, on kernel
`7.3.8-1-cachyos` with the existing `powersave` governor. Builds
and test suites had finished. One-minute load was 0.96 before and
1.47 after on the 24-CPU host.

Eight pairs alternated which build ran first. Each workload warmed
up with a full sweep and 30 ticks, then timed 210 worker samples
with alternating PSS half sweeps. The fixture used 140 synthetic
processes and 16 temporary cgroup directories, including
`app.slice`. The modify-only workload wrote one existing
`cgroup.events` file. The topology workload alternated creating
and removing one scope. Fixture writes ran before timing. For
persistent failure, the watch-add seam returned `ENOSPC` on the
49th add, after 48 successful watches. The watch clock advanced
2 seconds per tick, giving one retry every 15 ticks. The baseline
had no watch clock.

The timing percentiles pool 1,680 ticks per build and workload.
CPU is worker thread CPU. The allocations column gives the glibc
allocator counter mean. Rebuilds count attempts, including failed
ones. Inotify counts are for active cgroup watches after samples,
with the warmed desktop-file watcher subtracted. Failed attempts
held one fd and 48 watches during setup and released them before
the sample returned. Both builds returned to their pre-collector
fd and watch counts at destruction.

| Tick | Build | Wall p50 / p90 / p95 (µs) | Worker CPU p50 (µs) | Allocations/tick | Rebuilds / 1,680 | Active inotify fds / watches | Watch clock calls / 1,680 |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Unchanged | `04eee36` | 310.5 / 315.1 / 320.1 | 309.6 | 3 | 0 | 1 / 49 | 0 |
| Unchanged | Working tree | 310.9 / 316.5 / 320.1 | 310.2 | 3 | 0 | 1 / 49 | 0 |
| Modify-only | `04eee36` | 990.3 / 5,039.4 / 5,650.6 | 544.3 | 2,086 | 1,680 | 1 / 49 | 0 |
| Modify-only | Working tree | 467.6 / 475.7 / 480.3 | 466.4 | 2,028 | 0 | 1 / 49 | 0 |
| Topology | `04eee36` | 1,074.1 / 5,038.4 / 5,544.8 | 581.6 | 2,115 | 1,680 | 1 / 49–52 | 0 |
| Topology | Working tree | 1,017.9 / 5,048.3 / 5,438.8 | 575.2 | 2,115 | 1,680 | 1 / 49–52 | 0 |
| Persistent failure | `04eee36` | 1,029.6 / 5,103.7 / 5,709.1 | 573.8 | 2,085 | 1,680 | 0 / 0 | 0 |
| Persistent failure | Working tree | 469.5 / 488.4 / 776.0 | 467.9 | 2,031.8 | 112 | 0 / 0 | 1,680 |

The median within-pair wall and worker CPU differences were
+0.80 and +0.68 µs for unchanged ticks, −528.66 and −76.33 µs
for modify-only ticks, −21.13 and −4.11 µs for topology, and
−542.80 and −105.75 µs for persistent failure. Unchanged and
topology differences went in both directions across pairs.
Modify-only and persistent-failure timings improved in all eight
pairs. In the failure workload both builds refreshed owners on
all 1,680 ticks.

The private-bus `AboutWindowTest::processSampling()` fixture verified
zero Processes walks on other pages. The benchmark measured worker
sampling on temporary mirrors. It did not time GUI delivery or
exercise live cgroup changes.

`build/cgroup-177/` contains the harness, 16 paired CSV files and
`paired-results.log`. With baseline and candidate Release data
libraries built, rerun from the project root.

```bash
bash build/cgroup-177/build-measure.sh
python3 build/cgroup-177/run-pairs.py
```

## 2026-12-09, Codex (GPT-6) — AMD CPU temperatures against `c8db184`

Paired Release builds used GCC 16.2.1, Qt 6.12.1 and
`-O3 -DNDEBUG -Wall -Wextra -DPTM_BENCHMARKS=ON`. The Intel Core
Ultra 7 270K Plus ran kernel `7.3.8-1-cachyos` with the existing
`powersave` governor. Each pair ran on the same P-core and alternated
which build went first. The desktop stayed running. One-minute load
during the measurements ranged from about 1.4 to 3.2 on the 24-CPU host.

### Worker sampling

CPU 5. Nine Intel pairs and five pairs per fixture, with 500 warm
ticks per build per pair, nominal cadence 2 s and no sleep. The
benchmarks report each run's median thread CPU and wall time. The
table gives the median of those run medians. CPU and wall times
are in microseconds. Intel read counts were 24 cores and one package
in Per core, and one package in Total. Only live sensor counts are
reported. The base bench was given the same `--root` argument parser
for fixture comparisons. The Intel Total row uses the same benchmark
with the Total sample parts.

| Live Intel view | Worker CPU, base → tree | Wall, base → tree | Paired CPU delta, median [range] | Open fds | Allocations per tick |
| --- | ---: | ---: | ---: | ---: | ---: |
| Total | 19.13 → 19.16 | 20.54 → 20.53 | +0.06 [−0.43, +0.36] | 28 → 28 | 0 → 0 |
| Per core | 23.95 → 24.04 | 25.41 → 25.46 | +0.09 [−0.29, +0.52] | 52 → 52 | 0 → 0 |

Intel discovery with Per core parts took 297.64 → 299.69 µs CPU.
The steady Intel tick differences were within pair-to-pair variation.
Fixture trees use ordinary files with `keepOpen = false`. They reopen
inputs each tick and hold zero extra descriptors between reads. All
fixture cases had zero steady allocations in both builds. Discovery
timing includes collector construction and the first sample.

| Fixture | Discovery CPU, base → tree | Steady CPU, base → tree | Steady wall, base → tree | Paired CPU delta | Successful node or package readings |
| --- | ---: | ---: | ---: | ---: | ---: |
| zen-desktop | 20.43 → 38.55 | 6.28 → 6.94 | 6.39 → 7.05 | +0.66 | 0 → 1 |
| offset | 20.53 → 36.60 | 6.29 → 6.96 | 6.39 → 7.07 | +0.68 | 0 → 1 |
| linux-5.4-to-5.6 | 20.55 → 36.91 | 6.31 → 7.00 | 6.42 → 7.11 | +0.67 | 0 → 1 |
| zenpower-alone | 20.55 → 36.80 | 6.29 → 6.93 | 6.40 → 7.04 | +0.62 | 0 → 1 |
| zenpower-sockets | 22.49 → 56.86 | 6.29 → 7.57 | 6.41 → 7.69 | +1.26 | 0 → 2 |
| zenpower-prefixed-tctl | 21.11 → 35.15 | 6.79 → 7.36 | 6.91 → 7.48 | +0.59 | 0 → 1 |
| invalid-zenpower-prefix | 21.06 → 39.01 | 6.79 → 7.39 | 6.90 → 7.51 | +0.62 | 0 → 1 |
| priority-k10temp | 22.37 → 36.55 | 6.34 → 6.96 | 6.45 → 7.07 | +0.62 | 0 → 1 |
| priority-coretemp | 35.34 → 35.39 | 6.90 → 6.97 | 7.02 → 7.08 | +0.04 | 1 → 1 |
| empty-preferred-driver | 34.89 → 34.86 | 6.80 → 6.83 | 6.91 → 6.95 | +0.04 | 0 → 0 |
| pre-zen | 20.56 → 33.19 | 6.30 → 6.92 | 6.41 → 7.04 | +0.59 | 0 → 1 |
| labelled-ccd-only | 20.53 → 32.77 | 6.35 → 6.38 | 6.46 → 6.49 | +0.08 | 0 → 0 |
| unlabelled-zenpower | 20.72 → 32.80 | 6.35 → 6.40 | 6.46 → 6.51 | +0.03 | 0 → 0 |
| package-only-coretemp | 33.78 → 33.73 | 7.39 → 7.43 | 7.50 → 7.54 | +0.04 | 1 → 1 |
| four-nodes-out-of-order | 26.77 → 87.14 | 6.80 → 9.21 | 6.91 → 9.32 | +2.42 | 0 → 4 |
| pci-fallbacks | 30.07 → 119.02 | 6.29 → 9.86 | 6.40 → 9.98 | +3.58 | 0 → 6 |
| negative | 20.54 → 35.34 | 6.28 → 6.93 | 6.40 → 7.04 | +0.63 | 0 → 1 |
| read-failed | 20.57 → 36.91 | 6.32 → 6.36 | 6.43 → 6.46 | +0.04 | 0 → 0 |
| no-sensors | 11.50 → 11.52 | 6.34 → 6.34 | 6.45 → 6.45 | +0.02 | 0 → 0 |

Reading a single synthetic AMD node added about 0.6–0.7 µs per tick.
Four nodes added 2.42 µs and the six-node fallback fixture added
3.58 µs. The base skipped those sensors. These runs measure ordinary
file handling. The cost of SMN accesses on real AMD hardware remains
unmeasured.

### Resize, paint and Details layout

Three pairs per preset and backend. CPU 4 for Breeze offscreen and
CPU 3 for Breeze in a private virtual KWin. Each drag run used 120
steps × 3 repeats, with 200 × 5 for the offscreen Intel row.
The wide mockup permits all number rows. The base AMD preset drew
synthetic core values. The working tree shows usage and clock only.
The base no-sensor case showed Unavailable. The working tree shows
Power in column 0 and uses the available width for its value. Delivery
measures 101 synthetic updates from `setView` through the next paint.
Times are GUI thread CPU, in µs.

| Backend and preset | Total diagonal resize, expanded | Per core diagonal resize, folded | Total delivery | Per core delivery | Per core widget paint |
| --- | ---: | ---: | ---: | ---: | ---: |
| Offscreen, Intel | 448.1 → 446.5 | 350.6 → 352.0 | 67.9 → 67.5 | 71.9 → 71.7 | 42.0 → 41.6 |
| Offscreen, AMD, one node | 369.8 → 368.1 | 338.2 → 329.4 | 53.5 → 53.1 | 89.1 → 84.1 | 54.8 → 49.9 |
| Offscreen, No sensors | 444.0 → 469.5 | 331.9 → 335.0 | 68.3 → 69.3 | 69.1 → 69.7 | 38.3 → 39.6 |
| Wayland, Intel | 1133.7 → 1161.6 | 979.1 → 1018.7 | 69.2 → 68.3 | 73.5 → 73.5 | 41.4 → 41.4 |
| Wayland, AMD, one node | 1047.8 → 1039.6 | 967.7 → 967.4 | 53.9 → 53.9 | 87.2 → 82.4 | 50.6 → 46.0 |
| Wayland, No sensors | 1126.0 → 1129.1 | 968.4 → 954.7 | 68.4 → 69.8 | 70.8 → 69.4 | 38.8 → 36.8 |

Dropping the row saved 4.6–4.8 µs of widget paint CPU for the
32-thread AMD preset. Intel Per core paint matched on Wayland.
The no-sensor expanded Total diagonal case initially rose by
31.7 µs per step in offscreen pairs. On Wayland its median paired
change was +3.1 µs, with individual differences from −61.7 to
+20.4 µs. QLabel paints per step fell by two in the offscreen case.
Eleven offscreen pairs focused on that drag measured 444.8 → 437.6 µs
per step, with a paired difference of -10.5 µs [-15.6, +4.1].

### Applications startup and idle

Startup used 21 alternating pairs on CPU 6, with a private D-Bus
session and throwaway Qt configuration. First paint came from
the normal Applications window. Wall time covers the process launch
through first paint. CPU is process CPU at that paint.

| First-paint metric | Base median | Working-tree median | Median paired change |
| --- | ---: | ---: | ---: |
| Wall time (ms) | 35.808 | 36.120 | +0.216 |
| GUI CPU (ms) | 33.859 | 33.997 | +0.092 |
| Process CPU (ms) | 34.199 | 34.335 | +0.088 |

The widest startup wall difference was a single +36.6 ms pair. Its
GUI CPU difference was within the observed range in the other runs.

Idle was measured for 30 s after 125 s of warm-up, with both test
instances pinned to CPU 6 and their launch order reversed for the
second pair. The normal Applications interval was 2 s. CPU comes
from summed thread `schedstat` deltas and memory from `smaps_rollup`.

| Idle pair | App CPU %, base → tree | RSS KiB, base → tree | PSS KiB, base → tree |
| --- | ---: | ---: | ---: |
| 1 | 2.332 → 2.302 | 92,132 → 91,928 | 21,856 → 21,719 |
| 2 | 1.824 → 1.822 | 91,852 → 91,832 | 25,800 → 25,733 |

The between-pair spread exceeded the CPU and memory differences
within a pair. There was no repeatable increase at startup or idle.

### Visual checks and reproduction

The 16 stock Plasma screenshots were captured with synthetic CPU
data for Intel, AMD one node, AMD several nodes and no sensors.
The cropped Intel window matched the baseline pixel for pixel at
both scales and in both themes. In the no-sensor mockup, Power
sits below Usage and Per core still shows the GHz row. Contact
sheets and raw captures are in `build/amd-temps/`. See
`build/amd-temps/screenshot-paths.txt` for the complete list.

Run from the project root with the recorded Release builds under
`build/release` and `build/amd-temps/base-release`.

```bash
python3 build/amd-temps/sample-pairs.py
python3 build/amd-temps/intel-total.py
python3 build/amd-temps/build-resize-probes.py
bash tests/private-gui-session.sh env QT_SCALE_FACTOR=1 PTM_RESIZE_STEPS=200 PTM_RESIZE_RUNS=5 python3 build/amd-temps/resize-pairs.py offscreen this
bash tests/private-gui-session.sh env QT_SCALE_FACTOR=1 python3 build/amd-temps/resize-pairs.py offscreen amd-32 no-sensors
PTM_BENCH_CORE=3 bash tests/private-gui-session.sh bash build/amd-temps/virtual-resize.sh
PTM_FOCUS=1 python3 build/amd-temps/build-resize-probes.py
bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen QT_SCALE_FACTOR=1 python3 build/amd-temps/resize-focus.py
python3 build/amd-temps/build-probes.py base candidate
bash tests/private-gui-session.sh python3 build/amd-temps/app-measure.py startup
bash tests/private-gui-session.sh python3 build/amd-temps/app-measure.py idle
```

## 2026-12-10, Codex (GPT-6) — CPU temperature colours (decision 32, #190–#194)

Release working tree on `791a9c8` paired against `1084c1d`, with
`-Wall -Wextra -DPTM_BENCHMARKS=ON` on both. Intel Core Ultra 7
270K Plus, CachyOS 7.3.8, Qt 6.12.1, KF 6.32, KWin 6.8.4, powersave
governor. Load average was 1.35 / 1.88 / 1.28 at the start of the
worker run. Each pair used one P-core, CPU 3 for CPU-page probes and
CPU 5 for Applications. Unless specified, pairs ran sequentially with
launch order reversed on alternate pairs. GUI runs used a private
D-Bus session and temporary configuration.

### Worker discovery and CPU-page ticks

Nine pairs per case, 11 fresh collector constructions and first
samples per run, then 1,000 warm ticks at nominal 2 s cadence
without sleeping. Values are medians of run medians in µs. The baseline
uses the identical benchmark tool with discovery allocation counting.
The host's 25 Intel sensors report 85/105 °C. The AMD fixtures have
synthetic limit files and use ordinary file I/O. AMD hardware access
was outside the measurement.

| Workload | Discovery CPU | Discovery wall | Discovery allocations | Steady CPU | Steady wall |
| --- | ---: | ---: | ---: | ---: | ---: |
| Intel Total | 269.78 → 392.28 | 340.22 → 1,757.14 | 1,931 → 2,081 | 19.05 → 18.82 | 20.51 → 20.29 |
| Intel Per core | 298.59 → 418.47 | 303.30 → 1,768.59 | 1,931 → 2,081 | 23.33 → 23.19 | 24.73 → 24.70 |
| AMD k10temp Tdie | 28.05 → 28.18 | 28.20 → 28.36 | 215 → 215 | 1.87 → 1.88 | 1.97 → 1.99 |
| AMD zenpower Tctl | 28.05 → 28.21 | 28.21 → 28.34 | 215 → 215 | 1.87 → 1.87 | 1.98 → 1.98 |
| AMD pre-Zen k10temp | 26.74 → 26.79 | 26.90 → 26.91 | 196 → 196 | 1.87 → 1.87 | 1.97 → 1.98 |
| AMD zenpower, two nodes | 43.83 → 43.78 | 43.97 → 43.92 | 335 → 335 | 2.44 → 2.44 | 2.55 → 2.55 |

The 50 Intel limit reads added a paired median 1.47–1.48 ms wall time,
about 120–122 µs worker CPU and 150 temporary allocations at discovery.
The paired steady CPU change was −0.12 µs [−0.96, +0.28] for Total
and −0.13 µs [−0.81, +1.02] for Per core. Both builds had zero warm
allocations in all measured rows. Intel retained 28 descriptors in Total
and 52 in Per core. The fixtures retained zero.

### Applications startup and idle

First normal Applications paint was measured offscreen in 21 startup
pairs. Wall time starts at process launch. CPU clocks stop at the first
paint. Times are in ms.

| Metric | Base → tree | Median paired change [range] |
| --- | ---: | ---: |
| Wall | 35.483 → 35.832 | +0.233 [−1.523, +4.313] |
| GUI CPU | 34.463 → 34.532 | +0.080 [−1.502, +3.761] |
| Process CPU | 34.896 → 34.884 | +0.130 [−1.163, +3.830] |

Two idle pairs used simultaneous processes on CPU 5, with the order
reversed in the second pair. Each run warmed for 125 s before the 30 s
interval at the normal 2 s Applications cadence. CPU is the sum of the
thread `schedstat` deltas. Memory is from `smaps_rollup`.

| Pair | CPU %, base → tree | RSS KiB, base → tree | PSS KiB, base → tree |
| --- | ---: | ---: | ---: |
| Base launched first | 1.909 → 1.915 | 82,972 → 82,848 | 20,039 → 19,998 |
| Tree launched first | 1.370 → 1.373 | 82,820 → 82,680 | 21,440 → 21,430 |

Startup and idle differences were within the observed variation.
`ldd` resolved the same runtime libraries in both builds, including
`libKF6ColorScheme.so.6`.

### CPU-page delivery, paint and resize

The resize probe wraps `ptm-resize-bench` with a wide 24-thread preset
and the same numbers and layout in both builds. The normal preset is
41 °C in Details. The warning preset is 105 °C, with one high core and
one critical core. The two warning numbers have the same glyphs in
both builds. Offscreen used seven pairs with 150 one-pixel drag steps
× five repeats. The delivery loop changes usage and drains the event
queue. It records 101 actual widget paints per view per run. All times
are GUI thread CPU in µs.

| Offscreen preset | Total diagonal resize, expanded | Per core diagonal resize, folded | Total delivery | Per core delivery | Per core widget paint |
| --- | ---: | ---: | ---: | ---: | ---: |
| Normal | 438.5 → 441.4 | 340.9 → 343.3 | 74.4 → 72.0 | 77.1 → 75.2 | 44.3 → 44.4 |
| Warning | 439.8 → 441.5 | 343.6 → 343.3 | 74.7 → 74.8 | 77.9 → 78.6 | 44.5 → 45.0 |

Five pairs per preset ran on Wayland in private virtual KWin with
the same drag and delivery counts.

| Wayland preset | Total diagonal resize, expanded | Per core diagonal resize, folded | Total delivery | Per core delivery | Per core widget paint |
| --- | ---: | ---: | ---: | ---: | ---: |
| Normal | 1,155.4 → 1,162.0 | 1,008.2 → 994.1 | 79.6 → 78.2 | 80.5 → 80.0 | 45.5 → 45.4 |
| Warning | 1,158.1 → 1,150.1 | 1,004.3 → 978.9 | 78.5 → 77.9 | 80.5 → 80.8 | 45.6 → 45.9 |

For the warning preset, median paired Per core paint CPU rose
0.6 µs [+0.4, +0.6] offscreen and 0.4 µs [+0.1, +0.8] on Wayland.
The warning glyphs pick a different pen before drawing. Normal
widget paint changed by +0.1 µs [−0.3, +0.5] offscreen and
−0.1 µs [−0.5, +0.5] on Wayland. Raw results include all drag
axes, folded and expanded rail cases, and cold CPU page opening.

The normal native run initially reported +669.5 µs paired GUI CPU
for the first Total to Per core switch. The warning run reported
+7.1 µs [−668.9, +52.8]. Nine focused pairs on P-core 4 measured the
normal switch through the first actual paint at 538.9 → 567.7 µs,
paired +32.2 [−732.7, +607.9]. With a 120 ms gap before switching,
it was 3,026.0 → 3,108.1 µs, paired +324.5 [−1,595.1, +2,065.6].
Both focused runs recorded one window and one viewport paint per
switch, with zero palette events. The initial difference did not
repeat consistently.

A separate nine-pair probe on P-core 4 alternated 84/85 °C in
Details and on one core every update. Total delivery was
82.5 → 87.3 µs, paired +4.7 [+2.2, +13.2], and Per core was
85.5 → 90.2 µs, paired +4.8 [+1.1, +7.3]. These updates apply or
clear the Details palette and change the accessible description.
Stable states skip those writes.

### Focus switching

Seven offscreen pairs used the warning preset and two top-level
windows. Each sample activates the other window, drains events,
reactivates the CPU window, and drains events. The probe checks
the actual active window on both transitions. The table uses
medians of 101 switch pairs per view per run, in µs.

| View | GUI CPU | Wall | Paired GUI CPU change [range] |
| --- | ---: | ---: | ---: |
| Total | 633.47 → 631.18 | 635.24 → 632.86 | −3.22 [−6.67, +4.00] |
| Per core | 452.17 → 450.87 | 453.31 → 452.21 | −1.30 [−5.36, +3.89] |

Median paired allocation counts were unchanged in both views. The
test changed the scheme file path before deactivation and observed
the old Inactive colours on the next paint. Rebuilding the cache on
a palette change then applied the new scheme.

### Visual checks and reproduction

All 56 captures came from the CPU mockup with synthetic CPU readings
and a synthetic system banner. The private virtual KWin captures use
stock Plasma light and dark at 100% and 150%. Both views cover normal,
high, critical, derived, default, AMD default and no sensors. AMD shows
the critical node in Details and has no Per core °C row. With no sensors
Power moves into the Temperature cell. Raw captures and contact sheets
are under `build/temperature-colours/screenshots/` and the complete
capture list is `build/temperature-colours/screenshot-paths.txt`.

Run the saved probes from the project root. The baseline source is a
`git archive 1084c1d` extraction in `build/temperature-colours/base-source`
with the matching `tools/cpu-sample-bench.cpp`. Baseline and candidate
binaries use the same Release flags. The scratch probes reuse their
Ninja compile and link commands.

```bash
area=build/temperature-colours
python3 "$area/sample-pairs.py"
python3 "$area/build-probes.py" resize base tree
for workload in normal hot focus-hot; do
    bash tests/private-gui-session.sh env QT_SCALE_FACTOR=1 python3 "$area/resize-pairs.py" offscreen "$workload"
done
for workload in normal hot; do
    bash tests/private-gui-session.sh bash "$area/virtual-resize.sh" "$workload"
done
bash tests/private-gui-session.sh bash "$area/virtual-first-view.sh"
bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen QT_SCALE_FACTOR=1 python3 "$area/crossing-pairs.py"
python3 "$area/build-probes.py" app base tree
bash tests/private-gui-session.sh python3 "$area/app-measure.py" startup
bash tests/private-gui-session.sh python3 "$area/app-measure.py" idle
python3 "$area/build-probes.py" mockup tree
for theme in light dark; do
    for scale in 1 1.5; do
        taskset -c 16-23 bash tests/private-gui-session.sh bash "$area/capture.sh" "$theme" "$scale" \
            this temp-high temp-critical temp-derived temp-default temp-amd no-sensors
    done
done
python3 "$area/contact-sheets.py"
```

## 2026-12-10, Codex (GPT-6) — CPU collector fixes (#195–#197)

Initial Release baseline at `5a7b507` on P-core 3. The 1,000-tick
warmed medians were 18.76 µs thread CPU and 20.24 µs wall for Total,
and 23.11 µs thread CPU and 24.58 µs wall for Per core. Both views
reported watts on all 1,000 ticks with zero steady allocations.
The raw run is in `build/cpu-audit-195-197/baseline-initial.log`.

Paired the working tree with `5a7b507` in Release using
`-Wall -Wextra -DPTM_BENCHMARKS=ON` for both builds. The host was an
Intel Core Ultra 7 270K Plus on CachyOS 7.3.8 with GCC 16.2.1, Qt
6.12.1 and the powersave governor. Both binaries ran on P-core 3.
The one-minute load average at the run boundaries was 0.80–1.18.

Two batches of 13 base/tree pairs alternated launch order. Each run
measured 11 fresh collector discoveries and 1,000 warmed samples at
nominal 2 s cadence with zero sleep. The benchmark's `Total page` and
`Everything` cases match Total and Per core. Times are in µs.
Per-build numbers are medians of run medians. Paired changes are
candidate minus baseline within each pair.

| View and phase | Thread CPU, base → tree | Paired CPU median [range] | Wall, base → tree | Paired wall median [range] |
| --- | ---: | ---: | ---: | ---: |
| Total steady | 18.892 → 19.008 | +0.119 [−0.747, +0.743] | 20.346 → 20.474 | +0.073 [−0.992, +0.763] |
| Per core steady | 23.239 → 23.410 | +0.201 [−0.169, +0.866] | 24.736 → 24.924 | +0.234 [−0.413, +1.088] |
| Total discovery | 390.816 → 392.315 | +0.707 [−14.025, +25.123] | 1,832.000 → 1,920.460 | +196.680 [−239.340, +675.090] |
| Per core discovery | 420.481 → 422.183 | +2.159 [−8.698, +27.102] | 1,856.530 → 1,911.645 | +45.720 [−711.210, +931.760] |

In 13 control pairs that ran the baseline binary twice, the paired
steady CPU medians were +0.076 µs [−0.263, +0.730] for Total and
+0.224 µs [−0.444, +0.838] for Per core. The paired steady wall
medians were +0.149 and +0.327 µs. The changes are within the
run-to-run variation observed in the control.

Every measured Total and Per core run returned watts on all 1,000
ticks, with zero steady allocations and 28 and 52 retained
descriptors respectively. Zero sleep exercises the warm sensor path.
These are worker timings with live sysfs and procfs data.

Raw logs and the pairing script are in `build/cpu-audit-195-197/`.
To reproduce from the project root with the current Release build:

```bash
area=build/cpu-audit-195-197
mkdir -p "$area/base-source"
git archive 5a7b507 | tar -x -C "$area/base-source"
cmake -S "$area/base-source" -B "$area/base-release" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS="-Wall -Wextra" -DPTM_BENCHMARKS=ON
cmake --build "$area/base-release" --target ptm-cpu-sample-bench
python3 "$area/sample-pairs.py"
python3 "$area/sample-pairs.py" repeat
python3 "$area/sample-pairs.py" control
```

## 2026-12-11, Claude Code (Claude Opus 5.5) — GPU read costs for the GPU page plan

Source reads only, from throwaway C programs (`-O2`), not the app.
RX 9070 XT, kernel 7.3.8-1-cachyos, normal desktop use, not pinned.
`pread` on kept-open files, 100 ms apart, 60 runs (12 at 2 s apart),
`CLOCK_THREAD_CPUTIME_ID`.

| Read | CPU median | Wall median / p95 |
| --- | ---: | ---: |
| `power/runtime_status` | 12.0 µs | 9.0 / 10.1 µs |
| `mem_info_vram_used` | 9.5 µs | 7.2 / 10.9 µs |
| `gpu_busy_percent` | 580 µs | 596 / 943 µs |
| `gpu_metrics` | 555 µs | 561 / 935 µs |
| each hwmon temperature, power, clock or fan file | 452–676 µs | 465–686 / 837–1,516 µs |
| 13 sysfs and hwmon files together | 551 µs | 548 / 757 µs |
| the same 13, 2 s apart | 588 µs | 585 / 790 µs |
| status, `gpu_metrics`, VRAM and GTT, 2 s apart | 617 µs | 614 / 840 µs |

Finding graphics clients through `/proc/<pid>/fd`: 8,968 µs CPU median
for a full walk (86 processes, 3,328 descriptors, 38 DRM), 30 runs.
Re-reading only the 38 known `fdinfo` files: 116 µs. `stat` on the 86
`/proc/<pid>/fd` folders: 54 µs, timed from Python, so an upper bound.

## 2026-12-11, Codex (GPT-6) — decision 33 source probes (#198–#208)

Audit of the plan on `59528d5`. No application code changed. No
before/after app comparison. Linux 7.3.8-1-cachyos HZ=1000, normal
Plasma desktop, 270K Plus, RX 9070 XT, unpinned, load average around
0.4–0.9 (1 min). Probes and logs under ignored `build/gpu-plan-audit/`.

### AMD selected, active, power/control on

GCC 16.2.1 `-O2`, kept-open `pread`, thread CPU and monotonic wall.
The 12 are runtime status, used VRAM, used GTT, GPU and VCN busy,
three temperatures, average power, both clocks and fan. The 13th
is `power1_cap`. The initial sweep checked status and control before
timing. The paired test checked control outside and status inside
each group. Initial rotating sweep of 60 samples per case, 100 ms
between cases, plus 12 at 2 s. Medians and wall p95 in µs.

| Group | CPU | Wall | p95 wall |
| --- | ---: | ---: | ---: |
| Status | 4.8 | 1.9 | 2.0 |
| Used VRAM | 7.8 | 5.1 | 6.3 |
| GPU busy | 208.6 | 205.6 | 999.3 |
| VCN busy | 531.9 | 544.8 | 929.9 |
| All 13 | 849.5 | 863.2 | 1916.1 |
| Status, used VRAM/GTT and gpu_metrics | 573.5 | 571.4 | 925.7 |
| All 13 at 2 s | 812.0 | 820.4 | 1759.1 |

Second run in repeated ABCDDCBA order, 100 observations per case
100 ms apart. Per-file CPU timestamps included, so absolute costs
include instrumentation. Group p95 is sorted element 96 of 100.

| Group | CPU | Wall | p95 wall |
| --- | ---: | ---: | ---: |
| A status + GPU busy | 581.9 | 588.8 | 972.5 |
| B 12 | 622.0 | 628.8 | 979.4 |
| C 13 | 854.3 | 859.0 | 1788.0 |
| D 13 with extra gpu_metrics immediately before busy | 858.7 | 867.9 | 1885.6 |

In C the median CPU slot for busy was 533.9 µs, the following
VCN/temperature/power/clock/fan slots 3.0–3.6 µs each and current
cap 203.1 µs. In D busy fell to 4.9 µs and cap stayed 204.8 µs.
The first sweep's isolated busy reading was unusually cheap. The
paired comparison and firmware paths support batching but not a
universal 0.6 ms cost. The earlier entry does not identify its 13th
path. No claim that an application regressed.

### Intel helper versus passive baseline

`0000:00:02.0`, i915, auto, 10,000 ms autosuspend, perf paranoia 2,
ksystemstats 6.8.4-1.1. A polled runtime status every 100 ms and
sampled active/suspended counters at each boundary. B did the same
with a fresh `/usr/lib/ksystemstats_intel_helper 0000:00:02.0`,
stdout and stderr separated. Start only when naturally active,
terminate the test child on leaving active or at window end. No
DRM node, client scan, clock read or induced Intel wake. ABBAABBA
at 32 s, then BAAB at 38 s. The second series ran without the
AMD benchmark. Same desktop, uncontrolled background work.

| Mode | Active ms by window | Suspended ms total |
| --- | --- | ---: |
| A | 32036, 32030, 32028, 32036, 38046, 38059 | 0 |
| B | 32039, 32039, 32024, 32039, 38052, 38064 | 0 |

204,235 vs 204,257 ms active. The 22 ms difference is elapsed
window length, not a power effect. All 210 helper lines included
Render/Video, all six runs had nonzero Render deltas and the class
4 stderr diagnostic. Child user+system CPU 38.08 ms over 204.26 s
(about 0.019% of one core including launches, excluding parent and
unattributed kernel sampling). No idle baseline with suspension, so
the sleep effect remains unresolved. No Xe helper launched.

### Discovery and hover

`scan.cpp`, GCC `-O2`, fixed set of readable proc directories, 30
runs after one warm-up, 100 ms apart, thread CPU. Median 100
processes, 3,886 FD entries, 64 DRM path matches. Directory stat
346.8 µs and full enumeration with `readlinkat` 9,417 µs. No fdinfo
reads in this probe. These are snapshot costs, not a lower bound
for every machine. Adding one such walk per 10 s to those counts
every 2 s already models about 0.112% of one core before discovery
churn, client reads, helper and painting. The earlier 54 µs count
measurement is not a portable bound.

`hover.cpp` linked the existing header against Qt 6.12.1 Widgets
offscreen with scale factors 1 and 1.5. One paint before and after
natural tooltip expiry, 1 → 0 visible and owned. Width samples in
#207. No GPU page to measure repaint cost, memory or latency yet.

To repeat in the ignored directory on this machine, check the same
PCI bindings and PM settings first. Run `cc -O2 amd.c -o amd` and
`cc -O2 pair.c -o pair`, then `./amd > amd.log` and `./pair > pair.log`.
Build `g++ -O2 scan.cpp -o scan`, run `./scan > scan.log`, then
`python3 results.py` and `python3 pair.py`. Run `python3 trial.py` in
the probe directory and `python3 quiet.py` inside `quiet/` for the
second series. `python3 lifetime.py` checks closed pipes on owned
children. For the tooltip use
`g++ -O2 -fPIC -std=c++20 -I../.. hover.cpp -o hover $(pkg-config --cflags --libs Qt6Widgets)`
and `QT_QPA_PLATFORM=offscreen QT_SCALE_FACTOR=1 ./hover`, then 1.5.

## 2026-12-11, Claude Code (Claude Opus 5.5) — KDE's i915 helper and GPU sleep, power limit (#198–#208)

Kernel 7.3.8-1-cachyos, normal Plasma desktop, i915 `0000:00:02.0`,
`control` auto, 10,000 ms autosuspend, ksystemstats 6.8.4-1.1. Deltas of
`runtime_active_time` and `runtime_suspended_time`. A is nothing running,
B is `/usr/lib/ksystemstats_intel_helper 0000:00:02.0`.

Helper started fresh for every window, 28 s each, in this order:

| Window | Awake ms | Asleep ms |
| --- | ---: | ---: |
| A | 13,300 | 14,702 |
| B | 17,522 | 10,484 |
| B | 17,526 | 10,483 |
| A | 13,973 | 14,037 |
| A | 12,241 | 15,762 |
| B | 17,086 | 10,918 |
| B | 18,017 | 9,992 |
| A | 12,850 | 15,161 |

Mean awake 13,091 ms without and 17,538 ms with it, +4,447 ms.

One helper left running, 60 s windows:

| Window | Awake ms | Asleep ms |
| --- | ---: | ---: |
| A, before | 33,215 | 26,792 |
| B, first 15 s after starting | 11,255 | 3,750 |
| B, next 60 s | 28,859 | 31,149 |
| B, next 60 s | 32,661 | 27,350 |
| A, after (12 s pause first) | 29,293 | 30,713 |

No steady effect was visible, though two windows can't rule out a small
one. **The startup cost is withdrawn:** these windows didn't start at the
same point in the GPU's sleep cycle. Codex's matched runs below found none
(#217).

Steam was closed for all of these (it exited at 21:44:50). It was open
during Codex's runs above, and it uses the Intel GPU here (user), which
fits their zero sleep. With Steam closed and no helper, a later 90 s window
gave 49,425 ms awake and 40,598 ms asleep, with no readable app doing any
work on it.

RX 9070 XT, `pread` on kept-open files, 100 ms apart, 60 runs, two rounds,
thread CPU median: status and busy 518 and 544 µs; the plan's 12 files 637
and 558 µs; with `power1_cap` 977 and 902 µs; `power1_cap` alone 669 and
649 µs.

## 2026-12-11, Codex (GPT-6) — revised GPU plan, phase-matched i915 repeat

Decision 33 working-tree re-check on `59528d5`, findings #209–#218.
No application code changes. Rechecked the preceding paired AMD
and proc measurements. At the paired medians (622 µs for 12 paths,
854 µs including current cap), refreshing the limit in an existing
batch once per minute costs roughly 232 µs per minute extra, or
0.00039% of one core, excluding entry/resume. This is an estimate.
9.0–9.4 ms per full walk gives 0.45–0.47% at 2 s or 0.09–0.094%
at 10 s before helper, rendering and additional validation. These
do not bound wall latency on older cards (see #209). The earlier
R9 report and Linux's 500 ms sleep loop are external evidence.

### i915 sleep with Steam closed

Kernel 7.3.8-1-cachyos, 270K Plus, i915 `0000:00:02.0`, automatic
runtime PM, 10,000 ms delay, Plasma desktop, ksystemstats 6.8.4-1.1.
Steam and other monitors checked absent before and between windows.
No clock, client or DRM reads in this experiment. A sampled runtime
status every 100 ms and active/suspended time at boundaries. B did
the same with `/usr/lib/ksystemstats_intel_helper 0000:00:02.0`.
Waited for suspended and then naturally active each time. Checked
active again before starting each child. Left it running through
subsequent sleep, stopped and reaped only that child at the end.
ABBA, 22:10–22:15 Phoenix time. Times in ms from the device counters.

| Run | First 16 s active | Suspended | Next 45 s active | Suspended |
| --- | ---: | ---: | ---: | ---: |
| A | 11564 | 4499 | 24031 | 21054 |
| B | 11135 | 4933 | 24238 | 20852 |
| B | 11735 | 4337 | 23871 | 21135 |
| A | 13006 | 3060 | 24001 | 21087 |

Steady B minus A mean awake +38.5 ms per 45 s. Early difference
−850 ms per 16 s. Two observations per condition, background wakes
about 22 s apart, timing resolution and scheduler noise. No evidence
for a fixed startup increment in this matched design. It establishes
that suspension occurs with the helper alive here. It cannot establish
zero cost. Both runs produced 62 complete records with increasing time
and the expected class-4 stderr warning. Total child CPU 11.57 ms
over about 122 s (0.0095% of one core, excludes parent and external
kernel work). No child left running.

### Offscreen and source checks

Qt 6.12.1, GCC 16.2.1 `-O2`, default offscreen scale. Tooltip handoff
gave zero Hide events, expiry gave one. The actual nearest-point
helper selected three hidden-only intermediate observations out of
five synthetic points. A finite dummy writer under QProcess with its
parent exiting returned SIGPIPE with ignored disposition reset, exit 0
when the mask blocked SIGPIPE, SIGPIPE with ResetSignalHandlers.
The probe reaped all three writers. No real app crash or Xe run.

Local probes and logs are in `build/gpu-plan-audit/recheck/`. To
repeat on this setup with Steam closed, `python3 compare.py` waits for
natural wakes. For the Qt checks, from that directory build with
`g++ -O2 -fPIC -std=c++20 qtcheck.cpp -o qtcheck $(pkg-config --cflags --libs Qt6Widgets)`,
then `python3 childcheck.py` and `QT_QPA_PLATFORM=offscreen ./qtcheck`.
No GPU page or application performance claim.

## 2026-12-12, Codex (GPT-6) — GPU preflight #226

Source review on `59528d5`. Rechecked the 2026-12-11 AMD probe numbers:
one kept-open status read measured 4.8 µs median thread CPU and 1.9 µs
median wall, versus 622 µs CPU for a 12-file batch in the paired run.
The proposed change adds one status read only on batches with EBUSY
and no EPERM. Those active-card timings do not measure a suspend race.
No code changed or new measurement taken. Step 1 awaits a decision.

## 2026-12-12, Codex (GPT-6) — step 1 baseline

Release on unchanged application sources at `59528d5`, -Wall -Wextra,
benchmarks on. Saved the executable to `build/gpu-step1/app-base`.
Offscreen first-paint probe smoke run on CPU 5, 35.75 ms GUI and
36.48 ms process CPU. No GPU collector, reads from it or GPU paints
in the app. Compare the new standalone path with the 2026-12-11 probes
above (12 reads 622 µs, 13 reads 854 µs CPU). Pair startup and idle
after building. No painting or sampling changes to the running app.

## 2026-12-12, Codex (GPT-6) — GPU step 1 results, decision 33

Working tree on `59528d5`. Linux 7.3.8-1-cachyos, Core Ultra 7 270K
Plus, RX 9070 XT, i915, GCC 16.2.1, Qt 6.12.1, Release -Wall -Wextra
with PTM_BENCHMARKS. Normal desktop, no induced GPU load. Pinned to
CPU 5 except where noted. The final AMD series ran 17:03–17:06 Phoenix
time, 1 min load 0.61 at the start and 0.25 at the end. Builds and
offscreen tests overlapped parts of the run. The desktop and driver
were not isolated. Logs and scratch probes in `build/gpu-step1/`.

### Live source cost

Thread CPU and steady-clock wall in µs, median / nearest-rank p95.
60 observations per phase with 100 ms sleeps or 12 per phase at
2,000 ms (the latter p95 is the maximum). Allocations are glibc
calls, median = maximum in these rows. FDs are the increase at the
end of each phase. First includes constructing a new collector, card
lookup within the supplied PCI directory, label and limit reads and
the initial live batch. Cold runs reuse the OS cache. The last
collector runs both later phases. The due pass advances the injected
clocks by 60 s each tick to isolate a refresh from page-entry lookup.
This is safe here with control on. The tool refuses repeated AMD live
passes without active status and control on.

| Card / gap / phase | CPU µs | Wall µs | Allocs | FDs |
| --- | ---: | ---: | ---: | ---: |
| AMD 100 ms first | 1976.6 / 3418.9 | 2082.6 / 3935.0 | 618 | 13 |
| AMD 100 ms steady | 1348.4 / 1927.0 | 1358.1 / 1931.8 | 0 | 14 |
| AMD 100 ms limit due | 1967.4 / 3177.5 | 1986.8 / 3198.7 | 0 | 14 |
| AMD 2 s first | 2750.5 / 4092.0 | 2803.4 / 4137.3 | 618 | 13 |
| AMD 2 s steady | 1020.0 / 1973.8 | 1036.7 / 2004.1 | 0 | 14 |
| AMD 2 s limit due | 2091.3 / 3230.6 | 2111.4 / 3243.6 | 0 | 14 |
| i915 100 ms status | 14.3 / 20.0 | 16.9 / 23.3 | 0 | 1 |
| i915 2 s status | 14.5 / 35.1 | 16.9 / 41.2 | 0 | 1 |

AMD retains the cap descriptor between refreshes. With low usage it
also reads control after the third low, so steady idle here has 13
reads including control. At high activity before the forced check
it has 12. The extra cap query when due makes 14 at idle. No AMD
quiet or unavailable results. The i915 2 s pass used CPU 6 alongside
the first AMD series, 6/12 status ticks asleep. At 100 ms on CPU 5
it was 60/60. No helper, engine, clock, process or other Intel device
reads by the collector. This only checks status sampling.

The 2 s steady median is about **0.051% of one core** at that cadence,
before drawing or any other sampling. The measured limit increment
at 2 s is about 1.07 ms per minute using the difference of medians.
The plan's 0.55–0.65 ms steady and 0.2–0.35 ms increment were optimistic
for today's conditions. The earlier 12/13-file probes also omitted
control. These are new standalone costs. Nothing calls this code in
the app.

### Separating collector and source time

- A separate `--timed` pass brackets each pread with thread CPU reads.
  At 100 ms, steady CPU 910.9 µs with 17.0 / 26.4 µs median / p95
  outside pread, limit due 1770.8 with 19.0 / 24.8 outside. At 2 s,
  steady 886.2 with 18.0 / 49.8 outside and limit due 1693.5 with
  21.0 / 27.2 outside. The remainder includes clock and probe overhead.
  These are separate runs, so do not subtract from the main table.
- `direct.cpp` used the benchmark's injected operations to record the
  exact steady descriptor order and alternate a direct read of the same
  descriptors with the collector. It checked active and control on first,
  status first in each batch. Three runs of 60 pairs per case, alternating
  order, 100 ms sleeps. CPU medians in µs, direct / collector. Steady
  829.8 / 814.4, 816.2 / 842.6, 901.8 / 907.8. Limit due 1762.5 /
  1774.7, 1736.8 / 1783.5, 2190.6 / 1870.2. Median within-pair CPU
  deltas were −10.7, +40.9, +1.7 steady and +86.5, +31.2, −63.6 due.
  No stable difference resolvable against that variation.
- `replay.cpp` on CPU 6 timed 31 blocks of 10,000 ticks after warmup
  with the default clock. Desktop fixture files 1.459 µs per tick,
  same values copied from memory instead of pread 0.192 µs. Inside a
  quiet window 0.155 and 0.061 µs respectively. Zero allocations in
  every block. This isolates the collector, parsing and snapshot cost
  for hot inputs without the live driver's wait or long gaps.

### Fixtures

1,000 samples per phase, no sleep. Steady median / p95 µs.
For the quiet case 998/1,000 ticks were inside the window. The one
window setup allocated 62 times to relist disconnected connectors,
allowed by the handoff. The replay check above isolates quiet ticks.
The broken fan fixture supplies malformed data every time.

| Fixture | CPU | Wall | Allocs median / max | FDs |
| --- | ---: | ---: | ---: | ---: |
| Old AMD without metrics | 1.224 / 1.279 | 1.333 / 1.386 | 0 / 0 | 11 |
| Integrated AMD, input power only | 1.008 / 1.034 | 1.115 / 1.141 | 0 / 0 | 10 |
| Full AMD | 1.395 / 1.416 | 1.503 / 1.525 | 0 / 0 | 14 |
| Broken fan | 1.981 / 2.030 | 2.092 / 2.143 | 0 / 0 | 13 |
| Auto with connected display | 1.483 / 1.501 | 1.591 / 1.610 | 0 / 0 | 15 |
| Auto, disconnected | 0.227 / 0.240 | 0.334 / 0.347 | 0 / 62 | 16 |

### Live value comparison

`--raw` printed the scalar inputs from the same batch as the result.
The collector matched the files, including 17,095,983,104 B total,
971,595,776 B used and 48,181,248 B GTT, and a 304 W current cap.
Immediately afterwards `amdgpu_top --json --no-pc -n 1` (0.11.5-1.1)
showed 16,304, 926 and 45 MiB respectively, consistent with truncation.
Both showed 0% graphics and media, 32/34/32 °C, critical 110/110/108 °C,
0/96 MHz and 0 RPM. Average power was 9 W then 11 W, different
samples. Only the reference tool opened the AMD device. No nvtop,
load generator or change to power settings. No live laptop sleep or
other AMD generation available.

### Applications and startup

The baseline and rebuilt Release executables byte-match, SHA-256
`3f15b6c197fb4f1ae6da140386ca3dccbc69f2234ab20424c53c00eec6d861e4`.
The static archive contributes no GPU code without a caller. Offscreen
Breeze in a private bus, isolated config and unique display names,
CPU 5. A scratch preload probe queued a callback on the first top-level
paint and closed the app cleanly. Across 21 alternating pairs, process
start to callback wall median 44.81 → 44.55 ms, GUI CPU 42.91 → 42.75 ms,
process CPU 43.72 → 43.55 ms. No claim of a speedup.

Two concurrent baseline/tree pairs in reversed launch order, 125 s
warmup then 30 s at 2 s cadence. CPU from summed thread schedstat
over elapsed time, RSS/PSS from smaps_rollup in KiB.

| Pair | CPU % of one core | RSS | PSS |
| --- | ---: | ---: | ---: |
| A | 0.380 → 0.382 | 90448 → 90208 | 26875 → 26726 |
| B | 0.396 → 0.389 | 90168 → 90048 | 26755 → 26753 |

No repeatable increase. GPU sample-to-screen latency and interaction
cost apply once there is a page. No new UI, idle work or timer here.

### Reproduction

From the project directory, configure Release with PTM_BENCHMARKS on.
Use the local PCI slot for the Intel placeholder, without printing it.
The scratch scripts and raw logs remain in ignored `build/gpu-step1/`.

```bash
area=build/gpu-step1
bench=build/release/ptm-gpu-sample-bench
taskset -c 5 "$bench" --raw 1 10
bash "$area/live.sh"
taskset -c 5 "$bench" --device i915 "$INTEL_PCI" 60 100
taskset -c 6 "$bench" --device i915 "$INTEL_PCI" 12 2000
python3 "$area/fixtures.py"
for name in old integrated fan desktop connected quiet; do
    taskset -c 5 "$bench" --root "$area/$name" 1000 0
done
taskset -c 6 "$area/replay" "$PWD/$area/desktop"
taskset -c 6 "$area/replay" "$PWD/$area/quiet"
taskset -c 5 "$area/direct"
bash tests/private-gui-session.sh python3 "$area/app.py" startup
bash tests/private-gui-session.sh python3 "$area/app.py" idle
```

## 2026-12-12, Claude Code (Claude Opus 5.5) — GPU step 1 re-measured

Release with benchmarks, RX 9070 XT, desktop in normal use (4–6% usage,
27 W, memory at 456 MHz), load 0.3. `plain` is a small C program that reads
the same 12 files. Alternating, thread CPU, median / p95 in µs.

| Run | Plain reads | Collector, steady | Collector, limit due |
| --- | ---: | ---: | ---: |
| 100 ms, not pinned | 724 / 982 | 737 / 1,017 | 902 / 1,898 |
| 100 ms, CPU 5 | 643 / 1,002 | 550 / 962 | 921 / 2,267 |
| 100 ms, not pinned | 671 / 1,037 | 724 / 1,057 | 879 / 1,899 |
| 100 ms, CPU 5 | 586 / 954 | 519 / 962 | 844 / 1,572 |
| 2 s, not pinned | 691 / 986 | 681 / 1,003 | 1,050 / 2,049 |

The collector adds nothing measurable to the plain reads. Zero steady
allocations. In all 420 plain batches only the first sensor read was slow,
so the driver's table lasts the whole batch.

Steady is 0.52–0.74 ms here against Codex's 1.02 ms at 2 s. Codex's card
was in a deeper idle (0% usage, 9–11 W, memory at 96 MHz), so the driver
may take longer to answer then. That wasn't tested separately. Either way
it's 0.03–0.05% of one core at a 2 s update.

## 2026-12-12, Codex (GPT-6) — audit of #228–#231

Same working tree collector on `59528d5`. No code change. Repeated
Release fixture checks pinned to CPU 5, load 0.33, 1,000 steady samples
per fixture with no sleep. Thread CPU median / p95 in µs.

| Fixture | CPU | Allocations median / max |
| --- | ---: | ---: |
| old | 1.292 / 1.325 | 0 / 0 |
| desktop | 1.422 / 1.440 | 0 / 0 |
| quiet | 0.220 / 0.233 | 0 / 62 |

998/1,000 quiet ticks, consistent with the earlier window setup count.
The #228 sleeping ticks and #229 empty tick each read only the status
through the fixture hook. Filesystem identity checks bypass that hook.

```bash
for name in old desktop quiet; do
    bwrap --ro-bind / / --dev /dev --proc /proc --tmpfs /sys --tmpfs /tmp -- \
        taskset -c 5 build/release/ptm-gpu-sample-bench --root "$PWD/build/gpu-step1/$name" 1000 0
done
```

Reviewed Claude's live 2 s medians (691 µs plain, 681 µs collector)
against the earlier paired descriptor replays. Both support no consistent
difference above run variation. The fixed 12-file comparison does not
cover every branch, e.g. a policy read after three lows. No new live
measurements or evidence isolating power state as the cause of the spread.

## 2026-12-12, Codex (GPT-6) — GPU #228–#231

Before edits, Release on `59528d5` plus step 1 (`gpudata.cpp` 86072b38),
RX 9070 XT, ordinary desktop, load 0.22–0.84. Unpinned
`ptm-gpu-sample-bench 12 2000`, 12 samples per phase. Steady thread CPU
median/p95 564/917 µs, wall 569/925 µs, 13 descriptors, zero allocations.
Last sample 7% usage, 29 W, 456 MHz memory. Release fixtures on CPU 5,
1,000 samples, zero gap, steady CPU median/p95 in µs before edits.
Desktop 1.415/1.442, old 1.223/1.248, quiet 0.219/0.233, sleeping
1.263/1.309, desktop with −5000 m°C edge 1.970/2.074.

Rebuilt from 8142634a. Compared the saved and rebuilt benchmarks in
alternating order on CPU 5, ten pairs per fixture. Median of each run's
steady median/p95, thread CPU in µs. The same 1,000 ticks and zero gap
as above. Local script `build/gpu-228-fix/paired.py` uses
`taskset -c 5 "$bench" --root "$fixture" 1000 0`. Sleep and subzero use
copies of the desktop fixture with only the indicated field changed.

| Fixture | Before | After |
| --- | ---: | ---: |
| Desktop | 1.407 / 1.430 | 1.403 / 1.512 |
| Old card | 1.224 / 1.276 | 1.216 / 1.240 |
| Quiet | 0.218 / 0.231 | 0.218 / 0.233 |
| Suspended | 1.254 / 1.308 | 1.256 / 1.304 |
| Edge −5000 m°C | 1.951 / 2.011 | 1.429 / 1.530 |

The first desktop p95 increase did not repeat in 40 more alternating
pairs (1.407/1.433 → 1.402/1.431). Valid negative readings now keep the
descriptor open and avoid a retry. No steady allocations except the
existing connector scan on window setup (62 maximum, 998 quiet ticks).
A separate wake probe at 10.1 s changed from one status read to 13 reads
including the fresh limit, as required after confirmed sleep. The two
unconfirmed cases still read status only.

The Release app SHA-256 still matches the step 1 baseline above
(`3f15b6c1…`). The collector has no caller, so the earlier Applications
idle, RSS/PSS and first-paint measurements apply to the identical binary.
There is no GPU sample-to-screen path yet. Live `--raw 1 0` and the next
`amdgpu_top --json --no-pc -n 1` (v0.11.5, already active AMD card
with runtime control on) agreed on 38/40/40 °C edge/junction/memory.
Raw limits and the reference tool agreed on 110/110/108 °C.

**Live steady reads.** Repeated in reverse order. All four unpinned
2 s runs used 12 samples per phase, 13 steady descriptors and zero steady
allocations. Last samples 7–8% usage, 29–30 W, 456 MHz memory. Normal
desktop with the suites and some compilation overlapping the first
post-change run. Load up to 1.32. Median/p95 in µs.

| Order | CPU before | CPU after | Wall before | Wall after |
| --- | ---: | ---: | ---: | ---: |
| Before then after | 564 / 917 | 567 / 933 | 569 / 925 | 574 / 936 |
| After then before | 508 / 1824 | 581 / 957 | 518 / 1849 | 587 / 966 |

Both live medians were higher after the change (+3 and +73 µs). The
second old run also had the slowest tail. At this sample count p95 is
the maximum. The two new medians are about 0.029% of one core at 2 s.

After the suites finished, `taskset -c 5 "$bench" 40 100`, load
0.62–0.74, showed steady CPU median/p95 in µs of 577/850 → 586/963,
then 597/943 after vs 654/1060 before in reverse order. Zero steady
allocations. 13–14 descriptors depending on whether the control file
was needed. The old runs bracket the new ones here. The variation in
live results and the paired fixtures do not establish a consistent added
collector cost. Keep the higher 2 s readings in view for page budgeting.

## 2026-12-12, Codex (GPT-6) — GPU audit recheck #232–#238

Release on 59528d5 plus step 1, gpudata.cpp 8142634a. No production
changes. CPU 5, load 0.54–0.58, three runs of 1,000 steady ticks with
no sleep. Median of run medians and p95s, thread CPU in µs. Isolated
fixtures with separate device and driver links, usage 5%, video 0%,
one disconnected output. Each row changes only the stated settings.

| Case | CPU median / p95 | Allocations median / max | FDs added |
| --- | ---: | ---: | ---: |
| Desktop, control on | 1.419 / 1.442 | 0 / 0 | 14 |
| Auto, delay −1 ms | 10.977 / 11.224 | 62 / 62 | 16 |
| temp1_crit denied | 1.885 / 1.959 | 0 / 0 | 14 |
| temp1_crit invalid | 2.039 / 2.095 | 0 / 0 | 14 |

Reproduce from the project root with the local ignored fixtures.
Avoid copying absolute symlinks that still point to the original tree.

```bash
for name in baseline negative denied invalid; do
    bwrap --ro-bind / / --dev /dev --proc /proc --tmpfs /sys --tmpfs /tmp -- \
        taskset -c 5 build/release/ptm-gpu-sample-bench \
        --root "$PWD/build/gpu-review-check/$name" 1000 0
done
```

This reproduces Gemini's #234 and #237 costs. The extra 9.56 µs is
about 0.00048% of a core at 2 s, plus repeated allocations. The driver
cost on a laptop with negative delay remains unknown. For #238 the
fixture showed no cap reads while metrics lookup was denied and one
on recovery. No live GPU, GUI or system suspend measurement this pass.

## 2026-12-12, Codex (GPT-6) — GPU fixes #232–#234 and #236–#238

Before edits, same Release collector 8142634a and fixtures as the preceding
audit. Baseline CPU medians 1.419 µs desktop, 10.977 µs negative delay,
1.885 µs denied limit and 2.039 µs invalid limit. Saved the benchmark
and app under ignored build/gpu-232 for paired comparisons.
RX 9070 XT before, 12 samples per phase 2 s apart, unpinned, desktop
load 0.22. Steady CPU 711/1056 µs, wall 715/1077 µs median/p95,
13 descriptors, zero steady allocations. Last sample 7%, 29 W.

After edits (c98d921a), same benchmark `ptm-gpu-sample-bench 12 2000`
on the already active AMD card with runtime control on. Steady CPU
722/945 µs, wall 729/959 µs, 13 descriptors and zero allocations.
Last sample again 7%, 29 W, 456 MHz memory. Load about 1 with test
suites running. Median +11 µs and p95 −110 µs. With only 12 samples
p95 is the maximum. Median CPU about 0.036% of one core at 2 s.

Ten alternating pairs with the preceding fixture command, CPU 5, same
1,000 steady samples per run. Local `build/gpu-232/paired.py` uses the
saved and rebuilt Release binaries. Median of run medians/p95 in µs.

| Fixture | CPU before | CPU after |
| --- | ---: | ---: |
| Desktop | 1.407 / 1.430 | 1.419 / 1.441 |
| Negative delay | 10.935 / 11.172 | 1.607 / 1.640 |
| Denied critical limit | 1.833 / 1.882 | 1.421 / 1.442 |
| Invalid critical limit | 2.049 / 2.112 | 1.422 / 1.471 |
| Quiet window | 0.218 / 0.232 | 0.219 / 0.233 |
| Connected display | 1.497 / 1.621 | 1.509 / 1.529 |

Negative delay dropped from 62 allocations each tick to zero. No other
steady allocations except the existing connector scan during quiet
window setup (62 maximum, 998/1,000 quiet). Forty more alternating
pairs showed desktop 1.413/1.440 → 1.420/1.449 and connected display
1.502/1.546 → 1.510/1.538. Small consistent median cost of 7–12 ns
on these fixtures with the new state checks. No new steady file reads.
The Release application still byte-matches the original 3f15b6c1 binary.
The earlier idle, RSS/PSS and startup measurements apply unchanged.
The data layer has no caller or GPU sample-to-screen path yet.

Additional RX 9070 XT runs pinned to CPU 5, load about 1, suites
overlapping. `taskset -c 5 "$bench" 40 100`, old/new/new/old, gave
steady CPU medians 436/530/655/221 µs. To locate the difference,
`taskset -c 5 "$bench" --timed 20 100` in the same order gave
427/640/630/410 µs total and 17.2/13.0/13.7/10.4 µs outside pread.
After the suites, reversing order to new/old/old/new gave
540/649/596/389 µs total and 12.4/11.5/19.1/14.9 µs outside pread.
The larger differences occurred inside reads and reversed with run
order. No consistent live effect isolated. All live steady passes
had zero allocations.

## 2026-12-12, Codex (GPT-6) — GPU step 2 height checkpoint (#244)

Working tree on 59528d5, step 1 Release objects, load 0.47. Private
offscreen Qt, Breeze, two synthetic GPU names on the Memory fixture,
four-row opening target. Scratch layout in the real AboutWindow stack
with a combo above the header, graph titles, two three-line plot minima,
time caption, six large-column lines and seven normal small-column lines.
Network spacing is 4 px between sections and 2 px between detail rows.
No extra allowance for wrapped values. Dimensions in logical pixels.

| Noto Sans | Opening | Stack space | Existing all-page minimum height | GPU layout height | Window after adding GPU | GPU height with zero spacing |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 10 pt | 883×396 | 292 | 465 | 362 | 883×466 | 338 |
| 14 pt | 883×490 | 372 | 619 | 506 | 883×624 | 482 |

Direct opening and visiting all existing pages first gave the same
final sizes. Reproduce locally with `bash build/gpu-step2/run.sh` and
`ALL_PAGES=1 bash build/gpu-step2/run.sh`. Logs direct.log and all.log
in that ignored directory. This is a layout feasibility probe, not
a finished page. No app changes or GPU sampling. Page cost, screenshots
and live checks pending the layout decision.

## 2026-12-12, Codex (GPT-6) — GPU step 2

Before edits, saved Release step 1 binary and sources in build/gpu-step2.
Private offscreen Breeze, load 0.4, CPU 5, ptm-resize-bench 50 3 network.
Folded vertical/horizontal/diagonal 263.8/257.5/278.7 µs. Network paint
16.8 µs, hover 1.6 µs. Opening sizes above. No GPU page on this baseline.

### Step 2 measurements, 2026-12-12, Codex (GPT-6)

Private D-Bus, offscreen Qt 6.12.1, Breeze, Release, same Step 1 baseline
as above. Raw probes and logs below are under ignored build/gpu-step2.
Host load 3.75 at the second start. Builds, tests, nested previews and
other desktop activity overlapped. These are comparisons on a busy host.

**Idle.** idle.py and idle.so opened one instance per page and variant,
using separate session names, sampled /proc task schedstat and switches,
then smaps_rollup. See final-idle.log, seconds
96–186, just before the rail icon correction. CPU as % of one core.
RSS and PSS in KiB reflect shared libraries across concurrent instances.
The hidden worker exited before this interval. Discard its negative
first-window delta from summing only threads still present.

| Page | Step 1 CPU | Step 2 CPU | GUI | Worker | Switches/90 s | RSS | PSS |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Applications | 2.1433 | 2.2234 | .0368 | 2.1865 | 367 | 90740 | 17217 |
| Processes | 2.1738 | 2.0856 | .0517 | 2.0339 | 301 | 91736 | 17576 |
| CPU Total | .0565 | .0552 | .0420 | .0133 | 206 | 91020 | 17011 |
| Memory | .0550 | .0547 | .0418 | .0129 | 164 | 92828 | 18519 |
| Network | .0531 | .0544 | .0334 | .0210 | 136 | 93144 | 18694 |
| GPU AMD | — | .0864 | .0358 | .0506 | 145 | 92696 | 18493 |
| GPU Intel status | — | .0194 | .0093 | .0101 | 135 | 92732 | 18461 |
| GPU hidden | — | 0 | 0 | 0 | 0 | 92740 | 18462 |

The first paired run (idle.log) had .0832/.0211/0% for AMD/Intel/hidden
and .0644% on CPU Total. Applications and Processes varied substantially
with PSS walks. The new GPU path doesn't run on either. No consistent
change across the other pages established from these two runs.

**Cost per update.** cadence.sh links a probe into the Release window
objects and calls collect serially with 2 s between calls, discarding
the first in each group. Nine RX 9070 XT samples per mode gave medians
of 924 µs regular vs 749 µs GPU-only (individual ranges 254–2943 and
154–1106 µs). Independent runs, so their difference includes driver
variation. In the tight loop with cached sensor reads, 18.9 vs 2.8 µs,
Intel 14.6 vs 0.3 µs. Zero steady malloc-family calls in both modes
on both cards, excluding Qt task scheduling. See cadence.log and probe.log.
First GPU open through offscreen paint 3.34 ms wall, Intel switch 1.19 ms,
AMD return 1.93 ms. With an injected 250 ms read, switching away returned
in 1.00 ms and the replacement sample and paint completed in 254 ms.
Destruction waited 254 ms in the existing worker join. A blocked kernel
read still delays exit until it returns.

**Opening and layout.** Alternating CPU 5 launches to first paint via
step 1 paint.so, repeat.sh, 24 pairs. Median GUI CPU 44.24 → 47.29 ms,
process CPU 44.99 → 48.02 ms. Ten earlier pairs gave 44.78 → 47.57 ms
GUI. This repeatable ~3 ms startup cost needs user acceptance. The
sixth rail item and theme lookup run on startup, the page and collector
do not. No separate attribution within Qt icon lookup. With the same
two-card fixture as #244, opening 883×396 → 883×451 and 883×490 →
883×609 at 10/14 pt. Visiting every other page first gives 883×465
and 883×619, unchanged by GPU (icon-direct.log, icon-after.log).

**Rendering.** Same CPU 5 benchmark as above, 50 steps × 3. Network
folded vertical/horizontal/diagonal 265.2/257.9/277.7 µs, paint 17.0 µs.
GPU folded 291.9/296.3/318.8 µs, expanded 417.6/368.3/406.7 µs,
or 3.50–5.01% GUI at 120 steps/s. GPU has two graph rows and three
series. With 241 synthetic points at 499 ms (a full ring), median sync
29.7 µs, through paint 140.8 µs, graph paints 38.4 µs. Moving linked
hover including flush 79.9 µs, repeated same position 3.5 µs. A still
pointer needs no polling. See icon-resize-gpu and icon-resize-network.

### Step 2 review measurements, 2026-12-12, Claude Code (Claude Opus 5.5)

Release, offscreen, user's KDE theme, CPU 5. The sanitizer and no-libudev
suites were running on other cores.

**Startup**, 12 alternating pairs, step 1 → step 2, whole process:
instructions 462.97 → 472.23 M (+2.0%), CPU 38.73 → 39.41 ms. Instruction
counts varied by under 1 M per side, so the earlier ~3 ms was mostly clock
speed. See `build/claude-gpu-review/start.log`.

**Idle at 2 s**, one live window, 39.9 s per page, two rounds, % of one core:

| Page | Round 1 | Round 2 |
| --- | ---: | ---: |
| GPU (AMD) | .0538 | .0863 |
| CPU | .0382 | .0548 |
| Network | .0409 | .0523 |

### GPU #245–248, 2026-12-12, Codex (GPT-6)

Before editing, saved the step 2 tree on 59528d5 and Release executables
in build/gpu-245. Prior baseline above, 472.23 M instructions, 39.41 ms
process CPU, 29.7 µs GPU sync and 140.8 µs through paint.

**Paired Release measurements.** The saved step 2 build → decision 34
and #246–247, on the Core Ultra 7 270K Plus, offscreen, KDE platform
theme, load average 1.04 / 0.74 / 0.84 at start. Two idle GPU windows
were running. Reproduce from the project root with
`bash build/gpu-245/bench.sh` and `python build/gpu-245/stats.py`.
Raw logs and the scripts below are in `build/gpu-245/`.

- Startup, 24 pairs on CPU 5 with starting order reversed each pair.
  Median whole-launch user instructions (perf cpu_core/instructions/)
  **470.94 → 459.32 million** (−2.47%). Median CPU through first paint
  (step 1 paint.so) **39.77 → 39.01 ms** process, 38.73 → 38.01 ms GUI.
  Whole-launch task-clock 93.88 → 92.25 ms includes worker activity
  during the 50 ms post-paint hold and shutdown. See start.log.
- GPU rendering, five pairs of `ptm-resize-bench 50 3 gpu` on CPU 5.
  Median µs per step, vertical / horizontal / diagonal, expanded
  410.6 / 414.3 / 440.3 → 409.2 / 409.4 / 433.5, folded
  332.4 / 341.5 / 364.4 → 331.3 / 337.3 / 360.8. With 241 points,
  sync 35.1 → 35.1 µs, through paint 151.7 → 151.0, graph painting
  35.5 → 35.5, moving hover 91.9 → 92.0 and repeated hover 3.6 → 3.7.
  Hover ranges overlap. See gpu-245-[1-5].log and release-[1-5].log.
- Idle, two simultaneous private offscreen windows on the RX 9070 XT
  at 2 s. Run with `bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME=kde python build/gpu-245/idle.py`.
  Two 90 s periods after 6 s warmup, including concurrent build/test
  activity. CPU as % of one core from schedstat, process / GUI / worker
  0.0801 / 0.0546 / 0.0255 → 0.0778 / 0.0533 / 0.0245, then
  0.0769 / 0.0462 / 0.0308 → 0.0694 / 0.0387 / 0.0307.
  Context switches 103 → 96 and 138 → 136. Final RSS / PSS in KiB
  88728 / 22480 → 88192 / 22269. One paired observation, with driver
  variation and shared pages. See idle.log. No sampling changes.

### Step 2 fixes, startup, 2026-12-12, Claude Code (Claude Opus 5.5)

Same setup as the review measurements above, 12 alternating pairs, step 1 →
current: instructions 462.89 → 460.62 M, process CPU 39.55 → 39.33 ms.

## 2026-12-12, Codex (GPT-6) — GPU step 3

Before edits, ef2e917 Release, offscreen, load 0.43, RX 9070 XT.
build/gpu-step3/base 5 2000 0 in tests/private-gui-session.sh,
20 steady regular collect calls at 500 ms spacing with the existing
2 s task, median CPU 838.17 µs, zero counted allocations, Settings
302.73 µs. CPU 5 ptm-resize-bench 50 3 gpu, 241 points, sync 28.7 µs,
through paint 131.4 µs. Paired runs below.

Paired runs against ef2e917, Core Ultra 7 270K Plus, RX 9070 XT and
i915, Qt 6.12.1 offscreen. Private test bus, Release with benchmarks,
-Wall -Wextra. Load 0.79 at the first idle launch, about 1–3 later.
Builds, tests and previews overlapped some periods. Intel runtime status
varied between suspended and active. No helper or load on that card.
The Intel page shows the step 2 placeholder. Scripts, binaries and raw
logs below are local to build/gpu-step3.

**Actual page timers.** run.py with base and probe linked to the Release
window objects, 36 s warmup then two 60 s periods, simultaneous windows.
From the project root run
`bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen python build/gpu-step3/run.py`.
CPU is schedstat % of one core, process / GUI / pooled worker. Switches
sum voluntary and involuntary counts over both periods. Memory is final
RSS / PSS KiB from smaps_rollup, affected by sharing. See idle.log.

| Page | Seconds | Process | GUI | Worker | Switches | RSS / PSS |
|---|---:|---:|---:|---:|---:|---:|
| AMD base | 2 | 0.0751 | 0.0586 | 0.0165 | 181 | 74784 / 13907 |
| AMD | 0.5 | 0.3714 | 0.2317 | 0.1396 | 748 | 74752 / 13824 |
| AMD | 1 | 0.1667 | 0.1163 | 0.0504 | 373 | 74592 / 13860 |
| AMD | 2 | 0.0655 | 0.0504 | 0.0151 | 185 | 74700 / 13845 |
| AMD | 5 | 0.0324 | 0.0198 | 0.0125 | 75 | 74408 / 13847 |
| Intel base | 2 | 0.0272 | 0.0147 | 0.0126 | 183 | 76172 / 15366 |
| Intel | 0.5 | 0.0924 | 0.0379 | 0.0545 | 724 | 76176 / 15364 |
| Intel | 1 | 0.0475 | 0.0215 | 0.0259 | 363 | 76072 / 15351 |
| Intel | 2 | 0.0282 | 0.0152 | 0.0129 | 183 | 76148 / 15358 |
| Intel | 5 | 0.0134 | 0.0083 | 0.0051 | 72 | 76200 / 15351 |
| CPU Total | 0.5 | 0.2825 | 0.2130 | 0.0694 | 921 | 72900 / 12388 |
| CPU Total | 1 | 0.1377 | 0.1049 | 0.0327 | 493 | 73116 / 12366 |
| CPU Total | 2 | 0.0712 | 0.0534 | 0.0178 | 250 | 73184 / 12361 |
| CPU Total | 5 | 0.0258 | 0.0194 | 0.0064 | 90 | 73252 / 12422 |

Paused and hidden on **both** cards had zero timer ticks and worker CPU.
In the last 60 s all four had **zero process CPU and zero switches**.
In the first 60 s each had three GUI switches (0.00029–0.00036% CPU),
also three on both hidden baseline windows. A second 60 s sample
(quiet.py, bus disabled, 50 s warmup) also had three switches on each,
including both hidden controls. Whole-process silence depends on the
measurement window. Paused / hidden RSS and PSS were 74792 / 13798 and
74732 / 13820 AMD, 76072 / 15302 and 76132 / 15327 Intel. No GPU pause
choice exists on the base. Tests count dispatched work and file reads.

At 0.5 s the first 328 timer gaps per card (first/probe-{5,6}-500)
were min / median / max 498.67 / 500.02 / 501.15 ms AMD and
498.50 / 500.10 / 525.88 ms Intel. 172 / 201 exceeded nominal by any
amount, 4 / 13 by over 1 ms and 0 / 9 by over 5 ms. None over 750 ms.
The second run had 239 / 240 gaps, maxima 525.43 / 501.19 ms. These
are QTimer deliveries, including initial alignment, before worker cost.

Other pages at 2 s, base → candidate process %, same 120 s run.
Applications 2.1056 → 2.1114, Processes 2.3156 → 2.2325, CPU Total
0.0706 → 0.0712, Memory 0.0586 → 0.0590 and Network 0.0654 → 0.0703.
Per-period ranges overlap. CPU Total at 0.5 / 1 / 5 s was
0.3122 / 0.1425 / 0.0328 on the base. No change to those sampling paths.

**Startup and painting.** bench.sh, stats.py, CPU 5. In 24 alternating
pairs median process CPU to first paint 38.404 → 38.343 ms, GUI
37.525 → 37.426 ms, whole-launch user instructions 460.93 → 461.08 M.
Five pairs of ptm-resize-bench 50 3 gpu, median µs per expanded
vertical / horizontal / diagonal step 349.9 / 350.7 / 371.9 →
352.1 / 350.4 / 372.9, folded 286.0 / 289.9 / 309.2 →
286.1 / 288.4 / 308.3. 241 points, sync 30.2 → 29.9 µs, through
paint 132.8 → 132.7, graph paint 34.1 → 34.1, moving hover
80.4 → 80.2, repeated 3.6 → 3.6.

**Opening Settings.** open.sh, 14 alternating pairs on CPU 5, median
of 61 warm openings per window, timer stopped. GUI CPU in µs including
event drain, AMD 215.93 → 225.07, Intel 116.63 → 126.02, CPU Total
188.69 → 188.78. GPU pays about 9 µs once per opening to synchronize
the checked choice and show the additional row and separator. This
measurable cost awaits user acceptance.

**Matched rates.** matched.sh and matched.py, two 35 s periods after
12 s of warmup, concurrent with tests and some measurement work.
The old build only offers 2 s. For this comparison a friend probe set
its sampling cadence and timer directly and restarted sampling. The old
page still labels each point as 2 s. No baseline preference is implied.
The new build used setPageInterval. Cells give process / GUI / worker %
and total switches (matched.log).

| Card | Seconds | Base with timer set by probe | Step 3 | CPU Total process % |
|---|---:|---|---|---:|
| AMD | 0.5 | .2961 / .1966 / .0995, 418 | .2596 / .1530 / .1067, 424 | .2258 |
| AMD | 1 | .1154 / .0817 / .0336, 210 | .1146 / .0772 / .0374, 211 | .0765 |
| AMD | 2 | .0608 / .0446 / .0162, 103 | .0535 / .0395 / .0140, 105 | .0405 |
| AMD | 5 | .0226 / .0184 / .0042, 36 | .0223 / .0169 / .0054, 37 | .0268 |
| Intel | 0.5 | .0737 / .0307 / .0430, 415 | .0731 / .0292 / .0439, 414 | .2258 |
| Intel | 1 | .0251 / .0124 / .0127, 203 | .0366 / .0177 / .0189, 204 | .0765 |
| Intel | 2 | .0183 / .0100 / .0083, 97 | .0180 / .0102 / .0078, 103 | .0405 |
| Intel | 5 | .0114 / .0089 / .0025, 36 | .0125 / .0086 / .0039, 40 | .0268 |

The AMD page can cost more than CPU Total. At 0.5 s, the first run's
difference was 0.089 percentage points of one core, 0.070 in the worker.
The matched run's difference was 0.034 points, with the GPU worker
using 0.055 more and GUI using 0.021 less. The old page with the timer
set to 0.5 s also exceeded CPU Total. This is consistent with existing
sensor costs. No evidence of an AMD increase from the cadence plumbing.
Driver load and thread placement vary, so the lower paired AMD figures
are not a claimed speedup.

**Latency and allocations.** latency.sh and repeat.sh, three paired
runs pinned to P-cores 2–5 with assignments swapped, 500 ms. Median
of 40 dispatches through worker completion and offscreen event drain,
including paint, excludes compositor presentation. AMD wall time
1567 → 1548 µs, GUI CPU 711 → 728 µs. Intel wall 456 → 437 µs,
GUI CPU 102 → 97 µs. Separate direct regular collect calls (20 after
two warmups per run and card) had zero counted allocations throughout.
Median worker CPU AMD 648 → 692 µs (ranges 617–673 → 443–774),
Intel 136 → 150 µs (130–143 → 129–180). Ranges overlap. The initial
unpinned-within-set run (lat-*.log) gave wall 944 → 894 µs AMD and
362 → 517 µs Intel. The Intel latency increase did not repeat.

Intel 1 s follow-up (intel.py, intel.log). The matched run's 0.0115
point increase shrank to 0.0007 when each pair shared a P-core.
Four pairs, alternating starting order on CPUs 2–5, two 25 s periods
after 6 s warmup, mean 0.03518 → 0.03586% of one core.

## 2026-12-13, Codex (GPT-6) — GPU step 4a baseline

Before changes, d69f4ef Release, CachyOS 7.3.8, load 1.54, no Steam,
Mission Center or nvtop detected. Saved binaries in build/gpu-step4a.
ptm-gpu-sample-bench --device i915 0000:00:02.0 30 1, pinned CPU
5 / 12, active status only, median 7.56 / 1.67 µs CPU, zero steady
allocations. Offscreen ptm-resize-bench 50 3 gpu on CPU 5, 241 AMD
points, sync 28.6 µs, through paint 131.3, graph paint 37.8, moving
hover 74.3, repeated 3.2. Paired measurements follow below.

## 2026-12-13, Codex (GPT-6) — GPU 4a, Intel app readings

Working tree against d69f4ef. Logs, copied base binaries, scripts and
scratch probes in build/gpu-step4a. Release -O3 -Wall -Wextra, same host
as above. Live i915 0000:00:02.0 and amdgpu 0000:04:00.0, xe fixtures
only. No synthetic Intel workload. The desktop stayed in use. The
sampling and window tests used offscreen Qt. Several checks overlapped
with builds and CTest, so small differences need a repeat before drawing
conclusions.

**Runtime power.** sleep.py, sleep.log. Four alternating periods using
deltas of runtime_active_time and runtime_suspended_time in ms. Closed
means no test app, open means one Intel page at 2 s. No other test page
or helper ran during this series. Steam, Mission Center and nvtop were
not running. The second open period included tooltip caching and the
unknown-topology fallback added after the first. The i915 sleep rules
were the same for both.

| Page | Active ms | Suspended ms | Awake |
|---|---:|---:|---:|
| Closed | 67151 | 53049 | 55.87% |
| Open | 61308 | 58836 | 51.03% |
| Closed | 67222 | 52978 | 55.93% |
| Open | 65125 | 54673 | 54.36% |

No increase observed. This doesn't prove zero cost or exclude a brief
wake. Xe power behaviour is covered only with fixtures.

**Leave and quit.** leave.cpp, leave-{base,probe}.log. Eight switches
and eight window destructions per build on CPUs 2–5. On the base the
worker notifies the GUI at the status read, the only Intel operation.
On 4a it notifies after reaching the 200th link. Page selection took
542 → 595 µs median wall, 540 → 585 µs GUI CPU. Through settling the
CPU page, 3960 → 3925 µs wall. Destruction including worker wait took
589 → 787 µs wall, 441 → 463 µs GUI CPU. All 16 cancelled walks stopped
at link 200. This measures cancellation between files, not a kernel
read already in progress.

**Live readings.** compare.py ran ptm-gpu-sample-bench --raw --device
i915 0000:00:02.0 14 2000 alongside the separately approved comparison
attempt, during the paired idle run. First awake sample 8.33 ms CPU,
169 allocations, three additional kept descriptors. No initial engine
rates, then 0% usage and video, shared 0 bytes and clock 0 Hz when
awake. Five sleeping ticks. Steady 10.53 ms median, 16.52 ms p95,
0 allocations maximum (comparison.log). No busy workload tested.
KDE ksystemstats 6.8.4-1.1 could not open an event (helper.log).
The session has NoNewPrivs=1 and no effective capabilities, the helper
has cap_perfmon=ep and perf_event_paranoid is 2. No privilege changes
attempted. Neither nvtop 3.4.0 nor Mission Center 1.2.0 was open.
No side-by-side result.
KDE helper comparison **not measured: sandbox (NoNewPrivs)**.
Claude Code will compare during review. See AUDIT.md for the command.

**Full scans.** cost.sh, scan.cpp, native.log. CPU 5 is a P-core and
12 an E-core per cpu_core and cpu_atom cpus. Before each run, 107
readable process fd folders with 4865 / 4859 files, loads 0.77 / 0.65.
Base steady status-only CPU 10.19 / 15.31 µs (45 samples, 50 ms).
On this i915 only, starting when already active, the scratch probe
advanced both clocks by 2 s every 50 ms to time full walks. Excluded
initial discovery and ticks without a walk. Included checks, parsing
and any clock read. Counts from the link and fdinfo hooks, allocations
from the glibc interposer. The 50 ms spacing is for timing only.

| CPU | Walks | Median links | Intel fdinfo | Median CPU / wall ms | Max allocations |
|---|---:|---:|---:|---:|---:|
| 5 | 45 | 4871 | 11 | 7.78 / 7.80 | 0 |
| 12 | 24 | 4972 | 11 | 11.40 / 11.45 | 0 |

**Open window.** run.py, idle.log, summary.py. Concurrent pairs at
every rate under offscreen Qt. Load 3.95 at launch, 34 probe windows
including the other pages. Warmup 36 s, two 60 s periods. CPU from
thread schedstat deltas as % of one core. RSS and PSS in KiB from
smaps_rollup after the second period. Both periods and all 68 rows
completed. The launcher was interrupted during the final wait, after
the measurements. No test processes remained. Context switches are
summed over 120 s. Three switches per paused or hidden process in
the first minute, zero in the second, no worker CPU in either.

| Intel interval | Base process | 4a process / GUI / worker | Switches base → 4a | RSS / PSS base → 4a |
|---|---:|---:|---:|---:|
| 0.5 s | .0761 | .5898 / .0775 / .5123 | 726 → 775 | 67552 / 15636 → 66080 / 14125 |
| 1 s | .0369 | .4662 / .0354 / .4308 | 369 → 443 | 67300 / 15610 → 65780 / 14082 |
| 2 s | .0205 | .3715 / .0204 / .3511 | 181 → 184 | 67228 / 15588 → 65732 / 14087 |
| 5 s | .0121 | .1703 / .0105 / .1598 | 72 → 75 | 67520 / 15608 → 65708 / 14073 |
| Paused | .0002 | .0002 / .0002 / 0 | 3 → 3 | 67448 / 15565 → 66036 / 14105 |
| Hidden | .0001 | .0001 / .0001 / 0 | 3 → 3 | 67252 / 15554 → 65976 / 14063 |

The Intel placeholder previously read status alone. The worker now
walks readable descriptors while awake and when needed to account
for work before i915 slept. The 0.5 s page costs more than the
2 s page despite the same scan gate. It still dispatches four times
as many status, CPU and Memory samples and redraws two graphs. The
worker also varies with scheduling, scan cost and sleep timing. The
1.5 MiB PSS decrease didn't reproduce in the pinned repeat below.

AMD at 0.5 / 1 / 2 / 5 s, process CPU .3218 / .1458 / .0707 / .0296
→ .3325 / .1468 / .0724 / .0347%. At 2 s, worker .0159 → .0174%,
RSS/PSS 65892/14079 → 65712/14115. Paused and hidden below .0004%
per period. At 2 s Applications 2.3305 → 2.4163%, Processes 2.1939 →
2.1062%, CPU Total .0651 → .0578%, Memory .0481 → .0479%, Network
.0526 → .0542%. Other pages have no Intel scan or new sampling path.

**Delivery.** interact.sh, lat-*.log. CPUs 2–5, 40 regular 2 s
dispatches through worker completion and offscreen event drain
including paint, no compositor presentation. Median wall / GUI µs
AMD 1759 / 871 → 1525 / 769, Intel 589 / 114 → 8963 / 425.
The extra Intel time includes both the walk and replacing a static
message with graphs. Direct worker calls at 500 ms (20 after warmup)
had zero counted allocations in all four runs.

**Startup and AMD paint.** bench.sh, stats.log. Load 0.50 at start.
CPU 5, 24 alternating pairs, median CPU to first paint 38.60 →
38.66 ms process, 37.75 → 37.73 ms GUI. Whole-launch user instructions
458.59 → 458.65 M. Five pairs of ptm-resize-bench 50 3 gpu with
241 AMD points. Median expanded vertical / horizontal / diagonal GUI
µs per step 409.6 / 409.5 / 433.7 → 409.3 / 411.1 / 433.4, folded
330.6 / 338.1 / 359.9 → 332.8 / 337.7 / 359.6. Sync 34.9 → 35.0,
through paint 149.9 → 151.4, graph paint 35.6 → 35.5, moving hover
92.0 → 91.5, repeated 3.6 → 3.6. Small shifts include extra card
and tooltip state handling in the common page. No new startup I/O.

**Repeat and Intel interaction.** repeat.py, repeat.log, reverse launch
order with paired windows sharing a P-core (Applications 2, AMD 3,
Intel 4), two 40 s periods after 10 s warmup. Applications at 2 s
1.5048 → 1.5227%, a much smaller spread than the first run. The
Applications worker does no GPU sampling. AMD at 0.5 / 2 / 5 s
.2212 / .0500 / .0160 → .2185 / .0508 / .0158%, no consistent
increase. Intel .0569 / .0135 / .0049 → .3709 / .2436 / .0814%.
Intel at 2 s RSS/PSS 66332/15319 → 66176/15312 KiB. No savings
claimed. Both comparisons include other running probes and real
i915 sleep. The lower CPU time here is consistent with the smaller
inventory and P-core placement.

Offscreen Intel mockup, scratch intel-resize.cpp based on resize-bench,
50 steps × 3, CPU 5, three runs, 60 points, two graphs. Median sync
23.8 µs, through paint 108.9, graph paint 13.5. With the pointer moving
one pixel per step the nearest point often stays the same at 2 s,
median 3.0 µs, repeated 2.5. First run expanded vertical / horizontal /
diagonal 291.8 / 282.9 / 302.6 µs, folded 212.4 / 212.4 / 231.3.
The old Intel message has no plots or linked hover to compare.

### GPU 4a live comparison, 2026-12-13, Claude Code (Claude Opus 5.5)

`ptm-gpu-sample-bench --raw` next to KDE's helper under load on the i915 GPU,
results in `AUDIT.md`. Scans under load, unpinned: 11.2–11.5 ms median CPU,
13.2 ms p95. Allocations 0 median, at most 4 when apps came and went.
Scripts: `cmp.py`, `cmp2.py` in `build/claude-gpu-review`.

## 2026-12-13, Codex (GPT-6) — GPU #256–#258 baseline

Reviewed step 4a working tree on d69f4ef, gpudata.cpp 48c0ffd9 and
gpuclients.cpp 784e31b3. Release -Wall -Wextra, benchmarks on.
Before fixes, build/gpu-256/measure.py before (baseline.log), pinned
i915 scans with 80 readable processes and 3286 descriptors counted
before the run, load 1.10. Median CPU over 30 full warm walks each
5.020 ms on P-core 5, 7.144 ms on E-core 12, zero allocations.
Same scan probe as 4a, injected 2 s increments and 25 ms real gaps,
excluding ticks without walks. No extra load on the GPU.

### Paired scans after #256–#258

Same probe against the saved Release library and the fixes (gpudata.cpp
740692cf, gpuclients.cpp 62049ba3). Six pairs alternating order, 30 warm
walks per batch, 180 per build and core. Arrow Lake i915, load 0.96–1.18
with tests running. Usually 99 readable process fd folders, 3468–3480
median links per batch and five Intel fdinfo reads. Values below are
medians of batch medians. Ranges give the lowest and highest batch CPU
medians. All 720 warm walks had zero counted allocations.

| Core | CPU ms before → after | CPU range ms before → after | Wall ms before → after |
| --- | --- | --- | --- |
| P 5 | 5.507 → 5.406 | 4.205–5.716 → 4.379–5.710 | 5.526 → 5.428 |
| E 12 | 6.774 → 6.826 | 6.112–7.186 → 6.497–7.365 | 6.806 → 6.852 |

The E-core increase of 0.052 ms was within run-to-run variation. The
P-core moved in the other direction. No consistent change in scan cost.
The i915 engine count uses the directory listing already read at discovery.

To isolate the two client paths, repeated with one process and five
fixture clients. Eight pairs per core, alternating order, 12 warmups
then 600 scans per case. CPU in µs, zero counted warm allocations.

| Case | P 5 before → after | E 12 before → after | Fresh usage readings per 600 |
| --- | --- | --- | --- |
| All readable | 10.178 → 10.182 | 15.314 → 15.186 | 600 → 600 |
| One denied twice every three scans | 9.620 → 9.587 | 14.549 → 14.469 | 200 → 400 |
| One backward every other scan | 10.157 → 10.122 | 15.340 → 15.175 | 300 → 600 |

Local reproduction from the project root with saved probes in
`build/gpu-256/` (paired.log, fixed.log, stats.log). The accelerated
clock measures scan cost only. The earlier 4a end-to-end numbers stand.
The user considered and declined skipping repaints. At 0.5 s the entire
GUI thread used 0.0775% of one core and repaints advance the timeline.

```sh
d=build/gpu-256
python3 "$d/measure.py" before after after before before after after before before after after before > "$d/paired.log"
bash "$d/fixed.sh" > "$d/fixed.log"
python3 "$d/stats.py"
```

## 2026-12-13, Codex (GPT-6) — GPU step 4b baseline

Unchanged fdc0957, Release with benchmarks, build/gpu-step4b/base.
Reference before edits from the 4a and #256–258 logs above, i915 at
2 s 0.3715% of one core, P-core walk 5.406 ms, zero warm allocations,
0.5 s GUI 0.0775%. Paired runs to follow.

### GPU 4b measurements, 2026-12-13, Codex (GPT-6)

Working tree on fdc0957. CachyOS, Core Ultra 7 270K Plus, i915 at
0000:00:02.0 and RX 9070 XT, Qt 6.12.1, GCC 16.2.1. Xe fixtures only.
All logs and scratch probes below live under `build/gpu-step4b/`.
`original/` and `before/` are a git archive of fdc0957 and its isolated
Release build. Discarded an earlier in-tree baseline build that overlapped
header edits. `bench/` is Release with PTM_KDE_LIBEXECDIR pointing to
`fake/`, containing the compiled test helper under KDE's i915 filename.
The normal Release build has the empty default. No real KDE helper run.

**Open window.** `idle.py`, `idle.log`. Same offscreen window probe linked
against both builds, concurrently, 40 s warmup then 120 s by thread
schedstat. RSS and PSS from smaps_rollup at about 160 s. Load 1.55 to
1.53, development and test activity during the run. Context switches
(voluntary plus involuntary) are a proxy for wakeups. Percentages are
of one core. The 4a baseline has Apps only. Each cell below gives app
CPU %, RSS/PSS in KiB and switches per 120 s. Last column is separate.

| Interval | 4a Intel | 4b Apps only | 4b Whole card | Fake child |
| --- | --- | --- | --- | --- |
| 0.5 s | 0.48061, 74940/14121, 865 | 0.49610, 74876/14100, 884 | 0.21870, 75012/14084, 885 | 0.00115, 4140/251, 120 |
| 1 s | 0.35436, 74920/14101, 533 | 0.38189, 74788/14079, 406 | 0.17242, 74996/14103, 484 | 0.00125, 4112/255, 120 |
| 2 s | 0.34987, 74748/14084, 183 | 0.28398, 74992/14078, 252 | 0.12792, 74940/14120, 350 | 0.00132, 4064/254, 120 |
| 5 s | 0.11195, 74840/14114, 86 | 0.14617, 74776/14075, 76 | 0.08886, 75144/14138, 217 | 0.00126, 4272/256, 120 |
| Paused | 0.00011, 74896/14090, 3 | 0.00012, 74904/14070, 3 | 0.00008, 74816/14037, 3 | none |
| Hidden | 0.00010, 74804/14077, 3 | 0.00009, 74876/14044, 3 | 0.00010, 74972/14058, 3 | none |

| Other views | 4a | 4b |
| --- | --- | --- |
| Applications 2 s | 1.69320, 73360/12848, 1011 | 1.70219, 73220/12818, 522 |
| Processes 2 s | 1.96067, 74004/13185, 216 | 1.79725, 74292/13084, 579 |
| CPU 2 s | 0.05638, 73108/12667, 277 | 0.05803, 73120/12640, 283 |
| Memory 2 s | 0.04872, 75040/14189, 213 | 0.04713, 75160/14189, 210 |
| Network 2 s | 0.05272, 75392/14352, 188 | 0.05597, 75520/14327, 184 |
| AMD 0.5 s | 0.27777, 74860/14121, 750 | 0.26986, 74824/14093, 762 |
| AMD 1 s | 0.12819, 74888/14096, 388 | 0.12313, 74752/14080, 364 |
| AMD 2 s | 0.06321, 74552/14105, 183 | 0.06391, 74892/14086, 186 |
| AMD 5 s | 0.02623, 74648/14099, 72 | 0.02474, 74880/14080, 75 |
| AMD Paused | 0.00013, 74632/14084, 3 | 0.00013, 74976/14048, 3 |
| AMD Hidden | 0.00010, 74584/14067, 3 | 0.00011, 74740/14061, 3 |

The fake emits a baseline then one record per second, even in sleep.
It neither opens counters nor exercises the permissions of KDE's helper.
Whole card walks clients for memory about every 10 s while awake. Apps
only can walk about every 2 s and both now read the clock at each awake
tick. Runtime power phase and the number of files visited affect these
figures. Faster and slower Apps runs both occurred. Hidden and Paused
had no surviving helper. No claim of a real helper saving from this run.

**GUI and worker.** `lat.sh`, `lat-{before,bench}-{5,6}`, `lat-bench-7`.
Forty regular 2 s dispatches through offscreen paint, then 20 warm
collector ticks at 500 ms, medians in µs. No counted C++ allocations
in those warm worker samples. Delivery includes event-loop polling and
is not a physical display measurement. CPU in the last column mixes
scan and quiet ticks and is not the cost of a full scan.

| View | Dispatch to paint wall | GUI CPU | Warm worker CPU |
| --- | ---: | ---: | ---: |
| AMD 4a | 1903.71 | 1016.31 | 719.91 |
| AMD 4b | 1851.52 | 957.63 | 719.25 |
| Intel 4a | 6127.17 | 498.16 | 250.57 |
| Intel Apps only | 6058.27 | 447.86 | 309.30 |
| Intel Whole card | 927.86 | 462.01 | 105.44 |

`start.log`, 15 starts while already awake, median 0.118 ms wall and
0.037 ms GUI CPU to return from start, 0.784 ms wall to first line,
0.215 ms for destruction of the running owner. `menu.py`,
`interaction.log`, alternating order, pinned CPU 5, 16 launches per
build, 9 Whole card launches with a running child. Startup through
first event processing was 20.895 → 20.764 ms CPU for the paired
Apps runs. Settings CPU for the first popup and median of repeated
opens (31 total), then wall time to return from leaving and from
destroying the window on alternating launches, all in ms.

| View | First Settings | Reopen | Leave | Quit |
| --- | ---: | ---: | ---: | ---: |
| Intel 4a | 0.424 | 0.171 | 2.652 | 0.693 |
| Intel Apps only | 0.487 | 0.179 | 2.685 | 0.509 |
| Intel Whole card | 0.525 | 0.175 | 2.530 | 0.748 |

Median RSS and PSS growth at first and repeated opens was 0 KiB in
each series. A separate unpinned Whole card run grew 48 KiB RSS at
first open. The extra menu and radio actions are built on first Intel
Settings use. Quit includes bounded child cleanup. Costs await review.
The first idle and latency runs preceded the delayed-first-line and
cadence fixes, menu resync and retiring pipe drain. The interaction
repeat used the updated build.

**Runtime power.** `sleep.py`, `sleep.log`, `sleep2.log`, `sleep3.log`.
Each 61 s window started just after a natural suspended → active
transition, polling runtime_status every 25 ms beforehand. Read the
differences of i915 runtime_active_time and runtime_suspended_time
in ms. The closed comparison had no task manager probe. Order was
closed, Apps only, fake Whole card, fake Whole card, Apps only,
closed. An interrupted third window was discarded and rerun from a
new transition. The first Apps run overlapped builds, tests, menu
probes and preview activity. The two Whole card runs and later Apps
run used the refreshed build. There was no forced wake.

| Mode | First awake / asleep ms | Second awake / asleep ms | Awake fractions |
| --- | ---: | ---: | --- |
| Closed | 36448 / 24752 | 37402 / 23798 | 59.56%, 61.11% |
| Apps only | 49425 / 12018 | 37308 / 23450 | 80.44%, 61.40% |
| Whole card with fake | 40402 / 20794 | 36154 / 24667 | 66.02%, 59.44% |

The GPU slept in every window. The higher first Apps result did not
repeat. These runs cannot isolate the app's effect or measure PMU cost.

**Wakeups and validation.** `wakeup-probe.log` records denied access
to the kernel sched_wakeup tracepoint. Direct scheduler wakeups
not measured: sandbox. In addition to the 120 child context switches
in 120 s at every active interval, a separate strace of the same
fake child showed 12 completed 1 s sleeps before the closed pipe
ended the process (`fake-wakes.log`). The comparison script below
matched all eight active fake samples, 35% Render and 20% Video
(`fake-video.log`, `fake-match.log`). The handoff explicitly reserved
KDE's helper for Claude Code. This shell showed NoNewPrivs 0, so the
previous sandbox restriction was not independently reproduced.

**Reverse order repeat.** `repeat.py`, `repeat.log`. Updated build,
same collection method, reversed build order, other pages launched
first. Load 0.97 to 0.53. A previous attempt ended before the second snapshot and was discarded.

| Interval | 4a Intel | 4b Apps only | 4b Whole card | Fake child |
| --- | --- | --- | --- | --- |
| 0.5 s | 0.45489, 74848/14162, 797 | 0.46301, 74644/14163, 796 | 0.23801, 74928/14185, 884 | 0.00145, 4264/260, 120 |
| 1 s | 0.39731, 74512/14166, 377 | 0.37840, 74464/14111, 375 | 0.16871, 74884/14164, 485 | 0.00235, 4256/255, 121 |
| 2 s | 0.33467, 74672/14134, 219 | 0.34642, 74704/14148, 193 | 0.10858, 74708/14188, 330 | 0.00152, 4208/255, 120 |
| 5 s | 0.13691, 74624/14190, 74 | 0.12300, 74564/14148, 82 | 0.08262, 74624/14183, 193 | 0.00132, 4260/259, 120 |
| Paused | 0.00010, 74492/14115, 3 | 0.00010, 74624/14096, 3 | 0.00009, 74712/14118, 3 | none |
| Hidden | 0.00006, 74620/14118, 3 | 0.00007, 74512/14115, 3 | 0.00006, 74636/14121, 3 | none |

| Other views | 4a | 4b |
| --- | --- | --- |
| Applications 2 s | 1.59355, 72960/12865, 301 | 1.47625, 73216/12854, 715 |
| Processes 2 s | 1.78134, 73956/13121, 309 | 1.83278, 73928/13109, 249 |
| CPU 2 s | 0.06200, 73308/12736, 272 | 0.06181, 72960/12684, 265 |
| Memory 2 s | 0.04215, 75072/14231, 200 | 0.05089, 74916/14264, 222 |
| Network 2 s | 0.04430, 74976/14371, 182 | 0.04976, 75068/14338, 181 |
| AMD 0.5 s | 0.30221, 74576/14173, 760 | 0.30290, 74636/14135, 738 |
| AMD 1 s | 0.14012, 74688/14130, 376 | 0.13403, 74628/14131, 366 |
| AMD 2 s | 0.06147, 74592/14133, 185 | 0.06023, 74616/14117, 180 |
| AMD 5 s | 0.02935, 74540/14160, 76 | 0.02954, 74536/14165, 73 |
| AMD Paused | 0.00008, 74468/14101, 3 | 0.00007, 74580/14108, 3 |
| AMD Hidden | 0.00006, 74796/14115, 3 | 0.00010, 74648/14142, 3 |

At 2 s the updated build used 0.10858% plus 0.00152% for the fake
child, versus 0.34642% Apps only and 0.33467% on 4a. Only the 0.5 s
Apps increase repeated across all four active Intel interval pairs
(+0.008 and +0.015 percentage points), consistent with more frequent
clock reads. Network also rose by 0.003 and 0.005 percentage points.
There is no Intel lookup or child on Network and these runs cannot
separate that small difference from background variation. No claim
of identical performance on unrelated pages.

### Claude Code follow-up on i915

Real helper CPU, memory, wakeups, sleep and video comparison **not measured: sandbox**.
Use the normal Release target, not the fake-path bench build. The scripts below
are in the ignored measurement folder on this machine. Run each command from
the project root in Bash outside Codex. Check that the second card is still
i915 at 0000:00:02.0. Keep other monitors and Steam closed for idle and
sleep. Wait for natural wakeups. Do not force the GPU awake. Xe fixtures only.

```bash
cd /home/pieman/Files/Archive/projects/platinum-task-manager/platinum-tm
d="$PWD/build/gpu-step4b"
grep NoNewPrivs /proc/self/status
grep '^PTM_KDE_LIBEXECDIR:PATH=$' build/release/CMakeCache.txt
readlink /sys/bus/pci/devices/0000:00:02.0/driver
bash "$d/link.sh" real "$PWD/build/release"
python3 "$d/idle.py" real > "$d/real-idle.log"
QT_QPA_PLATFORM=offscreen "$d/real-probe" 7 2000 -1 > "$d/real-start.log"
QT_QPA_PLATFORM=offscreen "$d/real-probe" 7 2000 -2 > "$d/real-leave.log"
QT_QPA_PLATFORM=offscreen "$d/real-probe" 7 2000 -3 > "$d/real-quit.log"
python3 "$d/sleep.py" real > "$d/real-sleep.log"
```

Expect four helper rows in real-idle.log. A missing row means the child
wasn't present at the 40 s boundary. Check for a failed start or sleep.
Repeat start/leave/quit during a natural awake period if the log says
asleep or has no start samples. Run the following while video decode is
active on i915. The comparison uses the helper's own cumulative time,
Render and Video at dispatch, with independent integer rounding. This
keeps the intervals aligned without launching a second copy of KDE's
helper. Check that Video shows work and MHz follows the requested
clock when actual is zero.

```bash
cd /home/pieman/Files/Archive/projects/platinum-task-manager/platinum-tm
d="$PWD/build/gpu-step4b"
QT_QPA_PLATFORM=offscreen VIDEO=1 "$d/real-probe" 7 2000 61000 > "$d/real-video.log"
python3 "$d/compare.py" "$d/real-video.log"
```

### GPU 4b with KDE's real helper, 2026-12-13, Claude Code (Claude Opus 5.5)

Release build `b413b471`, offscreen, load 0.2–1.0, no video or other monitor
open. `cost4b.py` in `build/claude-gpu-review`: 45 s warmup, 120 s by thread
schedstat, all windows at once. % of one core.

| Page | App | GUI thread | KDE's helper | Switches in 120 s |
| --- | ---: | ---: | ---: | ---: |
| Whole card 0.5 s | 0.2857 | 0.1171 | 0.0052 | 843 + 120 |
| Whole card 1 s | 0.1696 | 0.0672 | 0.0047 | 470 + 120 |
| Whole card 2 s | 0.1375 | 0.0426 | 0.0052 | 300 + 120 |
| Whole card 5 s | 0.0950 | 0.0237 | 0.0049 | 192 + 120 |
| Apps only 1 s | 0.3342 | 0.0580 | none | 377 |
| Apps only 2 s | 0.3426 | 0.0173 | none | 184 |
| Paused, hidden | 0.0001 | 0.0001 | none | 3 |

The helper's RSS is 4.7 MB. Its PSS can't be read by an ordinary user. Sleep
results are in `AUDIT.md`.

### 2026-12-13, Codex (GPT-6.2) — #265 GPU caption update

Baseline is the accepted step 4b working tree on fdc0957 before the #265
edits. Qt 6.12.1, GCC 16.2.1 Release, offscreen on CPU 5 of the Core Ultra 7
270K Plus. `build/gpu-265/build-probe.py` links separate saved copies of
`gpupage.cpp` into a small widget probe using the Release build commands.
`measure.py` runs 12 pairs with alternating launch order. Each batch warms
2,000 calls, then times 40,000 per case with CLOCK_THREAD_CPUTIME_ID
and CLOCK_MONOTONIC. The full test suites were running concurrently.
Per-call medians and batch CPU ranges follow, in µs.

| Operation | CPU before → after | CPU range before → after | Wall before → after |
| --- | ---: | --- | ---: |
| Refresh Apps only caption after helper failure | 1.554 → 1.571 | 1.507–1.589 → 1.520–1.591 | 1.556 → 1.574 |
| Refresh the paused Apps only caption after selecting Whole card | 1.373 → 1.572 | 1.350–1.394 → 1.522–1.592 | 1.375 → 1.574 |
| Apply a steady Apps only snapshot | 0.370 → 0.371 | 0.363–0.404 → 0.367–0.379 | 0.371 → 0.372 |

The paused caption now formats the retained failure line, accounting
for about 0.20 µs per refresh. The other differences are within batch
variation. Timings cover synchronous widget updates. Physical display
latency was outside this offscreen probe. Commands and raw numbers are in
`build/gpu-265/` (baseline.log, paired.log, captions.cpp, measure.py).

The paired idle probe used one offscreen GPU widget per process, a synthetic
Apps only snapshot every 2 s, 30 s warmup and 120 s of GUI schedstat. CPU was
0.01676% → 0.01655% of one core, RSS 51604 → 51572 KiB and
PSS 11072 → 11057 KiB at 150 s. This isolates the page without
the live worker or helper. Raw results and load are in `idle.log`.

### 2026-12-13, Codex (GPT-6) — #265 audit

Recomputed all six CPU and wall medians from paired.log and confirmed
the table above. Repeated the same Release probes with
`python3 build/gpu-265/measure.py` on CPU 5, 12 alternating pairs,
one-minute load 0.07 → 0.23. Median CPU per call in µs was 1.558 → 1.560
after failure, 1.380 → 1.559 for the paused retry, and 0.370 → 0.373 for
steady application. Only the paused retry had non-overlapping CPU ranges.
The retained line cost 0.179 µs per caption rebuild in this run.
Raw data in `build/gpu-265-audit/repeat.log`. Offscreen widget only.

### 2026-12-14, Codex (GPT-6) — GPU graph fill

Baseline on `f9b9e69`, before changing `gpupage.cpp`. CachyOS kernel
7.3.8, Core Ultra 7 270K Plus, CPU 5 (`powersave`), Qt 6.12.1 and GCC
16.2.1 Release. One-minute load 0.91 at the end. Offscreen at 100% scale,
750 × 555 GPU page, with synthetic samples and a full two-minute history.
The AMD memory plot stays at one-third full. Each paint batch warms 150
renders, then measures 2,500 renders of all visible graphs into a reused
image. Median thread CPU per batch divided by the render count, seven
batches. Intervals determine history density.

| Card | Interval | Points per graph | 5% CPU (µs) | 100% CPU (µs) |
| --- | ---: | ---: | ---: | ---: |
| AMD | 0.5 s | 240 | 54.098 | 54.157 |
| AMD | 2 s | 60 | 44.662 | 44.794 |
| Intel | 0.5 s | 240 | 41.280 | 41.309 |
| Intel | 2 s | 60 | 36.072 | 36.032 |

Raw baseline, probe source and build command are in `build/gpu-graph-fill/`.

Repeating the same renders in seven before/after pairs, alternating launch
order per batch, gave the following CPU medians. One-minute load was
3.65 → 3.43 during the paired run, with the preview captures and test
suites running on cores other than CPU 5. `paired.log` has CPU and wall
times for each batch.

| Card | Interval | 5% CPU before → after (µs) | 100% CPU before → after (µs) |
| --- | ---: | ---: | ---: |
| AMD | 0.5 s | 53.991 → 57.872 | 54.174 → 72.541 |
| AMD | 2 s | 44.949 → 46.872 | 44.894 → 61.475 |
| Intel | 0.5 s | 41.234 → 46.213 | 41.303 → 80.055 |
| Intel | 2 s | 36.051 → 39.431 | 36.094 → 72.685 |

At 5% the extra fill costs 1.9–5.0 µs per repaint. At 100% it costs
16.6–38.8 µs because both polygons shade nearly every pixel. Intel's
two plots were 369 × 423 each, compared with 369 × 183 on AMD.
At two repaints per second the largest added paint cost is about 0.0078%
of one core. These are raster measurements with synthetic samples.

For steady sampling, `periodic.py` ran both Release probes for each
card with staggered 2 s timers on CPU 5, using the same 5% synthetic
readings. After a 30 s warmup it measured 120 s of per-thread schedstat
and read smaps_rollup at about 150 s. The latency column starts at
snapshot application and ends when the widget backing-store update
returns. It averages 77 updates per build over the full run. One-minute
load 3.30 → 1.69.

| Card | Process CPU before → after (% of one core) | RSS before → after (KiB) | PSS before → after (KiB) | Wall to paint before → after (µs) |
| --- | ---: | ---: | ---: | ---: |
| AMD | 0.01790 → 0.01624 | 52628 → 52752 | 11004 → 11057 | 304.0 → 284.9 |
| Intel | 0.01614 → 0.01452 | 52752 → 52880 | 11024 → 11049 | 271.2 → 248.6 |

The periodic results are a single spot check. They include Qt event
delivery and backing-store work. The paint batch isolates the fill cost.
These probes exclude the live collector and measure only to client paint.

The existing AMD GPU resize benchmark uses the gaming preset, a full
history at 0.5 s, and the normal backing store. Offscreen on CPU 5,
`ptm-resize-bench 800 5 gpu` resized by one pixel per step, with five
runs per case. The baseline binary is in `before/` with the previous
`gpupage.cpp` object. The current one is in `build/release/`.

| Axis | Expanded rail CPU before → after (µs/step) | Folded rail CPU before → after (µs/step) |
| --- | ---: | ---: |
| Vertical | 324.8 → 460.4 | 262.1 → 395.2 |
| Horizontal | 306.5 → 395.0 | 281.3 → 369.3 |
| Diagonal | 350.0 → 488.6 | 323.0 → 457.3 |

The expanded diagonal run used 4.20% → 5.86% of one core at 120 steps/s.
With the launch order reversed it was 351.9 → 483.6 µs per step
(4.22% → 5.80%). Paint counts per step matched. On a synthetic snapshot
the median GUI CPU through the backing-store paint was 132.0 → 216.9 µs,
75.1 → 119.7 µs for a changed hover position in the repeat, and
3.3 → 3.5 µs for the same position. See `resize-*.log` and
`resize-repeat-*.log`. The AMD gaming trace is uneven and the resize
steps change plot area. Those workloads exercise the two new translucent
polygon draws beyond the flat-load isolated paint runs above.

### 2026-12-14, Codex (GPT-6) — GPU history on other pages

Before editing code, built `8390645` from git archive under
`build/gpu-history/` (Release, benchmarks, -Wall -Wextra). CachyOS
7.3.8-1-cachyos, Ultra 7 270K Plus, RX 9070 XT and i915, desktop running,
load around 1 before build. Offscreen `before-probe 5 2000 M 0` for M=1,2,
80 calls after 5 warmups at 50 ms spacing, median thread CPU in µs.
Full regular worker including shared reads and GPU page apply before paint
were 643.600 and 63.115 AMD, 189.361 and 26.681 Intel. Zero worker
allocations. Short burst, not representative of sleep or long scan deadlines.
See baseline.log and probe.cpp. KDE's installed helper emitted valid totals
on a natural wake.

**Intel runtime power.** Same method as 4b, using the real
`/usr/lib/ksystemstats_intel_helper`. Started each leg on the first
natural suspended → active transition, no load induced on the GPU.
Read deltas of the PCI device's `power/runtime_{active,suspended}_time`.
`build/gpu-history/sleep.py after`, first closed leg run separately.
Both CPU and GPU at 2 s, CPU visible. Each leg about 61 s.

| State | Active ms | Suspended ms | Awake |
| --- | ---: | ---: | ---: |
| Closed | 37581 | 23619 | 61.41% |
| Recording | 36526 | 25005 | 59.36% |
| Recording | 37634 | 23314 | 61.75% |
| Closed | 36806 | 24395 | 60.14% |

No sustained wake observed. This short comparison cannot exclude small
effects. Probe shutdown hides the window, so the printed helper flag
after quit is zero. The child was present during recording. Raw sleep.log.

**Paired page runs.** The same probe linked against each tree's Release
mockup objects (Qt 6.12.1, KF 6.33, GCC 16.2.1), offscreen with the live
collectors. `idle.py` started 54 windows staggered by 137 ms, in pairs
before → after, first 40 s warmup then 120 s measured. Loads 0.90–1.23
during the measurement. `pairs.json` and `table.py` in the same directory.
App CPU is summed per-thread schedstat time as % of one core. Switches are
voluntary plus involuntary in 120 s. Memory from smaps_rollup at the end,
KiB. The addend is the **real helper**, present in all nine Intel after runs,
with RSS from VmRSS. Its PSS is unavailable (permission denied with
cap_perfmon, user accepted this reporting limit). PSS is always the app's
own. GPU interval 2 s. Last column is median µs from delivery of the
visible page's timer event to completion of the next window update request
(including backing-store paint, excluding compositor and scanout). Latency
uses the whole 180 s run. Never means the GPU page was never visited.

| Visible page and seconds | GPU | CPU % | Switches | RSS KiB | PSS KiB | Tick to paint µs |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Applications 2.0 | Never | 1.7939 → 1.7608 | 284 → 589 | 73468 → 73740 | 12652 → 12683 | 27185.7 → 27597.5 |
| Applications 2.0 | AMD | 1.6777 → 1.7509 | 222 → 380 | 75476 → 75388 | 14207 → 14177 | 25909.5 → 26098.8 |
| Applications 2.0 | Intel | 1.7081 → 1.7528 + 0.0017 | 341 → 522 + 120 | 75564 → 75472 + 4688 | 14173 → 14194 | 35156.5 → 35993.6 |
| Processes 2.0 | Never | 1.5473 → 1.5853 | 683 → 428 | 74396 → 74288 | 12772 → 12804 | 32082.4 → 32397.2 |
| Processes 2.0 | AMD | 1.5830 → 1.6064 | 297 → 379 | 76148 → 76100 | 14329 → 14288 | 32111.5 → 32066.3 |
| Processes 2.0 | Intel | 1.6419 → 1.7086 + 0.0020 | 655 → 467 + 120 | 75844 → 76124 + 4684 | 14293 → 14349 | 33173.8 → 33819.7 |
| CPU 2.0 | Never | 0.0349 → 0.0319 | 262 → 244 | 73416 → 73580 | 12440 → 12449 | 667.9 → 625.4 |
| CPU 2.0 | AMD | 0.0336 → 0.0430 | 245 → 300 | 75336 → 74964 | 13931 → 13907 | 644.0 → 681.3 |
| CPU 2.0 | Intel | 0.0367 → 0.0444 + 0.0024 | 236 → 435 + 120 | 75404 → 75336 + 4676 | 13944 → 13939 | 754.2 → 791.5 |
| Memory 2.0 | Never | 0.0260 → 0.0257 | 210 → 228 | 75420 → 75388 | 14006 → 13998 | 637.0 → 524.2 |
| Memory 2.0 | AMD | 0.0252 → 0.0352 | 223 → 285 | 77072 → 76872 | 15519 → 15481 | 561.4 → 682.7 |
| Memory 2.0 | Intel | 0.0305 → 0.0386 + 0.0020 | 215 → 405 + 120 | 76940 → 77068 + 4676 | 15508 → 15488 | 626.4 → 653.8 |
| Network 2.0 | Never | 0.0437 → 0.0416 | 184 → 184 | 75520 → 75624 | 14142 → 14148 | 869.6 → 854.6 |
| Network 2.0 | AMD | 0.0465 → 0.0496 | 188 → 265 | 77116 → 77176 | 15614 → 15620 | 911.1 → 839.8 |
| Network 2.0 | Intel | 0.0348 → 0.0441 + 0.0023 | 181 → 369 + 120 | 77192 → 77008 + 4672 | 15621 → 15584 | 679.7 → 723.4 |
| CPU 0.5 | Never | 0.1461 → 0.1512 | 980 → 978 | 73508 → 73464 | 12483 → 12458 | 754.3 → 777.1 |
| CPU 0.5 | AMD | 0.1597 → 0.1899 | 978 → 1065 | 75192 → 75320 | 13940 → 13947 | 795.5 → 851.5 |
| CPU 0.5 | Intel | 0.1624 → 0.1788 + 0.0034 | 959 → 1168 + 120 | 75384 → 75304 + 4676 | 13975 → 13932 | 818.3 → 838.9 |
| CPU 1.0 | Never | 0.0760 → 0.0699 | 486 → 490 | 73348 → 73700 | 12485 → 12515 | 735.5 → 720.9 |
| CPU 1.0 | AMD | 0.0751 → 0.0970 | 484 → 591 | 75308 → 75164 | 14005 → 14022 | 797.0 → 770.7 |
| CPU 1.0 | Intel | 0.0738 → 0.0805 + 0.0020 | 500 → 672 + 120 | 75504 → 75500 + 4684 | 13979 → 14025 | 809.9 → 769.2 |
| Memory 0.5 | Never | 0.0960 → 0.0942 | 761 → 764 | 75400 → 75380 | 14081 → 14041 | 522.6 → 521.6 |
| Memory 0.5 | AMD | 0.0982 → 0.1125 | 783 → 884 | 77060 → 77088 | 15557 → 15568 | 529.8 → 519.1 |
| Memory 0.5 | Intel | 0.0965 → 0.1149 + 0.0029 | 788 → 951 + 120 | 77104 → 77232 + 4652 | 15593 → 15595 | 520.7 → 570.9 |
| Memory 1.0 | Never | 0.0526 → 0.0521 | 409 → 415 | 75316 → 75444 | 14058 → 14070 | 550.2 → 530.2 |
| Memory 1.0 | AMD | 0.0525 → 0.0719 | 384 → 501 | 76884 → 77212 | 15536 → 15543 | 546.5 → 515.5 |
| Memory 1.0 | Intel | 0.0501 → 0.0604 + 0.0027 | 403 → 605 + 120 | 76972 → 77112 + 4632 | 15560 → 15554 | 524.6 → 583.1 |

On CPU, Memory and Network at 2 s, the additional CPU was 0.0031–0.0100
percentage points for AMD, 0.0101–0.0116 for i915 including the helper.
At faster settings on CPU and Memory the corresponding ranges were
0.0143–0.0302 and 0.0087–0.0213. These include a separate Qt task for
each due reading, plus pipe delivery and about one wake per second for
the helper. With no GPU visit the six CPU and Memory fast/default pairs
and Network varied by up to 0.0061 points. Applications and Processes
have much larger swings even without a visit. They walk the live process
set, including the other probes. Differences up to +0.0732 points in
these two pages include that variation. No consistent PSS increase.

**Slow file.** `probes.sh`, seven runs each, CPU 5. An injected 30 ms
wait in the first AMD file read signalled the GUI to switch pages or
destroy the window. Medians in µs. Switching back to a previously
created GPU page costs less than opening the CPU page for the first time.

| In flight | Switch call wall / GUI CPU | Through new result and paint | Quit wall / GUI CPU |
| --- | ---: | ---: | ---: |
| GPU → CPU, before | 1991 / 1985 | 33187 | 30971 / 464 |
| GPU → CPU, after | 1984 / 1978 | 33679 | 30858 / 488 |
| CPU with recording → GPU, after | 72 / 72 | 30982 | 31099 / 589 |

The switch returns without waiting on the file. The next task and final
destruction still wait for an in-flight read, as on the GPU page. The
Applications test separately holds the GPU read and checks the updated
memory label before releasing it. No additional concurrent collector.

**Per reading.** `isolated.sh` and `isolated.log` use the same app probe
with GPU-only tasks (no aggregate CPU or memory read) versus history
tasks. CPU 5, two runs per version in ABBA order. Each cell gives the two
medians, µs of thread CPU, 80 measurements each after 5 warmups, 50 ms
apart. Includes live AMD reads or Intel runtime status and actual helper
totals. Short bursts sample different power states and clocks. Some
overlapped test builds. Use the sustained table for overall cost.

| Card | Full worker before | Full worker after | History worker | Full GUI before | Full GUI after | History append |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| AMD | 364.6 / 565.6 | 527.7 / 581.5 | 548.3 / 601.9 | 73.7 / 27.7 | 37.1 / 27.4 | 1.92 / 1.28 |
| i915 | 31.4 / 28.3 | 31.7 / 45.8 | 13.5 / 29.3 | 16.1 / 17.2 | 17.7 / 26.7 | 1.40 / 1.34 |

Zero allocations across the steady history worker and append in all four
batches. The allocation counter covers collection and the history-only
apply, excluding QtConcurrent dispatch, event delivery, child management
and paint. Full AMD workers also had zero. Full Intel workers had 0 or 86
per batch with discovery and memory scans. A separate pass with shared
CPU and Memory reads (`probes.log`) gave 655.6 → 529.2 µs full versus
515.3 µs history AMD, 228.0 → 266.7 versus 14.1 i915. AMD sensor work
dominates even with details skipped. The independent history worker's
roughly 0.55–0.60 ms alone costs 0.027–0.030% of a core at 2 s.

**Reverse launch order.** Repeated all 15 defaults with the new binary
first in each pair, 30 windows, warmup 20 s, measured 120 s. Load
2.61 → 1.37 with test suites also running. Same units, values still
shown before → after. See `reverse/`.

| Visible page and seconds | GPU | CPU % | Switches | RSS KiB | PSS KiB | Tick to paint µs |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Applications 2.0 | Never | 1.7543 → 1.7376 | 213 → 230 | 73712 → 73716 | 13122 → 13150 | 24016.4 → 23884.4 |
| Applications 2.0 | AMD | 1.6694 → 1.7484 | 1068 → 1151 | 75288 → 75376 | 14663 → 14629 | 25084.9 → 24436.8 |
| Applications 2.0 | Intel | 1.6802 → 1.7770 + 0.0022 | 230 → 398 + 120 | 75728 → 75796 + 4688 | 14690 → 14707 | 24914.3 → 24905.9 |
| Processes 2.0 | Never | 1.6677 → 1.5789 | 262 → 251 | 74548 → 74612 | 13428 → 13395 | 33521.4 → 31843.6 |
| Processes 2.0 | AMD | 1.6556 → 1.6753 | 433 → 357 | 76108 → 76228 | 14811 → 14900 | 33126.2 → 32774.7 |
| Processes 2.0 | Intel | 1.5787 → 1.7195 + 0.0031 | 497 → 410 + 120 | 76272 → 76152 + 4688 | 14889 → 14891 | 31904.0 → 34571.0 |
| CPU 2.0 | Never | 0.0297 → 0.0315 | 234 → 240 | 73700 → 73744 | 12941 → 12956 | 745.8 → 786.5 |
| CPU 2.0 | AMD | 0.0318 → 0.0576 | 227 → 327 | 75336 → 75464 | 14464 → 14493 | 769.5 → 786.4 |
| CPU 2.0 | Intel | 0.0333 → 0.0408 + 0.0027 | 238 → 417 + 120 | 75408 → 75536 + 4684 | 14515 → 14454 | 788.4 → 834.7 |
| Memory 2.0 | Never | 0.0263 → 0.0249 | 214 → 202 | 75428 → 75532 | 14521 → 14486 | 609.0 → 623.7 |
| Memory 2.0 | AMD | 0.0321 → 0.0541 | 198 → 322 | 77060 → 77192 | 16020 → 16027 | 780.2 → 718.0 |
| Memory 2.0 | Intel | 0.0327 → 0.0383 + 0.0023 | 208 → 382 + 120 | 77312 → 77428 + 4684 | 16061 → 16035 | 708.6 → 679.6 |
| Network 2.0 | Never | 0.0314 → 0.0354 | 178 → 179 | 75772 → 75748 | 14646 → 14690 | 626.8 → 754.7 |
| Network 2.0 | AMD | 0.0305 → 0.0641 | 181 → 295 | 77228 → 76960 | 16127 → 16088 | 709.9 → 863.9 |
| Network 2.0 | Intel | 0.0316 → 0.0409 + 0.0028 | 175 → 364 + 121 | 77384 → 77496 + 4668 | 16201 → 16204 | 612.8 → 737.4 |

The largest CPU difference was Processes on Intel, +0.1439 points
including the helper. Its tick to paint was 2.67 ms longer, already
before history work on that tick. The never-opened control on the same
page moved −0.0888 points and −1.68 ms. Applications AMD was +0.0790
points but painted 0.65 ms earlier. The client paint numbers vary on the
light pages too (Network in this run +0.128 ms without a GPU visit,
+0.154 ms AMD, +0.125 ms Intel). The two runs do not establish a fixed
latency penalty or prove identical timing. In particular, concurrent
live process sweeps are noisy and a helper adds a process to inspect.

**Isolated follow-up task check.** To distinguish that variation from
the task itself, `after-dispatch` (source `dispatch.cpp`, results
`async.log`) stops the shown page's timer after entry and submits only
the pending history task through `drainSamples()`. Process CPU includes
QtConcurrent dispatch, result delivery and apply using the normal event
loop. 60 iterations after 5 warmups with a 200 ms sleep between calls,
five offscreen windows per card, load around 1, tests also running.
The Intel helper delivered real lines independently. Its own CPU and
between-task activity are excluded here and included in the paired runs.

| Visible | AMD mean µs | i915 mean µs |
| --- | ---: | ---: |
| Applications | 621 | 128 |
| Processes | 551 | 87 |
| CPU | 612 | 136 |
| Memory | 656 | 103 |
| Network | 619 | 103 |

At one task every 2 s this is 0.0275–0.0328% of one core AMD and
0.0043–0.0068% i915 for the app task alone. Neither Applications nor
Processes had a consistently more expensive follow-up. The larger
end-to-end variations on process-walking pages cannot be attributed
to this task alone. A repeat with a fixed process workload would
make smaller differences there easier to distinguish.

### 2026-12-14, Codex (GPT-6) — #272 i915 history cache

Pre-fix working tree on `8390645` including GPU history. Release,
`-Wall -Wextra`, CPU 5, Ultra 7 270K Plus, CachyOS 7.3.8-1-cachyos,
desktop running, load 0.81. `build/gpu-272/bench.cpp` drives the real
collector against an i915 fixture, synthetic Whole card totals and
2 s clock increments. Five runs, each 100 warmups then 30,000 calls per
state. Median thread CPU before editing the worker was 142.983 ns fresh,
135.522 ns unchanged totals and 774.421 ns asleep. Zero allocations.
See baseline.log. This isolates the background reading from the helper,
task dispatch, live hardware and painting.

After the fix, `pairs.py` ran the unchanged probe against both static
libraries for 30 pairs, alternating which went first, pinned to CPU 5.
Load 2.26–2.40 with CTest running. Per-run mean thread ns per reading,
then median across runs. The last column takes paired differences first.
No allocations in any timed batch.

| i915 background reading | Before ns | After ns | Paired difference ns |
| --- | ---: | ---: | ---: |
| New helper totals | 143.97 | 146.64 | +3.01 |
| Same totals (Quiet) | 136.47 | 138.09 | +1.28 |
| Runtime suspended | 764.42 | 765.80 | +1.77 |

The worker now copies two timestamped values when a reading is available.
At two readings per second a 3 ns difference is about 0.0000006% of
one core. The smaller changes include run-to-run variation. No additional
file reads or memory scans. See `build/gpu-272/{link.sh,pairs.py,pairs.log}`.

Live spot check (`live.sh`, `live.py`, `live.json` in the same directory).
Two offscreen Release probes using the same window objects with the saved
before and after data libraries. CPU visible, i915 Whole card recording,
2 s intervals, 25 s warmup and 100 s measured, load 1.38 → 0.87 during
measurement with CTest running. App CPU 0.04545 → 0.04485% of one core,
372 → 343 context switches, RSS 75236 → 75372 KiB, PSS 23198 → 23261 KiB.
Median tick through client paint over the run 975 → 813 µs. Both kept
60 points without helper failure. Real helper CPU 0.00299 → 0.00262%,
100 switches each, RSS 4692 → 4656 KiB, PSS unavailable. One live pair
cannot resolve a few nanoseconds or establish a change in memory use.

### 2026-12-14, Codex (GPT-6) — page pause baseline (#273)

Before source edits, archived 937378d into `build/pause/base` and built
Release with benchmarks and -Wall -Wextra. CachyOS 7.3.8-1-cachyos,
Core Ultra 7 270K Plus, RX 9070 XT, i915, desktop up, load 1.20 before
build and 1.79 after. Offscreen CPU 5. Original GPU history probe
5 2000 1 0, 80 samples after 5 warmups, median worker 399.412 µs and
GPU page apply 60.467 µs before paint, zero worker allocations
(`baseline.log`). The paired window probe in `build/pause/probe.cpp`
and `gui.sh before` measured GUI thread µs for pause / resume / leave
after 5 warmups, 45 iterations, excluding worker and subsequent paint.
CPU 0.810 / 2.949 / 42.111, Memory 0.684 / 3.562 / 43.472, Network
4.371 / 8.100 / 51.285 and AMD GPU 0.772 / 2.744 / 46.926.
See `baseline-gui.log`. Old Paused has no regular worker or paint.

#### #273 paired Release results, 2026-12-14, Codex (GPT-6)

Same host as above, desktop running, Qt 6.12.1. All comparisons below
use 937378d → working tree. The baseline probe links against the archived
tree's Release objects and the other probe against the matching objects
in build/release, including the live collectors. See `build/pause/checked/`
for the final measurements. Offscreen throughout. No induced Intel load.

**Pause, resume and leave.** `gui.sh before` and `gui.sh after`, nine
pairs alternating order, CPU 5, medians of 45 warmed calls per run then
median across runs. The calls include dispatch and copying or freeing
history where applicable. They exclude the asynchronous work and deferred
paint. Leave switches to a warmed CPU page, or Memory from CPU. Load was
falling after the builds, with CTest and the live probes also running.

| Page | Pause µs | Resume at 2 s µs | Leave paused page µs |
| --- | ---: | ---: | ---: |
| CPU | 0.780 → 3.892 | 3.038 → 6.957 | 41.967 → 43.219 |
| Memory | 0.688 → 4.054 | 3.621 → 3.158 | 43.094 → 44.454 |
| Network | 4.561 → 7.678 | 7.963 → 6.936 | 51.106 → 51.992 |
| AMD GPU | 0.793 → 3.104 | 2.740 → 1.968 | 47.191 → 48.751 |

Pausing now queues an immediate seed. CPU and Memory also copy 11,576
and 7,720 bytes respectively. Only the current page retains a copy.
CPU resume restores the live plot and updates the view immediately.
The other pages can reuse the running timer. Small differences include
scheduler and layout variation.

**Shared reading.** `after-probe PAGE 0 0 -2` for PAGE 2 through 5,
CPU 5, ten warmups and 5,000 calls each. The old build ran no task.
Median thread CPU in µs for collect / apply was CPU 12.951 / 0.111,
Memory 13.018 / 0.116, Network 13.008 / 0.111 and GPU 12.906 / 0.111.
Zero allocations across all 20,000 pairs with the glibc hooks in
`tools/allocation-counter_p.h`. This burst measures the reading and
its publication in isolation. It excludes Qt future setup, thread
wakeup, any follow-up GPU task and helper IPC. See `alloc.log`.

**Whole window.** `idle.py` started 33 pairs 125 ms apart with unique
Wayland names. After at least 35 s warmup it measured 121 s of app CPU
(sum of thread schedstat deltas as % of one core) and voluntary plus
involuntary context switches. RSS and PSS are from smaps_rollup at the
end. Addends are the real KDE i915 helper, with RSS from VmRSS.
Helper PSS unavailable, permission denied, checked in `memory.log`.
Both intervals default to 2 s unless marked Paused. Tick to paint is
median wall time from delivery of the timer event through the end of
the next window update request over the 181 s run. It includes client
paint and excludes compositor and scanout. A dash means no measured
tick-to-paint pair. The fake-clock tests also count paints directly.

Never means no GPU visit on the other pages. For the paused GPU page
itself, the probe sets Paused before the first visit so there has been
no GPU sample. AMD and i915 mean the card was selected and sampled
before pausing. Pausing GPU itself suspends both cards' recording.
The hidden runs start with i915 selected. No helper remained in any
hidden or GPU-paused pair.

Final run with CTest in progress. Load fell from 4.54 to 1.06 during
the measurement after the builds. Raw `idle.log`, `pairs.json`, `table.py`
and individual window logs in `checked/`. The helper flag printed on
exit is after Qt hides the window. The process snapshots during the
run show which helpers were active.

**Visible, Paused**

| Page | GPU | CPU % | Switches | RSS KiB | PSS KiB | Tick to paint µs |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| CPU | Never | 0.00015 → 0.01223 | 6 → 189 | 73648 → 73312 | 12248 → 12321 | — |
| CPU | AMD | 0.00020 → 0.03420 | 5 → 305 | 75364 → 75288 | 13755 → 13787 | — |
| CPU | i915 | 0.00014 → 0.02442 + 0.00317 | 5 → 427 + 121 | 75584 → 75200 + 4668 | 13713 → 13791 | — |
| Memory | Never | 0.00016 → 0.01119 | 7 → 180 | 75508 → 75484 | 13775 → 13859 | — |
| Memory | AMD | 0.00015 → 0.03030 | 6 → 311 | 77100 → 77092 | 15280 → 15340 | — |
| Memory | i915 | 0.00014 → 0.02710 + 0.00262 | 6 → 432 + 121 | 77200 → 77164 + 4664 | 15288 → 15354 | — |
| Network | Never | 0.00012 → 0.01277 | 3 → 185 | 75556 → 75584 | 13934 → 13977 | — |
| Network | AMD | 0.00007 → 0.02703 | 3 → 307 | 77372 → 77152 | 15417 → 15454 | — |
| Network | i915 | 0.00006 → 0.02311 + 0.00324 | 3 → 420 + 121 | 77372 → 77248 + 4668 | 15405 → 15479 | — |
| GPU | Never | 0.00011 → 0.01094 | 3 → 184 | 75004 → 75260 | 13718 → 13795 | — |
| GPU | AMD | 0.00011 → 0.01175 | 3 → 180 | 75280 → 75168 | 13749 → 13792 | — |
| GPU | i915 | 0.00010 → 0.01235 | 3 → 180 | 75428 → 75360 | 13732 → 13806 | — |

**Hidden, Paused**

| Page | GPU | CPU % | Switches | RSS KiB | PSS KiB | Tick to paint µs |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| CPU | i915 | 0.00015 → 0.00015 | 5 → 5 | 75524 → 75444 | 13762 → 13775 | — |
| Memory | i915 | 0.00017 → 0.00018 | 6 → 6 | 77004 → 77260 | 15286 → 15322 | — |
| Network | i915 | 0.00008 → 0.00011 | 3 → 3 | 77352 → 77320 | 15440 → 15409 | — |
| GPU | i915 | 0.00013 → 0.00008 | 3 → 3 | 75436 → 75380 | 13753 → 13770 | — |

**Visible, running at 2 s**

| Page | GPU | CPU % | Switches | RSS KiB | PSS KiB | Tick to paint µs |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Applications | Never | 2.31804 → 2.27558 | 1163 → 576 | 73788 → 73664 | 12577 → 12563 | 44642.1 → 43248.2 |
| Applications | AMD | 2.26094 → 2.27940 | 377 → 439 | 75424 → 75312 | 14057 → 14064 | 43606.0 → 46164.9 |
| Applications | i915 | 2.33393 + 0.00243 → 2.31827 + 0.00223 | 445 + 121 → 965 + 121 | 75816 + 4596 → 75540 + 4580 | 14075 → 14062 | 45402.0 → 46304.8 |
| Processes | Never | 1.93547 → 1.89744 | 431 → 853 | 74464 → 74652 | 12777 → 12815 | 39621.5 → 39072.1 |
| Processes | AMD | 1.94053 → 1.94059 | 333 → 305 | 76368 → 76104 | 14261 → 14262 | 38809.7 → 38678.8 |
| Processes | i915 | 1.95279 + 0.00181 → 1.89301 + 0.00206 | 391 + 121 → 436 + 121 | 76224 + 4632 → 76096 + 4620 | 14245 → 14254 | 38609.0 → 38264.5 |
| CPU | Never | 0.04985 → 0.05103 | 268 → 261 | 73708 → 73840 | 12385 → 12355 | 1039.7 → 1097.5 |
| CPU | AMD | 0.06255 → 0.06137 | 322 → 347 | 75296 → 75332 | 13834 → 13817 | 1184.6 → 1137.3 |
| CPU | i915 | 0.05089 + 0.00250 → 0.05182 + 0.00224 | 426 + 121 → 428 + 121 | 75600 + 4648 → 75620 + 4672 | 13816 → 13838 | 994.7 → 1130.8 |
| Memory | Never | 0.03538 → 0.03753 | 213 → 225 | 75584 → 75400 | 13882 → 13874 | 810.0 → 955.8 |
| Memory | AMD | 0.05226 → 0.05537 | 308 → 302 | 77172 → 77168 | 15366 → 15370 | 749.1 → 780.2 |
| Memory | i915 | 0.04531 + 0.00258 → 0.04607 + 0.00245 | 398 + 121 → 409 + 121 | 77316 + 4576 → 77348 + 4556 | 15365 → 15386 | 1062.1 → 879.2 |
| Network | Never | 0.04898 → 0.04751 | 187 → 186 | 75660 → 75616 | 14014 → 14018 | 1089.8 → 926.9 |
| Network | AMD | 0.05806 → 0.06606 | 261 → 265 | 77388 → 77292 | 15490 → 15488 | 1068.8 → 1136.4 |
| Network | i915 | 0.05915 + 0.00216 → 0.06083 + 0.00244 | 371 + 121 → 367 + 121 | 77532 + 4388 → 77308 + 4464 | 15506 → 15488 | 1043.0 → 1031.7 |
| GPU | AMD | 0.06573 → 0.06388 | 183 → 184 | 75380 → 75224 | 13831 → 13814 | 1122.7 → 1165.8 |
| GPU | i915 | 0.14525 + 0.00206 → 0.14488 + 0.00221 | 326 + 121 → 333 + 121 | 75212 + 4416 → 75108 + 4460 | 13844 → 13840 | 752.2 → 722.7 |

The shared task alone cost 0.01094–0.01277% of one core including
dispatch, versus 0.00006–0.00020% across all old paused runs in the
final matrix. With eligible GPU recording, totals were 0.02703–0.03420%
AMD and 0.02635–0.02972% i915 including the helper. Both cards kept 60
points on each of CPU, Memory and Network. There were no tick-to-paint
events while paused. App PSS rose 32–84 KiB across paused pairs, including
the retained worker and any frozen ring. Hidden CPU was 0.00008–0.00018%
with the same switch counts in each pair. Median paired PSS change was
−2 KiB across the running pages. These concurrent runs share code pages
and affect each other's process inventories.

Two additional 121 s passes in `build/pause/` and `reverse/` used both
launch orders before the final resume power reset and helper failure
guard cleanup. Loads 1.21 → 1.10 and 1.32 → 1.28 approximately. See
their `idle.log`, `pairs.json` and `table`. Shared-only CPU was
0.01142–0.01577%, AMD 0.02732–0.03917% and i915 0.02464–0.03348%
including the helper. Memory-page PSS varied more in these runs, including
−1,937 and +3,600 KiB for the i915 pair in opposite orders. The cause
of that variation wasn't isolated. The final i915 Memory pair differed
by +66 KiB. On running pages, differences in tick latency changed direction
between runs, e.g. AMD GPU +242.6, −226.2 and +43.1 µs. Live process
and PSS scans varied by milliseconds. No consistent change across the
running pages established. These observations do not prove identical
cost. Desktop review and acceptance of the measured pause costs remain
with the user.

## 2026-12-14, Codex (GPT-6) — CPU Speed audit, #278–#281

Working tree on `dacf61e`, unchanged Release collector. Core Ultra 7
270K Plus, CPUs 0–7 P and 8–23 E, 7.3.8-1-cachyos, active intel_pstate,
powersave, 800000 kHz minimum on all 24 CPUs, HZ 1000, USER_HZ 100.
Desktop running. One-minute load 0.76 → 0.56 around the first series
and 0.53 → 0.60 around the counted bursts. No policy changes.

From the project root, local probes and logs in ignored
`build/clock-review-278/` (run scripts overwrite their own output).

```sh
cmake --build build/release --target cpu-data-test cpu-page-test ptm-cpu-sample-bench
bash build/clock-review-278/run.sh
bash build/clock-review-278/rate.sh
python3 build/clock-review-278/probe.py
bash build/clock-review-278/ui.sh
```

`taskset -c 2 build/release/ptm-cpu-sample-bench 1000 0` after the
first series, median warm CPU / wall µs, added descriptors. Usage
11.902 / 12.027, +1. Usage with clocks 16.905 / 17.045, +25.
Total page 18.561 / 19.986, +28. All three had zero counted allocations
in 1,000 samples (`bench.log`). Tight loop, no change to benchmarked code.
No before/after comparison or inference about desktop CPU cost.

`live.csv` and `rate.csv` use the real Release CpuCollector on CPU 5.
Each trial seeds UsageBaseline, then samples Usage | Clocks after 2 s.
One pinned worker spins from 0 to 1.15 s or 0.85 to 2.05 s, so both
cover about 1.15 s inside the window. The late worker continues through
the read. In the second series, count the worker's user cycles for
its first 1.10 s with per-thread perf hardware cycles on the matching
PMU, divided by thread user µs from getrusage. Enabled time equalled
running time. Medians of three per row, interleaved, in MHz.

| Worker and phase | Target usage | Worker cycles/µs | Target clock at read | Whole-machine Speed |
| --- | ---: | ---: | ---: | ---: |
| CPU 2 P early | 58.59% | 5379 | 1817 | 1675 |
| CPU 2 P late | 59.39% | 5363 | 5400 | 4535 |
| CPU 10 E early | 57.50% | 4656 | 800 | 871 |
| CPU 10 E late | 58.08% | 4655 | 4701 | 3592 |

The worker estimate covers only its own user work. It demonstrates
sensitivity to burst timing. Other work, kernel time and the final
50 ms of in-window work are outside that reference. No whole-machine
error percentage follows. In the first series without perf, all six
early Speed readings were below 1400 MHz, all six late above 3700 MHz.

Separate raw sysfs check (`raw.log`, one-minute load 0.60 → 0.47).
636/1200 readings exactly 800000 kHz in 50 sweeps 50 ms apart.
Six more 2 s windows using the first eight /proc/stat fields, dropping
rollback/zero deltas, excluding idle and iowait from busy and rounding
clocks to nearest MHz. Exact 800000 readings covered 11–15 CPUs,
10–13 E, and 16.7–43.4% of busy ticks. Speed with all readings versus
omitting those exact kHz matches, MHz in time order, was 1110.8/1349.1,
914.1/959.8, 1466.5/1599.8, 1356.7/1561.8, 1038.5/1087.1 and
911.1/965.0. This compares two weighting choices on the same samples.
The kernel gives no per-reading fallback flag. Fastest had 9, 1, 2,
5, 4 and 5 busy ticks respectively out of 192–199.

## 2026-12-14, Codex (GPT-6) — whole-machine APERF/MPERF follow-up to #278

Same `dacf61e` Release collector and 270K Plus as above. On recheck
`perf_event_paranoid` was 0, effective capabilities zero. No sudo,
policy change or direct MSR access. One-minute desktop load 0.47 → 1.07
including controlled work. PMU type 15 with events 1 and 2. All 48
system-wide descriptors opened, grouped by CPU. For 26 × 24 paired
deltas, running time equalled enabled time, ΔMPERF was positive and
counter windows lasted 1999.17–2001.24 ms. No multiplexing detected.

The ignored probe in `build/clock-review-278/pmu/` runs on CPU 5 and
copies the collector's actual /proc/stat bytes via a link-time pread
wrapper. Replaying the tick deltas and rounded MHz reproduced every
Speed. Read each group after the collector at both ends to keep counter
reads out of the gap between stat and sysfs. Boundaries differ by up to
a few ms. The probe can disturb idle CPUs. “Quiet” means no extra
worker. Early, late and steady use one spinning thread from 0–1.15 s,
0.85–2.05 s or 0–2.05 s respectively in a 2 s window.

Machine medians in MHz. In the fourth column replace only the per-CPU
clocks with 3700 × ΔAPERF / ΔMPERF, retaining the application's busy
ticks. The final column is 3700 × ΣΔAPERF / ΣΔMPERF across all CPUs,
which weights by hardware active time. These weights differ, especially
for CPUs with less than one accounted busy tick.

| Extra worker | Windows | App Speed | Same ticks, interval clocks | Hardware active time |
| --- | ---: | ---: | ---: | ---: |
| Quiet | 8 | 1629 | 1440 | 1419 |
| CPU 2 P early | 3 | 1674 | 4420 | 3865 |
| CPU 2 P late | 3 | 4639 | 4276 | 3854 |
| CPU 10 E early | 3 | 1127 | 3806 | 3271 |
| CPU 10 E late | 3 | 3792 | 3730 | 3235 |
| CPU 2 P steady | 3 | 4891 | 4978 | 4589 |
| CPU 10 E steady | 3 | 4209 | 4195 | 3805 |

Quiet median absolute paired deviation from the same-ticks reference
was 23.6%, signed range −48.0% to +50.6%. Steady P and E medians of
the absolute paired deviations were 2.14% and 0.97%. Small samples on
one desktop. These are not estimates of error due to fallback alone.

Calibration matters. `results.csv` and `report.log` contain the initial
TSC-based conversion (3686.37 MHz). Use `calibrated.log` for final
numbers. CPUID 0x16 base was 3700 MHz. Two separate sustained-load
windows on each core type gave ΔMPERF / running µs = 3700 within
0.001 MHz on **both** CPUs. The corrected per-CPU readings rounded
to 5396/5395 MHz on CPU 2 and 4676/4687 on CPU 10, matching concurrent
`turbostat --no-msr` 2026.09.28 Bzy_MHz in all four windows. See
[Linux v7.3 turbostat](https://github.com/torvalds/linux/blob/v7.3/tools/power/x86/turbostat/turbostat.c#L3272-L3282).
The validation windows overlap without exact synchronization.
`cpus.csv` stores clock kHz reconstructed from rounded MHz, unsuitable
for identifying raw exact 800000 kHz matches.

Opening all groups took 1.63 ms wall once. Median end-of-window counter
sweep alone (24 group reads) was 1333 µs calling-thread CPU / 1342 µs
wall. Range 885–1991 µs CPU. That projects to 0.067% of one core at
one sweep every 2 s with retained baselines. The instrumented Usage
plus Clocks sample before each sweep was 155 µs median wall. This is
a probe cost, excludes remote CPU work and energy effects, and does
not measure an integrated application change.

Local reproduction from the repo root (overwrites probe logs)

```sh
D=build/clock-review-278/pmu
bash "$D/run.sh" > "$D/run.log" 2>&1
bash "$D/validate.sh"
(cd "$D" && python3 report.py && python3 calibrated.py)
```

## 2026-12-15, Codex (GPT-6) — #307 then CPU clocks step 1

Baseline before source edits on dacf61e, Core Ultra 7 270K Plus, 24 CPUs,
powersave, CachyOS 7.3.8, readable primary package 0 and MMIO present.
Release -Wall -Wextra. Scratch drivers and logs in `build/clocks1/`.
On CPU 2, `tools/cpu-sample-bench.cpp` with an isolated Power case added,
2,000 warm samples, no sleep, nominal cadence 2 s, CPU / wall µs medians.
Usage + clocks 16.965 / 17.106, Power 0.962 / 2.237, both zero allocations.
Power discovery including construction and first sample 44.671 / 123.613
(11 runs, 373 allocations). Offscreen Speed tooltip repeat 2.728 µs,
updating while hovered 42.399 µs. Longer paired checks below.

### Worker and GUI

A is #307 alone. A+B includes clocks step 1. Medians of six rotated
runs per build and nominal cadence on P-core 2, then three on P-core
7 during a pinned CPU 10 busy loop. Qt 6.12.1. Release objects linked
to scratch drivers. Other test jobs ran concurrently, including some
compilation. The two sets have different core placement, so compare
builds within a set. For each worker run use 11 discoveries and 2,000
back-to-back warm samples as above. All had 24 clocks on Usage + clocks,
one Power descriptor, watts in every warm Power sample and zero steady
allocations. Initial Power allocations fell from 373 to 370. Only
discovery parses IDs and checks coverage.

| Run | Interval | Build | Power discovery CPU / wall µs | Power steady CPU / wall µs | Usage + clocks steady CPU / wall µs |
| --- | ---: | --- | ---: | ---: | ---: |
| repeat | 2 s | Before | 43.811 / 106.032 | 1.038 / 2.425 | 16.959 / 17.098 |
| repeat | 2 s | A | 42.581 / 46.446 | 1.043 / 2.473 | 17.049 / 17.188 |
| repeat | 2 s | A+B | 42.575 / 45.727 | 1.039 / 2.542 | 16.857 / 16.999 |
| repeat | 0.5 s | Before | 46.011 / 70.612 | 1.010 / 2.331 | 17.019 / 17.156 |
| repeat | 0.5 s | A | 43.674 / 46.719 | 1.038 / 2.441 | 17.075 / 17.214 |
| repeat | 0.5 s | A+B | 60.129 / 185.593 | 1.097 / 2.586 | 17.023 / 17.162 |
| busy | 2 s | Before | 42.400 / 45.577 | 1.073 / 2.534 | 17.329 / 17.470 |
| busy | 2 s | A | 43.381 / 122.607 | 0.994 / 2.327 | 17.401 / 17.538 |
| busy | 2 s | A+B | 74.277 / 174.804 | 1.085 / 2.496 | 17.416 / 17.561 |
| busy | 0.5 s | Before | 43.256 / 46.130 | 1.048 / 2.398 | 17.458 / 17.602 |
| busy | 0.5 s | A | 46.166 / 144.927 | 1.066 / 2.430 | 17.447 / 17.587 |
| busy | 0.5 s | A+B | 45.104 / 134.752 | 1.019 / 2.355 | 17.267 / 17.402 |

Discovery includes construction and the first energy read, with variable
wall time. A separate CPU 7 probe timed discoverRapl alone on the live
tree. Median of three runs of 501 discoveries in µs CPU / wall was
32.05 / 32.19 before, 32.13 / 32.29 A, 32.04 / 32.19 A+B. Small
steady Power differences varied across runs. No new steady reads.

Back-to-back samples often have no ticks. To exercise the state checks,
the Release scratch probe also called calculateSpeed directly on 24
readable clocks, with summary reset, 31 batches of 100,000 calls per
case, three runs. Median CPU ns for idle / 16 busy / 24 busy were
18.3 / 36.6 / 56.5 before, 13.9 / 36.5 / 56.3 A and 13.2 / 30.4 /
50.7 A+B. One A+B run reached 78 / 113 ns on the two busy cases.
These timings are sensitive to code layout and frequency. The full
worker results are the better guide to application cost.

Offscreen CPU µs per call. Total changes usage and Speed on the live
page. Hover repeats a help event at the same position. Update changes
the reading while that tooltip is open. Per core includes column updates.
Each measures 1,000 calls after warmup. Resize includes event processing
(200 one-pixel changes). Switch times 60 Memory and CPU round trips
without waiting for a worker sample.

| Run | Interval | Build | Total | Hover | Update | Resize | Per core | Switch |
| --- | ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| repeat | 2 s | Before | 2.98 | 1.65 | 42.28 | 178.55 | 1.23 | 36.19 |
| repeat | 2 s | A | 2.82 | 1.22 | 42.40 | 178.68 | 1.23 | 36.14 |
| repeat | 2 s | A+B | 1.78 | 1.30 | 62.90 | 180.66 | 1.23 | 36.28 |
| repeat | 0.5 s | Before | 2.44 | 1.30 | 42.36 | 179.51 | 1.23 | 36.21 |
| repeat | 0.5 s | A | 2.77 | 1.38 | 42.48 | 179.37 | 1.22 | 36.18 |
| repeat | 0.5 s | A+B | 2.63 | 1.33 | 62.68 | 179.34 | 1.22 | 35.98 |
| busy | 2 s | Before | 4.21 | 1.21 | 42.53 | 179.99 | 1.23 | 36.21 |
| busy | 2 s | A | 4.41 | 1.29 | 42.80 | 180.60 | 1.23 | 35.99 |
| busy | 2 s | A+B | 3.90 | 1.56 | 63.32 | 180.33 | 1.22 | 36.08 |
| busy | 0.5 s | Before | 4.43 | 1.49 | 43.10 | 180.45 | 1.24 | 36.13 |
| busy | 0.5 s | A | 4.11 | 1.75 | 42.81 | 181.10 | 1.22 | 36.10 |
| busy | 0.5 s | A+B | 5.50 | 1.37 | 62.47 | 179.68 | 1.23 | 36.04 |

The longer Speed message cost about 20 µs more per change while open
(42 → 63 µs at 2 s). At two updates per second this is roughly 0.004%
of one core if continuously hovered. The page still builds that text
only on demand. Total formatting varied between runs. No clear change
in Per core, resize or switch cost.

### Live CPU page

`tools/idle-cpu.sh` ran six offscreen windows side by side with unique
display names. Each used a test entry point linked to the same Release
window and collector objects, selecting CPU Total and its interval.
The idle set used CPUs 1–3 at 2 s and 4–6 at 0.5 s in table order.
The loaded set repeated that placement with a busy loop on CPU 10.
Each ran for 90 s after five seconds of warmup. CPU is percent of one
core from user plus kernel time, rounded separately by the script.
Per-thread percentages need not sum to the process percentage. Latency
is median timer to end of the window update, including worker and GUI,
excluding compositor and scanout. Process memory in KiB. Background
suites, brief probe builds, and some additional measurements during
the loaded run make these comparisons approximate.

| Run | Interval | Build | Process % | GUI % | Worker % | RSS | PSS | Updates | Latency µs |
| --- | ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| idle | 2 s | Before | 0.04 | 0.04 | 0.00 | 65264 | 15964 | 44 | 1061 |
| idle | 2 s | A | 0.05 | 0.04 | 0.01 | 64556 | 15798 | 44 | 1030 |
| idle | 2 s | A+B | 0.04 | 0.03 | 0.01 | 64756 | 15837 | 44 | 1014 |
| idle | 0.5 s | Before | 0.22 | 0.16 | 0.05 | 65016 | 15869 | 178 | 1252 |
| idle | 0.5 s | A | 0.21 | 0.17 | 0.06 | 64992 | 15965 | 178 | 1268 |
| idle | 0.5 s | A+B | 0.21 | 0.17 | 0.07 | 64764 | 15878 | 178 | 1261 |
| loaded | 2 s | Before | 0.04 | 0.04 | 0.01 | 64476 | 16118 | 44 | 1240 |
| loaded | 2 s | A | 0.05 | 0.04 | 0.01 | 64920 | 16117 | 44 | 1160 |
| loaded | 2 s | A+B | 0.05 | 0.03 | 0.02 | 64832 | 16133 | 44 | 1268 |
| loaded | 0.5 s | Before | 0.21 | 0.17 | 0.05 | 64752 | 16076 | 178 | 1344 |
| loaded | 0.5 s | A | 0.23 | 0.17 | 0.05 | 64688 | 16176 | 178 | 1304 |
| loaded | 0.5 s | A+B | 0.21 | 0.15 | 0.05 | 64840 | 16174 | 178 | 1290 |

One-minute load went from 4.28 to 1.79 in the idle set and 1.73 to
1.46 in the loaded set. Separate 120 s runs after five seconds of warmup gave the following
settled RSS / PSS in KiB, before → A → A+B. At 2 s, 65020 / 16169 →
64812 / 18038 → 64812 / 16610. At 0.5 s, 64836 / 16061 → 64796 /
18051 → 64712 / 16780. File-backed PSS varied with other builds and
processes. Anonymous PSS stayed between 12352 and 12412 KiB. The matched
runs above reduce the effect of different numbers of processes sharing
libraries. CPU page cost and desktop appearance await user review.

Local logs in `build/clocks1/` include `reset.log` for isolated discovery
and Speed, `repeat-*` and `busy-*` for worker and GUI runs, `idle-*` and
`loaded-*` for matched windows, and `{base,partA,b}-idle-*` for longer runs.
`python3 build/clocks1/report.py` summarizes the logs. Replay fixtures
match both original CSVs byte for byte. All 26 Speed results were within
0.001 MHz before and after step 1. No new PMU measurements or system
changes.

## 2026-12-15, Codex (GPT-6) — audit of RAPL and combined Speed

Fresh Release builds from `dacf61e`, then patch A, then patches A+B
(byte-identical to the working implementation and fixtures). Core Ultra
7 270K Plus, 24 online CPUs, one readable primary package plus MMIO,
CachyOS 7.3.8, Qt 6.12.1, GCC 16.2.1, powersave. Local probes and raw
logs under `build/clocks-audit/`. The desktop, test suites and some
compilations were active. Treat small differences as noise.

### Collector

`perf.cpp` links each Release library with pread counting and the project's
allocation counter. Separate collectors for Power then Usage + clocks.
CPU / wall µs per call, medians. Two runs reversing placement on CPUs
1–3 for paced samples. CPU 7 in forward then reverse build order for
warm calls. Discovery is the first Power sample on a newly constructed
collector, excluding construction, 602 trials per cell. Warm runs have
20,000 subsequent calls per case and build. Paced rows sleep to actual
deadlines, 80 calls at 500 ms and 20 at 2 s per case and build.

| Schedule | Build | Power discovery | Power steady | Usage + clocks steady |
| --- | --- | ---: | ---: | ---: |
| Warm | Before | 34.25 / 35.72 | 1.24 / 2.77 | 17.65 / 17.83 |
| Warm | A | 34.20 / 35.72 | 1.25 / 2.77 | 17.83 / 17.99 |
| Warm | A+B | 34.26 / 35.77 | 1.25 / 2.77 | 17.67 / 17.82 |
| 500 ms | Before | 46.44 / 48.36 | 27.03 / 250.90 | 173.73 / 174.53 |
| 500 ms | A | 46.16 / 47.72 | 27.39 / 285.31 | 203.18 / 206.54 |
| 500 ms | A+B | 47.27 / 48.80 | 25.13 / 245.14 | 182.64 / 193.42 |
| 2 s | Before | 49.59 / 51.21 | 32.18 / 245.91 | 213.79 / 215.21 |
| 2 s | A | 48.22 / 49.72 | 28.55 / 222.64 | 204.79 / 208.70 |
| 2 s | A+B | 49.19 / 50.73 | 36.59 / 274.78 | 221.66 / 222.90 |

All steady calls had zero allocations and exactly one Power pread or
25 Usage + clocks preads. First Power allocations fell from 164 to 161.
Only 1,207 / 1,189 / 1,190 warm Usage calls had a valid usage delta
before / A / A+B. All paced calls had deltas and watts. The warm
figures are throughput measurements. Real deadlines include CPU
frequency and hardware read variability. Paced collectors run together,
so contention is possible. No consistent increase in steady worker
cost. This benchmark measures the calling thread, not remote CPU work.

`twelve.cpp` used separate fixture trees with eight CPUs per package,
1 W through N W, plus excluded psys, dram and MMIO counters. First
Power median CPU µs over 101 trials, before / A / A+B, including
opening energy files but excluding collector construction. One package
32.92 / 32.97 / 32.82, 12 packages 71.39 / 81.03 / 81.08, 64 packages
212.19 / 236.71 / 236.80. At 12 packages the total went from 55 W to
78 W, at 64 from 1,180 W to 2,080 W. More complete discovery necessarily
opens more files on these machines. These are ordinary files, not live
multi-socket measurements.

### CPU page and hover

`match.sh` repeated the previous offscreen app comparison using the saved
Release window drivers, six processes, then reversed core assignment
on CPUs 1–6. Two 65 s windows per cadence after 5 s warmup. One-minute
load 2.60 → 1.37 and 1.34 → 0.79. Process CPU in percent of one core,
rounded by `tools/idle-cpu.sh`. Latency is median timer to end of window
update in ms, without compositor. Entries show first / second run.

| Cadence | Build | CPU % | RSS KiB | PSS KiB | Latency ms |
| --- | --- | ---: | ---: | ---: | ---: |
| 500 ms | Before | 0.21 / 0.23 | 65012 / 64772 | 15565 / 16104 | 1.22 / 1.40 |
| 500 ms | A | 0.20 / 0.26 | 64192 / 64816 | 15374 / 16146 | 1.20 / 1.43 |
| 500 ms | A+B | 0.20 / 0.23 | 64692 / 64444 | 15517 / 16001 | 1.20 / 1.37 |
| 2 s | Before | 0.07 / 0.08 | 65056 / 64592 | 15454 / 16077 | 1.29 / 1.50 |
| 2 s | A | 0.05 / 0.07 | 64492 / 64628 | 15478 / 16061 | 1.40 / 1.44 |
| 2 s | A+B | 0.05 / 0.08 | 64684 / 64924 | 15447 / 16107 | 1.29 / 1.44 |

`hover.cpp` and `bash build/clocks-audit/hover.sh` isolate the live
CPU page adapter at constant usage and locale. Three runs per build,
1,000 timed calls each after 100 warmups on CPU 7. Changed Speed with
the tooltip closed took 0.64 / 0.64 / 0.65 µs CPU. With the tip open
it took 39.09 / 39.02 / 57.50 µs and 233 / 233 / 239 allocations
including Qt. This reproduces the cost of the longer message.

**#315** A+B with the tooltip open, state Busy, constant clocks and
winners. Alternating only the number of busy CPUs between two and
three generated 1,000 redundant tooltip events for identical text.
Median 1.648 µs and 32 allocations per call versus 0.493 µs and 9
allocations when unchanged. The avoidable difference is about 1.16 µs
and 23 allocations per such refresh. At two updates per second the
CPU impact is small. The earlier builds did not track these counts.

### Accuracy

`live.cpp` copied the actual pread results and injected a monotonic
clock into a separate diagnostic build. `check.py` parsed the captured
stat counters, per-policy kHz and energy independently. For 48 half-second
and 12 two-second intervals with 24 clocks, aggregate usage, Speed,
highest and busiest IDs, mean, counts and watts agreed within 1e-8
in their respective units. No live wraps. This checks computation on
the same input, not sensor calibration. The saved 26-trial replay had
a maximum absolute difference from recorded sysfs Speed of 0.000474 MHz
rounded up. Using the recorded counter deltas at 3700 MHz and the same
tick weights, early-burst median errors were −58.49% on P and −67.68%
on E. Late medians were +5.66% and +0.48%, steady −2.14% and +0.97%.
Quiet median absolute error was 23.60%. No new PMU access. See the
earlier calibration entry and the audit for coverage limits.

## 2026-12-15, Codex (GPT-6) — RAPL recovery and Speed hover #313–#315

Release, same 270K Plus and single accessible package, CachyOS
7.3.8-1-cachyos. Before is the audited A+B tree on `dacf61e`. After
includes all three fixes. Probes and logs in `build/clocks-fix/`.
Tests ran concurrently, with some builds during the first app pass.
The second app pass and reversed worker order reduce this confounder.
No physical hotplug, live multi-socket system or compositor timing.

### Collector

`bash build/clocks-fix/perf.sh` and `bash build/clocks-fix/reverse.sh`
used the audit's wrapped collector benchmark. Matched paced runs on
CPUs 5 and 6, swapping cores and reversing launch order, four passes
of 40 half-second and 10 two-second reads per build. Warm runs on
CPU 7, two passes of 10,000 calls without sleeping. Medians in µs.

| Operation | Before CPU / wall | After CPU / wall |
| --- | ---: | ---: |
| First Power including scan, warm (602) | 34.29 / 35.82 | 34.46 / 35.96 |
| Power, warm | 1.23 / 2.75 | 1.23 / 2.75 |
| Usage + clocks, warm | 17.72 / 17.87 | 17.56 / 17.74 |
| Power at 500 ms | 20.37 / 240.44 | 21.49 / 237.03 |
| Usage + clocks at 500 ms | 143.89 / 144.68 | 146.64 / 147.63 |
| Power at 2 s | 22.25 / 223.57 | 23.75 / 252.63 |
| Usage + clocks at 2 s | 173.19 / 173.87 | 166.32 / 167.01 |

Every steady call had zero allocations and one Power or 25 Usage +
clocks preads. First Power took 161 allocations in both. Only 1,154
and 1,166 warm Usage samples had a valid delta. All paced samples
produced valid readings. Paced values include hardware variability.
Paced Power medians rose by 1.12 and 1.50 µs CPU overall. In the two
passes with reversed launch order those differences were 0.27 and
0.22 µs. The individual 2 s pass medians ranged from 15.94 to 30.94
µs. These readings do not establish the cause of the difference.
One-minute load fell from 7.97 to 3.50 and 2.96 to 1.10.

**Cost of recovery.** `reset.cpp`, three runs per build on CPU 7,
50 warmups and 1,000 timed resets plus first Power sample each.
Median CPU / wall 1.00 / 2.32 → 34.29 / 35.74 µs, 0 → 161 allocations.
This pays for a new scan and open when coverage might have changed.
The extra live descriptor count after reset fell from one to zero
and stayed at one while sampling after 1,000 cycles. An unsuccessful
scan retries only on demand after one minute or a reset or topology
event. No additional timer. The synthetic 1/12/64 package checks
returned 1/78/2080 W. In `recheck.sh` the 48 half-second and 12
two-second live intervals agreed with independent calculations to
within 1e-8, including one wrap from 262131651817 to 72580380 µJ.
The 26-window replay still differs by at most 0.000474 MHz from the
recorded sysfs results. The burst error documented above still applies.

### CPU page

`bash build/clocks-fix/hover.sh` repeated the previous offscreen
comparison on CPU 7. Medians of three passes of 1,000 calls per build.
Changing only hidden counts in Busy dropped from 1.646 to 0.496 µs CPU,
32 to 9 allocations per update and 1,000 to zero tooltip events per
pass. Unchanged calls took 0.490 → 0.499 µs. A visible MHz change with
the tooltip open took 57.25 → 57.20 µs and 239 allocations in both,
with 1,000 events. With the tooltip closed it took 0.636 → 0.649 µs.

`bash build/clocks-fix/match.sh` ran the Release CPU page via
`tools/idle-cpu.sh` offscreen on CPUs 1–4. Each cell gives a 120 s
pass and a 65 s pass with reversed CPU assignments after 5 s warmups.
Process CPU adds rounded user and system percentages of one core.
Latency is median timer to end of window update in ms.
One-minute load fell from 8.40 to 2.41 and 2.30 to 1.09.

| Cadence | Build | CPU % | RSS KiB | PSS KiB | Latency ms |
| --- | --- | ---: | ---: | ---: | ---: |
| 500 ms | Before | 0.21 / 0.25 | 64884 / 64920 | 15868 / 16808 | 1.17 / 1.29 |
| 500 ms | After | 0.21 / 0.24 | 65032 / 64888 | 15904 / 16808 | 1.10 / 1.33 |
| 2 s | Before | 0.05 / 0.05 | 64788 / 64900 | 15797 / 16851 | 1.13 / 1.16 |
| 2 s | After | 0.04 / 0.07 | 64900 / 65056 | 15781 / 16828 | 1.06 / 1.29 |

## 2026-12-15, Codex (GPT-6) — offline package coverage #316

Release on the Core Ultra 7 270K Plus, CachyOS 7.3.8-1-cachyos.
Compared the audited #313–#315 build with the two-line coverage
guard on the same tree. Evidence in ignored `build/rapl316/`.
The previous section records the starting baseline. Suites ran
concurrently and a separate Part A build used CPUs 12–23.

**Hotplug.** `bash build/rapl316/offline.sh` ran two- and four-CPU
fixtures on CPU 7. Three passes of 1,000 timed resets and Usage +
Power reads after 100 warmups. When all CPUs of the removed package
were offline the median rose from 21.22 to 21.62 µs CPU. The corrected
path opens and seeds the surviving energy counter where the old one
returned unavailable. With a CPU still online on the missing package,
both rejected the set, 21.27 → 21.13 µs. Reused and fresh collectors
disagreed in 8/32 cases before and 0/32 after. These were fixture
files. No physical CPU was taken offline.

**Live worker.** `bash build/rapl316/bench.sh` used the previous
`perf.cpp` and `reset.cpp`. Warm runs on CPU 7, three passes per build.
Two paced passes swapped launch order and CPUs 5 and 6. Medians in
µs for a single package. All steady Power calls had one pread, zero
allocations and a valid result. First Power made 161 allocations.

| Operation | Samples per build | Before CPU / wall | After CPU / wall |
| --- | ---: | ---: | ---: |
| First Power, warm | 903 | 34.20 / 35.69 | 34.49 / 35.99 |
| Power, warm | 30000 | 1.23 / 2.74 | 1.22 / 2.73 |
| Power, 500 ms | 120 | 19.46 / 196.64 | 22.56 / 242.81 |
| Power, 2 s | 30 | 22.62 / 189.86 | 20.65 / 221.62 |
| Explicit reset and next Power sample | 3000 | 34.20 / 35.63 | 34.10 / 35.58 |

Paced results varied. At 500 ms the first pass measured 20.41 → 20.74
µs CPU and 264.24 → 262.50 µs wall. On reversed cores it measured
16.15 → 26.02 CPU and 74.80 → 236.50 wall. At 2 s CPU medians
moved in opposite directions on the two passes. The new branch runs
only during discovery. The spread in steady calls does not establish
a cost attributable to it. One-minute load fell from 1.89 to 1.53.

**Offscreen CPU page.** `bash build/rapl316/match.sh` used
`tools/idle-cpu.sh` with a 5 s warmup and 120 s / 60 s passes on
CPUs 1–4, reversing core assignment. Load 1.84 → 1.13 and 1.76 → 0.98.
CPU adds rounded user and system percentages of one core. Latency
is median timer to end of window update, excluding the compositor.

| Cadence | Build | CPU % | RSS KiB | PSS KiB | Latency ms |
| --- | --- | ---: | ---: | ---: | ---: |
| 500 ms | Before | 0.23 / 0.25 | 73436 / 73112 | 16594 / 17576 | 1.22 / 1.42 |
| 500 ms | After | 0.22 / 0.25 | 73000 / 73164 | 16513 / 17577 | 1.16 / 1.41 |
| 2 s | Before | 0.05 / 0.07 | 73064 / 73292 | 16579 / 17722 | 0.89 / 1.42 |
| 2 s | After | 0.05 / 0.07 | 73092 / 73300 | 16646 / 17692 | 0.78 / 1.41 |

## 2026-12-15, Gemini (Gemini 4 Neon) — RAPL unreadable primary name #317

Release (`-Wall -Wextra`) on the Core Ultra 7 270K Plus, CachyOS
7.3.8-1-cachyos, Qt 6.12.1, GCC 16.2.1. Compared the pre-#317 tree
(after #316) against the #317 `discoverRapl()` fix. Raw logs and
binaries in ignored `build/rapl317/`. No background test suites ran
during measurement.

**Fixture discovery (`build/rapl317/prefix.cpp`).** Single-package
fixture on CPU 7, 100 warmups then 3 passes × 1,000 timed resets plus
Power samples. Medians in µs CPU:

- `nameless-primary+mmio` (`intel-rapl:0` without `name` + complete
  `intel-rapl-mmio:0` `package-0`): `Baseline` → `Unavailable`
  (`IncompleteZones`), **22.80 → 19.96 µs** (−2.84 µs; stops
  immediately on primary without scanning or opening MMIO).
- `core-primary+mmio` (`intel-rapl:0` `"core"` + `intel-rapl-mmio:0`
  `"package-0"`): `Baseline` → `Baseline`, **23.02 → 23.10 µs**.
- `package-primary+mmio` (`intel-rapl:0` `"package-0"` + MMIO):
  `Baseline` → `Baseline`, **21.66 → 21.58 µs**.

**Live worker (`build/rapl317/`).** Same `build/clocks-fix/{perf,reset}.cpp`
on the single accessible primary package. Warm runs on CPU 7 (3 passes
interleaved); paced runs on CPUs 5 and 6 swapping cores and launch
order across 2 passes. One-minute load 0.44 → 0.39. Medians in µs.
Every steady call had zero allocations and 1 Power or 25 Usage + clocks
preads; First Power and reset+re-seed made 161 allocations (energy fds
1 active, 0 after reset, 1 after loop).

| Operation | Samples per build | Before CPU / wall | After CPU / wall |
| --- | ---: | ---: | ---: |
| First Power, warm | 903 | 34.30 / 35.78 | 34.17 / 35.66 |
| Power, warm | 30000 | 1.26 / 2.77 | 1.25 / 2.75 |
| Usage + clocks, warm | 30000 | 17.80 / 17.97 | 17.83 / 18.02 |
| Power, 500 ms | 120 | 26.63 / 264.42 | 21.97 / 200.10 |
| Power, 2 s | 30 | 25.11 / 217.26 | 29.17 / 254.76 |
| Explicit reset and next Power sample | 3000 | 34.13 / 35.59 | 34.14 / 35.58 |

Discovery does not run during steady calls; the 500 ms and 2 s spread
is normal paced wake/hardware variance (500 ms passes 33.29 / 22.68 →
27.30 / 17.76 µs CPU; 2 s passes 21.71 / 28.41 → 25.32 / 30.43 µs CPU).

**Offscreen CPU page.** `tools/idle-cpu.sh` with `rapl316-app` (before)
vs `rapl317-app` (after), 5 s warmup, 120 s / 60 s passes on CPUs 1–4
reversing core assignment. Load 0.45 → 0.30 and 0.36 → 0.27. CPU adds
rounded user and system percentages of one core; latency is median
timer to end of window update, excluding the compositor.

| Cadence | Build | CPU % | RSS KiB | PSS KiB | Latency ms |
| --- | --- | ---: | ---: | ---: | ---: |
| 500 ms | Before | 0.25 / 0.27 | 78392 / 78480 | 19286 / 19350 | 1.35 / 1.42 |
| 500 ms | After | 0.23 / 0.21 | 78484 / 78600 | 19395 / 19368 | 1.33 / 1.27 |
| 2 s | Before | 0.07 / 0.05 | 78828 / 78424 | 19480 / 19355 | 1.42 / 1.18 |
| 2 s | After | 0.08 / 0.05 | 78924 / 78964 | 19424 / 19426 | 1.42 / 1.22 |

## 2026-12-15, Codex (GPT-6) — P/E row and Power visibility

Before edits, Release on 9afc75c, CachyOS 7.3.8, Core Ultra 7 270K
Plus, P-core 2, load 0.44. In ignored `build/pe-row/logs/`,
`base-worker` from ptm-cpu-sample-bench 3000 0 2000 measured Usage +
clocks at 17.037 µs CPU / 17.181 µs wall, 0 steady allocations.
`base-page` from the clocks1 offscreen probe measured Total 4.767,
Per core 1.223, Speed hover 1.381, hovered update 62.509, resize
179.598 and a Memory/CPU switch pair 35.932 µs GUI CPU.

**Paired Release runs.** Qt 6.12.1, GCC 16.2.1, 24 logical CPUs,
8 P and 16 E, readable package RAPL. Scripts, linked probes and logs
are in ignored `build/pe-row/`. No counter or permission changes.
`measure.sh` compared 9afc75c and the first implementation for 120 s
per condition. After fixing a forced window height increase by making
vertical gaps shrinkable, `paired-final.sh` compared 9afc75c with the
final build for 90 s per condition with CPU assignments reversed.
The latter overlapped the test suites. Idle means no deliberate load
beyond the probes and other reported work. Load adds one busy loop on
CPU 10. The two cadences ran together. Warm and GUI passes alternated
build order on CPU 7 in the first run and CPU 0 in the final run.

**Usage + Clocks.** Median CPU / wall µs. Warm columns are medians of
four `ptm-cpu-sample-bench 2000 0 <cadence>` passes per build. Paced
columns use the clocks-fix pread-counting probe on CPUs 5–8 at the
actual intervals, 45 or 180 final samples per build. All paced reads
had a delta, 25 preads and zero allocations. Warm steady allocations
were also zero. Warm calls isolate the small extra arithmetic better
than paced calls, which include frequency-dependent wake and read costs.

| Condition | Warm before | Warm final | Paced before | Paced final |
| --- | ---: | ---: | ---: | ---: |
| 2000 ms idle | 17.38 / 17.52 | 17.56 / 17.71 | 164.31 / 164.99 | 166.59 / 172.71 |
| 500 ms idle | 17.50 / 17.64 | 17.57 / 17.71 | 247.32 / 257.42 | 155.46 / 157.99 |
| 2000 ms load | 17.45 / 17.59 | 17.55 / 17.69 | 142.62 / 147.24 | 160.45 / 161.25 |
| 500 ms load | 17.41 / 17.55 | 17.56 / 17.71 | 60.60 / 61.31 | 153.41 / 155.30 |

**Details and interaction.** Offscreen GUI thread µs, medians of four
runs of `probe.cpp` with a live sample. Per run 1,000 changes to Usage
and combined MHz in Total and Per core, 1,000 Speed help events and
1,000 updates while hovered, 200 one-pixel resizes with event delivery
and 60 Memory/CPU switch pairs. Switch timing covers dispatch only.
The original probe holds P/E steady. The separate group probe below
changes all three. The extra labels add resize work and the longer
combined tooltip costs more to refresh when its contents change.

| Condition | Build | Total | Hover | Hovered update | Resize | Per core | Switch pair |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 2000 ms idle | before | 5.135 | 1.632 | 62.543 | 179.956 | 1.232 | 36.266 |
| 2000 ms idle | final | 3.646 | 1.688 | 65.662 | 193.469 | 1.240 | 36.068 |
| 500 ms idle | before | 4.117 | 1.538 | 62.606 | 179.353 | 1.231 | 36.160 |
| 500 ms idle | final | 4.065 | 2.256 | 65.534 | 194.613 | 1.229 | 36.089 |
| 2000 ms load | before | 4.022 | 2.113 | 62.965 | 179.782 | 1.230 | 36.240 |
| 2000 ms load | final | 3.320 | 1.546 | 66.119 | 193.850 | 1.220 | 36.276 |
| 500 ms load | before | 3.803 | 1.721 | 62.812 | 179.630 | 1.232 | 36.256 |
| 500 ms load | final | 5.370 | 2.405 | 65.938 | 193.930 | 1.236 | 36.154 |

`hover.cpp` on CPU 2, three passes of 1,000 timed updates per group
after 100 warmups. Changing all three displayed speeds took 1.11–1.15
µs per call. Alternating Power present/absent took 8.60–8.74 µs
through layout submission. Hidden Busy counts alone took 0.50–0.52
µs with zero help events. A visible tooltip MHz change took 57.03–57.47
µs with 1,000 help events per pass for both P and E.

**Offscreen CPU page.** `tools/idle-cpu.sh` on CPUs 1–4 after 5 s
warmup. CPU percentages sum rounded user and system percentages of
one core, so threads need not sum to the process. D-Bus rounded to
zero. RSS/PSS in KiB. Median latency in ms from sampling timer through
the window update, excluding compositor and display scanout.

| Condition | Build | Process % | GUI % | Worker % | RSS | PSS | Latency |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 2000 ms idle | before | 0.04 | 0.03 | 0.01 | 73196 | 16961 | 0.896 |
| 2000 ms idle | final | 0.04 | 0.03 | 0.01 | 73504 | 17006 | 0.982 |
| 500 ms idle | before | 0.18 | 0.13 | 0.04 | 73584 | 17024 | 1.018 |
| 500 ms idle | final | 0.18 | 0.13 | 0.05 | 73328 | 17016 | 1.080 |
| 2000 ms load | before | 0.04 | 0.03 | 0.01 | 73484 | 18413 | 0.891 |
| 2000 ms load | final | 0.04 | 0.04 | 0.01 | 73732 | 18420 | 1.131 |
| 500 ms load | before | 0.18 | 0.15 | 0.05 | 73512 | 18348 | 1.042 |
| 500 ms load | final | 0.21 | 0.15 | 0.05 | 73392 | 18338 | 1.065 |

The earlier 120 s run (load 0.61 → 0.55 idle and 0.58 → 1.18 loaded)
measured 0.06 → 0.07% CPU at 2 s in both conditions, 0.25 → 0.26%
idle and 0.26 → 0.27% loaded at 500 ms. PSS rose by 1,216–1,407
KiB with the taller window. The final run used the corrected geometry.
Paced worker results varied on reversed CPUs. For example the first
500 ms idle pass rose from 149.56 to 246.50 µs CPU. The repeat went
in the opposite direction. Avoid attributing that spread to the split.

In the final pass, one-minute load was 2.55 → 1.13 idle and
1.28 → 1.45 loaded. Final PSS differences ranged from −10 to +45 KiB.
At 500 ms under load, process CPU increased 0.03 percentage points.
The sample adds group arithmetic, formatting and two painted values.
Latency increased 0.023–0.240 ms across the four pairs. The overlapping
suites, wake variability and coarse process ticks limit attribution.
Desktop appearance and cost acceptance are pending.

## 2026-12-15, Codex (GPT-6) — P/E and Power audit on 9afc75c plus working tree

Recomputed the preceding Release tables from the original paired logs
on the 24-thread machine. Ran `python3 build/pe-row/perf.py` and compared
the 20 condition rows with this file. All matched, including the checks
on 900 paced samples across both builds (25 preads and zero allocations
each). Warm Usage + Clocks CPU increased 0.07–0.18 µs. Resize increased
13.5–15.3 µs. Loaded 500 ms process CPU went from 0.18% to 0.21% of a
core. The same overlap and timing limits apply. The latency probe times
the sampling timer through the next window UpdateRequest. It does not
correlate a paint with a particular sample or time desktop presentation.
No new timing run or hot path changes during the audit.

Offscreen Release checks in `build/pe-audit/` counted paints on CPU
page return (#318). On Breeze at 100%, 2 of 5 unblocked runs painted
the obsolete speed pair before the corrected frame. The delayed-worker
probe reproduced it at both scales. For #319, the 8-thread Breeze
fixture lost 13 logical px of wrapped Power error text height compared
with the archived build at both scales. See `AUDIT.md` for commands.

## 2026-12-15, Codex (GPT-6) — page return and wrapped Power errors (#318, #319)

Release, same 24-thread Core Ultra 7 270K Plus, Qt 6.12.1 and GCC
16.2.1. Compared the audited P/E working tree on `9afc75c` with the
two fixes. No collector changes. Scripts and logs in ignored
`build/pe-fix/`. Ran `bash build/pe-fix/perf.sh` with the live CPU
page offscreen at 2 s. Six alternating runs of the previous GUI probe
on CPU 0. Median GUI thread µs per operation across runs, including
event handling for resize and dispatch only for the switch pair.

| Live CPU page | Total | Hover | Hovered update | Resize | Per core | Memory/CPU |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Before | 2.26 | 1.47 | 65.99 | 193.56 | 1.24 | 36.09 |
| Fixed | 1.53 | 1.64 | 66.07 | 193.23 | 1.23 | 34.17 |

`bash build/pe-fix/extra.sh` and `python3 build/pe-fix/report.py`
compare the Power paths on a temporary 2P + 6E fixture with Breeze
offscreen. Six alternating runs on CPU 0, 20 warmups and 400 timed
events per run, including layout and paint delivery. One-pixel
resizes at minimum width with 40 px spare height. Transition
alternates a valid reading and a read error at fixed width.

| Median GUI µs | Resize with watts | Resize with read error | Transition |
| --- | ---: | ---: | ---: |
| Before | 200.12 | 207.97 | 180.09 |
| Fixed | 199.24 | 217.14 | 178.09 |

Always invalidating layout on width changes during an error cost
236.03 µs per resize in the first fix. Checking the old and new
line heights limits invalidation to wrap changes. The remaining
9.17 µs increase applies to resizing with a visible error. At the
opening size the two-line label needs 34 logical px. The Breeze
fixture grows 13 px and Fusion 12 px to fit it. The minimum drops
on recovery and the window keeps its height. A wider 24-thread
fixture fits both errors on one line.

`tools/idle-cpu.sh` ran both live Release probes for 120 s after a
5 s warmup at the default 2 s interval. `reverse.sh` swapped CPUs 2
and 4. No deliberate load. The first run overlapped test suites,
builds and previews (one-minute load 3.06 → 1.76). The repeat
overlapped test suites (1.51 → 0.94). CPU is percent of one core.
RSS and PSS are KiB. Latency is the median sampling timer to next
window update proxy over 59 events each, excluding the compositor.

| Run | Build | Process % | GUI % | Worker % | RSS | PSS | Latency ms |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| First | Before | 0.04 | 0.03 | 0.01 | 73220 | 16667 | 0.814 |
| First | Fixed | 0.04 | 0.03 | 0.01 | 73404 | 16545 | 0.846 |
| Reversed | Before | 0.06 | 0.04 | 0.01 | 73672 | 19289 | 1.352 |
| Reversed | Fixed | 0.06 | 0.05 | 0.02 | 73684 | 19164 | 1.323 |

Thread ticks round separately. Process CPU was unchanged in each
pair. The latency difference changed sign on the repeat. The
background activity and resolution limit finer comparisons.

## 2026-12-15, Gemini (Gemini 4 Neon) — independent audit verification of P/E, Power and #318/#319

Recomputed all tables in the preceding P/E and `#318/#319` entries directly
from `build/pe-row/perf.py`, `build/pe-fix/report.py`, and the raw logs under
`build/pe-fix/logs/` (including `logs/reverse/`); every reported median,
CPU %, RSS/PSS, and latency value matched.

Independent Release spot-check on the same 24-thread Core Ultra 7 270K Plus
pinned to P-core 5 (`taskset -c 5`, load `0.49 → 1.17`, no code changes):

- `ptm-cpu-sample-bench 3000 0 2000`:
  - `Usage + clocks`: `17.316 µs CPU / 17.457 µs wall`, `fds +25`, `allocations 0/3000` (consistent with Codex's `17.55–17.57 µs CPU`).
  - `Total page`: `19.734 µs CPU / 21.514 µs wall`, `fds +28`, `watts 3000/3000`, `allocations 0/3000`.
  - `Everything`: `24.097 µs CPU / 25.866 µs wall`, `fds +52`, `allocations 0/3000`.
- `ptm-resize-bench 400 3 cpu` (offscreen): `opening width 631, min width 631`,
  `cpu-total-expanded-diagonal 812.5 µs/step` (`9.75% GUI CPU at 120 steps/s`),
  `this total setView through paint 59.9 µs` (`widget paint 28.7 µs`).

No hot-path code changed during the audit. User acceptance of the earlier
paired Release costs remains pending.

## 2026-12-16, Codex (GPT-6) — Preferences step 2, RAPL

Before edits on 753cb47, Release, P-core 5, load initially 0.42.
Scratch probes in `build/prefs2/`. Direct readPower median of 101
batches of 200 with held descriptors and a synthetic clock, CPU/wall µs.
Real package 0.771/2.151 at 1 ms and 1.426/3.333 at 60 s clock steps,
four fixture packages 0.423/0.422 and 0.422/0.422. Zero allocations.
Offscreen regular to reset seed through window update, 100 samples,
327 µs median including event pump waits. No request existed yet, so
the probe set the reset flag and restarted sampling directly.

### Paired results

Same machine (Core Ultra 7 270K Plus), Qt 6.12.1, Release -O3.
Six alternating pairs on CPU 5, load 3.70 at start, other builds
overlapped. `build/prefs2/perf.sh`, `bench.cpp`, `report.py`. Median
of batch medians as above. Only the collector clock advances between
iterations, so these isolate the cost of the two paths. All 20,200
calls per case per run produced watts with zero counted allocations
(glibc hooks in tools/allocation-counter_p.h). Before has no recheck.

| Held set | Clock step | Before CPU / wall µs | Step 2 CPU / wall µs |
| --- | --- | ---: | ---: |
| Real package | 1 ms | 0.868 / 2.347 | 0.962 / 2.538 |
| Real package | 60 s | 1.429 / 3.314 | 3.313 / 4.854 |
| Four fixture packages | 1 ms | 0.421 / 0.421 | 0.422 / 0.422 |
| Four fixture packages | 60 s | 0.422 / 0.421 | 2.368 / 2.368 |

Normal real reads varied from 0.774 to 1.268 µs CPU before and
0.779 to 1.311 after. The normal difference is within that variation.
The fresh open, identity checks and close cost about 1.9 µs CPU per
minute here. No separate timer or polling task.

Offscreen request through window UpdateRequest completion, same pairs,
100 measurements per run after 10 warmups, regular sample before each
seed. Median 327.3 µs before (equivalent manual reset) and 327.0 µs
after (privilegesChanged). A separate temporary fixture alternating
mode 0000 and 0444 measured 436.8 µs to show Power and 399.9 µs
to hide it (100 each, `toggle.cpp`). Includes event pump sleeps of
100 µs, excludes chmod, authorization and compositor presentation.

CPU page idle, four offscreen Release window probes using
`tools/idle-cpu.sh` on P-cores 1–4, 5 s warmup. First pair 120 s
(load 3.19 → 3.18, some concurrent compilation), then 90 s swapped
cores during testing. Process CPU sums separately rounded user and
system percentages. Latency is median timer to window update in ms.
Raw logs and harnesses in `build/prefs2/` and `reverse/`.

| Run | Interval | Build | CPU % | RSS KiB | PSS KiB | ms |
| --- | ---: | --- | ---: | ---: | ---: | ---: |
| First | 2 s | Before | 0.04 | 64532 | 16931 | 0.758 |
| First | 2 s | Step 2 | 0.04 | 64484 | 16996 | 0.745 |
| First | 0.5 s | Before | 0.15 | 64564 | 16913 | 0.842 |
| First | 0.5 s | Step 2 | 0.15 | 64572 | 17013 | 0.812 |
| Swapped | 2 s | Before | 0.05 | 62992 | 15905 | 1.087 |
| Swapped | 2 s | Step 2 | 0.04 | 62732 | 15771 | 1.073 |
| Swapped | 0.5 s | Before | 0.17 | 63124 | 15807 | 1.039 |
| Swapped | 0.5 s | Step 2 | 0.19 | 62852 | 15841 | 1.003 |
| Repeat | 2 s | Before | 0.05 | 73592 | 17624 | 1.207 |
| Repeat | 2 s | Step 2 | 0.07 | 73324 | 17541 | 1.128 |
| Repeat | 0.5 s | Before | 0.18 | 73416 | 17537 | 1.170 |
| Repeat | 0.5 s | Step 2 | 0.21 | 73168 | 17476 | 1.127 |

Swapped load 2.75 → 1.87. Repeat with original assignments, 65 s,
load 1.83 → 0.81 (`third/`). At 2 s the sign changed. At 0.5 s
the last two pairs were up 0.02 and 0.03 percentage points, roughly
two ticks per run. RSS and PSS varied more between runs than within
pairs.

To resolve the 0.5 s difference, ran two more simultaneous pairs
for 75 s, each pair sharing one P-core, launch order reversed on
the second core. Load 0.65 → 0.37. `build/prefs2/high.sh` adds summed
per-thread schedstat runtime deltas to the idle script. CPU 2 before
132.91 ms (0.1772%), after 128.83 ms (0.1718%). CPU 4 before
129.32 ms (0.1724%), after 129.49 ms (0.1727%). No consistent idle
increase resolved across runs. These are offscreen measurements and
cannot rule out smaller effects.

## 2026-12-16, Gemini (Gemini 4 Neon) — independent audit verification of Preferences step 2

Recomputed all worker, seed, toggle, idle (`First`, `Swapped`/`reverse/`,
`Repeat`/`third/`), and same-core (`paired/`) numbers in the preceding entry
directly from `build/prefs2/report.py`, `toggle.log`, and the raw `.idle`/`.lat`
logs; every reported figure matched `docs/PERFORMANCE.md`.

Independent Release spot-check on the same 24-thread Core Ultra 7 270K Plus
pinned to P-core 5 (`taskset -c 5`, load `0.52`, no code changes), running
`build/prefs2/before-worker` vs `build/prefs2/after-worker`:

- Real package, 1 ms step: `0.777 / 2.522 µs` CPU/wall before → `0.988 / 2.551 µs` after, `0` allocations.
- Real package, 60 s step: `1.028 / 2.617 µs` before → `3.253 / 4.822 µs` after, `0` allocations (~`2.2 µs` CPU/wall per minute).
- Four fixture packages, 1 ms step: `0.417 / 0.417 µs` before → `0.420 / 0.420 µs` after, `0` allocations.
- Four fixture packages, 60 s step: `0.423 / 0.423 µs` before → `2.351 / 2.352 µs` after, `0` allocations (~`1.93 µs` CPU/wall per minute).

Consistent with Codex's paired medians. No code changed during the audit;
user acceptance of the measured costs remains pending alongside `#320` and `#321`.

## 2026-12-16, Claude Code (Claude Opus 5.5) — #320 and #321 fixes in `readPower()`

Release, Core Ultra 7 270K Plus, P-core 5, load 0.43 → 0.47. Codex's
`build/prefs2/bench.cpp` (direct `readPower()`, held descriptors,
synthetic clock, median of 101 batches of 200 calls) built from the
working tree before (Codex's step 2) and after the fix, six alternating
runs each. Median of run medians, CPU / wall µs. Zero allocations in
every run.

| Held set | Clock step | Step 2 | With fix |
| --- | --- | ---: | ---: |
| Real package | 1 ms | 1.175 / 2.870 | 1.268 / 3.040 |
| Real package | 60 s | 3.276 / 4.821 | 3.294 / 4.841 |
| Four fixture packages | 1 ms | 0.422 / 0.422 | 0.422 / 0.421 |
| Four fixture packages | 60 s | 2.345 / 2.346 | 2.354 / 2.356 |

The fixture rows, which exclude the kernel's RAPL read, show no change.
Real package reads ranged 0.778–1.259 µs before and 1.074–1.313 after,
the same spread Codex saw (0.774–1.311); the success path adds one
comparison per package. Not measured: the failure path, which now
reopens every package of a failing set each sample (no extra opens on
this one-package machine), and idle app CPU (success path unchanged).

## 2026-12-16, Gemini (Gemini 4 Neon) — independent spot-check of #320/#321 fix

Release, Core Ultra 7 270K Plus, P-core 5 (`taskset -c 5`, load `0.84`, no
code changes), comparing Codex's `build/prefs2/after-worker` against
`bench.cpp` freshly compiled with the updated `cpudata.cpp` (`0` allocations
in all cases):

- Real package, 1 ms step: `1.025 / 2.654 µs` CPU/wall (step 2) → `1.349 / 3.186 µs` (with fix; within kernel RAPL read spread).
- Real package, 60 s step: `3.220 / 4.792 µs` → `3.254 / 4.809 µs`.
- Four fixture packages, 1 ms step: `0.418 / 0.418 µs` → `0.421 / 0.420 µs`.
- Four fixture packages, 60 s step: `2.356 / 2.358 µs` → `2.382 / 2.385 µs`.

Consistent with Claude Code's paired table (no measurable regression on the
success path). User acceptance of the measured costs remains pending.

## 2026-12-16, Codex (GPT-6) — Preferences step 3, read-only CPU power

Release `6abc8fe` vs working tree. Core Ultra 7 270K Plus, powersave,
CachyOS 7.3.8, Qt 6.12.1. Both live package files were 0444. Harnesses
and raw logs in `build/prefs-window/{src,logs}/`. No permission changes.
No baseline Preferences window existed.

- Startup through first main-window paint, 25 alternating pairs after a
  warmup, private bus, offscreen, core 5, `first.cpp` / `first.py`.
  Median process CPU / wall from launch in ms, 27.74 / 28.15 before,
  27.71 / 28.12 after. The action is registered at startup, the menu
  supplies its icon and the window is built on demand.
- `measure.sh` and `report.py`, load 3.20 to 2.94, other tests running.
  Seven paired runs on core 5. Median of 101 batches of 100 live
  Power samples per run. Resetting the baseline for every sample forces
  discovery. CPU / wall in µs fell from 33.955 / 35.253 to 8.890 / 10.132
  with direct directory enumeration in place of QDir filtering. Steady
  held-file samples were 0.998 / 2.317 before and 0.992 / 2.289 after.
  The separate Preferences read on a pooled thread (101 batches of 20,
  seven runs) took 39.906 / 40.020 µs. It checks the online mask and
  package IDs, reads names, checks modes and opens the selected counter
  once. No energy sample, recurring work or new persistent descriptor.

Breeze offscreen on cores 4–5, 15 fresh processes per scale, 60 close and
reopen cycles each. Medians in µs. First paint is the end of the first
state label paint from triggering the action. Filled is the first paint
with the answer. Expand ends at the inline label paint. GUI CPU for the
two toggles includes draining layout and repaint events. These times
exclude compositor presentation and physical input.

| Scale | Open | First paint | Filled | Expand | Expand / collapse GUI CPU |
| --- | --- | ---: | ---: | ---: | ---: |
| 100% | First | 588 | 588 | 1955 | 1997 / 160 |
| 100% | Repeat | 87 | 184 | 403 | 438 / 132 |
| 150% | First | 826 | 826 | 2290 | 2349 / 211 |
| 150% | Repeat | 102 | 225 | 488 | 540 / 178 |

All 30 first opens painted the answer directly. On repeats the first
paint beat the read in 525/900 and 613/900 opens respectively. Only
those painted Checking…. Expansion added 180 logical pixels for this
host at both scales and collapse returned them. A 64-zone fixture
scrolled within half a screen of extra height.

Default Applications page at 2 s, offscreen, 5 s warmup, four concurrent
instances on cores 1–4 in the order below, then cores 4–1, 120 s each.
`bench.cpp` with `tools/idle-cpu.sh`, process CPU as a percentage of
one core, median timer to completed window update in ms, settled RSS/PSS
in KiB. The first round preceded the cancellation and missing-online-mask
follow-up. Neither condition occurs here. The second used the final build.

| Configuration | CPU A / B | Update A / B | RSS A / B | PSS A / B |
| --- | --- | --- | --- | --- |
| Before | 0.63 / 0.97 | 16.75 / 22.87 | 73848 / 73636 | 20473 / 18522 |
| Never opened | 0.63 / 1.02 | 16.75 / 24.04 | 73932 / 73924 | 19532 / 17554 |
| Open | 0.61 / 1.00 | 16.40 / 23.23 | 73944 / 73792 | 19788 / 17612 |
| Closed after opening | 0.63 / 1.03 | 17.00 / 24.27 | 74152 / 73928 | 19556 / 17657 |

Load A 0.22 → 0.43, B 2.49 → 0.51. B overlapped both test suites and
other probes. There were about 490 vs 530 processes. B was up to 0.06
percentage points higher than its baseline, mainly worker system time.
A third round on the final tree (90 s, cores 3/4/1/2, load 0.47 → 0.10,
about 495 processes) gave the following in the same order.

| Configuration | CPU | Update ms | RSS / PSS KiB |
| --- | ---: | ---: | ---: |
| Before | 0.78 | 19.22 | 73764 / 20410 |
| Never opened | 0.78 | 19.23 | 73856 / 19560 |
| Open | 0.79 | 19.80 | 74208 / 19744 |
| Closed after opening | 0.77 | 18.91 | 73820 / 19712 |

No repeatable idle CPU increase in these runs. The closed case was
+0.00, +0.06 and −0.01 percentage points against baseline. The window
and its widgets remain allocated after close. Within the same build,
opening added 58–256 KiB PSS vs never opened and the closed case retained
24–152 KiB. Shared file pages affect PSS across different binaries.
No polling or sampling callback was added. These measurements do not
prove zero cost. User acceptance pending.

## 2026-12-16, Codex (GPT-6) — Preferences #322 and #323

Release before and after on the uncommitted step 3 tree at `6abc8fe`.
Core Ultra 7 270K Plus, powersave, Qt 6.12.1, CachyOS 7.3.8. No sampling,
data, or startup changes. `build/prefs-fit/src/time.sh` and `report.py`
use saved pre-fix binaries and the preceding step's harness. Breeze
offscreen, cores 4–5, load 1.63 → 2.91 with suites and other checks
running. Median µs from 15 alternating process pairs per scale, each
with one first open and 60 repeat opens. Paint and filled are wall times
from action trigger. Toggle CPU includes layout and repaint.

| Scale and open | First paint | Filled paint | Expand to paint | Expand GUI CPU | Collapse GUI CPU |
| --- | ---: | ---: | ---: | ---: | ---: |
| 100% first | 602 → 625 | 615 → 625 | 2030 → 1684 | 2051 → 1806 | 165 → 166 |
| 100% repeat | 103 → 102 | 193 → 191 | 419 → 419 | 455 → 455 | 138 → 136 |
| 150% first | 873 → 909 | 873 → 909 | 2359 → 2014 | 2421 → 2199 | 219 → 219 |
| 150% repeat | 117 → 116 | 214 → 212 | 503 → 503 | 556 → 555 | 184 → 182 |

First paint now reserves the widest translated state, adding 23–36 µs
in these runs. The size is cached until font or language changes. An
intermediate fix showed Details while still collapsed and repeat
expansion cost 1041 / 1128 µs at 100 / 150%. Reserving the height before
showing the text removed that extra layout work. No resize handler was
added. Scrollbar range changes determine keyboard focus eligibility.

Resize on core 5, 400 alternating one-pixel diagonal steps per run,
median of five runs. Process CPU / wall µs per step including paint.

| Fixture | Before | After |
| --- | ---: | ---: |
| Unavailable, 14 pt | 265 / 266 | 267 / 267 |
| On, 14 pt | 354 / 356 | 358 / 359 |
| 64 zones, normal font | 2156 / 2160 | 2151 / 2155 |

The 14 pt window paints the full state at 491 px instead of 460 px.
Default-font live views (collapsed and expanded) matched the earlier
Breeze Light and Dark captures pixel for pixel at both scales.

Idle Applications, 2 s, offscreen, 5 s warmup. Four instances in parallel
for 120 s on cores 1/2 (open before/after) and 3/4 (closed after opening
before/after), load 1.64 → 0.96. The 75 s pair reversed those assignments,
load 2.26 → 1.22. Runs overlapped briefly and included other tests. CPU
is percent of one core, update is median timer to window update in ms,
RSS and PSS are settled KiB. Logs in `build/prefs-fit/logs/`.

| Run | CPU | Update | RSS | PSS |
| --- | ---: | ---: | ---: | ---: |
| 120 s open | 1.33 → 1.33 | 27.69 → 26.53 | 74032 → 73572 | 18707 → 18698 |
| 120 s closed | 1.35 → 1.30 | 26.81 → 27.43 | 73844 → 73616 | 18875 → 18826 |
| 75 s open | 1.39 → 1.34 | 26.72 → 27.50 | 73884 → 73732 | 15771 → 15737 |
| 75 s closed | 1.37 → 1.40 | 27.51 → 26.70 | 73484 → 73780 | 15793 → 15823 |

No consistent increase in idle CPU, update latency or memory in the two
pairs. The longest list was a fixture. User cost acceptance pending.

## 2026-12-16, Codex (GPT-6) — Preferences step 4 plan review

No application code changed. Reviewed the step 3 Release baseline above
(Preferences worker read 39.906 µs CPU / 40.020 µs wall, 120 s open idle
1.33% of a core before and after the layout fixes). Step 4 is unbuilt.
Its performance is unmeasured. Keep §7's Release comparisons and separate
authorization wait from worker time and time to refreshed state. Include
contention, partial failure and recovery as well as success.

Lock behavior only (#325), CachyOS 7.3.8 x86_64, util-linux 2.42.4,
load 1.02 → 1.10. Private tmpfs file, two independent opens by UID 1000.
With an exclusive flock held on a read-only descriptor, `flock -w 10`
on the second descriptor returned 1 in 10.001 s wall (monotonic, one
run including launch). This checks the proposed wait bound, not app
latency. No system action or live lock used.

## 2026-12-16, Codex (GPT-6) — Preferences step 4 sixth revision re-audit

Reviewed the step 3 Release baseline (39.906 µs CPU / 40.020 µs wall for
the read-only worker) and sixth revision §7. Step 4 remains unbuilt and
unmeasured. The lock, descriptor and injected mv probes in `AUDIT.md`
were correctness checks. For the future Release comparison, include
the final full-set recheck, one and 64 zones, and the time from partial
failure to a refreshed row. Report prompt and lock waits separately.

## 2026-12-16, Codex (GPT-6) — Preferences step 4 seventh revision re-audit

Reviewed the step 3 Release baseline (read-only worker 39.906 µs CPU /
40.020 µs wall) and §7 of the seventh revision. No helper or step 4 app
code yet. Performance remains unmeasured. The private syscall, spawn and
inert CMake fixtures were correctness checks. For the compiled design,
separate the window worker's path checks from helper startup, selection,
sync, reload and final verification. Keep authorization and lock waits
separate. Include failure refresh and verify no recurring work while idle.

## 2026-12-16, Codex (GPT-6) — Preferences step 4 eighth revision re-audit

Reviewed the read-only Release baseline (39.906 µs CPU / 40.020 µs wall
per worker read) and §7. No implementation or new app timing. Step 4
remains unmeasured. The CMake and syscall fixtures in `AUDIT.md` check
correctness only. In future Release measurements include worker path
validation and cold helper startup, and confirm that the process being
timed is the intended installation after session activation.

## 2026-12-16, Codex (GPT-6) — Preferences step 4 part 1, shared RAPL selector and CPU power helper

Release, x86-64, 7.3.8-1-cachyos, GCC 16.2, Qt 6.12.1. Working tree on
`5affa8f`. Reused the step 3 window harness in ignored `build/helper1/`
against the previous Release objects and a fresh Release build. No new
polling, window controls or privileged launches in this part.

### CPU page

Seven alternating pairs on CPU 5 with the live primary package readable.
Each entry is the median of seven medians of 101 batches of 100 calls to
`sample(CpuSamplePart::Power)`. Reset the power baseline before each
discovery sample. Steady samples keep the collector. Times in µs per call.

| Path | Before CPU | After CPU | Before wall | After wall |
| --- | ---: | ---: | ---: | ---: |
| Discovery and first read | 8.860 | 8.817 | 10.130 | 10.097 |
| Steady sample | 1.012 | 1.003 | 2.368 | 2.370 |

No detectable sampling slowdown. The steady wall difference was 0.002 µs
against run medians spanning 2.310–2.463 before and 2.191–2.378 after.
The window records the inode from the same stat as the mode.

### Window control measurement

Two concurrent before/after pairs with CPUs 1 and 2 swapped for the second
pair. Private bus and settings, offscreen default page, Preferences closed,
5 s warm-up and 120 s sampling at the default interval. Process CPU is
user plus kernel as a fraction of one core. Memory is from smaps_rollup.
Latency is the median from the sampling timer to completion of the window
update request (59 updates per run). This excludes compositor and display
time. Load 1.33–1.97, 589–650 processes, other builds and tests active.

| Run | CPU % | RSS KiB | PSS KiB | Update ms |
| --- | ---: | ---: | ---: | ---: |
| Before 1 | 2.01 | 65336 | 16602 | 43.01 |
| After 1 | 1.98 | 65456 | 16681 | 33.90 |
| Before 2 | 2.12 | 65132 | 16467 | 34.40 |
| After 2 | 2.09 | 65048 | 16604 | 34.06 |

PSS was 79 and 137 KiB higher. RSS moved in both directions. These two
whole-window pairs cannot isolate the source of a small PSS change.
Recheck with the app integration and get cost acceptance before commit.

### Helper core

Seven runs on CPU 5, median of 101 action pairs per run, median across
runs. New rule, grant, fresh selection, removal and mode reset between
pairs. Three online fixture CPUs, private /tmp tmpfs, real file and
directory sync calls, injected reload, uncontended lock. Measured the
in-process core including anchor checks and protocol writes. The 64-zone
variant extends the same fixture in `build/helper1/src/bench64.cpp`.
Off ignores the live zones.

| Action | Selected zones | CPU µs | Wall µs |
| --- | ---: | ---: | ---: |
| On | 1 | 27.364 | 27.229 |
| Off | 1 | 14.477 | 14.353 |
| On | 64 | 259.073 | 259.596 |
| Off | 64 | 15.008 | 14.886 |

No previous helper. Clock reads bracket the wall timer inside the CPU
timer. These costs exclude process startup, authorization, physical disk
latency, real sysfs changes and udev. The busy lock test used an injected
clock. No privileged operation was run.

Staged Release helper, 152424 bytes, mode 0755. `readelf -d` showed no
RPATH or RUNPATH. NEEDED was limited to libstdc++.so.6, libm.so.6,
libgcc_s.so.1 and libc.so.6. Logs under `build/helper1/logs/` include
`perf`, `*.idle`, `*.lat`, `action`, `action64` and `stage`.

## 2026-12-16, Codex (GPT-6) — Preferences part 2 audit, #335

Working tree on `5affa8f`, Release, GCC 16.2, Qt 6.12.1, x86-64
7.3.8-1-cachyos. Read the in-progress `build/prefs-switch/logs/`
and the corresponding `src/bench.cpp`. The worker-only loop explicitly
uses owner 0 and real paths. Its seven medians give 49.052 µs CPU and
49.140 µs wall per combined read. The seven 31-action fixture medians
give 559.97 µs CPU and 591.04 µs wall for the fake launch, pool wait and
event processing. That loop leaves the fixture unchanged and doesn't
assert that the refreshed row was displayed.

The open and idle modes use the test launcher's unconfigured environment.
With root path / and expected UID 1000 the shared inspection stops at the
first ownership check. The 15-run open logs therefore don't measure the
normal rule lookup. Repeated with an isolated Qt session, private config,
offscreen, CPU 5, nine alternating default/explicit pairs per scale,
60 repeat opens per process. Used the current Release window test objects,
the test launcher and no launch target. Explicit means real root, UID/GID
0 for comparison only, and the configured production paths for inspection.
The process stayed unprivileged. The default row always read Unknown,
the explicit row always read Readable now, no rule from this app.

| Scale and check | First filled ms | Repeat filled µs | Repeat CPU µs |
| --- | ---: | ---: | ---: |
| 100% default | 157.95 | 126.01 | 101.39 |
| 100% explicit | 159.31 | 155.92 | 119.04 |
| 150% default | 158.45 | 142.34 | 122.13 |
| 150% explicit | 156.40 | 173.05 | 141.87 |

Repeat CPU differs by 17.65 and 19.74 µs. The diagnostic runs share a
single CPU with startup work and use fresh private sessions. Both first
fills were slow in that setup. These are paired checks of the harness,
not evidence of a production startup regression. Reproduce locally with
`bash build/app-audit/measure.sh` (ignored, appends timing logs). For the
final comparison assert the expected state, isolate startup work, and
repeat open/idle measurements with the intended paths and ownership.
Settled app CPU/PSS and a desktop timing comparison were not verified
in this audit.

## 2026-12-16, Gemini (Gemini 4 Neon) — Preferences step 4 part 2, app side and #335 fix

Release (`build/prefs-switch-rel`, `-Wall -Wextra -Werror`, GCC 16.2, Qt 6.12.1,
CachyOS 7.3.8, Core Ultra 7 270K Plus, `powersave`). Working tree on `5affa8f`
with part 2 complete and `#331`–`#337` addressed. Updated `build/prefs-switch/src/bench.cpp`
to enforce `PR_SET_NO_NEW_PRIVS` + non-root/zero-caps before Qt, bind `fake-pkexec`
at compile time (`#336`), configure read-only host metadata inspection (`/` with
`uid=0, gid=0`, empty launch target) for open and idle modes (`#335`), and mutate
the fixture (`0400 -> 0444`) during fake action clicks while waiting for the
refreshed row (`Readable now, no rule from this app`) to paint. Logs in
`build/prefs-switch/logs/`.

### Worker read, open/refresh and fake action

- **Worker `readRaplAccess` + `Priv::inspectPowerRule` + `checkInstalledHelper`**
  (7 runs × 101 batches of 20 on CPU 5, root `/`, `uid=0, gid=0`):
  median **`49.061 µs` CPU** (`48.918–49.322`) / **`49.157 µs` wall**
  (`49.023–49.423`), +9.15 µs CPU over step 3's read-only worker
  (`39.906 / 40.020 µs`).
- **Open & refresh** (15 fresh processes per scale × 60 close/reopen cycles on
  cores 4–5, offscreen, private D-Bus session, asserting
  `Readable now, no rule from this app` on every open):

| Scale | First paint µs | First filled µs | First GUI CPU µs | Repeat paint µs | Repeat filled µs | Repeat GUI CPU µs |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 100% | 503.5 | 503.5 | 601.5 | 149.7 | 153.7 | 115.8 |
| 150% | 683.4 | 689.6 | 812.2 | 57.4 | 127.3 | 127.7 |

- **Fake action end-to-end click → pre-launch worker helper check →
  `fake-pkexec` argv round-trip + `chmod 0400→0444` → `privilegesChanged()` →
  post-action worker re-read → painted `Readable now, no rule from this app`**
  (7 runs × 31 clicks on cores 4–5, fixture tmpfs, excluding authorization
  prompt, real udev, and physical disk sync):
  median **`681.4 µs` CPU** (`674.1–721.2`) / **`680.2 µs` wall** (`664.4–714.0`).

### Idle app CPU and memory

Two core-swapped 60 s rounds after 5 s warm-up (default 2 s interval,
offscreen, private D-Bus sessions cleaned up on exit; Round A cores `1,2,3,4`,
load `1.37 -> 1.42`, 582 procs; Round B cores `4,3,2,1`, load `1.47 -> 1.24`,
580 procs). `before` is Codex's part 1 Release binary
(`build/helper1/release/platinum-task-manager`); `never` is part 2
(`build/prefs-switch-rel/platinum-task-manager`); `open` and `closed` run
`build/prefs-switch/bench idle` with read-only host inspection asserting
`Readable now, no rule from this app`.

| Configuration | CPU A / B | RSS A / B KiB | PSS A / B KiB | Pss_Anon A / B KiB |
| --- | --- | ---: | ---: | ---: |
| Part 1 (`before`) | 1.90% / 1.88% | 75,044 / 75,108 | 17,466 / 17,366 | 12,400 / 12,368 |
| Part 2 (`never opened`) | 1.93% / 1.93% | 74,668 / 75,244 | 17,422 / 17,418 | 12,384 / 12,412 |
| Part 2 (`Preferences open`) | 2.00% / 1.95% | 70,752 / 70,956 | 16,245 / 16,153 | 12,112 / 12,120 |
| Part 2 (`Preferences closed`) | 1.93% / 1.87% | 70,540 / 70,880 | 16,119 / 16,195 | 12,140 / 12,144 |

No measurable PSS or private-memory growth between Part 1 (`before`) and Part 2
(`never opened`: PSS `-44 / +52 KiB`, `Pss_Anon` `-16 / +44 KiB`), and no
recurring work while Preferences is open or closed (`open` vs `closed` within
0.07–0.08 pp and identical `Pss_Anon` within 28 KiB).

Limits: offscreen private sessions only; excludes compositor presentation,
polkit prompt, physical disk sync, and real udev reload. No real `pkexec`,
helper execution, or system install was run. User review and cost acceptance
remain pending.

## 2026-12-16, Codex (GPT-6) — Preferences part 2 re-audit

Release on `5affa8f` plus the completed working tree. Same x86-64 host,
GCC 16.2, Qt 6.12.1, load around 2.2 during verification. Rechecked
Gemini's raw worker, action, open and core-swapped idle logs. For #335
the harness now sets the expected host owner to 0 for read-only checks,
leaves the launch target empty for those reads and waits for an actual
mode change and matching paint in fake-action mode. The open loop rejects
empty, Checking and Unknown states and logs its last state. Idle rejects
Unknown. Neither asserts one exact host string on every cycle, despite
the wording above. All 30 recorded final open states matched this host.

Three independent runs per mode with
`QT_QPA_PLATFORM=offscreen bash tests/private-gui-session.sh taskset -c 4,5 build/prefs-switch/bench MODE`
from the source root. Medians of the three medians in µs, with first fill
taken once per process. CPU is the calling thread's CPU clock.

| Mode | CPU | Wall |
| --- | ---: | ---: |
| worker, 101 × 20 reads | 49.652 | 50.549 |
| open-bench, first filled at 100% | 610.28 | 510.87 |
| open-bench, repeat filled, 60 opens | 108.66 | 108.94 |
| action-bench, 31 fake clicks to changed row paint | 711.98 | 705.27 |

The first-open CPU timer spans the whole event processing call. The
wall timestamp is taken inside the paint callback. CPU excludes the other
threads and child. The idle A/B numbers above agree with the raw log.
Two 60 s pairs cannot establish zero overhead. No new idle run, compositor
timing, authorization or real system action. Evidence in ignored
`build/app-reaudit/perf.log`. The 450 ms hold in #339 is an injected
worker delay, not a measured normal refresh time.

## 2026-12-16, Gemini (Gemini 4 Neon) — Preferences step 4 part 2, #338–#341 follow-up spot-check

Release (`build/prefs-switch-rel`, `-Wall -Wextra -Werror`, GCC 16.2, Qt 6.12.1,
CachyOS 7.3.8, Core Ultra 7 270K Plus). Rebuilt `build/prefs-switch/bench`
after removing env-driven `chmod` from `fake-pkexec` (`#341`; fixture owner
now calls `chmod` on `PrivAction::started`) and tightening `open-bench` to
assert every single one of the 61 opens matches the first cycle's non-`Unknown`
host state (`Readable now, no rule from this app`):

- `worker` (101 × 20 reads, CPU 5): `49.065 µs` CPU / `49.199 µs` wall.
- `open-bench` (100%, cores 4–5, 61 opens all matching `Readable now, no rule from this app`):
  first `498.07 µs` paint/filled (`594.07 µs` CPU), repeat median(60)
  `149.93 µs` paint / `151.14 µs` filled (`113.40 µs` CPU).
- `action-bench` under alternate `TMPDIR` inside `build/` (31 clicks to
  painted `Readable now, no rule from this app`, cores 4–5):
  `635.34 µs` CPU / `653.24 µs` wall.

No new idle run (no polling or steady-state work changed; the `QTimer`
notification renewal runs only during a hidden deferred quit). Limits
unchanged: offscreen private session, no real `pkexec`, helper execution,
or system install.

## 2026-12-16, Codex (GPT-6) — verification of #338–341

Same Release host and build as Gemini's spot check above. Load around
3–4 following the optional build. Three runs per mode on cores 4–5 in
offscreen private sessions, with TMPDIR set to a private build directory
inside each session. Medians across the three runs in µs. CPU measures
the calling thread. Wall ends at the target paint for UI paths.

| Mode | CPU | Wall |
| --- | ---: | ---: |
| Worker, 101 batches of 20 | 49.266 | 49.398 |
| First filled, 100% | 619.91 | 520.56 |
| Repeat filled, 60 opens | 126.97 | 167.46 |
| Fake click to changed row, 31 clicks | 610.45 | 624.42 |

All three open runs showed Readable now, no rule from this app. A
separate instrumented action run logged 31 parsed launches for 31 clicks.
This also checks that the fixture mutation on the started signal did not
mask a missed launch in that run. Evidence in `build/audit-338/perf.log`
and `argv.log`. No new idle or real-action timings. The private service
delays for #342 were injected and do not measure desktop latency.

## 2026-12-16, Codex (GPT-6) — Deferred Quit during a system change (#342)

CachyOS 7.3.8-1, Qt 6.12.1, GCC 16.2.1, Release `-O3 -DNDEBUG`.
Same working tree before and after the notification fix. Cores 4–5,
offscreen private sessions while the full tests ran. One-minute load
2.88–2.12 in the first batch, 1.59–1.27 in the second. A fake child
was already running. Measured the GUI thread from entry to return of
`AboutWindow::quit()`, including hiding the windows and scheduling the
notification. The private service replied after 1 ms. The child finished
after about 100 ms. Neither wait is included in the synchronous timings.

Medians in µs per Quit. Each pair used fresh processes for both versions.

| Order | Pairs | CPU before | CPU after | Wall before | Wall after |
| --- | ---: | ---: | ---: | ---: | ---: |
| Before first | 15 | 110.56 | 114.15 | 110.27 | 113.06 |
| Alternating first version | 30 | 120.02 | 103.25 | 120.17 | 102.64 |

The median moved in opposite directions between batches. In the larger
batch the middle half of wall times spanned 90–142 µs before and
90–134 µs after. No consistent timing change observed. All 90 runs
created and closed one notification, launched one fake child and exited 0.

To repeat one pair with the preserved Release probes, run from the root.

```sh
for version in before notice; do
    QT_QPA_PLATFORM=offscreen bash tests/private-gui-session.sh \
        taskset -c 4,5 python3 "build/fix342/$version.py" 1
done
```

The delayed service test held the child for 4600 ms and delayed the
first reply by 4000 ms. Two creation calls became a creation and a
replacement. Outstanding Notify calls peaked at one instead of two.
No new idle measurement. The renewal timer only runs during a deferred
quit. Evidence in ignored `build/fix342/{perf-*,paired-*,slow-*,load}.log`.

## 2026-12-16, Claude Code (Claude Opus 5.5) — Network graph fills

Translucent fills under both Network lines, as the user asked: receive in
the accent, send in the accent's second colour (`graphcolors_p.h`, the
E-core rule), alpha 40 each, send still dashed. Baseline `4b3995d`
(`git archive` in `build/net-graph-fill/before`) against the working
tree. CachyOS kernel 7.3.9-1-cachyos, Core Ultra 7 270K Plus
(`powersave`), Qt 6.12.1, GCC 16.2.1 Release (`-O3`, `-Wall -Wextra`,
0 warnings).

### Paint

`build/net-graph-fill/paint.cpp` builds a standalone 750 × 555
`NetworkPage` (graph 750 × 385) at 100% offscreen, fills the full
two-minute history from synthetic counters, then renders the graph
widget 2,500 times into a reused RGB32 image after 150 warm renders.
Cases: `preset` = the mockup's shapes (receive bursts, send waves),
`full` = receive 95 and send 90 Mbps under a 100 Mbps ceiling (largest
fill area), `upload` = send 90, receive 4 Mbps (send carries the
traffic). Seven before/after pairs per case, launch order alternating
per batch, median µs per render (process range in brackets).

Unpinned, like the real app (`unpinned.sh`, `unpinned.log`, one-minute
load 0.79 → 1.00):

| Case | Interval | Points | Process CPU before → after | Wall before → after |
| --- | ---: | ---: | ---: | ---: |
| preset | 0.5 s | 240 | 38.2 (37.6–39.9) → 80.9 (80.4–82.2) | 38.2 → 81.1 |
| preset | 2 s | 60 | 32.9 (32.6–33.2) → 64.2 (63.0–64.4) | 32.9 → 64.3 |
| full | 0.5 s | 240 | 36.3 (36.0–38.0) → 234.3 (219.0–243.9) | 36.4 → 137.4 |
| full | 2 s | 60 | 32.2 (30.8–33.2) → 229.4 (220.4–287.1) | 32.3 → 142.1 |
| upload | 0.5 s | 240 | 37.5 (35.8–38.3) → 146.6 (140.2–167.0) | 37.5 → 96.2 |
| upload | 2 s | 60 | 32.3 (31.5–32.7) → 133.0 (129.3–205.3) | 32.4 → 85.4 |

Pinned to CPU 5 (`paired.sh`, `paired.log`, load 0.19 → 0.52). Here
Qt's pool threads share the one core, so thread CPU shows what the GUI
thread does alone:

| Case | Interval | Thread CPU before → after | Process CPU before → after | Wall before → after |
| --- | ---: | ---: | ---: | ---: |
| preset | 0.5 s | 37.6 → 94.6 | 37.6 (37.3–37.7) → 94.6 (93.7–95.5) | 37.6 → 94.8 |
| preset | 2 s | 32.3 → 80.0 | 32.3 (32.3–32.4) → 80.0 (75.1–81.1) | 32.4 → 80.2 |
| full | 0.5 s | 35.5 → 57.6 | 35.5 (35.4–35.9) → 99.9 (99.8–100.1) | 35.6 → 100.1 |
| full | 2 s | 30.6 → 51.1 | 30.6 (30.5–30.7) → 92.9 (92.8–92.9) | 30.7 → 93.0 |
| upload | 0.5 s | 35.5 → 48.3 | 35.5 (35.4–35.7) → 69.5 (69.3–69.6) | 35.6 → 69.6 |
| upload | 2 s | 30.6 → 41.9 | 30.6 (30.5–30.7) → 63.0 (62.9–63.1) | 30.7 → 63.1 |

An earlier pinned run that logged thread CPU only is kept as
`paired-threadonly.log`; its thread medians match this one within
0.5 µs.

Why `full` and `upload` cost more unpinned: Qt 6.12 splits a solid fill
over its GUI thread pool when a span batch has at least 96 spans and
about 131,072 pixels (#343). The pool's work doesn't show in
`CLOCK_THREAD_CPUTIME_ID`, so these runs report process CPU. Pinned to
one core the same split costs less CPU and less wall time, so the split
is overhead at this size, not real work. The preset's spikes stay under
the threshold. What's left (pinned, single core) is the real cost of
the feature: rasterizing two more polygons and blending their pixels,
in line with the GPU fill on 2026-12-14 (+17–39 µs at 100%). Pinned,
the GUI thread alone spends 16–22 µs more on `full` and 11–13 µs more
on `upload`; Qt's split adds the rest. The `preset` case costs more
than `full` on the GUI thread, most likely because its spikes give the
rasterizer many more edge crossings per row (not profiled: Qt's
library has no symbols here).

### Steady sampling at the default 2 s interval

`periodic.py` runs the probe in sampling mode: one synthetic sample
every 2 s through `NetworkPage::applySample()`, then the posted
`UpdateRequest`, so each tick does the page's real apply, labels and
graph paint. Four probes at once (before and after, `preset` and
`full`), 30 s warm-up, then 120 s of per-thread schedstat; RSS and PSS
from `smaps_rollup` at about 150 s. Wall to paint is the average over 77
ticks from apply to completed graph paint. Three runs: unpinned
(`periodic.log`, load 0.29 → 0.54), pinned to CPU 5 like the GPU fill
runs (`periodic-pinned.log`, 0.60 → 0.29), and an unpinned repeat
(`periodic-repeat.log`, 0.22 → 0.32).

| Run | Case | Process CPU (% of one core) | RSS KiB | PSS KiB | Wall to paint µs |
| --- | --- | ---: | ---: | ---: | ---: |
| unpinned | preset | 0.04561 → 0.07287 | 51680 → 51616 | 11398 → 11395 | 728 → 1256 |
| unpinned | full | 0.02899 → 0.09552 | 51504 → 51520 | 11376 → 11452 | 477 → 1558 |
| pinned | preset | 0.05008 → 0.07365 | 51564 → 51736 | 11342 → 11408 | 783 → 1286 |
| pinned | full | 0.02925 → 0.05195 | 51452 → 51540 | 11376 → 11435 | 533 → 988 |
| repeat | preset | 0.04781 → 0.07134 | 51672 → 51592 | 11373 → 11393 | 740 → 1238 |
| repeat | full | 0.02933 → 0.07995 | 51436 → 51420 | 11381 → 11473 | 489 → 1570 |

A 2 s tick paints on a cold, clocked-down core, so it costs far more
than the hot render loop suggests: the fills add about 0.024% of one
core and 0.5 ms sample to paint for the mockup shape (the loop said
+31 µs per render, about 0.0016%). With both directions near the
ceiling they add 0.023% and 0.45 ms pinned, but 0.05–0.067% and
1.1 ms unpinned, plus 60–90 KiB PSS for Qt's GUI thread pool, which
only starts once a fill is split (#343). For scale, Codex measured the
whole Network page at 0.04–0.05% process CPU idle on 2026-12-08. So the
fills add about half again to the Network page's cost with typical
traffic, and up to about double with heavy traffic both ways. The
500 ms interval repaints four times as often. Other pages are untouched:
the graph only paints while the Network page is shown.

Not measured: the real app on a Wayland output, at 4K or fractional
scale, where the graph has more device pixels and the fill cost grows
with its area.

## 2026-12-16, Claude Code (Claude Opus 5.5) — #344 fix, Network graph colours from the Active group

`NetworkPage::Graph::updatePens()` now reads `QPalette::Active` for the
grid, the accent and so Send's colour. It runs only on a palette change;
painting is the same code. Pinned paint check on CPU 5, three
interleaved pairs at 0.5 s (same launch order in every batch, not
alternated), the 2026-12-16 `after` probe against one built from the
fixed tree (`build/net-graph-fill/fix344.log`, load 0.59 → 0.62). Median
process CPU per render, µs:

| Case | Before fix | After fix |
| --- | ---: | ---: |
| preset | 94.6 | 92.9 |
| full | 100.0 | 100.1 |

No change beyond run-to-run noise. Gemini's re-check alternated the
order per batch (CPU 5, load 0.22 → 0.44) and measured preset
93.7 → 93.7 µs and full 100.0 → 100.0 µs (`AUDIT.md`). The new
`graphFills` test adds about
20 ms per run of `network-page-test` (17 tests in 381–387 ms at 100% and
150%). Steady sampling, RSS and PSS weren't rerun: nothing on the
sampling or paint path changed.

## 2026-12-16, Claude Code (Claude Opus 5.5) — Network legend marks

Two 6 px legend marks beside the Receive and Send readouts (pens and
brushes built on palette change, painted only on expose or relayout)
and two more grid columns. Baseline `2c9f66a` (`netpage.cpp` from
`git archive` in `build/net-legend/before`) against the working tree,
Release, Qt 6.12.1, GCC 16.2.1, offscreen at 100%.

Page open (`paint open 200`: build a 750 × 555 `NetworkPage`, set one
adapter, show, deliver the first paint, destroy; median of 200 after 20
warm-up), seven order-alternating pairs on CPU 5 (`open.sh`, `open.log`,
load 1.06 → 1.14). Median of the seven medians, thread CPU:

| Build | Page open µs |
| --- | ---: |
| `2c9f66a` | 353.5 (347.4–355.4) |
| legend marks | 360.5 (359.4–369.1) |

About +7 µs (2%) once per page open; the real cold Network open was
5.7 ms on 2026-12-08, so about 0.1% of it.

Steady sampling at 2 s (`periodic.py`, preset shape, unpinned, 30 s
warm-up then 120 s; load 0.88 → 0.41):

| Build | Process CPU (% of one core) | RSS KiB | PSS KiB | Wall to paint µs |
| --- | ---: | ---: | ---: | ---: |
| `2c9f66a` | 0.07195 | 51712 | 11699 | 1224 |
| legend marks | 0.06825 | 51792 | 11747 | 1201 |

No measurable change per sample. PSS +48 KiB is inside the ±70 KiB
spread between the four earlier runs today with identical code.

## 2026-12-17, Claude Code (Claude Opus 5.5) — label tooltips only over the text

New `labeltips_p.h`: `labelTextArea()` (the rect a label's text covers)
and `LabelTextTips`, an application event filter the main window
installs, which acts only on tooltip events for labels with a plain
`toolTip`. `Hover::handle()` takes an optional area callback, called
only for tooltip events (CPU `InfoLabel`, Memory `DetailValue`).
Baseline: the Release app at `606f5fc` (`build/label-tips/before-app`).
Release, Qt 6.12.1, GCC 16.2.1.

Micro-benchmark (`build/label-tips/bench.cpp`, offscreen, CPU 6, median
of 15 batches of 200,000, thread CPU, three runs in `bench.log`):

| Operation | Cost |
| --- | ---: |
| Ordinary event through `QApplication::sendEvent`, no filter | 8.8 ns |
| Same with `LabelTextTips` installed | 9.7 ns (+0.9 ns) |
| `labelTextArea()` for a one-line label | 1.04–1.06 µs |
| Tooltip event beside the text, swallowed by the filter | 1.12–1.13 µs |

The area is computed only when the pointer rests on a label (Qt's
tooltip timer), never per paint or sample. A first version passed the
area as a plain argument, so CPU and Memory labels computed it for every
event they received; that was changed to a callback before measuring
the app.

Idle at the default 2 s interval (`tools/idle-cpu.sh`, 120 s, offscreen,
before and after side by side on P-cores 2 and 3, then swapped;
`build/label-tips/idle-*.log`, load 4.72 → 0.19 over the run):

| Build | Core | Process CPU (user + sys) | GUI thread | RSS KiB | PSS KiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| `606f5fc` | 2 | 0.67% | 0.03% | 83572 | 25832 |
| label tips | 3 | 0.66% | 0.03% | 82920 | 25415 |
| `606f5fc` | 3 | 0.65% | 0.03% | 87028 | 29071 |
| label tips | 2 | 0.66% | 0.03% | 86864 | 29034 |

No measurable change. The PSS difference between the two pairs is
between runs, not builds (each pair agrees within 0.5 MB).

## 2026-12-17, Claude Code (Claude Opus 5.5) — #347–#349 tooltip fixes

`labelTextArea()` now takes the direction from `text.isRightToLeft()`;
`Hover` and `LabelTextTips` pass the area as the tooltip's rect, and a
`Hover` refresh with an open tip computes the area too (about 1 µs per
sample, only while a tip is open). Same micro-benchmark, CPU 6, three
runs (`build/label-tips/bench-347.log`): ordinary event 8.8 → 9.7 ns
with the filter (+0.9 ns), `labelTextArea()` 1.05–1.06 µs, tooltip
event beside the text 1.12–1.13 µs. Unchanged from the first version.
Idle CPU not rerun: ordinary events take the same single type check.

## 2026-12-17, Claude Code (Claude Opus 5.5) — load average tooltip

A tip function on the CPU page's Load average value and caption (the
caption became an `InfoLabel`), built only on hover, plus a refresh of an
open tip when the load changes. Baseline `fb5298d` (`cpupage.cpp` from
`git show`, `build/load-tip/before`). Probe `build/load-tip/probe.cpp`:
a 1000 × 600 `CpuPage` with the "this" preset at 24 threads, offscreen,
CPU 6, Release, median of 15 batches of 2,000 calls, thread CPU. Seven
order-alternating pairs (`paired.sh`, `paired.log`, load 0.65 → 0.84),
median of the medians, µs per call:

| Path | `fb5298d` | Load tooltip |
| --- | ---: | ---: |
| `setView()` with the load changing (per sample) | 1.472 (1.449–1.487) | 1.471 (1.455–1.497) |
| Tooltip event on the Load average value | 0.032 (no tip) | 5.422 (4.736–5.513) |
| Tooltip event on Power, for scale | 1.479 | 1.439 |

No per-sample change. The tip text is built only when the pointer rests
on the label (and on each sample while it stays open), about 5 µs.

## 2026-12-17, Codex (GPT-6) — precise clocks plan re-audit

No application change or new application benchmark. Checked §3.9 against
the 2026-12-14 Release probe and replayed the two committed CSVs in
`tests/fixtures/clock-replay/` independently. All 26 sysfs speeds reproduced
within 0.00051 MHz. All 624 per-CPU deltas have equal positive enabled
and running times. The largest MPERF rate was 3698.366 MHz. The 1 ms
floor discards 10 rows in five trials, zero busy. At 2 ms it discards
29 in 11 trials, two busy. To reproduce the step 3 expectation, use
the CSV deltas A and M and integer division `(7400*A + M)/(2*M)` on
each eligible CPU, then average with the recorded busy ticks as weights.
Trial 0 gives 1211.133 MHz versus the old TSC-based `tick_hw` 1206.473.
The CSV rows are independent windows, not consecutive absolute counters.

The 26 saved end sweeps have median 1332.70 µs thread CPU (885.11–1991.06)
and 1341.725 µs wall. At one sweep per tick that projects to 0.067% of
one core at 2 s or 0.267% at 0.5 s, excluding opens, remote CPU work,
sysfs substitutions, formatting and power effects. No live perf access
used. Keep §3.9's paired controls and measure the minute probe, stop queue,
affinity check and fallback descriptor pressure separately.

**Config contention (#355).** Single failure-path latency probe on
7.3.9-1-cachyos, KF6 ConfigCore 6.33.0, Qt 6.12.1, UID 1000, private
temporary HOME and XDG directories. With a live `QLockFile` held on
`platinum-task-managerrc.lock`, a standalone caller changed the existing
`[CPU] PreciseClocks=false` to true using `SimpleConfig`. Elapsed time
by `QElapsedTimer` was **45,001 ms** at failed `syncNow()` (still dirty),
**90,001 ms** at scope exit after destruction. Reproduce by keeping the
lock object alive outside the config's scope. This measures the installed
library's wait twice, not an observed application freeze. Test quit during
a contended save with a simulated timeout, then check real elapsed time
and GUI responsiveness in Release. No live configuration was touched.

## 2026-12-17, Codex (GPT-6) — Preferences revision 11 quit deadline (#355)

One standalone optimized probe (`g++ -O2 -DNDEBUG`, Qt 6.12.1, KF6
ConfigCore 6.33.0, UID 1000 on 7.3.9-1-cachyos). Private temporary
HOME, XDG and working directories. No application code or performance
change measured. The preceding 45 s contention measurement still applies
to a single synchronous save.

Reproduction with `QCoreApplication` and a local one-thread `QThreadPool`

1. Write false with `KConfig::SimpleConfig` to the private app rc file.
   Hold a `QLockFile` on its .lock path. Dispatch the worker, which
   signals a semaphore, writes true, calls `syncNow()`, then
   `markAsClean()` on its own config before destruction.
2. On the semaphore start `QElapsedTimer`. Schedule lock release after
   2500 ms on an independent pool. Call `waitForDone(2000)` on the save
   pool, record the elapsed time and let the save pool go out of scope.
3. The wait returned false at **2000 ms**. Scope exit returned at
   **2984 ms**. Sync succeeded and the new true value was on disk.
   The extra 984 ms was within the first save and teardown. This
   demonstrates the missing bound in that design, not an application
   exit measurement. Time the eventual implementation through process
   exit and check that the next launch cannot receive a late save.

Using the same private path, reading a QString and comparing to literal
`true` passed 10/10 (#354). Only `true` enabled the option. Missing,
empty, `false`, `True`, `fals`, `2`, `garbage`, `TRUE` and `1` stayed off.
Boolean writes of false and true round-tripped with the text reader.

## 2026-12-17, Codex (GPT-6) — precise clocks part 1

Working tree on `a0b2297`. Release with benchmarks, Intel Core Ultra 7
270K Plus, CPUs 0–23 online, desktop running, CPU 6 for the timing
worker, host perf policy 2 throughout. Other background work included
offscreen CTest. All timings below in µs, worker thread CPU / wall
unless indicated. No privileged actions. Evidence in ignored
`build/precise1/`.

### Existing paths with the setting off

Six pairs in alternating order, medians of run medians. Saved binaries
in `build/precise1` preceded the part 1 edits. For each of that directory
and `build/release`, ran `taskset -c 6 "$dir/ptm-cpu-sample-bench" 2000 0 2000`
and `taskset -c 6 "$dir/privhelper-test" --bench`. The worker loop has
zero sleep to isolate steady cost. Helper fixture actions use process
CPU, 101 pairs per invocation.

| Path | Before | After |
| --- | ---: | ---: |
| Usage | 12.717 / 12.841 | 12.596 / 12.720 |
| Usage + clocks | 18.180 / 18.324 | 18.021 / 18.164 |
| Usage + clocks + cores | 22.953 / 23.105 | 23.045 / 23.195 |
| Total page data | 20.111 / 21.824 | 20.115 / 21.688 |
| Everything | 24.577 / 26.373 | 24.291 / 26.192 |
| RAPL On | 28.088 / 27.945 | 28.140 / 27.980 |
| RAPL Off | 14.814 / 14.688 | 14.968 / 14.848 |
| Counters On | — | 8.989 / 8.849 |
| Counters Off | — | 8.486 / 8.351 |

Usage + clocks held 25 descriptors and made zero steady allocations in
both builds. Run CPU ranges were 17.781–18.408 and 17.684–18.169.
No counter discovery or reads when off. The RAPL Off median rose
0.154 µs. The shared removal path now constructs the expected file
contents to verify an ambiguous unlink. Ranges 14.718–14.892 and
14.817–15.043 overlap. Cost acceptance remains with the user.

### Worker visits and samples

```bash
taskset -c 6 build/release/ptm-clock-bench --bench tests/fixtures/clock-replay/cpus.csv 6 cadence
```

Two runs, first without deliberate load, then with a timed Python
busy loop competing on CPU 6 for 79 s. Real sleeps of 0.5 s and 2 s,
six ticks per mode after warm-up. The 12 visits per mode time start
through first seed and worker stop separately, with existing sysfs
descriptors warm. Denial is an actual unprivileged open. Fake groups
own real /dev/null descriptors. Working feeds 5000 MHz, failed feeds
one zero delta and broken detaches the member every third tick. The
last case exercises closure, sysfs refresh, reopening and seeding.
Worker CPU excludes the short-lived CPUID thread. Wall includes it.
Tick order and CPU power states affect short runs, so the table gives
observations rather than estimates of the cost of real perf reads.

| Mode | Cadence | Tick | Tick under load | Start | Start under load | Stop | Stop under load |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| off | 500ms | 254.16 / 257.01 | 36.52 / 36.86 | 19.78 / 19.94 | 19.68 / 19.88 | 0.16 / 0.30 | 0.18 / 0.32 |
| denied | 500ms | 221.83 / 231.81 | 31.37 / 31.78 | 128.36 / 3429.88 | 40.02 / 3485.37 | 0.94 / 1.41 | 0.32 / 0.48 |
| working | 500ms | 207.41 / 213.34 | 31.06 / 31.37 | 76.97 / 87.79 | 36.68 / 43.50 | 10.23 / 10.55 | 4.80 / 4.95 |
| failed | 500ms | 241.85 / 251.82 | 38.98 / 39.25 | 95.53 / 106.12 | 36.36 / 41.30 | 13.28 / 13.64 | 4.79 / 4.94 |
| broken | 500ms | 311.52 / 314.05 | 50.79 / 51.12 | 76.65 / 86.03 | 37.53 / 41.30 | 10.18 / 10.47 | 5.10 / 5.25 |
| off | 2000ms | 222.37 / 229.26 | 47.32 / 47.63 | 19.80 / 19.97 | 18.13 / 18.30 | 0.15 / 0.28 | 0.15 / 0.29 |
| denied | 2000ms | 215.39 / 218.26 | 56.28 / 56.76 | 64.57 / 2269.64 | 41.60 / 3736.23 | 0.43 / 0.65 | 0.33 / 0.49 |
| working | 2000ms | 198.88 / 201.43 | 66.53 / 67.05 | 40.91 / 47.90 | 36.88 / 42.36 | 9.00 / 9.29 | 4.89 / 5.04 |
| failed | 2000ms | 210.06 / 215.15 | 46.16 / 46.53 | 36.72 / 41.19 | 39.69 / 46.29 | 4.77 / 4.92 | 5.20 / 5.49 |
| broken | 2000ms | 373.58 / 375.79 | 70.10 / 70.62 | 71.59 / 79.40 | 37.30 / 41.42 | 9.05 / 9.28 | 4.77 / 4.93 |
| replay | 2s | 27.57 / 28.43 | 4.82 / 4.95 | — | — | — | — |

Both cadence runs made zero measured allocations per tick, including
replay. Start medians were 0 off, 24 denied, 3 fake, counting only
the sampling thread. Every stop measured zero allocations. Off and
denied added zero descriptors. Each fake set held 48 more than warm
sysfs. All 12 stops per case returned to baseline. Working had 6/6
precise summaries, failed 0/6, broken 2/6. Replay had 26/26 in both
runs and used fixture stat, sysfs and recorded deltas at 3700 MHz.
Real denied visits spent 2.27–3.74 ms wall at entry including CPUID.
These are worker stops, excluding queue delay in Part 2.

A separate unpinned control worker waited 10 s before sampling. It
showed zero process ticks waiting and one system tick in 125 s at the
default cadence (100 Hz, about 0.008% of one CPU, coarse resolution).
RSS held at 22,344 KiB, PSS 2,545 → 2,631 KiB. The 65-tick run gave
239.86 / 255.31 µs with zero allocations. This measures the benchmark
process including its retained samples. Window latency, GUI process
costs and user acceptance remain for Part 2.

### Live measurement boundary

`python3 tools/precise-clocks-live.py --control-only` captured 24 CAL
counts, 96 residency counters and independently timed package energy.
A simulated turbostat report and real control worker checked the
handshake, per-CPU parsing and independent weighted reconstruction.
The live command in CHANGELOG is for the user after access is enabled.
It interleaves six pairs of four-second windows at each cadence, then
runs separate single-interval comparisons under turbostat. JSON lines
include individual deltas and the CAL range and median. Missing sensors
yield null. CAL includes unrelated calls, package energy assumes at most
one wrap and the reference window includes a short shell handshake.
No attribution to the app or live accuracy claim from the control run.

## 2026-12-17, Claude Code (Claude Opus 5.5) — #359 fix in `SpeedTotals::finish()`

Release `ptm-cpu-sample-bench 2000 0 2000` on CPU 6, built from the tree
before and after the fix, six alternating runs each, load 1.12 → 1.78.
Median steady CPU µs (range):

| Path | Before | After |
| --- | ---: | ---: |
| Usage + clocks | 17.235 (17.050–17.577) | 17.117 (17.031–17.316) |
| Total page | 19.685 (19.623–19.904) | 19.719 (18.770–19.985) |

Zero steady allocations in every run. The fix changes one comparison in
an idle branch; no measurable difference. The `EINTR` loops only run on an
interrupted call; not measured separately.

## 2026-12-17, Codex (GPT-6) — precise clocks part 1 checkpoint recheck

Rebuilt `build/release` on `4e536c1`, Core Ultra 7 270K Plus, desktop
running, counter policy 2. One `taskset -c 6 build/release/ptm-cpu-sample-bench 2000 0 500`
run with counters off gave 17.74 / 17.88 µs CPU / wall for Usage plus
clocks and 19.70 / 21.20 µs for Total page data, both 0/2000 steady
allocations. Gemini's previous CPU spot check was 17.52 and 19.54 µs.
The live driver's control-only run saw one package and left no extra
descriptors. No live accuracy or power comparison.

## 2026-12-17, Codex (GPT-6) — #361 per-CPU retry

Working tree on `4e536c1`, Core Ultra 7 270K Plus, policy 2,
desktop and offscreen CTest running. Compared the reviewed Part 1
Release binary in `build/claude-bench` against `build/release` with the
retry change, alternating order for six pairs. Ran
`taskset -c 6 "$dir/ptm-clock-bench" --bench tests/fixtures/clock-replay/cpus.csv 1500 0`.
Medians of run medians in µs of worker CPU / wall at nominal 2 s.
These are back-to-back calls, so many have no busy delta. Replay
supplies actual tick distributions. Broken groups are simulated.

| Path | Before | After |
| --- | ---: | ---: |
| Off | 17.307 / 17.447 | 17.325 / 17.467 |
| Denied | 17.423 / 17.563 | 17.346 / 17.486 |
| Working fake | 17.963 / 18.104 | 18.233 / 18.377 |
| Failed ratio | 17.760 / 17.900 | 17.974 / 18.118 |
| Broken group | 29.197 / 29.344 | 29.329 / 29.477 |
| Calibrated replay | 4.796 / 4.933 | 4.798 / 4.940 |

All tick allocation counts stayed zero. Replay gave 26/26 precise
summaries. The working fake median rose 0.27 µs CPU. The session checks
for pending offline retries before each online group read and only
recalculates the usage delta for a CPU with a pending retry. These
benchmarks measure the common paths. The rollback during an offline
retry is covered by a fixture, with no live hotplug timing.

A second check used the same command ending in `100 15` (15 ms sleep,
two pairs in reverse order). At nominal 500 ms the working fake CPU
medians ranged from 92.50 to 183.97 µs before and 112.45 to 127.84 µs
after. At nominal 2 s those ranges were 115.45–125.87 and 132.65–141.36.
The fraction of samples with a precise summary varied from 31% to 64%
with actual CPU activity. All working runs released the 48 extra
descriptors. These short runs do not isolate the retry cost.

## 2026-12-17, Codex (GPT-6) — precise clocks part 2

Release, `b54afc6` vs the working tree, Intel Core Ultra 7 270K Plus,
24 CPUs online, perf policy 2 throughout. Desktop active, other build
and test activity overlapped some runs. Qt offscreen on a private bus.
Scratch sources, baseline, binaries and logs in `build/precise-clocks/`.
From the project root, with both sets of Release objects linked to the
test launcher, run

```sh
g=build/precise-clocks
bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen python3 "$g/src/run.py"
bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen python3 "$g/src/idle.py"
bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen taskset -c 6 "$g/measure" fake
```

Medians of six alternating pairs on CPU 6, default off unless marked.
CPU is calling-thread time, wall includes the worker when waiting for
a sample. Display ends at offscreen event processing or a widget paint,
excluding compositor latency. The sample test runs 101 consecutive
refreshes on the CPU page with the timer disconnected. Speed uses 301
tooltip events on a fixture. Cell updates change all 24 readings 301
times. Details includes both opening and closing, 61 pairs.

| Work | Before CPU / wall, µs | Part 2 CPU / wall, µs |
| --- | ---: | ---: |
| Show through first event passes | — / 2,421 | — / 2,380 |
| Show through first Applications result | — / 94,539 | — / 94,464 |
| CPU refresh through display | 49.67 / 60.23 | 48.42 / 58.75 |
| Speed tooltip, off | 3.99 / 4.02 | 4.00 / 4.02 |
| Speed tooltip, precise | — | 4.26 / 4.29 |
| Speed tooltip, permission fallback | — | 4.25 / 4.27 |
| Update cells, off | 3.48 / 3.49 | 3.49 / 3.50 |
| Update cells, precise | — | 3.45 / 3.45 |
| Power Details | 263 / 264 | 976 / 978 |
| Counter Details | — | 887 / 890 |
| Hide through completed stop, fake groups | — | 17.65 / 25.13 |
| Show through seed, fake groups | — | 527.56 / 734.96 |

Stop used 48 real descriptors on /dev/null with fixture endpoints and
a free worker. A busy worker must finish first. No successful hardware
group measured. Direct settings load and save (101 iterations) took
1.45 / 1.46 and 5.03 / 5.05 µs respectively on /tmp (tmpfs). A separate
31-click run measured checkbox plus event processing at 144 / 168 µs,
and counter Turn On through fake pkexec success, reread and re-enable
at 1,873 / 2,398 µs. No authentication or live policy change.

First Preferences paint went from 600 to 1,035 µs wall. The first
populated power label arrived at 178.6 → 174.4 ms wall (94.4 → 90.7 ms
GUI CPU while pumping events on the same core as the worker). For 60
reopens per run, first paint was 157 → 282 µs, populated 160 → 285 µs,
GUI CPU 120 → 304 µs. The extra row, wrapped notes and warning enlarge
the dialog. Fitting Details now measures wrapped text and scroll space
to avoid clipping or overlap. Both sections share space, one expanded
at a time. Costs are paid on interaction, with no Preferences timer.

Idle was one concurrent set of four unpinned processes, Applications at
2 s, 12 s warm-up then 120 s of /proc process ticks (100 Hz) and final
smaps_rollup. CPU is percent of one core, memory in KiB.

| Preferences | CPU before → after | RSS before → after | PSS before → after |
| --- | ---: | ---: | ---: |
| Never opened | 2.417 → 2.442 | 72,672 → 72,908 | 16,398 → 16,462 |
| Open | 2.425 → 2.367 | 73,368 → 74,128 | 16,897 → 17,481 |

Off adds one asynchronous startup read and window state. The save thread
starts only on a change. No clear sampling or idle CPU penalty in these
runs. Small memory differences include shared-page variation. The larger
open window retained 584 KiB more PSS in this comparison.

Quit used 21 pairs of fresh fixture processes, waiting for actual process
exit after a marker just before window destruction. No click vs clicking
and immediately quitting took 1.854 → 1.949 ms from marker to exit,
30.750 → 31.051 ms including startup. All 21 saves matched the exact
file on exit. A save can finish before the join. These tmpfs timings
do not bound fsync latency on disk or a slow home mount. User review
of the costs and live hardware validation remain pending.

### CPU page at the two cadences

Run `bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen python3 build/precise-clocks/src/cadence.py`.
Five concurrent unpinned Release processes per block. The old build and
four new modes all use the host CPU page and real sysfs. Denied uses the
ordinary unprivileged open at policy 2. Working and failed use fixture
groups with 5,000 MHz or a zero APERF delta, respectively. Thirty seconds
per block, manual refresh against absolute deadlines, 15 or 60 ticks per
process, then 101 alternating 8-pixel width changes with event processing
and 101 Speed tooltip events. Load adds one busy process on CPU 6. The
old build shares fewer pages with the four identical new binaries, which
skews PSS. Use the paired Applications results above for memory comparison.

Process CPU is percent of one core over the sample block. Each timing is
median GUI CPU / elapsed µs. Tick includes worker wait and offscreen
painting. Off and old use the regular sysfs path. Raw results including
the number of matching states are in `build/precise-clocks/log/cadence`.

| Load | Interval | Mode | Process % | RSS / PSS KiB | Tick | Resize | Hover |
| --- | ---: | --- | ---: | ---: | ---: | ---: | ---: |
| no | 2000 ms | old | 0.0792 | 72768 / 18109 | 1561.05/1670.23 | 287.93/289.65 | 8.63/8.69 |
| no | 2000 ms | off | 0.0855 | 73292 / 16926 | 1600.14/1978.23 | 279.64/280.83 | 8.57/8.63 |
| no | 2000 ms | denied | 0.0757 | 72868 / 16898 | 1542.33/1806.07 | 206.57/207.27 | 6.06/6.08 |
| no | 2000 ms | working | 0.0649 | 72852 / 16857 | 1237.81/1400.96 | 278.73/279.21 | 8.76/8.81 |
| no | 2000 ms | failed | 0.0766 | 72920 / 16892 | 1460.01/1564.53 | 290.76/291.10 | 9.22/9.28 |
| no | 500 ms | old | 0.3117 | 73052 / 18154 | 1501.68/1735.12 | 289.04/289.69 | 8.75/8.82 |
| no | 500 ms | off | 0.2370 | 73164 / 17022 | 1250.54/1458.18 | 216.29/217.39 | 6.23/6.27 |
| no | 500 ms | denied | 0.2965 | 73096 / 16832 | 1446.15/1662.37 | 290.72/291.08 | 9.31/9.37 |
| no | 500 ms | working | 0.2514 | 73056 / 16835 | 1191.74/1439.71 | 288.79/289.35 | 8.94/9.01 |
| no | 500 ms | failed | 0.2937 | 73012 / 16857 | 1433.88/1676.31 | 289.16/290.11 | 9.05/9.11 |
| yes | 2000 ms | old | 0.0228 | 73048 / 18146 | 410.21/408.27 | 209.61/209.84 | 5.94/5.98 |
| yes | 2000 ms | off | 0.0753 | 73156 / 16840 | 1493.21/1703.02 | 298.53/299.70 | 8.81/8.86 |
| yes | 2000 ms | denied | 0.0772 | 72848 / 16891 | 1497.23/1719.24 | 283.14/283.89 | 8.66/8.70 |
| yes | 2000 ms | working | 0.0600 | 73156 / 16875 | 1208.45/1502.59 | 280.22/280.84 | 8.92/8.96 |
| yes | 2000 ms | failed | 0.0694 | 73176 / 16939 | 1440.47/1641.79 | 297.83/298.65 | 9.33/9.39 |
| yes | 500 ms | old | 0.2396 | 73132 / 18102 | 1301.49/1412.89 | 215.73/217.09 | 6.00/6.03 |
| yes | 500 ms | off | 0.1399 | 73072 / 16872 | 365.39/377.50 | 213.35/214.74 | 6.13/6.17 |
| yes | 500 ms | denied | 0.2703 | 72984 / 16882 | 1320.95/1474.42 | 288.84/289.60 | 8.98/9.03 |
| yes | 500 ms | working | 0.2283 | 73292 / 16951 | 1094.88/1322.55 | 287.62/287.96 | 8.73/8.78 |
| yes | 500 ms | failed | 0.0892 | 73244 / 16906 | 294.13/295.17 | 212.38/213.24 | 6.27/6.29 |

All observed states matched, including 150 denied, 150 working and 150
failed ticks across the four blocks. The spaced samples include painting
a new graph point. They vary with scheduling and CPU frequency. These
short blocks do not establish equivalence or a speedup. The section
above uses six alternating pairs to isolate the cost of repeated calls.
See part 1 for worker allocations, descriptor counts and separate worker
timings. Actual successful perf group reads remain for the live test.

The loaded 2 s old and off medians diverged sharply in the unpinned
run, with the opposite ordering at 500 ms. Rechecked with the same
command as cadence.py, substituting pinned.py then repeat.py. The four
processes shared CPU 6 with load on CPU 8. First pair at 2 s, old → off,
894 → 1,460 µs elapsed. At 500 ms, 1,273 → 1,135 µs. The repeat ran
four such sets concurrently on CPU 6, spacing launches by 54 ms and
alternating launch order. Median of four run medians and elapsed range
in µs, same tick and process CPU definitions as above.

| Cadence | Build | Process % | GUI CPU | Wall | Wall range |
| --- | --- | ---: | ---: | ---: | ---: |
| 2000 ms | old | 0.0574 | 939.9 | 1330.0 | 1126.0–1556.8 |
| 2000 ms | off | 0.0538 | 877.2 | 1247.2 | 1116.0–1383.0 |
| 500 ms | old | 0.1967 | 779.3 | 1141.5 | 966.8–1217.3 |
| 500 ms | off | 0.2199 | 870.8 | 1311.8 | 1020.1–1416.2 |

The larger original 2 s difference did not reproduce. At 500 ms the
repeat showed +0.0232 percentage points and +170 µs wall with overlapping
ranges, reversing the first pair. Pinning many windows to one core adds
contention. No consistent direction across these runs. Exact off-mode
parity remains uncertain.

## 2026-12-17, Codex (GPT-6) — Part 2 follow-up, #362 and #363

Compared the uncommitted Part 2 immediately before and after the fixes
on `b54afc6`. Release on the same Core Ultra 7 270K Plus, 24 online,
policy 2, active desktop, concurrent CTest and some nested KWin captures.
Private session, Qt offscreen. Scratch tools under `build/precise-clocks`.
The `fix/` subdirectory contains the earlier bench and measure binaries,
Preferences sources and old gallery. Reproduce from the project root with

```sh
g=build/precise-clocks
for run in drag timing362 idle362; do
    bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen python3 "$g/src/$run.py"
done
```

Medians of six alternating pairs on CPU 6, GUI thread CPU / wall in µs.
The resize test uses two action rows and 301 changes in 6 px steps per
axis, draining events after each. Switching Details alternates the two
buttons 100 times. Timing362 follows the previous section's method,
including 60 reopens and 61 expand/collapse pairs. The checkbox and fake
action are one separate 31-click run per build.

| Work | Before | After |
| --- | ---: | ---: |
| Resize width, collapsed | 175.88 / 176.35 | 200.76 / 201.31 |
| Resize height, collapsed | 138.55 / 139.04 | 138.48 / 138.89 |
| Resize width, counters expanded | 424.12 / 425.50 | 450.34 / 451.82 |
| Switch expanded section | 587.15 / 588.79 | 578.32 / 580.81 |
| Power Details pair | 975.46 / 977.81 | 974.99 / 977.23 |
| Counter Details pair | 881.21 / 883.58 | 882.15 / 884.44 |
| Reopen through populated policy | 305.59 / 285.08 | 303.15 / 283.05 |
| Toggle checkbox | 137.79 / 153.14 | 139.92 / 154.82 |
| Counter action via fake pkexec | 1,874.79 / 2,408.89 | 1,871.74 / 2,407.02 |
| CPU page refresh through event drain, off | 47.90 / 58.48 | 50.74 / 61.08 |
| Hide through stop, fixture groups | 17.66 / 25.06 | 15.39 / 22.72 |

First paint 1,033 → 1,121 µs wall. First populated power label
217.4 → 225.9 ms while the worker and spinning harness shared CPU 6.
Wall stops at paint, so GUI CPU measured through return from event
processing can exceed that number. The measured change on width drags
is about 25–26 µs per event for recomputing the minimum from wrapped
text. A height-only resize reuses that minimum. Only an undersized
native resize queues a correction. An intermediate attempt to skip
layout when switching Details took 958 µs per switch and was dropped.
No change to sample collection. Hidden Preferences now defers clock UI
updates until the next open. The small change in the repeated off-mode
refresh fell within previously observed variation. See
`fix/deliver-{drag,timing362,idle}.log` for raw results.

Applications at 2 s, 12 s warmup then 120 s idle, four concurrent
unpinned windows. /proc ticks in percent of one CPU, final RSS and
PSS in KiB from smaps_rollup.

| Preferences | CPU before → after | RSS before → after | PSS before → after |
| --- | ---: | ---: | ---: |
| Never opened | 2.717 → 2.783 | 73,336 → 72,776 | 17,045 → 16,811 |
| Open | 2.742 → 2.775 | 74,384 → 74,056 | 17,952 → 17,933 |

One concurrent run, affected by other tests, shared pages and desktop
activity. These small CPU differences cannot be attributed to layout
from this run. No new background timer or polling. User cost review
is pending.

## 2026-12-17, Claude Code (Claude Opus 5.5) — #364 `openat2` retry in the helper

Release `privhelper-test --bench` on CPU 6, built from `b54afc6` (before)
and the working tree (after), six alternating pairs, load 0.46. Median of
run medians, CPU µs (range):

| Action | Before | After |
| --- | ---: | ---: |
| RAPL On | 27.482 (27.171–27.811) | 27.633 (27.417–27.707) |
| RAPL Off | 14.570 (14.497–14.884) | 14.671 (14.581–14.718) |
| Counters On | 8.772 (8.690–9.000) | 8.807 (8.786–8.926) |
| Counters Off | 8.372 (8.323–8.399) | 8.420 (8.375–8.455) |

Ranges overlap; the success path adds one comparison per confined open.
These actions only run on the user's click.

## 2026-12-18, user with Claude Code (Claude Opus 5.5) — live precise clocks run

The user's own run of `tools/precise-clocks-live.py` on the installed
build, hardware counters turned on in Preferences, with load running
(about 57–61 W package). Results in ignored `build/precise-clocks-live.jsonl`.

- **Accuracy vs turbostat (Bzy_MHz, aligned windows):** all 6 comparison
  samples precise. Busy-weighted speed matched turbostat's busy-weighted
  value within 1 MHz (−0.02 to 0.00 %): 4881/4881, 4870/4870, 4904/4905,
  4850/4850, 4833/4834, 4861/4862 MHz. Per CPU, 144 precise readings:
  median error −0.01 %, largest 0.1 %.
- **Worker cost with counters on:** 48 descriptors held (2 per CPU), none
  left after stop. Per tick 181–679 µs worker CPU (24 group reads with
  cross-CPU calls; the sysfs sample is about 17 µs), start 289–674 µs,
  stop 96–350 µs, zero allocations per tick. At the default 2 s that is
  roughly 0.01–0.03 % of one core.
- **Cross-CPU calls (CAL, summed per window, median):** 500 ms 85,683 →
  89,597 (+4.6 %), 2 s 76,068 → 76,491 (+0.6 %); ranges overlap
  (71,295–93,025 vs 79,129–95,541; 66,681–88,994 vs 65,365–79,285).
- **Package power (median W):** 500 ms 60.20 → 61.15, 2 s 56.94 → 56.98;
  ranges overlap (56.95–62.21 vs 57.22–61.73; 53.95–60.38 vs
  54.06–58.17). No measurable power cost under this load.

## 2026-12-18, Codex (GPT-6) — Source layout trial comparison (#366)

Rechecked Claude’s retained scratch builds of `41e2413` before and after
the proposed move. Both caches show Release, `-Wall -Wextra`,
`PTM_BENCHMARKS=ON`, prefix `/usr/local`. Staged file sizes in bytes
matched on both sides (app 2,952,896, task plugin 24,040, helper 176,248,
launcher 250). All four `cmp` calls returned 0. Paths and modes matched.
To repeat in the trial directory while available, or with fresh stages
named `stage-base` and `stage-moved` in a scratch directory, use Bash.

```bash
diff -rqs stage-base stage-moved
for path in usr/local/{bin/platinum-task-manager,lib/platinum-task-manager/libplatinum-task-manager-tasks.so,libexec/platinum-task-manager-helper,share/applications/io.github.orlfman.PlatinumTaskManager.desktop}; do
    cmp "stage-base/$path" "stage-moved/$path" || exit 1
done
```

Trial only. No runtime measurements. Decision 41 requires a new comparison
for the actual source move. See `docs/PLAN-SOURCE-LAYOUT.md`.

<a id="source-layout-comparison"></a>

## 2026-12-18, Codex (GPT-6) — Source layout move, decision 41

Compared the working tree with the 62 root sources at `41e2413`. Fresh
Ninja Release builds used CMake 4.5.1, GCC 16.2.1, `-Wall -Wextra`,
`PTM_BENCHMARKS=ON` and prefix `/usr/local`. Each produced 279 build
steps with no warnings. Two separate empty stages contained exactly
these four files. Permissions and sizes matched and each `cmp` returned 0.

| Installed path under `/usr/local/` | Mode | Before bytes | After bytes |
| --- | --- | ---: | ---: |
| `bin/platinum-task-manager` | 0755 | 2,952,896 | 2,952,896 |
| `lib/platinum-task-manager/libplatinum-task-manager-tasks.so` | 0755 | 24,040 | 24,040 |
| `libexec/platinum-task-manager-helper` | 0755 | 176,248 | 176,248 |
| `share/applications/io.github.orlfman.PlatinumTaskManager.desktop` | 0644 | 250 | 250 |

The first baseline used `git archive`, which gave the unchanged Tux GIF
the commit timestamp. Qt embeds its modification time. The generated
`qrc_tux.cpp` differed only in that field. The app differed in four
timestamp bytes and the 20-byte build ID. Verified GIF contents with
`cmp`, copied the working image timestamp onto the scratch baseline GIF
and rebuilt the baseline from scratch. The working tree stayed unchanged and no binaries were edited. With identical inputs all
four outputs matched byte for byte. Decision 41 therefore applies to this
move alone. No runtime performance measurements were taken.

Reproduce from the repository root with the moved sources checked out.
Use the same toolchain for both builds. The temporary folder belongs to
this comparison. Local logs and hashes from this run are in ignored
`build/source-layout/` (`matched` and `after`).

```bash
(
    set -euo pipefail
    w=$(mktemp -d)
    mkdir "$w/base"
    git archive 41e2413 | tar -x -C "$w/base"
    cmp tux/sit3-shine.7.gif "$w/base/tux/sit3-shine.7.gif"
    touch -r tux/sit3-shine.7.gif "$w/base/tux/sit3-shine.7.gif"
    for side in base moved; do
        source_dir="$w/base"
        if [[ $side == moved ]]; then source_dir=$PWD; fi
        cmake -S "$source_dir" -B "$w/$side-build" -G Ninja \
            -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr/local \
            '-DCMAKE_CXX_FLAGS=-Wall -Wextra' -DPTM_BENCHMARKS=ON
        cmake --build "$w/$side-build"
        DESTDIR="$w/$side-stage" cmake --install "$w/$side-build"
        (cd "$w/$side-stage" && find . -type f -printf '%P %m %s\n' | sort) >"$w/$side-files"
    done
    diff -u "$w/base-files" "$w/moved-files"
    test "$(wc -l <"$w/base-files")" -eq 4
    while read -r path mode size; do
        cmp "$w/base-stage/$path" "$w/moved-stage/$path"
    done <"$w/base-files"
    for side in base moved; do
        DESTDIR="$w/$side-stage" cmake --build "$w/$side-build" --target uninstall
        test -z "$(find "$w/$side-stage" ! -type d -print)"
    done
    rm -rf -- "$w"
)
```

## 2026-12-19, Codex (GPT-6) — #369 windowless menu test

Only the test in `tests/aboutwindow-test.cpp` changed relative to the
source move in `b3b751a`. With Qt 6.12.1, GCC 16.2.1, Release, offscreen and
a private D-Bus session, QtTest reported these full-case wall times
(including initialization and cleanup). Runs spanned midnight in Phoenix.

| Environment | Before | After |
| --- | --- | --- |
| Standard session | 5/5 passed, median 285 ms (285–287) | 5/5 repeat passed, median 287 ms (286–288) |
| Private PID and network namespaces | 0/3 passed, median 81 ms to early failure | 10/10 passed, median 185 ms (182–190) |

The first ten standard runs after the change overlapped parallel CTest
startup and all passed (median 333.5 ms, 287–340). The smaller repeat ran
after the short suites finished. These are test durations. The isolated
failure used to stop before opening the menu, so its duration covers
less work. No app path changed. SHA-256 checks of the app, plugin, helper
and launcher in both build directories matched their pre-fix hashes
(8/8). No runtime app benchmarks or use of decision 41 for this test fix.

Run from the repository root with a Release build of the desired revision.
For the isolated case use the command in `AUDIT.md` #369. Logs and the
repeat script are in ignored `build/fix-369/`.

```bash
bash tests/private-gui-session.sh build/release/about-window-test -platform offscreen endTaskWindowlessMenu
```

## 2026-12-19, Codex (GPT-6) — Preferences revision 14 plan re-check

Reviewed the Dec 17 #362–#363 Release measurements (first paint 1,121 µs
wall, populated reopen 283.05 µs wall, collapsed width resize 200.76 µs
GUI CPU, open PSS 17,933 KiB) and Dec 18 live run (181–679 µs worker CPU
per tick with 24 groups). These describe the existing implementation.
The re-check stopped at #374 before code changes. No new feature timings.
The existing Release collector test run in AUDIT.md #374 took 3 ms total
with fake events. That duration does not measure sampling cost.

## 2026-12-19, Codex (GPT-6) — Preferences new look baseline

Before source edits on 5c43ef9, Release -Wall -Wextra, Qt 6.12.1,
24 online, load 0.49, CPU 6, private D-Bus, offscreen. Using the
scratch link.py and bench.cpp under build/prefs-new-look/src, open-bench
first/repeat paint 1084/278 µs wall, checkbox repaint 12.29 µs GUI CPU,
width/height resize 186.2/128.1 µs GUI CPU, worker inspection 52.90 µs.
ptm-clock-bench --bench tests/fixtures/clock-replay/cpus.csv 1000 0
at 2 s simulated cadence, denied/working 17.14/17.14 µs CPU per tick,
zero allocations. Binaries saved in before/ for paired runs.

## 2026-12-19, Codex (GPT-6) — Preferences revision 15, #374 and #375

Release 5c43ef9 → working tree. CachyOS, Core Ultra 7 270K Plus,
24 online CPUs, perf_event_paranoid 2, Qt 6.12.1, GCC 16.2.1. Active
desktop, load 3.56 → 2.97 during the main comparison, overlapping tests
and idle probes. Six pairs in alternating order, CPU 6, offscreen on
private D-Bus. Medians across processes. The scratch programs use
ptm-resize-bench objects with the test launcher and no new privileges.
Host inspection is read-only. The action run uses temporary files and
fake-pkexec. Reproduce from the repository root with the saved binaries
and scripts in ignored build/prefs-new-look (raw output in logs/).

```bash
g=build/prefs-new-look
bash tests/private-gui-session.sh bash "$g/src/measure.sh"
python3 "$g/src/summary.py"
bash tests/private-gui-session.sh bash "$g/src/extra.sh"
bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen python3 "$g/src/idle.py"
```

bench.cpp measures the first paint of powerPolicy and the first paint
with a result, after opening from Applications. One cold dialog per
process then 60 reopens. First paint **1,048 → 3,276 µs wall**, repeat
278 → 532 µs wall. First populated paint 211.39 → 214.63 ms wall
(109.31 → 113.22 ms GUI CPU through return). The event pump spins
while sharing one core with the worker. This exaggerates wait costs.
Populated reopen 299/279 → 489/538 µs GUI CPU/wall through return
and to paint respectively.

| Operation (µs CPU/wall) | Before | After |
| --- | ---: | ---: |
| Precise control repaint | 23.81/24.01 | 14.60/14.62 |
| Width change | 187.69/188.08 | 266.57/267.15 |
| Height change | 129.13/129.42 | 208.98/209.45 |
| Enabled Precise click | 119.64/126.87 | 15.74/22.15 |
| Counters Details click | 414.86/415.75 | 533.60/535.11 |
| Fixture power Turn On to painted result | 1879/2393 | 2289/2789 |
| Worker access, rules, helper and now CPU support | 53.20/53.33 | 58.36/58.44 |

400 direct repaints or one-pixel resizes per axis (100 px sawtooth,
Details closed), draining events each time. extra.cpp times 60 clicks
per control including eight event drains, excluding any later async
write completion. 31 fixture outcomes per process, no real prompt.
Worker inspection uses 101 batches of 20. Costs in #375 reflect more
controls, theme and icon setup, nested wrapping and larger repaints.
The CPU support check adds PMU reads and CPUID on the worker. No new
animation, idle polling or per-paint colour scheme lookup. Repaint
varied across runs (12.29 µs CPU in the initial baseline).

With ptm-clock-bench --bench tests/fixtures/clock-replay/cpus.csv 3000 0
on CPU 6, simulated 2 s cadence without sleeps, host sysfs, medians in
µs worker CPU/wall per tick, zero steady allocations per tick:

| Mode | Before | After |
| --- | ---: | ---: |
| Off | 17.320/17.463 | 17.051/17.195 |
| Policy 2 | 17.221/17.362 | 17.357/17.500 |
| Working injected groups | 17.779/17.922 | 17.397/17.543 |
| Replay (26/26 precise both) | 4.834/4.969 | 4.866/4.995 |

Small differences within run variation. Fast live-sysfs loops rarely
yield a valid interval. Working events were injected, so real reads
under load remain unmeasured here. Policy 2 start 61.93/1734.95 →
24.52/24.70 µs, one sysctl descriptor cached instead of none. 48
descriptors with working groups, zero left after stop in either case.
Fixtures count zero event opens while greyed and one live read at
start and per minute.

Idle, Applications at 2 s, four unpinned concurrent processes, 12 s
warm-up then 120 s of /proc stat ticks (100 Hz, % of one CPU) and
final smaps_rollup in KiB, logs/idle-final:

| State | CPU % | RSS | PSS |
| --- | ---: | ---: | ---: |
| Never opened | 3.017 → 3.075 | 73116 → 73376 | 16387 → 16366 |
| Preferences open | 3.042 → 3.000 | 74116 → 74736 | 17239 → 17585 |

Open PSS grew 346 KiB (earlier run +440 KiB). Builds, process counts
and shared pages affect these numbers. Earlier open CPU 1.817 → 1.908%.
No clear idle CPU change. The dialog costs need user review before commit.

## 2026-12-19, Gemini (Gemini 4 Neon) — Independent #375 audit repeat (quiet machine)

Verified provenance of `build/prefs-new-look/{bench,extra,ptm-clock-bench}`
(all linked after the final `src/` edits and `build/release` objects) and
recalculated all raw log medians in `build/prefs-new-look/logs/`: every value
in Codex's revision 15 entry above matches the raw files. Repeated the full
paired Release comparison (`measure.sh`, `extra.sh`, and 120 s `idle.py`)
redirected into ignored `build/gemini-prefs.eEf3yv/` on a quiet machine
(Core Ultra 7 270K Plus, 24 online CPUs, `perf_event_paranoid` 2, load
`0.18, 0.41, 0.67`, CPU 6, offscreen on private D-Bus, six alternating pairs):

| Operation (µs CPU/wall, or wall where noted) | Before (`5c43ef9`) | After (rev 15) | Delta |
| --- | ---: | ---: | ---: |
| First policy paint (wall) | 1,039.1 | 3,211.2 | +2,172.1 (+2.17 ms) |
| First populated paint (wall / GUI CPU, pinned spin) | 41,900 / 23,821 | 45,527 / 27,099 | +3,627 / +3,278 |
| Repeat reopen paint (wall) | 269.7 | 523.5 | +253.8 |
| Repeat populated reopen (GUI CPU / wall) | 295.3 / 272.1 | 485.8 / 530.6 | +190.5 / +258.5 |
| Precise control repaint | 23.47 / 23.65 | 14.57 / 14.60 | −8.90 / −9.06 |
| Width change (400× 1 px sawtooth) | 188.89 / 189.17 | 266.22 / 266.65 | +77.33 / +77.48 |
| Height change (400× 1 px sawtooth) | 129.49 / 129.69 | 209.02 / 209.42 | +79.53 / +79.73 |
| Enabled Precise click (60×) | 119.92 / 127.20 | 15.80 / 22.22 | −104.12 / −104.98 |
| Counters Details click (60×) | 413.36 / 414.41 | 530.89 / 531.81 | +117.53 / +117.40 |
| Fixture power Turn On to painted result (31×) | 1,879 / 2,390 | 2,283 / 2,775 | +404 / +385 |
| Worker inspection (101 × 20) | 51.09 / 51.15 | 56.28 / 56.35 | +5.19 / +5.20 |

Steady `ptm-clock-bench --bench tests/fixtures/clock-replay/cpus.csv 3000 0`
(CPU 6, simulated 2 s cadence, 0 steady allocations/tick, µs worker CPU/wall):
Off `18.22/18.38 → 17.84/17.98`, Policy 2 `17.98/18.13 → 17.98/18.12` (cold
start `84.29/3,327 → 24.67/24.85`, 1 cached sysctl fd), Working injected
`18.64/18.78 → 18.38/18.52` (48 fds, 0 after stop), Replay (26/26 precise)
`4.829/4.956 → 4.823/4.956`.

Quiet 120 s `idle.py` repeat (12 s warm-up, 4 unpinned processes,
`build/gemini-prefs.eEf3yv/idle`):

| State | CPU % | RSS (KiB) | PSS (KiB) |
| --- | ---: | ---: | ---: |
| Never opened (`idle`) | 0.558 → 0.558 | 77,988 → 78,316 (+328) | 19,856 → 19,988 (+132) |
| Preferences open (`open`) | 0.583 → 0.550 | 79,512 → 80,052 (+540) | 21,189 → 21,325 (+136) |

Net `idle → open` PSS delta was `+1,333 KiB` before vs `+1,337 KiB` after
(`+4 KiB`), with zero idle CPU regression.

**Avoidability analysis (#375):** Part of the `+2.17 ms` first-paint and
`+254 µs` reopen cost is avoidable: `Preferences` loads `dialog-warning` via
`KIconEngine` three separate times (including the normally hidden `m_saveRow`),
constructs `KColorScheme` four times during dialog setup instead of sharing one
`Window` + one `View` lookup, and performs duplicate layout
`activate()`/`invalidate()`/`resize()` passes across `showAccess()` and
`fitDetails()`. The remaining cost (loading 5 distinct Breeze icons, richer
nested cards/pills/switches with antialiasing, and `+5.19 µs` worker PMU+CPUID
check) is inherent to the approved §3b design. All dialog interactions remain
well below one 8.33 ms (120 Hz) frame, and steady-state sampling/idle paths
have zero regression. `#375` stays open for the user's decision.

## 2026-12-19, Codex (GPT-6) — #375–#377 pre-fix baseline

Using Gemini's quiet repeat immediately above as the reviewed baseline.
Saved copies of the matching Release bench, extra and ptm-clock-bench
in ignored build/prefs-fix-376/before for interleaved measurements.
First paint 3211 µs wall, reopen 523, width/height 266/209 µs GUI CPU.

## 2026-12-19, Codex (GPT-6) — #376 hint order, #377 icons and #375 layout

Release from Gemini's reviewed working tree → this fix, six alternating
pairs on CPU 6, Qt 6.12.1 offscreen, private D-Bus, Core Ultra 7 270K Plus,
24 online, live policy 2, desktop running, load 1.20 → 1.15. CTest and
idle probes overlapped. Same method as revision 15 above. Reproduce
with the preserved binaries and scripts from the repository root.

```bash
g=build/prefs-fix-376
bash tests/private-gui-session.sh bash "$g/src/measure.sh"
python3 "$g/src/summary.py"
bash tests/private-gui-session.sh bash "$g/src/extra.sh"
python3 "$g/src/actions.py"
bash tests/private-gui-session.sh bash "$g/src/original.sh"
python3 "$g/src/original.py"
bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen python3 "$g/src/idle.py"
```

| Median | Reviewed | Fixed |
| --- | ---: | ---: |
| First policy paint µs wall | 3128 | 3130 |
| First populated ms GUI CPU/wall | 70.37/131.41 | 69.01/128.68 |
| Reopen paint µs wall | 529.60 | 517.08 |
| Populated reopen µs GUI CPU/wall | 485/534 | 474/521 |
| Precise repaint µs CPU/wall | 14.56/14.58 | 14.57/14.61 |
| Width resize µs CPU/wall | 265.19/265.78 | 264.60/265.14 |
| Height resize µs CPU/wall | 207.42/207.79 | 207.59/207.99 |
| Precise click µs CPU/wall | 15.85/22.25 | 15.74/22.21 |
| Details click µs CPU/wall | 532.22/533.05 | 532.91/533.87 |
| Fixture power action µs CPU/wall | 2291/2786 | 2285/2781 |
| Access inspection µs worker CPU/wall | 58.14/58.39 | 57.93/58.05 |
| Clock tick off µs worker CPU/wall | 17.74/17.88 | 17.60/17.76 |
| Clock tick greyed µs worker CPU/wall | 17.62/17.77 | 17.59/17.74 |
| Clock tick working µs worker CPU/wall | 17.92/18.07 | 17.74/17.89 |
| Replay 26/26 µs worker CPU/wall | 4.84/4.98 | 4.85/4.99 |

Zero steady allocations, no fds left after stop. Simulated cadence
and injected working groups only. First populated wait includes a
spinning GUI sharing the worker's core. First paint varied from
3.05 to 4.85 ms after the fix. Removing the intermediate resize and
duplicate fits saved about 13 µs on reopen. The warning pixmap is now
shared across three labels. First paint and resize remain effectively
unchanged. The live nested Wayland probe (src/live.py) measured 48/77 µs
wall per palette change in light/dark, 100 alternating changes each,
including synchronous widget work before paint. Previously the icon
pixels stayed stale. No palette resolution added to painting.

**#375 remains open.** A separate six-pair comparison (original.sh)
against the pre-redesign 5c43ef9 binary gave first paint 982 → 3267 µs
wall, reopen 280 → 516 µs and width/height 187/128 → 265/208 µs GUI CPU.
The extra controls, theme setup and nested layout still cost time.

An isolated Release check of the other proposed deduplication
(`bash build/prefs-fix-376/src/schemes.sh`, CPU 6 offscreen, 31 × 1000)
took 13.94 µs wall for one extra Window and View KColorScheme pair with
the six colour lookups. This happens on construction and palette changes
only. Kept the widget-local colours so each widget can refresh against its
own palette without a shared cache or invalidation ordering dependency.

Four concurrent unpinned Applications instances at 2 s, 12 s warm-up
then 120 s of /proc ticks and final smaps_rollup, reviewed → fixed.
Never opened 1.783 → 1.725% of one CPU, RSS 72892 → 72992 KiB,
PSS 17356 → 17308 KiB. Open 1.775 → 1.708%, RSS 75104 → 74808 KiB,
PSS 18631 → 18607 KiB. This repeat overlapped both full test suites.
Small differences with shared pages and changing process load do not
establish an idle CPU or memory improvement. Source log in logs/idle.

## 2026-12-19, Codex (GPT-6) — where #375 spends time

Diagnostic builds only. Uncommitted #376–377 tree vs 5c43ef9. No shipping
source edits. Scratch instruments the earlier open-bench (same test
launcher), CPU 6, Release, Qt 6.12.1 offscreen, policy 2, load about
0.6–1.1. Six processes per variant in rotating order on private D-Bus.
Median first powerPolicy paint wall from Applications, then 400 resizes
per axis with event drains, with and without QWidget updates. Disabling
updates is a proxy for separating geometry from rendering. It also
suppresses some update bookkeeping. Timings exclude the compositor.
Reproduce with `bash build/prefs-375-study/src/reproduce.sh` from the
repo root using the saved baseline build in build/prefs-new-look/base.
See logs/, paint100/ and paint150/ in build/prefs-375-study/.

| 100%, µs | First paint wall | Width CPU | Height CPU | Width/height CPU, updates disabled |
| --- | ---: | ---: | ---: | ---: |
| Original (old), 540 × 385 | 1083 | 188 | 129 | 58/7 |
| Current (0), 540 × 469 | 3234 | 265 | 208 | 55/7 |
| Same-size blank icons (1) | 2231 | 264 | 207 | 55/7 |
| Skip card and note backgrounds and borders (2) | 3091 | 213 | 155 | 55/7 |

Resolving five themed icons took 1003 µs on first construction,
including 530 µs for the first lookup. Transparent placeholders saved
about the same amount. This is a diagnostic bound, not an equivalent
UI. Using QIcon::fromTheme (5) gave 3284 µs first paint. Static window
contents (3) did not speed resize. Square cards (4) saved ~25 µs per
axis. Skipping card painting entirely saved ~52–53 µs of the 77–79 µs
extra CPU per resize. Geometry time alone was similar to the old design.

Separate render trials, width/height GUI CPU in µs, 100% and 150%:

| Variant | 100% | 150% |
| --- | ---: | ---: |
| Current rounded rectangles (0) | 265/208 | 611/431 |
| Two fills with no stroke (6) | 267/215 | 638/460 |
| Stretch a cached border with qDrawBorderPixmap (7) | 271/220 | 647/457 |
| Cached corners and straight fills for edges and centre (8) | 234/178 | 565/371 |

Compared QWidget grabs in the same process at the starting size. Variant
8 changed 80 of 253260 pixels by at most one channel level at 100%.
At 150% it changed 5518 of 570240 pixels by up to 75 levels. Fractional
edge alignment needs more work before that approach could preserve the
approved appearance. For now keep the native antialiased painting.
Do not move icon work to startup or treat the blank controls as savings.
No new sampling, idle or hardware claims.

**User decision, 2026-12-19.** The user accepted #375 as a reasonable
feature cost for the measured Preferences revision 15 implementation.
Keep the current rendering, including at fractional scales.

## 2026-12-19, Claude Code (Claude Opus 5.5) — #378 and #379, Preferences

Release, reviewed tree → with fixes, six alternating pairs on CPU 6,
offscreen, private D-Bus, quiet machine (load 0.06). The `open-bench` from
`build/prefs-fix-376/src/bench.cpp`, binaries and logs in ignored
`build/claude-prefs-cost/`. Medians:

| Operation | Before | After |
| --- | ---: | ---: |
| First paint, µs wall (noisy) | 4054 | 3208 |
| Reopen paint, µs wall | 522.86 | 522.02 |
| Precise clocks repaint, µs CPU | 14.59 | 14.61 |
| Width resize, µs CPU | 267.46 | 265.80 |
| Height resize, µs CPU | 209.60 | 200.50 |

First paint varies too much between runs to call that a gain. Sampling
code is untouched.

## 2026-12-19, Codex (GPT-6) — #378–#380 audit

Recomputed medians from build/claude-prefs-cost/logs/{before,after}-*.txt
using the summary.py from build/prefs-fix-376/src with the log path
adjusted. Six pairs match Claude's table above. Reopen 522.86 → 522.02
µs wall, height resize 209.60 → 200.50 µs CPU. No new regression evident.
Reviewed measurements only. The scratch Details and resize probe checked
correctness, without measuring latency.

## 2026-12-19, Claude Code (Claude Opus 5.5) — #380 wording

Same method as #378 and #379 above, six pairs, CPU 6, load about 0.5.
Reopen 523.38 → 521.66 µs wall, width and height resize 267.27/200.95 →
266.59/201.01 µs GUI CPU. No difference, as expected for one sentence.

## 2026-12-19, Codex (GPT-6) — Preferences plain-language baseline

Using the #380 Release tree above (522 µs reopen, width/height 267/201
µs CPU). Saved its bench in build/prefs-plain/before before changing UI.

## 2026-12-19, Codex (GPT-6) — plain-language Preferences (#381)

Release #380 → revised copy, Core Ultra 7 270K Plus, Qt 6.12.1, CPU 6,
private D-Bus offscreen. Two runs of six alternating pairs. Each opens
from Applications, reopens 60 times, then compares medians across processes.
Repaint and resize use the previous 400-event loops. Tests overlapped,
load 4.66 → 4.52 then 2.48 → 2.52. Logs and binaries under the ignored
build/prefs-wording directory. Reproduce from the project root.

```bash
g=build/prefs-wording
bash tests/private-gui-session.sh bash "$g/repeat.sh"
python3 "$g/src/repeat.py"
bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen python3 "$g/src/idle.py"
```

| Operation | First comparison | Repeat |
| --- | ---: | ---: |
| First policy paint, µs wall | 5049 → 5671 | 4092 → 4954 |
| Populated first paint, ms wall | 235 → 242 | 176 → 174 |
| Reopen paint, µs wall | 522 → 591 | 519 → 585 |
| Populated reopen, µs GUI CPU/wall | 477/528 → 550/600 | 474/523 → 544/592 |
| Precise repaint, µs GUI CPU | 14.61 → 14.79 | 14.58 → 14.66 |
| Width resize, µs GUI CPU | 267 → 305 | 264 → 301 |
| Height resize, µs GUI CPU | 202 → 224 | 200 → 221 |

The extra label and wrapped text add about 66–69 µs on reopen and
37/21 µs per width/height change. Earlier longer draft was 624 µs wall
on reopen and 322/234 µs CPU during resize. First paint is noisy
(3.10–6.62 ms before and 3.29–5.15 ms after on repeat). The harness
spins while sharing CPU 6 with the worker. No sampling changes. The user
accepted this increment as a reasonable feature cost on 2026-12-19
(#381), separately from the #375 baseline.

Four unpinned processes in Applications at the default 2 s interval,
12 s warm-up then 120 s of /proc ticks and final smaps_rollup in KiB.
Never opened CPU 2.133 → 2.100% of one core, RSS 72992 → 72792, PSS
17012 → 16899. Open CPU 2.058 → 2.167%, RSS 74764 → 74552, PSS
18357 → 18359. Concurrent tests and another idle comparison overlapped.
This run cannot resolve small idle changes. No new timer or background work.

## 2026-12-19, Codex (GPT-6) — default interval plan review

Documentation only. No runtime measurements. #386 adds private config
roots and matched four-page rates before and after opening GPU to the
[verification plan](plans/PLAN-DEFAULT-UPDATE-INTERVAL.md#verification-before-shipping).
Capture the Release baseline before implementation.

## 2026-12-19, Codex (GPT-6) — tab layout plan follow-up

#388–#390 are plan changes only. No new measurements. Include keyboard
tab switching and manual resize with expanded Details in the planned
Release comparison against the current dialog.

## 2026-12-19, Codex (GPT-6) — Gemini interval plan follow-up

Documentation only. No measurements. The proposed checks now include
repeated resize detection under compositor constraints (#391) and counting
seeds when both values load together on live CPU (#395).

## 2026-12-19, Codex (GPT-6) — default interval implementation baseline

Release 0aef02d, private offscreen sessions on the local host. Captured
before changes under build/defaults. First window drain 27.95 ms wall,
Preferences open 11.84 ms process CPU, width resize 381 µs closed and
871 µs with counter Details, alternating CPU intervals 82 µs per edit.
First 500 ms CPU run before GPU visited 1248 µs CPU/sample and 1212 µs
timeout to paint. Full matched comparison follows.

## 2026-12-19, Codex (GPT-6) — General and CPU tabs, saved interval (#396)

Release 0aef02d → working tree. Core Ultra 7 270K Plus, Qt 6.12.1,
private offscreen sessions, isolated XDG config, Precise clocks off.
The suites, builds and preview runs overlapped parts of the measurements.
Raw binaries, harness sources and results are in ignored `build/defaults/`.
From the project root, `bash build/defaults/repeat` runs five alternating
pairs pinned to CPU 6. Each process measures 100 width changes per CPU tab
state, 100 tab changes where available and 100 alternating 500/1000 ms
edits. Times include event draining. Medians across processes follow.

| Operation | Before | First tab layout | Final |
| --- | ---: | ---: | ---: |
| Window construction through first event drain, ms wall | 24.29 | 23.42 | 24.65 |
| First Preferences open, ms process CPU | 4.56 | 6.20 | 3.95 |
| CPU width resize, µs CPU | 260 | 609 | 309 |
| Same with Hardware counters Details open, µs CPU | 783 | 1990 | 1005 |
| Tab switch, µs CPU | — | 1407 | 742 |
| Interval edit, µs CPU | 4.6 | 62.8 | 22.9 |

The new dialog opens on General, so the first open no longer includes
starting a CPU policy read. The former edit only changed the CPU page.
The new edit applies the shared value and queues persistence. Rapid edits
coalesce. A separate 51-edit run waiting for each save callback measured
27.3 µs median wall, 27.4 µs process CPU on temporary config storage
(`complete/save.log`). This doesn't predict disk sync time on every system.
The first layout resized content twice. Explicitly sizing the scroll
content at the wrapped width halved the cost. The final CPU tab still
pays for measuring and scrolling the whole page, including expanded text.
User cost review pending before commit.

`bash build/defaults/paired` runs four processes with 12.9 s per page
and rate before and after opening GPU. The baseline uses the same setter
as the menu on all four pages, the candidate reads the saved rate.
CPU is process time per displayed tick including GPU history. Latency is
from the timer signal to completion of the next window paint offscreen.
Values below are before → after in µs. GPU counts matched in each pair.

| Interval | Page | CPU before GPU visit | Paint latency | CPU after GPU visit | Paint latency | GPU samples after |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 2000 ms | CPU | 740 → 759 | 514 → 613 | 1504 → 1641 | 1244 → 1295 | 6 |
| 2000 ms | Memory | 1334 → 1324 | 1367 → 1197 | 897 → 999 | 1105 → 848 | 6 |
| 2000 ms | Network | 724 → 720 | 537 → 550 | 1262 → 1291 | 783 → 894 | 6 |
| 500 ms | CPU | 806 → 797 | 724 → 670 | 2005 → 2011 | 1258 → 1195 | 25 |
| 500 ms | Memory | 978 → 959 | 793 → 838 | 1213 → 951 | 802 → 666 | 24 |
| 500 ms | Network | 1172 → 1151 | 905 → 858 | 1420 → 1366 | 800 → 885 | 24 |

No GPU samples before the first GPU visit. Six ticks at 2 s, 24–25
at 500 ms. These short runs check sampling behavior, with too few points
to resolve small timing changes. Selecting 500 ms also increases the
number of background GPU reads after visiting GPU.

Applications, 2 s, five seconds warm-up plus 126 s, baseline on CPU 2
and candidate on CPU 4 concurrently. Load 3.55 → 0.95 with 670 processes
at end. CPU 3.51 → 3.43% of one core, RSS 78176 → 78148 KiB, PSS
20185 → 20224 KiB, anonymous PSS 12480 KiB both. Pooled thread context
switches differed (127 → 1751). Different cores and competing work make
this inconclusive for scheduler effects. There is no periodic settings
polling. Logs under `build/defaults/complete/idle-*`. Reproduce with
`bash tests/private-gui-session.sh bash tools/idle-cpu.sh "$PWD/build/defaults/baseline" 126 2`
and the same command with `candidate` and core 4.

## 2026-12-19, Gemini (Gemini Neon) — independent spot-check of #396 probes

Release `0aef02d` (`build/defaults/probe-base`) vs working tree
(`build/defaults/probe`), 3 alternating pairs pinned to CPU 6 in private
offscreen sessions (`QT_QPA_PLATFORM=offscreen`). Medians across the 3
runs:

- Startup (`startup_us`): `23.53 → 23.47 ms` (no regression)
- First Preferences open (`open_us`): `10.90 → 9.21 ms` (faster on General)
- CPU width resize (`resize_us`): `329.6 → 378.9 µs` (`+49.3 µs`)
- CPU width resize with Details (`expanded_us`): `781.7 → 1004.5 µs` (`+222.8 µs`)
- Tab switch (`switch_us`): `737.8 µs`
- Interval edit (`interval_us`): `42.0 → 118.4 µs` (unsaved CPU edit vs saved shared default)

Confirms `#396`'s direction and magnitude. Note (`#401`): `probe` emits
~100 redundant `propagateSizeHints()` warnings per run because
`fitDetails()` calls `setMinimumWidth()` / `setMinimumHeight()`
unconditionally even when unchanged; guarding unchanged values should
recover part of the resize/switch overhead once `#397–#401` are fixed.

## 2026-12-19, Codex (GPT-6) — #397–#401 immediate baseline

Retained the pre-fix Release application and probe in build/fix397.
Private offscreen CPU 6 spot run (baseline.txt) measured 338/1000 µs
per closed/expanded width resize and 739 µs per tab change. The
probe emitted no size-hint warnings here (baseline.err). Recheck with
paired runs after the changes.

## 2026-12-19, Codex (GPT-6) — Preferences fixes #397–#401

Immediate pre-fix working tree → corrected working tree over 0aef02d.
Core Ultra 7 270K Plus, Qt 6.12.1, Release, offscreen private sessions.
The retained binaries and logs are under ignored `build/fix397/`.
`bash build/fix397/repeat` and `bash build/fix397/height-repeat` each
alternate five pairs on CPU 6. Medians across processes, 100 operations
per loop, process CPU including event draining unless marked wall.

| Operation | Before | After |
| --- | ---: | ---: |
| Initial window through first event drain, ms wall | 24.64 | 24.49 |
| Open Preferences, ms | 4.01 | 3.89 |
| CPU width resize, µs | 308.1 | 310.2 |
| Width with counter Details expanded, µs | 1000.5 | 1005.1 |
| Switch tab, µs | 740.9 | 741.1 |
| Rapid saved interval edit, µs | 21.9 | 23.8 |
| Height only, same overflow state, µs (second series) | 331.7 | 325.0 |

The second series measured 309.3 → 309.6 and 1002.7 → 1002.5 µs for
the same two width loops. Open and edit varied with competing work
(8.97 → 9.66 ms and 96.9 → 97.0 µs in that series). No evidence of a
large change to #396. The first series overlapped builds and previews,
the second overlapped tests. Neither version of the probe reproduced
the reported 100 offscreen size-hint warnings. Guarding identical sizes
is still worthwhile. The stock Breeze General and CPU width rose from
634 to 650 logical px because the maximum pill width now includes both
8 px insets. Hidden controls leave no holes inside the actual row.

Applications at 2 s, CPUs 2 and 4 respectively, 5 s warm-up then 125 s,
load 3.30 → 2.06, 623–626 processes. Run `tools/idle-cpu.sh` through
`tests/private-gui-session.sh` with `build/fix397/before` and `after`.
CPU 3.35 → 3.30% of one core, RSS 78564 → 78636 KiB and PSS
19487 → 19549 KiB. Pooled thread context switches 194 → 1834 on
different cores, as in the previous comparison. No sampling code
changed. The dialog focus listener is connected only while shown.

`bash build/fix397/paired` and `python3 build/fix397/stats.py` use
the same saved interval for both builds. Across CPU, Memory and Network
before and after visiting GPU, 12.9 s per case, per displayed tick
including background GPU work:

| Saved rate | Ticks each | GPU samples each | Process CPU, µs | Timeout to paint, µs |
| --- | ---: | ---: | ---: | ---: |
| 2 s | 36 | 18 | 1238 → 1007 | 1039 → 936 |
| 0.5 s | 146 | 73 | 1321 → 1148 | 1006 → 778 |

These short concurrent runs confirm cadence. They do not establish a
speedup or resolve small differences in idle CPU or memory.

## 2026-12-19, Claude Code (Claude Opus 5.5) — #396 by cause

Release flags, offscreen private sessions, CPU 6, load 0.56. Codex's
`build/fix397/src/probe.cpp` with the tab switch loop skipped, linked with
scratch copies of `preferences.cpp`. Medians, process CPU per width step.

| Build | Runs | Details closed, µs | Details open, µs |
| --- | ---: | ---: | ---: |
| Before the tabs (`build/defaults/probe-base`) | 3 | 320.7 | 783.2 |
| Working tree | 5 | 376.5 | 1007.2 |
| Scratch, overflow width measured once | 5 | 366.1 | 704.1 |

Instrumented run, 101 fits with Details open: first measurement 203 µs,
second 199 µs, content resize 15 µs, whole fit 419 µs. Details closed: one
measurement, 44 µs, whole fit 71 µs. The closed numbers vary between runs
(324-400 µs), so the closed difference is approximate.

## 2026-12-19, Gemini (Gemini Neon) — #396 avoidable resize/switch cost and #402 fixed

Release builds (`-Wall -Wextra -O3 -DNDEBUG`), Core Ultra 7 270K Plus,
Qt 6.12.1, private offscreen sessions (`QT_QPA_PLATFORM=offscreen`),
pinned to CPU 6. Retained binaries and raw logs under ignored
`build/fix402/`. Load 2.38 → 1.44 during the probe runs, 0.27 → 0.20
during the idle comparison.

1. **5× alternating triplets on CPU 6** (`probe-0aef02d` vs immediate
   pre-fix `probe-before` vs post-fix `probe-after`, using
   `build/fix397/src/probe.cpp`, 100 ops per loop, process CPU medians
   including event draining unless marked wall):

| Operation | `0aef02d` (pre-tabs) | Before fix | After fix |
| --- | ---: | ---: | ---: |
| Startup through first drain, ms wall | 22.78 | 23.43 | 23.61 |
| First Preferences open, ms CPU | 10.96 | 11.15 | 9.85 |
| CPU width resize, Details closed, µs | 335.9 | 381.1 | 376.7 |
| CPU width resize, Details open, µs | 781.6 | 1000.7 | **703.8** |
| Tab switch with Details open, µs | — | 735.7 | **578.9** |
| Interval edit, µs | 38.5 | 103.3 | 99.4 |

   Details-open width resize dropped `1000.7 → 703.8 µs` (`-296.9 µs`,
   `-29.7%`, and `77.8 µs` faster than `0aef02d` before tabs) by using a
   per-page monotonicity overflow proof (`PageFit`) instead of measuring
   both full and scrollbar-reduced widths on every step. Tab switching
   with Details open dropped `735.7 → 578.9 µs` (`-156.8 µs`, `-21.3%`)
   by avoiding redundant re-wrapping on unchanged tab switches and queued
   `LayoutRequest` events.

2. **5× alternating continuous widening drag and height-only pairs on CPU 6**
   (`build/fix402/drag-before` vs `drag-after`, extending
   `build/fix397/src/height.cpp` with 100 widening steps `minWidth + 2*i`
   across the scrollbar-drop boundary):

| Operation | Before fix | After fix |
| --- | ---: | ---: |
| Height-only resize, same overflow, µs | 327.1 | 333.6 |
| CPU width resize, Details closed, µs | 312.2 | 311.0 |
| CPU width resize, Details open, µs | 1010.8 | **707.9** |
| Continuous widening drag (0 → 200 px, across boundary), µs | 1081.6 | **997.1** |
| Tab switch with Details open, µs | 715.7 | **558.6** |

3. **Applications idle, 2 s, 5 s warm-up + 60 s** (`tools/idle-cpu.sh`
   through `tests/private-gui-session.sh`, `build/fix402/app-before` on
   CPU 2 vs `build/release/platinum-task-manager` on CPU 4, load
   0.27 → 0.20, 622 processes):
   - Process CPU: `2.70%` (`0.15%` user, `2.55%` sys) → `2.72%` (`0.17%`
     user, `2.55%` sys); GUI thread `0.02% / 0.00%` both.
   - RSS `83,156 → 83,416 KiB`, PSS `24,004 → 24,021 KiB` (`Pss_Anon`
     `12,376 → 12,400 KiB`, `Pss_File` `11,628 → 11,621 KiB`). No idle
     or memory regression.

Reproduce from `platinum-tm/`:
`for n in 1 2 3 4 5; do for a in probe-0aef02d probe-before probe-after; do bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen taskset -c 6 ./build/fix402/$a 0; done; done`
and `bash tests/private-gui-session.sh bash tools/idle-cpu.sh "$PWD/build/release/platinum-task-manager" 60 4`.

## 2026-12-19, Claude Code (Claude Opus 5.5) — recheck of the #396 fix

Gemini's `build/fix402` probes, five alternating runs on CPU 6, offscreen,
load 0.76. Medians, process CPU in µs.

| Operation | `0aef02d` | Before fix | After fix |
| --- | ---: | ---: | ---: |
| CPU width resize, Details closed | 326.1 | 374.3 | 387.6 |
| CPU width resize, Details open | 782.2 | 1004.2 | 704.2 |
| Tab switch with Details open | — | 741.8 | 583.9 |

Confirms Gemini's numbers. Details closed varies by about 20 µs between runs.

The user accepted the remaining #396 cost on 2026-12-19.

## 2026-12-19, Gemini (Gemini Neon) — #403 and #404 fixes

Release builds (`-Wall -Wextra -O3 -DNDEBUG`), Core Ultra 7 270K Plus,
Qt 6.12.1, private offscreen sessions (`QT_QPA_PLATFORM=offscreen`), 5×
alternating pairs on CPU 6 (`build/fix403/probe-before` vs `probe-after`,
load 0.90 → 0.77). Medians, process CPU unless marked wall:

| Operation | Before fix | After fix |
| --- | ---: | ---: |
| Startup through first drain, ms wall | 23.74 | 23.51 |
| First Preferences open, ms CPU | 11.93 | 10.23 |
| CPU width resize, Details closed, µs | 367.7 | 369.7 |
| CPU width resize, Details open, µs | 704.0 | 705.1 |
| Tab switch with Details open, µs | 579.6 | 580.6 |
| Interval edit, µs | 119.6 | 101.9 |

No performance regression. No sampling code changed. Reproduce with
`for n in 1 2 3 4 5; do for a in probe-before probe-after; do bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen taskset -c 6 ./build/fix403/$a 0; done; done`.

## 2026-12-19, Claude Code (Claude Opus 5.5) — recheck of #403 and #404

Gemini's `build/fix403` probes, five alternating runs on CPU 6, offscreen,
load 0.47. Medians before → after, process CPU. Width resize 365 → 374 µs
with Details closed (runs span 361-394), 704.6 → 706.3 µs open, tab switch
583.4 → 585.2 µs. No clear change.

## 2026-12-19, Codex (GPT-6.2) — #405 hidden font change

Immediate working tree before and after #405, Release, Qt 6.12.1, CPU 6
on the Core Ultra 7 270K Plus. Five alternating pairs in private offscreen
sessions. Logs and retained binaries are in `build/fix405/`. Reproduce
from the repository with `bash build/fix405/measure.sh`.

| Operation | Before | After |
| --- | ---: | ---: |
| Change font while closed and reopen, µs process CPU | 503.7 | 616.0 |
| First Preferences open, ms process CPU | 3.83 | 3.80 |
| Width resize with Details closed, µs process CPU | 311.1 | 309.6 |
| Width resize with Details open, µs process CPU | 702.9 | 704.9 |
| Switch tabs, µs process CPU | 585.6 | 581.2 |

The first row uses 400 alternating 10/14 pt changes per process and
includes draining queued events. The additional ~112 µs pays for the
single refit after child fonts settle. Ordinary opens schedule a refit
only if a prior metrics change still needs one. Interactive timings
above did not show a meaningful change.

At a saved 2 s interval on CPU, Memory and Network, matched before and
after opening GPU, both builds produced 36 displayed ticks and 18
background GPU samples. Process CPU per displayed tick, including
background samples, was 1602 → 1597 µs. Timer-to-paint latency averaged
1188 → 1176 µs. These short concurrent offscreen runs do not resolve
small differences. Raw results in `sampling-before.log` and
`sampling-after.log`.

Applications idle at 2 s, paired on CPU 2 in private sessions with 5 s
warm-up and 125 s measurement. Load 0.71 → 1.70. CPU 3.82 → 3.78% of
one core, RSS 79876 → 79460 KiB and PSS 21099 → 20881 KiB. Anonymous
PSS 13680 → 13720 KiB. The runs overlapped the test suites. Results
are consistent with no meaningful idle change. See `idle-paired-*`.

## 2026-12-19, Claude Code (Claude Opus 5.5) — recheck of #405

Codex's `build/fix405` binaries, five alternating runs on CPU 6, offscreen,
load 0.58. Medians before → after, process CPU. Reopen after a hidden font
change 543 → 676 µs (`reopen-*` without the `measure` argument, so not the
same loop as Codex's 504 → 616). Width resize 372 → 371 µs closed, 703.6 →
704.3 µs open, tab switch 584.8 → 583.5 µs. Only the reopen changed.

## 2026-12-19, Claude Code (Claude Opus 5.5) — one Preferences window size

Working tree before and after sharing the CPU tab's size, Release, offscreen,
CPU 6, five alternating runs, load 1.23. Binaries in `build/tabsize/`
(`probe-before`, `probe-after`). Medians, process CPU.

| Operation | Before | After |
| --- | ---: | ---: |
| First Preferences open, ms | 9.89 | 9.83 |
| Width resize, Details closed, µs | 366.9 | 373.4 |
| Width resize, Details open, µs | 704.4 | 704.4 |
| Tab switch with Details open, µs | 584.0 | 615.4 |

A tab switch costs about 31 µs more here. The likely reason is painting
General in the taller window. Opening and resizing show no clear change. No
sampling code changed, idle cost not measured again.

## 2026-12-19, Gemini (Gemini Neon) — recheck of one Preferences window size

Claude's `build/tabsize` probes (`probe-before`, `probe-after`), five
alternating pairs on CPU 6, Release, offscreen, load 0.31. Medians before →
after, process CPU:

| Operation | Before | After |
| --- | ---: | ---: |
| First Preferences open, ms | 10.02 | 11.45 |
| Width resize, Details closed, µs | 378.2 | 370.0 |
| Width resize, Details open, µs | 705.2 | 706.2 |
| Tab switch with Details open, µs | 577.3 | 618.0 |
| Interval edit, µs | 106.5 | 108.4 |

Confirms Claude's finding: width resize and interval edit are flat, while tab
switch with Details open adds ~41 µs (577.3 → 618.0 µs) from painting General
in the taller Details-expanded window. First-open single-shot runs had wide
spread (before 3.98–11.02 ms, after 10.27–12.60 ms) and do not resolve a clear
difference. No sampling code changed; idle cost not re-measured.

## 2026-12-19, Gemini (Gemini Neon) — #406 and #407 fixes

Immediate working tree before and after fixing `#406` and `#407`, matched
Release builds against the same `build/release` objects, Qt 6.12.1, CPU 6 on
the Core Ultra 7 270K Plus, offscreen, five alternating pairs, load 0.52.
Retained binaries and logs in `build/fix406/`. Medians before → after, process
CPU:

| Operation | Before | After |
| --- | ---: | ---: |
| Startup, ms | 23.59 | 23.83 |
| First Preferences open, ms | 10.44 | 10.74 |
| Width resize, Details closed, µs | 401.4 | 391.9 |
| Width resize, Details open, µs | 723.1 | 723.5 |
| Tab switch with Details open, µs | 627.4 | 627.7 |
| Interval edit, µs | 109.6 | 107.4 |

No performance regression. Note that `build/fix406/probe-before` was linked
against the current `build/release` objects for an apples-to-apples code
comparison (the older `build/tabsize/probe-after` binary ran ~15–20 µs faster
on resize/switch solely from object layout differences across rebuilds). No
sampling code changed; idle cost not re-measured. Reproduce with
`for n in 1 2 3 4 5; do for a in probe-before probe-after; do bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen taskset -c 6 ./build/fix406/$a 0; done; done`.

## 2026-12-19, Claude Code (Claude Opus 5.5) — #408 fix

Gemini's `build/fix406/probe-after` against `build/tabsize/probe-final`, five
alternating runs on CPU 6, offscreen, load 1.08. Medians, process CPU. Open
10.73 → 10.45 ms, width resize 378 → 368 µs closed, 723 → 705 µs with Details
open, tab switch 628 → 617 µs. The two were linked in separate builds, so
small differences may be object layout. No regression.

## 2026-12-19, Claude Code (Claude Opus 5.5) — tab switch cost by cause

The user asked whether the +31 µs above is our work or inherent. Per-tab
window size (before) against one shared size (now), Release, offscreen, CPU
6, five alternating runs of 400 switches, load 0.37. Process CPU per switch,
average of both directions, medians in µs.

| Screen | Details | Before | Now | Sizing and layout only |
| --- | --- | ---: | ---: | ---: |
| 3840x2160 | closed | 274 | 245 | not measured |
| 3840x2160 | open | 466 | 441 | not measured |
| 800x800 | closed | 273 | 248 | 69 → 62 |
| 800x800 | open | 558 | 586 | 197 → 191 |

Only the last case is slower, and all of it is drawing (324 → 366). The page
doesn't fit that screen, so it needs the scrollbar. Going to the CPU tab then
draws in two passes instead of one. On the 4K screen there is one pass, and
switching is faster than before. Activating the dialog layout, or also
sending the scroll area's pending layout requests, after the fit did not
merge the two passes. The earlier benchmark only measured the 800x800 case.

The user accepted this cost on 2026-12-19.

## 2026-12-20, Claude Code (Claude Opus 5.5) — Network counter reads, for planning

`taskset -c 2 build/release/ptm-network-sample-bench 201`, three runs, existing
Release build of 2026-12-19, load 0.29. Mean CPU per read, no failures, no
steady-state allocations in the counter reads. No code changed.

| Read | Run 1 | Run 2 | Run 3 |
| --- | ---: | ---: | ---: |
| Ethernet counters | 93.259 µs | 93.279 µs | 93.289 µs |
| Wi-Fi counters | 2.206 µs | 2.092 µs | 2.261 µs |
| Watcher, empty | 0.216 µs | 0.216 µs | 0.218 µs |
| Inventory, warm | 131.447 µs | 131.578 µs | 132.116 µs |

Same session, same build and core: `ptm-cpu-sample-bench` usage-only steady
reads 156.2 / 108.3 / 82.9 µs CPU over three runs, too noisy for a comparison.
`ptm-memory-sample-bench short / 201 0` steady 1.687 µs CPU, one run.
`ptm-gpu-sample-bench`, one run, RX 9070 XT, median CPU per reading of ten:
first 1,637 µs, steady 656 µs. Full page readings, not history-only.

## 2026-12-20, Codex (GPT-6) — Background graphs part 1, step 1 baseline

Archived `762ab59` before editing code. Working tree `3b33e4c` had identical
src, tests, tools and CMake inputs. Local evidence in
`build/background-graphs-part1/` (below, `b`). Release, GCC 16.2.1, Qt 6.12.1,
Linux 7.3.9-1-cachyos, 270K Plus, powersave, 62 GiB, RX 9070 XT active with
control on, i915, eno1 and wlan0 connected. Private D-Bus, Qt offscreen.
Fresh / after Network and GPU visits, 2 s unless marked, CPU as % of one
core. The hidden row is fresh only.

| View | CPU % | Voluntary switches | RSS KiB | PSS KiB | Tick to paint µs |
| --- | ---: | ---: | ---: | ---: | ---: |
| Minimized | 0.0001 / 0.0001 | 7 / 3 | 65136 / 67532 | 13440 / 15136 | — / — |
| Hidden | 0.0001 | 7 | 65036 | 13425 | — |
| Applications | 1.3996 / 1.3941 | 422 / 670 | 65624 / 67788 | 13651 / 15326 | 56388 / 55818 |
| Processes | 1.5506 / 1.5768 | 501 / 826 | 66220 / 68288 | 13859 / 15538 | 61440 / 61460 |
| CPU | 0.0714 / 0.0927 | 430 / 751 | 65548 / 67800 | 13524 / 15225 | 1642 / 1569 |
| Memory | 0.0368 / 0.0488 | 320 / 567 | 67020 / 67664 | 15018 / 15191 | 764 / 1316 |
| Network | 0.0563 / 0.0694 | 356 / 591 | 67360 / 67424 | 15184 / 15157 | 1809 / 1547 |
| GPU | 0.0736 / 0.0710 | 363 / 375 | 66988 / 67776 | 14952 / 15196 | 1982 / 2008 |
| CPU 0.5 s | 0.2438 / 0.2790 | 2012 / 2240 | 65652 / 67856 | 13573 / 15254 | 1919 / 2038 |
| Network paused | 0.0143 / 0.0306 | 323 / 622 | 65268 / 67516 | 13495 / 15239 | — / — |

Twenty concurrent probes pinned across cores 2–7. After 50 s warmup,
182 s of Linux process CPU clock, voluntary switches from each thread's
status, end smaps_rollup. The concurrent instances share library pages, so
PSS is specific to this setup. Latency is median timer delivery through the
first completed Qt UpdateRequest across the full run. Discarded a 23 s
warmup run because worker expiry made sums of live thread times go backwards.
Scheduler wakeups **not measured: sandbox**. Voluntary switches are a proxy.
`perf stat -e sched:sched_wakeup -- true` failed on tracefs permissions.

Launch, 25 after a warmup on core 2, median from before spawning the actual
binary to the first main-window paint event and the first paint with
`m_appHardwareApplied`, 27.90 and 109.24 ms. Alternation with the candidate
belongs to step 5. Page switch medians in µs, 25 warm round trips, through
four event drains, excluding the subsequent wait for sampling.

| Applications to/from | Wall out / back | GUI CPU out / back |
| --- | ---: | ---: |
| Processes | 1033 / 2322 | 1027 / 653 |
| CPU | 426 / 2219 | 424 / 558 |
| Memory | 429 / 2220 | 428 / 562 |
| Network | 402 / 2230 | 401 / 569 |
| GPU | 492 / 2206 | 490 / 547 |

Core 2, worker calls 2 s apart, median after five warmups, 19 each.
Network page 317.1 µs CPU, AMD history 176.3 µs, zero allocations for each
steady path. Short loops gave 114.6 and 1.17 µs so keep the spacing.
Separate collector runs (`logs/collectors-before`) in CPU µs gave Ethernet
93.32, Wi-Fi 2.21, empty watcher 0.216, warm inventory 132.44, CPU usage
94.32, short meminfo 1.73 and AMD full read 364.06. No steady allocations
for counters, CPU usage, meminfo or AMD. In 6.6 s traces, Network active
sent 11 netlink requests, Network paused, CPU and minimized sent zero each.

Reproduce in the repository from the archived build. Scratch files under
`$b` contain the instrumentation only.

```bash
b=$PWD/build/background-graphs-part1
bash "$b/link.sh" before "$b/release"
bash tests/private-gui-session.sh python3 "$b/idle.py" before
bash tests/private-gui-session.sh taskset -c 2 python3 "$b/launch.py" release
for args in '6 2000 1 0' '7 2000 1 2000' '2 2000 2 12500'; do
  bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen taskset -c 2 "$b/before-probe" $args
done
bash "$b/trace.sh" before
for bench in 'network-sample-bench 201' 'gpu-sample-bench 20 10' 'cpu-sample-bench 101 5' 'memory-sample-bench short / 201 0'; do
  taskset -c 2 "$b/release"/ptm-$bench
done
```

Load 0.78 → 0.42 over the page measurement. Zero timer ticks while hidden
and minimized, including the GPU-paused minimized case (0.00013%, 7
voluntary switches, 65172 / 13442 KiB RSS / PSS). Network watcher absent
off page. No watcher activations on either active Network run over 254 s.

Intel helper and both-card cost **not measured: sandbox**. NoNewPrivs 1,
no effective capabilities, perf_event_paranoid 2. The installed helper
has cap_perfmon=ep. Selecting Intel through the application reported
`helper 0 failed 1` after 12.5 s. Kernel tracing denied as above. No
permission changes. On an idle desktop outside the sandbox, with the
probes linked, repeat the helper check above, then run these offscreen
commands and confirm a helper child persists for the recording leg.
The probes leave the card to wake on its own.

```bash
b=$PWD/build/background-graphs-part1
for version in before after; do
  bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen taskset -c 6 python3 "$b/awake.py" "$version"
done
bash tests/private-gui-session.sh python3 "$b/idle.py" before after
```

Minimized baseline, Intel at 0000:00:02.0, no helper. Over 600.007 s of
runtime PM counters, active 327.492 s (54.58%), suspended 272.515 s.
Offscreen tests and probes overlapped this leg, load 4.22 → 0.45. This
is a baseline only. Repeat both legs for an idle comparison. Both archived
builds warning-free, Release and leak-checked ASan/UBSan 21/21 each.
Sanitized launch and desktop validation passed.

## 2026-12-20, Codex (GPT-6) — Background graphs part 1, step 2 stores

Same machine, offscreen probes and 182 s method as step 1, archived
`762ab59` → working tree (snapshot in `$b/stores.tar`). Forty probes,
`bash tests/private-gui-session.sh python3 "$b/idle.py" before stores`,
load 3.95 at launch, 0.50 at end. Full results in `$b/before-stores.json`.
Fresh, then after both visits. Wakeup proxy as above.

| View | CPU % | Voluntary switches | RSS KiB | PSS KiB | Tick to paint µs |
| --- | ---: | ---: | ---: | ---: | ---: |
| Minimized | .00012 → .00012 | 7 → 7 | 65092 → 65220 | 12914 → 12911 | — |
| Network | .0609 → .0520 | 291 → 328 | 67432 → 67516 | 14646 → 14664 | 1060 → 2137 |
| GPU | .0679 → .0715 | 375 → 358 | 66848 → 66828 | 14452 → 14445 | 1800 → 1881 |
| Network after visits | .0687 → .0640 | 526 → 533 | 67308 → 67452 | 14650 → 14652 | 1803 → 1990 |
| GPU after visits | .0689 → .0710 | 361 → 374 | 67604 → 67332 | 14689 → 14643 | 1713 → 1756 |

25 alternating launches (`launch.py release stores`), first paint
28.06 → 28.52 ms, filled 111.12 → 110.66 ms. GUI CPU µs for 25 warm
switches from Applications and back, Network 394 / 570 → 390 / 565,
GPU 492 / 531 → 493 / 528. Network timer to paint varied substantially
under concurrent load, including between identical paths. Recheck in
the final pair. GPU CPU up 0.002–0.004 percentage points in this run.
No added reads, same tick and stop rules. Both suites 21/21.

## 2026-12-20, Codex (GPT-6) — Background graphs part 1, step 3

Archived `762ab59` → visible-page recording, working tree over `3b33e4c`.
Hidden and minimized still stop. No final step 5 numbers yet.

| View | CPU % | Voluntary switches | RSS KiB | PSS KiB | Tick to paint µs |
| --- | ---: | ---: | ---: | ---: | ---: |
| Minimized | 0.00007 → 0.00009 | 7 → 7 | 65660 → 66140 | 13383 → 13481 | — → — |
| Hidden | 0.00010 → 0.00011 | 7 → 7 | 65588 → 66308 | 13369 → 13470 | — → — |
| Applications | 1.2790 → 1.3074 | 457 → 1201 | 65772 → 66688 | 13600 → 13739 | 76784 → 76149 |
| Processes | 1.1681 → 1.1879 | 475 → 1153 | 66432 → 67140 | 13833 → 13898 | 69132 → 68987 |
| CPU | 0.0536 → 0.0735 | 492 → 997 | 65856 → 66756 | 13442 → 13627 | 1515 → 1667 |
| Memory | 0.0327 → 0.0554 | 388 → 945 | 67784 → 68196 | 14998 → 15128 | 1439 → 1602 |
| Network | 0.0548 → 0.0573 | 278 → 528 | 67748 → 67980 | 15099 → 15024 | 1024 → 1553 |
| GPU | 0.0540 → 0.0725 | 324 → 510 | 67384 → 68056 | 14929 → 15028 | 2119 → 2056 |
| CPU 0.5 s | 0.1822 → 0.2044 | 1800 → 2262 | 66096 → 66552 | 13489 → 13630 | 2532 → 2672 |
| Network paused | 0.0113 → 0.0215 | 308 → 605 | 65952 → 68132 | 13443 → 15013 | — → — |
| Minimized after visits | 0.00005 → 0.00005 | 3 → 3 | 67916 → 68060 | 15073 → 14960 | — → — |
| Applications after visits | 1.3439 → 1.3246 | 833 → 1141 | 68388 → 68332 | 15272 → 15215 | 79151 → 77917 |
| Processes after visits | 1.1880 → 1.5628 | 750 → 1060 | 68964 → 68840 | 15527 → 15421 | 69467 → 30986 |
| CPU after visits | 0.0601 → 0.0701 | 756 → 1011 | 68164 → 68380 | 15135 → 15060 | 1789 → 1687 |
| Memory after visits | 0.0451 → 0.0527 | 600 → 841 | 69816 → 69824 | 16690 → 16587 | 1299 → 1108 |
| Network after visits | 0.0597 → 0.0560 | 537 → 525 | 68128 → 68276 | 15137 → 15097 | 1780 → 1776 |
| GPU after visits | 0.0526 → 0.0804 | 328 → 587 | 68056 → 68288 | 15129 → 15045 | 2185 → 1281 |
| CPU 0.5 s after visits | 0.2098 → 0.2132 | 2005 → 2288 | 68372 → 68460 | 15181 → 15047 | 2511 → 2775 |
| Network paused after visits | 0.0246 → 0.0257 | 604 → 589 | 68124 → 68120 | 15179 → 15009 | — → — |

| Median launch, ms | Before | Step 3 |
| --- | ---: | ---: |
| First paint | 27.80 | 27.81 |
| First filled page | 88.97 | 89.91 |

Same host and protocol as step 1. Forty concurrent private offscreen probes,
50 s warmup, 182 s sample on cores 2–7. Load 3.33 at launch, 2.50 at
measurement start, 0.51 at end. Full suites ran concurrently. One run
per case, fresh then after visiting Network and GPU. PSS depends on shared
libraries and the other probes. Voluntary switches are counts over 182 s.
Direct scheduler wakeups and real Intel helper overhead **not measured: sandbox**.
Step 1 records the restrictions and commands for the live check.

25 alternating launches after warmup on core 2. GUI CPU µs to switch from
Applications and back, 25 warm pairs. Network 387 / 474 → 423 / 480,
GPU 478 / 459 → 501 / 450. Medians for direct worker calls 2 s apart
after five warmups, 19 readings per path, CPU µs. Full Network 188.2 →
345.2, AMD history 466.0 → 665.2. Separate step 3 counter-only Network
117.7, two-card batch 61.7 (AMD plus i915 status and helper-source
path with empty totals, no live helper). Zero steady worker allocations
in all four step 3 cases. Concurrent probes share device state, so these
are costs under load. The staggered pair ran a second apart as the
other probes wound down. The larger single-card number than the two-card
run illustrates how strongly device contention and timing can affect these
medians. Recheck these increases in the final pair before attributing them
to code. Fresh 2 s pages added 0.0025–0.0284 percentage points of one core.

6.6 s traces from launch, including initial inventory. CPU 11, Network 13,
Network paused after launch 5 and minimized after launch 5 netlink requests.
No watcher activations during the idle runs. With GPU paused, minimized
CPU was 0.00009% → 0.00010%. The new tasks and histories add work before
a first visit. These costs need user acceptance before commit. Another pair
is due after hidden recording. No Intel awake-time conclusion at this gate.

Reproduce using the step 1 scratch directory and the final step 3 Release
build. `cost3.sh` links the probe, copies the Release binary under the
scratch directory and runs the idle, launch, worker, trace and switch checks.

```bash
b=build/background-graphs-part1
bash "$b/cost3.sh"
python3 "$b/report.py"
for v in before step3; do
  bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen taskset -c 2 "$b/$v-probe" 7 2000 3 2000 >"$b/logs/$v-worker-pair" 2>&1 &
  sleep 1
done
wait
```

Raw results in `$b/before-step3.json` and `$b/logs/`. Each suite passed
21/21. Offscreen measurements do not establish desktop responsiveness.

## 2026-12-21, Codex (GPT-6) — Background graphs part 1, steps 4 and 5

Archived `762ab59` → working tree over `3b33e4c`. Fresh launches, 2 s
unless marked. CPU is percent of one core. Voluntary context switches
are a proxy over 182 s. Direct scheduler wakeups **not measured: sandbox**.

| Page | CPU % | Voluntary switches | RSS KiB | PSS KiB | Tick to paint µs |
| --- | ---: | ---: | ---: | ---: | ---: |
| Minimized | 0.00011 → 0.0340 | 7 → 903 | 73648 → 74348 | 13031 → 13219 | — |
| Hidden | 0.00014 → 0.0442 | 7 → 701 | 73496 → 74484 | 13023 → 13214 | — |
| Applications | 1.7321 → 1.6065 | 562 → 1029 | 73856 → 74952 | 13275 → 13452 | 36399 → 65104 |
| Processes | 1.6889 → 1.7084 | 420 → 1078 | 74784 → 75300 | 13500 → 13577 | 67313 → 67025 |
| CPU | 0.0489 → 0.0690 | 445 → 935 | 74240 → 74864 | 13115 → 13245 | 2277 → 2323 |
| Memory | 0.0397 → 0.0573 | 388 → 895 | 75884 → 76512 | 14623 → 14776 | 996 → 1868 |
| Network | 0.0570 → 0.0702 | 321 → 530 | 76044 → 76176 | 14767 → 14698 | 2482 → 2107 |
| GPU | 0.0737 → 0.0731 | 294 → 536 | 75536 → 76008 | 14589 → 14665 | 1439 → 2294 |
| CPU 0.5 s | 0.2021 → 0.2326 | 1796 → 2242 | 74160 → 74712 | 13127 → 13281 | 3009 → 3078 |
| Network paused | 0.0125 → 0.0187 | 327 → 614 | 74004 → 76056 | 13111 → 14692 | — |
| Minimized, GPU paused | 0.00012 → 0.0265 | 7 → 592 | 73800 → 74708 | 13019 → 13258 | — |
| Minimized, AMD only | 0.00011 → 0.0413 | 7 → 793 | 73648 → 74468 | 13031 → 13192 | — |
| Minimized, hidden recording off | 0.00011 → 0.00014 | 7 → 7 | 73648 → 74488 | 13031 → 13178 | — |
| Hidden, hidden recording off | 0.00014 → 0.00016 | 7 → 7 | 73496 → 74504 | 13023 → 13163 | — |

| Launch and power | Before | After |
| --- | ---: | ---: |
| First paint | 27.59 ms | 27.71 ms |
| First filled Applications page | 89.53 ms | 90.63 ms |
| Intel active, 600 s each, no working helper | 55.08% | 53.59% |

For the additional AMD-only and hidden-recording-off controls, the
baseline column repeats the fresh reading for the same window state.
The minimized window now reads graph data instead of sleeping between
window events. There were 126 timer ticks across the 254 s probe
and no paints. The unexposed and minimized controls with the internal
flag off had zero ticks. At 2 s, the extra GPU and Network tasks added
worker dispatch, sensor reads, netlink queries, appends and resident
history buffers. The user has not accepted the new costs (#420).

**After visiting Network and GPU**

| Page | CPU % | Voluntary switches | RSS KiB | PSS KiB | Tick to paint µs |
| --- | ---: | ---: | ---: | ---: | ---: |
| Minimized | 0.00006 → 0.0314 | 3 → 877 | 76224 → 76324 | 14735 → 14726 | — |
| Applications | 1.5936 → 1.7320 | 649 → 1089 | 76508 → 76584 | 15022 → 14881 | 63997 → 36212 |
| Processes | 1.7233 → 1.7221 | 807 → 1164 | 76828 → 76988 | 15175 → 15081 | 67335 → 67498 |
| CPU | 0.0618 → 0.0820 | 683 → 1035 | 76408 → 76504 | 14800 → 14747 | 2375 → 1420 |
| Memory | 0.0498 → 0.0603 | 585 → 844 | 76136 → 76648 | 14794 → 14688 | 1542 → 1762 |
| Network | 0.0725 → 0.0723 | 526 → 572 | 76076 → 76396 | 14761 → 14702 | 2264 → 1187 |
| GPU | 0.0563 → 0.0734 | 322 → 548 | 76116 → 76352 | 14797 → 14725 | 2396 → 2212 |
| CPU 0.5 s | 0.2236 → 0.2331 | 2018 → 2218 | 76492 → 76668 | 14826 → 14725 | 3054 → 3404 |
| Network paused | 0.0188 → 0.0256 | 584 → 661 | 76232 → 76392 | 14810 → 14709 | — |

**Setup.** Same hardware and instrumentation as step 1. Linux
7.3.9-1-cachyos, powersave, eno1 and wlan0 up. 43 offscreen probes
on cores 2–7 with private D-Bus. The 1-minute load averages were
1.2978515625 at launch, 0.6103515625 at measurement start and 0.26171875 at the
end. No builds or CTest during these page runs. After 50 s warmup,
measure process CPU clocks, thread voluntary switches and final
`smaps_rollup`. Library sharing affects PSS. Latency is the median
from timer delivery through the first completed Qt update request.
The watcher had 0 activations across the final probes. Startup and
switch measurements used core 2 before the concurrent idle run.
Each launch median uses 25 alternating runs after warmup. The tests
measure the Qt offscreen backend. The fresh Applications paint median
rose from 36.4 to 65.1 ms, but the direction reversed after visits.
A smaller 61.4 s repeat with two fresh Applications probes on core 4,
launches staggered by one second, measured 39.85 →
41.17 ms. This timing is sensitive to concurrent process
walks. The paired run does not establish a desktop frame-time change.

| Page | To page, µs | Back to Applications, µs | To page GUI CPU, µs | Back GUI CPU, µs |
| --- | ---: | ---: | ---: | ---: |
| Processes | 1023 → 981 | 2353 → 684 | 1019 → 977 | 687 → 632 |
| CPU | 435 → 428 | 2223 → 2190 | 434 → 425 | 564 → 526 |
| Memory | 425 → 429 | 2220 → 2221 | 424 → 427 | 562 → 560 |
| Network | 404 → 452 | 2232 → 2217 | 403 → 451 | 571 → 556 |
| GPU | 496 → 514 | 1751 → 574 | 490 → 512 | 533 → 517 |

25 warm switches each way. Wall times include scheduling and may
overlap the worker. GUI CPU better isolates the switch itself.
Network entry GUI CPU rose from 403 to 451 µs, GPU from 490.5 to
512 µs. The pages now show histories already present on return.

**Worker CPU.** Direct Release calls 2 s apart, 19 measured after
five warmups. Full Network 323.8 → 325.0 µs, AMD history
224.1 → 179.7 µs. New paths took 156.2 µs for hidden CPU and
Memory, 174.1 µs for Network counters and 558.0 µs for a two-card
batch. The latter exercises AMD and the i915 helper-source path
with empty totals. Zero steady C++ allocations on these worker calls.
The hidden and history probes ran alongside page measurements.
The corrected full readings ran afterward, staggered by 1 s.
Driver timings varied between runs.

**Correction to step 3 and the first direct worker probes.** Probe mode
3 paused GPU without visiting Network. The archived build then had
an empty adapter list. The new one had two adapters at startup.
Discard the resulting 188.2 → 345.2 µs Network comparison from step 3,
and the first two mode 3 pairs at this gate. The corrected mode 7
above visits Network, verifies two connected awake adapters in each
build, then times steady reads. Logs are `before-equal5` and
`after-equal5`. The page-level runs used normal sampling and needed
no correction.

In 6.6 s strace runs the final build sent 11 route requests on CPU,
13 on Network and 11 while minimized. With hidden recording disabled
it sent five at startup and none during minimization. With Network
paused before launch it sent none. The latter two cases use probe-only
controls. No user-facing switches were added.

**Intel limitation.** KDE helper CPU, resident memory, wakeups and
effect on GPU sleep with both cards recording **not measured: sandbox**.
The process had NoNewPrivs 1, no effective capabilities and
`perf_event_paranoid` 2. The installed helper carries `cap_perfmon=ep`.
The cold recording run reported `helper 0 failed 1`. No permissions
changed. The default result here includes the AMD card and Intel
fallback when the helper fails. AMD only explicitly disables the second card in the probe.
It cannot estimate the incremental cost of a working helper.

Runtime PM counters for 0000:00:02.0, sampled every minute after
12 s settling, minimized and offscreen. Baseline 330.469 s active,
269.538 s suspended. Recording 321.540 s active, 278.467 s suspended.
The card still slept in both runs. Neither had a persistent helper.
Builds and tests overlapped parts of these legs. No concurrent idle
probes. The recording leg began before #421's destructor-only fix.
That change affects multiple helper owners at shutdown, outside
this measurement. All page, launch and worker pairs use the final build.

**Quit.** Three test children ignoring termination took 3002 ms just
to destroy their window before #421. The entire focused test took
3184 ms before and 1181, 1179 and 1182 ms after. The original run
used the Release production objects with a fast-built test harness,
the repeat used the full Release test. All three children reaped.
No user processes involved.

**Reproduction.** Local instrumentation in the existing ignored build
tree. Start in the repository. `cost5.sh` uses private offscreen sessions
and saves the raw pairs in `before-after.json` and `logs/`.

```bash
cd /home/pieman/Files/Archive/projects/platinum-task-manager/platinum-tm
b="$PWD/build/background-graphs-part1"
bash "$b/cost5.sh" prepare
bash "$b/cost5.sh" >"$b/logs/cost5" 2>&1
bash "$b/equal.sh" >"$b/logs/paired5" 2>&1
bash "$b/latency5.sh"
python3 "$b/report5.py"
```

Outside the sandbox, on an idle desktop, repeat the two legs before
the page runs. Check for a persistent helper PID and `helper 1 failed 0`
in the recording leg. If it keeps the GPU awake, stop and report it.
The commands below sample only test processes and existing power
counters. No permission changes are needed for these instructions.

```bash
cd /home/pieman/Files/Archive/projects/platinum-task-manager/platinum-tm
b="$PWD/build/background-graphs-part1"
for v in before after; do
  bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen taskset -c 6 python3 "$b/awake.py" "$v"
done
bash tests/private-gui-session.sh python3 "$b/idle5.py" before after
for v in before after; do
  bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen perf stat -e sched:sched_wakeup "$b/$v-probe" -1 2000 0 182000
done
```

Tracefs scheduler events were inaccessible here. The perf event above
counts wakeups emitted by the monitored tasks. It does not count all
wakeups received by them. The per-thread proxy and Qt watcher activation
counts are reported separately.

## 2026-12-21, Codex (GPT-6) — Window restore after hidden recording (#424–425)

Compared the uncommitted part 1 tree over `3b33e4c` immediately before
the restore fixes with the same tree after them. Saved the sources and
linked a separate Release probe before editing. Same Core Ultra 7 270K
Plus, powersave, Linux 7.3.9-1-cachyos, RX 9070 XT and i915. Private
D-Bus, Qt offscreen, 2 s interval. The desktop was active and test runs
overlapped these comparisons. The Intel row measures app fallback.
`NoNewPrivs=1` here, no successful live Intel helper run.

Each restore followed a hide and a completed hidden refresh. Medians of
four run medians per build, 41 restores per run after five warmups,
CPU 2, before/after/after/before then the reverse. Times in µs, before
→ after. The first two columns start just before show and end after
handling the exposed window event and the first window paint respectively.
Settled includes the foreground sample and event processing.

| Page | GUI CPU through expose | Wall to first paint | Settled GUI CPU | Settled wall |
| --- | ---: | ---: | ---: | ---: |
| Memory | 424.9 → 429.4 | 216.5 → 219.6 | 468.6 → 468.8 | 620.6 → 620.6 |
| Network | 412.2 → 409.9 | 228.1 → 225.1 | 468.0 → 459.3 | 619.6 → 611.3 |
| GPU AMD | 450.3 → 466.4 | 224.7 → 238.1 | 572.8 → 582.5 | 1023.6 → 1232.2 |
| GPU Intel | 357.3 → 369.3 | 207.8 → 218.3 | 409.6 → 421.6 | 562.5 → 574.8 |

GPU spends 12–16 µs more GUI CPU through expose to clear hover and
refresh captions, tooltips and readings before the worker returns.
AMD settled wall time varied substantially (1006–1295 µs before,
990–1393 µs after). The +209 µs median includes the asynchronous read
and scheduling. Memory advances the graph end immediately (+4.5 µs
through expose). These costs are part of the pending #420 decision.

Page entry from Applications, same run order on CPU 6, 25 warm switches
per run. Median GUI CPU / wall µs through four event drains, before waiting
for worker completion. Memory 415.4 / 416.7 → 420.4 / 423.1, Network
439.8 / 441.8 → 435.8 / 438.2, AMD GPU 511.5 / 515.3 → 490.9 / 494.0.
The GPU keeps its existing card selector on return.

Paired processes on CPUs 2–5, one CPU per page shared by both versions.
After 50 s warmup, measured process CPU as a percentage of one core
over 182 s, summed voluntary context switches across threads as a wakeup
proxy, then read RSS/PSS from smaps_rollup. Tick to completed Qt update
is the median over the 254 s run. No compositor timing. All eight runs
had 126–127 ticks, zero network notifier activations and no live helper.

| State | CPU % | Switches | RSS KiB | PSS KiB | Tick to update µs |
| --- | ---: | ---: | ---: | ---: | ---: |
| Memory | 0.0616 → 0.0580 | 882 → 915 | 76424 → 76376 | 16973 → 17053 | 1133 → 1251 |
| Network | 0.0558 → 0.0543 | 595 → 581 | 76268 → 76376 | 16916 → 16907 | 958 → 972 |
| AMD GPU | 0.0699 → 0.0689 | 607 → 608 | 76148 → 76116 | 16895 → 16890 | 892 → 1021 |
| Minimized | 0.0310 → 0.0271 | 916 → 898 | 74676 → 74596 | 15381 → 15344 | No paint |

Single paired observation. Onscreen update medians increased by 14–130 µs
in this run. The new work runs on entry and restore, outside steady
sampling. A separate before-only run measured 1012, 1619 and 1608 µs
respectively. The pairs share a CPU and libraries, so scheduling and PSS
can differ from isolated runs. Direct wakeup tracing unavailable.

Local reproduction with the retained Release binaries and probe sources
in the ignored build directory (pre linked before edits, post after).

```bash
f=build/fix424-425
bash "$f/bench.sh" pre post post pre post pre pre post
for v in pre post post pre post pre pre post; do
  bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen taskset -c 6 "$f/$v-probe" 6 2000 0 0
done
bash tests/private-gui-session.sh python3 "$f/idle.py" pre post
```

## 2026-12-21, Gemini (Gemini Neon) — #420 targeted optimization audit (per-thread switches, syscalls, live Intel helper)

Working tree over `3b33e4c` (after `#424–#425` fixes, using existing Release
`build/background-graphs-part1/after-probe`). Core Ultra 7 270K Plus, powersave,
Linux 7.3.9-1-cachyos, RX 9070 XT (`0000:04:00.0`, `amdgpu`, `control=on`),
Intel iGPU (`0000:00:02.0`, `i915`, `control=auto`), `eno1` + `wlan0` up,
private D-Bus, Qt offscreen, pinned to CPU 2. Active desktop session; `NoNewPrivs=0`
allowed `/usr/lib/ksystemstats_intel_helper` (`cap_perfmon=ep`) to run normally.

Per-thread voluntary context switches and CPU over 14.00 s (7 ticks at 2 s)
after 5 s warmup, single probe at a time (no concurrent probe contention):

| Mode (Minimized, 2 s) | GUI vol_sw (/ 2 s) | Worker vol_sw (/ 2 s) | Main vol_sw (/ 2 s) | Helper vol_sw (/ 2 s) | Main CPU % | Helper CPU % |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| GPU paused (`Regular` + `NetworkHistory`) | 3.00 (21) | 2.00 (14) | 5.00 (35) | — | 0.0263% | — |
| AMD-only (`Regular` + `GpuHistory` + `NetworkHistory`) | 4.00 (28) | 3.00 (21) | 7.00 (49) | — | 0.0437% | — |
| Default (live `ksystemstats_intel_helper`) | 6.00 (42) | 3.00 (21) | 9.00 (63) | 2.00 (14) | 0.0634% | 0.0186% |

- **Dispatch cost:** Every sequential `QtConcurrent::run` + `QFutureWatcher`
  round-trip adds exactly `2.00` voluntary switches per 2 s tick (`1.00` GUI +
  `1.00` `Thread (pooled)`). `QDBusConnectionManager` had `0` switches.
- **Syscall trace (`strace -f -T -tt -y` on minimized AMD-only, mode 5):**
  One 2 s tick ran 21 `write(eventfd)`, 6 `read(eventfd)`, 15 `futex`, and 6
  `ppoll` calls around 17 collector syscalls (`/proc/stat`, `/proc/meminfo`,
  5 AMD `pread64`, and 5 syscalls × 2 NICs). Zero `openat`/`close`/`stat` in
  steady state.
- **GPU two-card batch (`strace -T -y` on `after-probe 7 2000 0 0`):** 7
  `pread64` syscalls total (5 `amdgpu`, 2 `i915` with empty totals; 1 `i915`
  once helper runs), `15.0 µs` tight-loop, zero allocations. At 2 s spacing,
  `amdgpu`'s `gpu_busy_percent` SMU read took `~289 µs`; `i915` `runtime_status`
  took `~1.8 µs`.
- **Network counters:** `eno1` `sendto(RTM_GETLINK)` took `~148 µs` inside
  `igc`; `wlan0` took `~20 µs`.
- **Live `ksystemstats_intel_helper`:** Persistent single-threaded child
  (`VmRSS: 4,620 KiB`, `RssAnon: 248 KiB`, `RssFile: 4,372 KiB`), `0.0186%`
  CPU (`186 µs/s`), `1.00` vol_sw/s (hardcoded 1 s `sleep(1)` loop). Waking
  Platinum's GUI thread every 1 s via `readyReadStandardOutput` added `+0.0095%`
  GUI CPU (`0.0074% → 0.0169%`) and `+2.00` vol_sw / 2 s.
- **PM limit:** `0000:00:02.0` stayed `active` across all three 14 s legs
  (including GPU-paused) due to active desktop usage (lifetime counters
  4,419 s active / 3,371 s suspended). Idle-desktop 10-minute paired sleep
  check still pending. `perf_event_paranoid` is `2`.

Reproduce:

```bash
cd /home/pieman/Files/Archive/projects/platinum-task-manager/platinum-tm
bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen strace -f -T -tt -y taskset -c 2 build/background-graphs-part1/after-probe -1 2000 5 8500
bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen strace -T -y taskset -c 2 build/background-graphs-part1/after-probe 7 2000 0 0
```

## 2026-12-21, Claude Code (Claude Opus 5.5) — Review of the #420 optimization audit

Current part 1 tree (`build/fix424-425/post-probe`, no code changed), Release,
minimized, 2 s, one probe at a time on CPU 2, private D-Bus, offscreen, load 0.2 to
0.3. `NoNewPrivs` 0, so KDE's real Intel helper runs. Thread CPU from `schedstat`,
6 s warmup, then 24 s (30 s for the default case). Everything per 2 s tick.

| Case | GUI thread | Worker | Process CPU | GUI / worker switches |
| --- | ---: | ---: | ---: | ---: |
| GPU paused | 170 µs | 491 µs | 0.0330% | 3.00 / 2.00 |
| AMD only | 200 µs | 945 µs | 0.0572% | 4.08 / 3.00 |
| Default, both cards | 373 µs | 1,022 µs | 0.0697% | 6.07 / 3.00 |

The helper itself used 65 µs per 2 s (0.0032%) and 1.93 switches, with the Intel
card asleep for about 40% of that run.

**One extra worker dispatch.** A standalone Qt program with an empty worker task,
20 ticks 2 s apart: 24, 109, 153 and 195 µs of process CPU per tick with 0, 1, 2
and 3 dispatches in a row. So 43 µs for each one after the first. Three together
take 174 µs of wall time, right after the tick.

**Reading the helper.** Standalone, a fake helper that prints an i915 line once a
second, 15 ticks 2 s apart:

| Reader | Process CPU per 2 s | Switches per 2 s |
| --- | ---: | ---: |
| No helper | 30 µs | 1.00 |
| `QProcess` output, as now | 121 µs | 3.00 |
| Same with a coarse watchdog and a stack array | 112 µs | 3.00 |
| Pipe read without blocking at the tick | 37 µs | 1.00 |

Parsing alone: 0.139 µs per line with the `QSet`, 0.057 µs with the stack array.

**Intel GPU sleep with the real helper.** Runtime PM counters of 0000:00:02.0, legs
of 100 s after 10 s of settling, in this order, minimized, desktop in light use,
load 0.50 falling to 0.03. The helper was running at all 20 checks of both "both cards"
legs and never in the others.

| Leg | Awake |
| --- | ---: |
| No app | 57.5% |
| Both cards | 57.4% |
| AMD only | 56.0% |
| AMD only | 54.2% |
| Both cards | 52.2% |
| No app | 50.5% |

Averages 54.0% without the app, 55.1% AMD only, 54.8% both. Recording doesn't keep
the card awake here. The slow drift is larger than any difference between legs.

Sources in `build/review420/`. Reproduce the first table with

```bash
bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen python3 build/review420/prof.py build/fix424-425/post-probe 0 2 30
```

and the sleep legs (about 11 minutes) with

```bash
bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen python3 build/review420/legs.py build/fix424-425/post-probe 100 n0550n
```

## 2026-12-21, Claude Code (Claude Opus 5.5) — #426, Intel helper read at the tick

Before is `build/fix424-425/post-probe`, after is the same probe with the new
`gpuhelper.cpp`. Release, offscreen, private D-Bus, KDE's real helper, load 0.1 to
0.4. Measured only once the helper was running, after 6 s more. Everything per 2 s.

**Minimized, 2 s, both cards**

| Run | GUI thread | GUI switches | Worker |
| --- | ---: | ---: | ---: |
| Side by side, 3 × 24 s, before | 393 µs | 6.22 | 1,104 µs |
| Side by side, 3 × 24 s, after | 238 µs | 4.22 | 747 µs |
| Alone, 2 × 18 s, before | 324 µs | 6.00 | 1,052 µs |
| Alone, 2 × 18 s, after | 230 µs | 4.67 | 779 µs |

So 95 to 156 µs and up to two switches less. Side by side means both at once on CPUs
2 and 4, swapped every round. **Don't count the worker column as a gain.** Its code
hasn't changed. It is mostly the AMD reading, and in an earlier set of runs it was
the other way round (910 and 977 µs before, 1,039 and 1,152 µs after). That set is
left out above because the Intel card was asleep at launch in two of its four runs, so
the helper started late.

**Window visible,** side by side, 2 × 14 s

| Case | GUI before | GUI after | Switches before | after |
| --- | ---: | ---: | ---: | ---: |
| CPU page, 2 s | 1,507 µs | 1,493 µs | 6.00 | 3.79 |
| Intel GPU page, 0.5 s | 2,406 µs | 2,420 µs | 14.78 | 12.86 |

Two switches less, CPU time the same within noise, also when it reads more often than
the helper writes.

**Calls,** fake helper, process with 120 MB in use, median of 60, three runs

| Call | Before | After |
| --- | ---: | ---: |
| `start()` | 663, 700, 688 µs | 496, 662, 650 µs |
| `start()` without `UseVFork` | | 637 µs, one run |
| `totals()` with one or two lines | 0.2 µs | 7 to 17 µs |
| `stop()` | 20 to 22 µs | 8 to 19 µs |

**Memory,** both running: RSS 78,892 and 78,768 KiB, PSS 23,664 and 23,511 KiB,
private dirty 11,724 and 11,716 KiB. Same number of open files (60 and 44). The
helper itself is unchanged at 62 to 84 µs and two switches.

Sources in `build/fix426/`. Reproduce with

```bash
bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen python3 build/fix426/pair.py -1 2000 0 24 3
```

and `solo.py` with the same arguments for one at a time.

## 2026-12-21, Claude Code (Claude Opus 5.6) — Audit of #426, measured again

Same probe source and the same "before" binary as the entry above, "after" built fresh in
`build/audit-426/rel`. Release, offscreen, private D-Bus, KDE's real helper, load under
0.3. Side by side on CPUs 2 and 4, swapped every round, with an even number of rounds so
each version gets both. Per 2 s.

| Run | GUI before | GUI after | Switches before | after |
| --- | ---: | ---: | ---: | ---: |
| Minimized, 2 s, 4 × 11 s, before started first | 331 µs | 218 µs | 5.73 | 4.00 |
| Minimized, 2 s, 2 × 16 s, after started first | 344 µs | 277 µs | 6.00 | 4.31 |
| Intel GPU page, 0.5 s, 2 × 14 s | 2,977 µs | 2,296 µs | 14.36 | 12.57 |

The GPU page rounds vary too much (2,147 to 3,381 µs) to call that a gain, only no loss.
The worker used less in the new version in both minimized runs (1,435 and 1,293 µs
before, 671 and 763 µs after). Its code is the same and the cause wasn't found, so don't
count it. PSS is 1.6 to 1.9 MB higher for whichever version is read second, because the
other has already been stopped and no longer shares its file pages. Private dirty memory is the same
(12,060 to 12,100 KiB minimized), and so are the open files (33 and 44).

```bash
bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen python3 build/audit-426/pair.py -1 2000 0 11 4
```

`pair-rev.py` with the same arguments starts the new version first.

## 2026-12-21, Claude Code (Claude Opus 5.6) — #427, limit for a silent helper

Before is the working tree with #426, after has the 4.2 s limit. In the disassembly of
`gpuhelper.cpp` only the constant differs, in two places. Release, offscreen, KDE's real
helper, minimized at 2 s, side by side on CPUs 2 and 4, swapped, 2 × 18 s. Per 2 s.

| | Before | After |
| --- | ---: | ---: |
| GUI thread | 147 µs | 156 µs |
| GUI switches | 4.06 | 4.00 |
| Worker | 837 µs | 879 µs |
| Private anonymous memory | 12,104 to 12,108 KiB | 12,056 to 12,072 KiB |

The differences are noise. Startup and sample-to-screen latency weren't measured.

```bash
bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen python3 build/audit-426/pair-rev.py -1 2000 0 18 2
```

## 2026-12-21, Claude Code (Claude Opus 5.6) — Background graphs part 2, the switches

| | Result |
| --- | --- |
| All switches on | Same as part 1 |
| All switches off | Same as before background graphs (`762ab59`) |
| Minimized, all on | 0.051% of one core (part 1 0.049% in the same run) plus 0.002% for the Intel helper |
| Minimized, all off or only the last one off | 0.0004 to 0.0006%, nothing is read |
| Launch, first paint and filled page | Same as part 1 |
| Opening Preferences | First time 2.8 → 3.1 ms, again 1.8 ms as before (4.4 and 2.7 ms before #433) |
| Clicking a switch, with its save | 0.02 ms of GUI time, saved after 0.05 to 0.12 ms |

Working tree over `8a746b7`, against part 1 (`8a746b7`) and `762ab59`. Release, Core Ultra
7 270K Plus, powersave, Linux 7.3.9-1-cachyos, private D-Bus, Qt offscreen, 2 s, AMD and
Intel cards with KDE's real Intel helper, `NoNewPrivs=0`.

**While open,** CPU in % of one core, round 1 / round 2 of 60 s after 35 s warmup, with
the order of the variants reversed. 34 processes on CPUs 2 to 7, load 1.7 falling to 1.0.
The minimized and hidden rows come from one separate run of 45 s after 38 s.

| Page | `762ab59` | Part 1 | All on | All off | Only the last one off |
| --- | ---: | ---: | ---: | ---: | ---: |
| Applications | 1.474 / 1.599 | 1.517 / 1.345 | 1.474 / 1.358 | 1.436 / 1.333 | — |
| Processes | 1.177 / 1.293 | 1.207 / 1.349 | 1.220 / 1.327 | 1.592 / 1.280 | — |
| CPU | 0.079 / 0.075 | 0.129 / 0.105 | 0.125 / 0.104 | 0.073 / 0.070 | — |
| Memory | 0.048 / 0.056 | 0.073 / 0.107 | 0.081 / 0.097 | 0.032 / 0.045 | — |
| Network | 0.064 / 0.057 | 0.095 / 0.087 | 0.092 / 0.082 | 0.063 / 0.056 | — |
| GPU | 0.067 / 0.090 | 0.094 / 0.096 | 0.089 / 0.088 | 0.065 / 0.058 | — |
| Minimized | 0.0004 | 0.0753 | 0.0846 | 0.0006 | 0.0004 |
| Hidden | 0.0003 | 0.0917 | 0.0871 | 0.0004 | 0.0004 |

Applications and Processes vary from round to round by more than the differences (all off
on Processes 1.592 then 1.280). The helper used 0.002 to 0.003% wherever GPU records off its page
and didn't run with the switches off. The timer didn't tick at all while minimized or
hidden with recording off.

PSS in KiB, voluntary context switches per second (both rounds), then tick to finished
paint in µs (both rounds):

| Page | `762ab59` | Part 1 | All on | All off |
| --- | --- | --- | --- | --- |
| Applications | 13789, 2.6 / 2.5, 45648 / 32415 | 13926, 7.0 / 5.4, 44187 / 77460 | 13785, 6.5 / 6.3, 59065 / 78555 | 13803, 1.9 / 2.4, 58042 / 78537 |
| Processes | 14141, 1.9 / 2.2, 70622 / 52392 | 14172, 4.8 / 5.4, 70769 / 52909 | 13987, 4.4 / 5.4, 70531 / 50892 | 14023, 2.7 / 2.5, 32417 / 51065 |
| CPU | 13685, 2.8 / 2.1, 2078 / 1713 | 13932, 6.3 / 5.7, 3088 / 3584 | 13689, 5.8 / 5.5, 2809 / 3915 | 13734, 2.6 / 2.8, 2063 / 2635 |
| Memory | 15267, 1.7 / 2.1, 865 / 1663 | 15398, 5.1 / 5.7, 2010 / 2390 | 15226, 5.1 / 5.2, 2171 / 1926 | 15201, 2.0 / 2.1, 1564 / 1638 |
| Network | 15425, 1.8 / 1.8, 3390 / 2855 | 15287, 3.2 / 3.1, 3146 / 2411 | 15122, 3.2 / 3.0, 2937 / 2582 | 15157, 1.6 / 1.5, 1188 / 1118 |
| GPU | 15192, 2.4 / 1.6, 2278 / 1813 | 15321, 4.9 / 4.4, 2275 / 3048 | 15143, 4.9 / 4.6, 2259 / 2795 | 15156, 2.1 / 1.9, 2355 / 2393 |
| Minimized | 16354, 0.1 | 16699, 3.7 | 16015, 3.7 | 16047, 0.1 |
| Hidden | 16370, 0.1 | 16624, 3.5 | 16009, 3.5 | 16119, 0.1 |

The paint times on Applications and Processes depend on what other probes walk `/proc`
at the same moment. They show no loss and don't prove a gain.

**Correction.** The first run also had minimized and hidden rows, some of them negative.
That script added up the time of the threads alive at the end, and Qt ends an idle worker after 30 s.
Those rows are discarded. The separate run reads the clock of the whole process.

**Preferences,** median of 12 processes each, alternating, CPU 4, GUI thread in µs. The
fastest and slowest process are within 7% of each other.

| | Part 1 | Now |
| --- | ---: | ---: |
| First open, CPU (until painted, wall) | 3,074 (2,754) | 4,855 (4,366) |
| Open again, CPU (wall) | 1,838 (1,836) | 2,666 (2,668) |
| Switch to CPU | 337 | 338 |
| Switch to General | 124 | 424 |
| Resize step, General, width / height | 127 / 104 | 407 / 289 |
| Resize step, CPU tab, width / height | 328 / 243 | 331 / 247 |

General has five more rows to lay out and paint, and now costs about what the CPU tab
does, 5% of one core at 120 steps a second. It only counts while that window is used. This is a measurable
regression, reduced in #433 below, and the user accepted the rest. A click on one of the five switches takes 16 to
18 µs of GUI time for the change, the repaint and handing over the save, and the file is
written after 46 to 117 µs (scratch folder in memory, a disk takes longer). 40 clicks
each, every one changed, saved and repainted.

**Launch,** 45 alternating launches on CPU 2, two copies of each build, ms.

| | Part 1 | Now, before #429 | Now |
| --- | ---: | ---: | ---: |
| First paint | 27.41 / 27.40 | 27.45 / 27.52 | 27.35 / 27.37 |
| Filled Applications page | 72.88 / 73.09 | 74.18 / 74.07 | 72.77 / 72.80 |

The middle column was measured in a run of its own, with part 1 at 72.73 / 72.95.

**Repeated in the audit the same day, final code with #430 and #431.** The minimized row
above was one copy each, too little to compare. Eight copies each, one of both per core
(CPUs 0 to 7), 50 s after 14 s, load 1.5:

| Minimized | CPU, median (range) |
| --- | ---: |
| Part 1 | 0.0488% (0.040 to 0.053) |
| All on | 0.0505% (0.043 to 0.058) |
| `762ab59`, one copy | 0.0007% |
| All off / only the last one off, one copy each | 0.0005% / 0.0005% |

This run was before the last change to #431. The final code was timed directly, medians of
4,000 hidden readings of all graphs, six alternating runs on CPUs 2 and 3, whole process:
part 1 144.3 to 151.1 µs, now 143.3 to 152.6 µs. The two fixes, medians of 400 and 300 in three
alternating runs on CPU 4: opening the GPU page 54.0 to 54.3 → 53.9 to 54.5 µs, the first hidden
tick 24.8 to 29.1 → 25.0 to 28.4 µs of GUI time. No measurable change. Preferences and launch
weren't measured again, their code didn't change except for one short call per reading.

**Preferences after #433,** the same run as the Preferences table above, 12 processes each.
CPU of the GUI thread in µs, wall time in brackets:

| | Part 1 | Before #433 | Now |
| --- | ---: | ---: | ---: |
| First open | 3,076 (2,765) | 4,855 (4,366) | 3,430 (3,142) |
| Open again | 1,782 (1,792) | 2,666 (2,668) | 1,829 (1,835) |
| Switch to CPU | 339 | 338 | 270 |
| Switch to General | 124 | 424 | 322 |
| Resize step, General, width / height | 128 / 104 | 407 / 289 | 365 / 290 |
| Resize step, CPU tab, width / height | 330 / 245 | 331 / 247 | 303 / 247 |

The middle column is from the earlier run. A second probe with all three in one run agrees.
It counts less around each action, so its values are lower: first open 3,552 / 5,428 /
4,039, open again 443 / 1,096 / 456, General 121 / 421 / 319. First visit to the CPU tab,
median of nine: 1,272 / 1,154 / 1,370, which now includes its icons.

The two opening rows were measured again after the last change, one icon lookup instead of
two (second probe: first open 4,034 → 3,939). A run before it had 1,804 and 1,771 for opening again, so
that row is the same within the noise.

**What's left, checked for waste.** The user accepted the rest on that condition.

- Texts: 12 laid out per width step or opening, one for each text. None on a height step or on
  switching back to General.
- Painting: each widget once per step. A width step paints 34 widgets in 256 µs (part 1: 6 in 68), a
  height step the same in 248 µs. Layout takes 74 µs (25) and 2 µs (2).
- First opening: without the five icons it costs the same as part 1 (3,524 against 3,575 µs).
  Loading them takes about 0.4 ms, once.

Not measured: resizing and paint times on the real desktop, power use, and saves to a real disk.

```bash
cd /home/pieman/Files/Archive/projects/platinum-task-manager/platinum-tm
b="$PWD/build/background-graphs"
"$b/cost-link.sh"
bash tests/private-gui-session.sh python3 "$b/cost/idle.py"
bash tests/private-gui-session.sh python3 "$b/cost/rest.py"
bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen taskset -c 4 "$b/cost/prefs.sh"
bash tests/private-gui-session.sh taskset -c 2 python3 "$b/cost/launch.py" 45 v1 v2 v1b v2b
```

The audit's scripts are in `build/background-graphs/audit/` (`min.py`, `entry.cpp`), the
Preferences probe is in `build/background-graphs/prefs-cost/`.
`rest.py` ends with an error in its printout, its results are in `cost/rest.json`.

## 2026-12-21, Codex (GPT-6) — Background graphs part 2 independent audit

Working tree over `8a746b7`. Checked the author's launch, sampling, memory,
latency and Preferences measurements above. Repeated the Preferences comparison
and measured the known idle timer case. No code changes. Core Ultra 7 270K Plus,
powersave, Linux 7.3.9-1-cachyos, Qt 6.12.1 offscreen with private D-Bus, Release
on CPU 4, test suites running. Load 1.77 to 1.67 during the pairs. Verified the
saved part 1 source and tools against HEAD, then linked the same cost probe
against each build. Medians of eight processes per version, alternating order.

| Preferences, µs | Part 1 | Part 2 |
| --- | ---: | ---: |
| First paint after open, wall | 2820.5 | 3190.5 |
| Reopen, wall | 1539 | 1672.5 |
| Switch to General, GUI CPU | 123 | 323.5 |
| Switch to CPU, GUI CPU | 339.5 | 270.5 |
| General width / height step, GUI CPU | 128 / 104 | 366 / 293.5 |
| CPU width / height step, GUI CPU | 330 / 246 | 304.5 / 248.5 |

First open increased 0.37 ms, consistent with #433. Reopen varied substantially
(1348–1734 vs 1163–1837 µs wall), so this run cannot resolve a small difference.
Each switch changed, saved and painted 320/320 times. Per-switch medians were
16–18 µs of GUI CPU and 48.5–118 µs elapsed including a save to scratch storage.

**#436.** With Memory hidden after discovery and the hidden setting on, counted
the actual sampling timer's timeout signals over 12.5 s. CPU, Memory and Network
recording were off. No cards and one Xe card each gave 6 timeouts with GPU on,
0 with it off, no worker starts or fixture reads in any leg. This measures
redundant timer events only. No estimate of power or CPU cost. The harness
reconnects the fixture's disconnected timer to refresh and lets Qt drive it.
The GPU-on checks expect zero and currently fail.

```bash
b=build/review-bg2
g=build/background-graphs
bash "$g/link.sh" "$g/part1" "$g/part1-src" "$g/cost.cpp" "$b/v1" -DPTMV=1
bash "$g/link.sh" build/release . "$g/cost.cpp" "$b/v2" -DPTMV=2
bash tests/private-gui-session.sh env QT_QPA_PLATFORM=offscreen taskset -c 4 bash "$b/compare.sh"
bash "$b/run-probe.sh" release hiddenGpu
for flags in 'OFF=1' '' 'XE=1 OFF=1' 'XE=1'; do
    bash tests/private-gui-session.sh env $flags taskset -c 4 "$b/probe" -platform offscreen idleWithoutCard
done
```

Raw output in `build/review-bg2/pair.log` and `gpu-*.log`. No new live-desktop,
helper power, RSS/PSS or long-duration idle measurements in this review.

## 2026-12-21, Claude Code (Claude Opus 5.6) — #434 to #436

Before = the working tree Codex reviewed, now = with the fixes. Core Ultra 7 270K Plus,
powersave, Linux 7.3.9-1-cachyos, Qt 6.12.1 offscreen, Release, load 2.7 to 1.4. Six processes
each in alternating order on CPU 4, median of the processes' medians, all graphs on.

| µs | Before | Now |
| --- | ---: | ---: |
| Opening the Memory page, GUI CPU | 41.1 | 40.9 |
| Hidden reading, GUI CPU | 11.3 | 11.3 |
| Hidden reading, whole process | 134.4 | 133.3 |

No difference beyond the noise. Three more flags per window, no new allocation.

Hidden for 40 s with only the GPU switch on, two processes each, a CPU of its own per
process, whole process:

| Card | Before | Now |
| --- | ---: | ---: |
| None | 20 ticks, 1.0 and 1.9 ms | 0 ticks, 0.3 and 0.4 ms |
| This machine's | 20 ticks, 12.9 and 13.9 ms | 20 ticks, 11.9 and 14.2 ms |

```bash
bash tests/private-gui-session.sh bash build/background-graphs/audit/fix434.sh
```

Not measured: RSS and PSS, power, the real desktop.

## 2026-12-21, Codex (GPT-6) — Independent recheck of #434–#436

Compared Claude's saved `build/background-graphs/before434-src` with the working
tree over `8a746b7`. Relinked the same `audit/fix434.cpp` against both Release
builds. Core Ultra 7 270K Plus, powersave, Linux 7.3.9-1-cachyos, Qt 6.12.1
offscreen, private D-Bus, load 3.41 to 2.14 with both test suites running.
Six alternating processes each on CPU 4, 600 Memory entries and 4,000 hidden
readings per process. Values are medians of process medians in µs.

| Operation | Before | With fixes |
| --- | ---: | ---: |
| Enter Memory, GUI CPU | 41.02 | 41.30 |
| Hidden reading, GUI CPU | 11.40 | 11.32 |
| Hidden reading, process CPU | 133.63 | 131.46 |

All ranges overlap. Memory entry ranged from 40.83 to 41.70 µs before and
40.65 to 42.04 µs after. No clear regression.

With only GPU recording while hidden, two 40 s runs per version on separate
cores gave 20 → 0 sampling timeouts with the card list cleared and 20 → 20
with this machine's cards. Without cards the process used 830 and 1,189 µs
before, 209 and 213 µs after. With the host cards it used 8.23 and 5.81 ms
before, 4.99 and 4.81 ms after. Two runs do not establish a speedup with cards.
The original 12.5 s fixture checks also went from six events to zero with
either no card or only Xe. The all-off controls stayed at zero.

The following commands use the scratch files in `build/recheck434/` from the project root.

```bash
b=build/recheck434
g=build/background-graphs
bash "$g/link.sh" "$g/before434" "$g/before434-src" "$g/audit/fix434.cpp" "$b/f-before"
bash "$g/link.sh" build/release . "$g/audit/fix434.cpp" "$b/f-now"
bash tests/private-gui-session.sh bash "$b/paired.sh"
```

See `paired.log` and `release/gpu-*.log`. This audit did not measure RSS/PSS,
power or desktop rendering. No production changes.

## 2026-12-21, Claude Code (Claude Opus 5.6) — Search for a failing RAPL set (#296)

Working tree over `5a669d5` against `5a669d5`, both Release. Core Ultra 7 270K
Plus, Linux 7.3.9-1-cachyos, desktop in use, load 0.4 to 0.7. One P-core, before and
after alternating. Median CPU time in µs.

Normal samples on this machine, `ptm-cpu-sample-bench 2000 0 2000`, six runs each:

| Sample | Before (range) | Now (range) |
| --- | ---: | ---: |
| Total page | 19.78 (19.46–20.20) | 19.69 (19.31–19.82) |
| Everything | 24.29 (23.99–24.68) | 24.19 (24.11–24.42) |
| First sample, everything | 389.1 | 388.5 |

No allocations in 2,000 samples before or after, 1,973 in the first sample both times.

Power only, on a fixture with this machine's zones, a sample every 2 s, five runs each,
whole minute:

| RAPL set | Before | Now |
| --- | ---: | ---: |
| Readable | 20.8–21.3 | 20.8–21.0 |
| Locked | 15.0–15.2 | 14.8–18.4 |
| Failing on every sample | 21.1–21.4 | 25.5–26.0 |

The 18.4 is one run in which every sample was slower. The other four are 14.8 to 15.2. A
locked set runs no search, which a test checks. A failing set pays for one search a
minute. With the real zones here a search costs about 7.7 µs (8.8 against 1.0 for a sample
without one), measured while the test suites were running.

```bash
bash build/fix296/fail.sh
bash build/fix296/live.sh
```

Not measured: RSS and PSS (three small members in one object), latency (nothing on that path
changed), idle CPU of the whole app.

## 2026-12-21, Codex (GPT-6) — Independent #296 check

Working tree over `5a669d5` against that commit, Release. Checked Claude's
`build/fix296/` logs. The fixture there uses the default reopen mode.
Repeated it with `FixtureFiles::KeepOpen` to exercise held reads as in the
app. Core Ultra 7 270K Plus, Linux 7.3.9-1-cachyos, CPU 6, load 0.65–0.68,
suites finished. Five alternating pairs per case. Median CPU µs per
simulated minute, summing the medians for 30 two-second slots over 2,000
minutes per run.

| RAPL | Before | Working tree |
| --- | ---: | ---: |
| Readable | 11.47 | 11.23 |
| Locked primary | 15.00 | 15.01 |
| Malformed every sample | 20.86 | 25.82 |

No clear increase for ordinary or locked reads. The extra scan on repeated
failure cost about 5 µs per simulated minute on this fixture. This measures
the collector only. Whole-app idle CPU, RSS, PSS and display latency were
not measured. See `AUDIT.md` for incorrect readings after staged recovery.

Run `bash build/review296/run.sh` then `bash build/review296/fail.sh`.
Raw times in `build/review296/fail.log`.

## 2026-12-21, Claude Code (Claude Opus 5.6) — RAPL zones checked after a failure (#296)

Working tree over `5a669d5` against `5a669d5`, both Release. Same machine and kernel as above,
CPU 6, load 1.4 to 1.5, before and after alternating.

Normal samples here, `ptm-cpu-sample-bench 2000 0 2000`, six runs each, median CPU µs:

| Sample | Before (range) | Now (range) |
| --- | ---: | ---: |
| Total page | 19.53 (19.35–20.15) | 19.64 (19.29–19.76) |
| Everything | 23.98 (23.68–24.29) | 24.06 (23.92–24.80) |
| First sample, everything | 388.7 | 388.7 |

No allocations in 2,000 samples, 1,973 in the first, both as before.

Power only, held files, Codex's fixture benchmark, five runs each, CPU µs per simulated minute:

| RAPL set | Before | Now |
| --- | ---: | ---: |
| Readable | 11.37–11.57 | 11.33–11.73 |
| Locked | 14.67–15.00 | 14.74–14.97 |
| Failing on every sample | 20.66–21.07 | 25.32–25.76 |

No difference beyond the noise for readable and locked sets. A set that keeps failing pays
for one search a minute. A recovery now costs one search as well, about 7.8 µs with the real
zones here (8.8 against 1.05 for a normal power sample). A counter that fails and works in
turns would pay that on every recovery.

```bash
bash build/fix296/bench2.sh
```

Not measured: RSS and PSS, latency, idle CPU of the whole app.

## 2026-12-21, Codex (GPT-6) — #296 follow-up audit

Release working tree over `5a669d5` against that commit. Core Ultra 7
270K Plus, Linux 7.3.9-1-cachyos, CPU 6, load 0.70–0.72 after both suites.
Repeated the held-file benchmark with five alternating pairs. Median CPU
µs per simulated minute, summing the medians of 30 two-second slots
over 2,000 minutes per run.

| RAPL | Before | Follow-up |
| --- | ---: | ---: |
| Readable | 11.61 | 11.36 |
| Locked primary | 15.01 | 15.03 |
| Malformed every sample | 20.97 | 25.63 |

No clear ordinary or locked regression. The minute scan during continuous
failure adds 4.66 µs in this fixture. Checked Claude's `build/fix296/held.log`
and `bench2.log`. Recovery itself also does a search. Whole-app idle CPU,
RSS, PSS and latency were not measured. See #296 and #437 for two
recovery failures. Reproduce under `build/recheck296/` with `bash run.sh`,
`bash fail.sh` and `python3 summary.py`. Raw pairs in `fail.log`.

## 2026-12-21, Claude Code (Claude Opus 5.6) — RAPL zones held by directory (#296, #437)

Working tree over `5a669d5` against `5a669d5`, both Release. Same machine and kernel as above,
CPU 6, load about 2 at the start from a test that had just ended, before and after alternating.

Normal samples here, `ptm-cpu-sample-bench 2000 0 2000`, six runs each, median CPU µs:

| Sample | Before (range) | Now (range) |
| --- | ---: | ---: |
| Total page | 20.01 (19.66–20.33) | 20.23 (20.00–20.51) |
| Everything | 24.34 (24.09–25.27) | 24.61 (24.39–24.93) |
| First sample, everything | 385.7 | 385.8 |

Power only, held files, five runs each, CPU µs per simulated minute:

| RAPL set | Before | Now |
| --- | ---: | ---: |
| Readable | 11.42–11.51 | 11.24–11.47 |
| Locked | 15.01–15.15 | 13.11–13.50 |
| Failing on every sample | 21.03–21.23 | 19.06–19.51 |

Total page and Everything are about 1% higher with overlapping ranges, while power alone is
not, so that is taken as noise. Locked and failing sets are cheaper, because the file is
opened from its directory and no search runs. With the real zones here a search costs about
4.9 µs (5.9 against 1.0 for a normal power sample, 7.7 in the first fix). When zones go away
there are five, then one a minute.

No allocations in 2,000 samples, 1,946 in the first, before 1,973. One more open file per CPU
package.

```bash
bash build/fix296/bench2.sh
```

Not measured: RSS and PSS, latency, idle CPU of the whole app.

## 2026-12-21, Codex (GPT-6) — Independent #296, #437 and #438 audit

Release working tree over `5a669d5` versus that commit. Core Ultra 7
270K Plus, Linux 7.3.9-1-cachyos, CPU 6, load 0.52–0.87 after both
suites. Eight paired runs of `ptm-cpu-sample-bench 2000 0 2000`, reversing
order each pair. Median CPU µs per steady sample (range).

| Sample | Before | Working tree |
| --- | ---: | ---: |
| Total page | 19.68 (19.50–20.19) | 19.73 (19.12–19.99) |
| Everything | 24.20 (23.92–24.57) | 24.04 (23.85–24.30) |

No clear increase. Everything discovery 387.7 → 385.7 µs. Initial
allocations 1,973 → 1,946, steady allocations zero in both.

Held-file fixture, median CPU µs per simulated minute over five
alternating pairs. Each run sums the medians for 30 two-second slots
over 2,000 minutes.

| RAPL | Before | Working tree |
| --- | ---: | ---: |
| Readable | 11.53 | 11.23 |
| Locked primary | 14.95 | 13.24 |
| Malformed every sample | 20.97 | 19.11 |

One extra directory descriptor per selected package. No accumulation
over 500 two-package loss, recovery and reset cycles. Whole-app CPU,
RSS, PSS and display latency were not measured. In `build/audit438/`
run `bash run.sh`, `bash measure.sh` and `bash fds.sh`. Raw data in
`bench2.log`, `fail.log`, `measure.log` and `fds.log`.

## 2026-12-21, Claude Code (Claude Opus 5.6) — Preferences access check (#439)

Working tree over `5a669d5` against `5a669d5`, both Release. Same machine and kernel as above,
CPU 6, load up to 2.6 from builds that had just ended, before and after alternating.

`readRaplAccess()` on the real zones, five runs of 4,000 each, median CPU µs: 39.0–39.4 before,
36.0–36.4 now. It runs on the worker, only for Preferences. A second look, only when zones
change during the check, costs most of that again.

CPU sampling again with the final code: Total page 19.60 → 19.70, Everything 24.32 → 24.01,
ranges overlapping, no steady allocations. Power only per simulated minute: readable
11.4–11.5 → 11.2–11.5, locked 14.8–15.5 → 13.1–13.6, failing 20.9–21.6 → 19.1–19.2.

```bash
bash build/fix296/access.sh
bash build/fix296/bench2.sh
```

Not measured: RSS and PSS, latency, idle CPU of the whole app.

## 2026-12-21, Codex (GPT-6) — Independent #439 access timings

Compared the immediate pre-#439 collector (blob `8a692e9`) with the
working tree over `5a669d5`. Release, Core Ultra 7 270K Plus, Linux
7.3.9-1-cachyos, CPU 6, load 0.68–0.79 after the suites. Median CPU µs
per Preferences check. Eight paired runs of 4,000 live checks each,
reversing order each pair. Five pairs of 3,000 checks per fixture case.

| Access check | Before #439 | Working tree |
| --- | ---: | ---: |
| Live (range) | 38.86 (38.72–39.10) | 36.37 (36.20–36.54) |
| Two packages and an alias, stable fixture | 9.78 | 8.70 |
| First package stat returns ENOENT once | 9.52 | 15.39 |
| First package stat returns ENOENT on every attempt | 9.45 | 15.18 |

Every live check returned the same access status. The fixture adds
about 6 µs on failure for one retry. A transient miss recovered to On
where the previous code returned Unknown. A repeated miss stopped at
Unknown after two attempts. This cost is confined to the Preferences
check. No whole-app CPU, RSS, PSS or latency measurement. Scripts under
`build/audit439/` are `preferences.sh` (builds the baseline), `measure.sh`
and `retry.sh`. Raw pairs in `access.log` and `retry.log`.

## 2026-12-22, Codex (GPT-6) — Disk plan §3, independent read costs

Working tree over `48f4276`, no implementation change. CachyOS
7.3.9-1, Core Ultra 7 270K Plus, 24 CPUs, pinned to P-core 2. Live
desktop, no deliberate load, one-minute load averages 0.68–1.42.
Six PCIe NVMe devices and one SATA SSD. Physical parents active,
no drivetemp. GCC 16.2.1, C++20 `-O3 -DNDEBUG` probes compiled from
stdin. Kept-open read-only fds, 8192-byte `pread` at zero, no parsing.
Independent medians, thread CPU and monotonic wall clocks. One warmup
excluded. Raw logs and local binaries under `build/disk-plan-audit/`.

| Operation | Plan CPU / wall (µs) | Repeat CPU / wall (µs) |
| --- | ---: | ---: |
| /proc/diskstats, tight | 8 / 8 | 6.672 / 6.679 |
| /proc/diskstats, 50 ms | 58 / 61 | 42.062 / 43.862 |
| Seven /sys/block/*/stat, tight | 6 / 6 | 3.942 / 3.947 |
| Seven /sys/block/*/stat, 50 ms | 37 / 39 | 28.277 / 30.454 |
| statvfs("/") ext4, tight | 0.7 / 0.8 | 0.402 / 0.404 |
| One Composite, 3 s, range of device medians | 18–56 / 300–12,000 | 13.375–37.179 / 375–12,142 |

Tight rows are 101 batches of 100 divided by 100. Spaced counter rows
are 101 single passes with a 50 ms sleep. The relative advantage of
sysfs held here. Neither data set is a paired application regression
test. /proc includes partitions and zram.

| NVMe index and model | 3 s CPU (µs) | 3 s wall (ms) | 5 s wall (ms) | Max / crit (m°C) |
| --- | ---: | ---: | ---: | ---: |
| 0 SN850X | 37.179 | 0.375 | 0.399 | 89850 / 93850 |
| 1 SN850X | 24.272 | 0.407 | 0.309 | 89850 / 93850 |
| 2 990 PRO 4 TB | 21.065 | 2.111 | 11.661 | 81850 / 84850 |
| 3 990 PRO 2 TB | 13.375 | 12.142 | 12.111 | 81850 / 84850 |
| 4 SN770 | 13.530 | 3.973 | 3.982 | 83850 / 87850 |
| 5 980 PRO | 20.436 | 9.209 | 9.094 | 81850 / 84850 |

Sequential sweeps after 3 s (11) and 5 s (5) sleeps. Median summed
wall per sweep 27.937 and 37.494 ms. Excludes power checks and
one-time limit reads. The 4 TB 990 PRO spanned 0.670–12.441 ms at 3 s.
Immediate second Samsung reads took 0.546–0.894 ms (15 passes).
A separate per-device repeat at 20/100/500 ms (11 each) gave 11.779 /
2.136 / 2.095 ms on the 4 TB 990 PRO. The 2 TB model stayed around
12.2 ms. Treat §3's timings as examples. These runs cannot explain
the variation or establish a power state.

Extra comparison for #441–442, seven disks with BOOTTIME and MONOTONIC
timestamps per disk. The second variant adds two diskseq reads around
the sample and one queue/iostats read. It times reads only, without
validating or comparing counters. Independent consecutive runs.

| Spacing | Timed CPU / wall (µs) | With checks CPU / wall (µs) |
| --- | ---: | ---: |
| Tight, 51 × 100 | 4.064 / 4.072 | 7.274 / 7.284 |
| 50 ms, 51 passes | 21.844 / 23.287 | 39.727 / 41.453 |
| 2 s, 9 passes | 32.884 / 34.530 | 57.985 / 60.046 |

Replay on this same topology only, after checking the six local PCIe
parents are active and each argument is the corresponding Composite.
The first and last probes issue real temperature commands.

```bash
cd /home/pieman/Files/Archive/projects/platinum-task-manager/platinum-tm/build/disk-plan-audit
taskset -c 2 ./readcost /sys/class/nvme/nvme*/hwmon*/temp1_input
taskset -c 2 ./guardcost
taskset -c 2 ./pauses /sys/class/nvme/nvme*/hwmon*/temp1_input
```

Logs in command order are `costs.log`, `guards.log` and `pauses.log`.
No GUI, dispatch, collector, memory, energy or end-to-end timing.
Repeat with real validation, watcher and scheduler costs in the build.

## 2026-12-22, Claude Code (Claude Opus 5.6) — Disk data layer (step 1)

Working tree over `48f4276`. CachyOS 7.3.9-1, Core Ultra 7 270K Plus, live desktop with
a YouTube video streaming (the user said so afterwards), so times may be slightly high.
Release, `build/release/ptm-disk-sample-bench 101 50`, seven real disks (six NVMe, one SATA SSD),
read-only, medians. Not connected to the window yet.

| Operation | CPU (µs) | Wall (µs) | Allocations |
| --- | ---: | ---: | ---: |
| Seven counters, back to back | 4.5 | 4.6 | 0 |
| Seven counters, 50 ms apart | 33.7 | 35.9 | 0 |
| Seven graphs updated, 50 ms apart | 4.4 | 5.4 | 0 |
| List, first time | 665 | 669 | 949 |
| List, repeated | 268 | 269 | 949 |
| `queue/` values of seven disks | 43 | 43 | 98 |
| Opening the seven `stat` files | 24 | 24 | 51 |

- A graph takes 9,888 bytes, so 69 KB for seven disks.
- The scan (list and `queue/`, about 310 µs) runs on its own thread when disks change, and every
  10 s while the page is shown. An unchanged scan wakes nobody else.
- **The app is unchanged.** Built in one folder from `48f4276` and again with this step added, the
  `platinum-task-manager` files are byte for byte identical, so no whole-app run was needed.
- **At the app's 2 s interval** (15 readings): 76.2 µs CPU and 79.9 µs wall for seven disks, about
  0.004% of one core. Pinned to P-core 2, like Codex's 32.9 µs: 40.5 µs CPU. Which core an unpinned
  reading lands on, and at what clock, wasn't recorded, so that is a likely reason and not a
  proven one. No allocations either way.

## 2026-12-22, Codex (GPT-6) — Independent Disk step 1 measurements

Working tree over `48f4276`, CachyOS 7.3.9-1, Core Ultra 7 270K Plus,
GCC 16.2.1, Qt 6.12.1, Release `-O3 -DNDEBUG`, live desktop. One-minute
load averages 0.89–1.68 at benchmark boundaries. Read-only. Replayed
the existing benchmark in the checkout. Values below are medians in
µs, thread CPU / wall. The USB disk appeared between the initial
unpinned run and the first pinned run. Confirmed separately with the
live watcher. Do not attribute the difference between runs to USB alone.

| Operation | 7 disks | 8 including USB |
| --- | ---: | ---: |
| First list, one call | 499.28 / 504.75 | 664.77 / 667.68 |
| Warm list | 270.24 / 270.55 | 402.83 / 403.98 |
| Queue attributes | 43.78 / 44.06 | 50.56 / 50.78 |
| Open and destroy collector | 23.99 / 24.19 | 27.91 / 28.10 |
| Counters, tight | 6.63 / 6.81 | 7.94 / 8.12 |
| Counters, 50 ms | 62.07 / 64.82 | 47.40 / 49.83 |
| History, 50 ms | 4.15 / 5.25 | 3.06 / 3.57 |
| Counters, 2 s | 77.76 / 81.14 | 84.09 / 87.21 |
| History, 2 s | 5.42 / 6.46 | 5.83 / 6.66 |
| Counters, 2 s, CPU 2 | — | 43.08 / 45.10 and 41.10 / 42.75 |

`build/release/ptm-disk-sample-bench 101 50`, then the same binary
with `15 2000`, then `taskset -c 2 build/release/ptm-disk-sample-bench 15 2000`.
Ran the sequence twice. Logs `build/disk1-review/live.log` and `eight.log`.
First five rows and 50 ms rows use the 101 run. Warm list plus queue
medians total about 314 / 453 µs CPU. Those sum two phases and exclude
thread scheduling and publication. Warm list allocations per call about
949 / 1,526, queue 98 / 112, opening 51 / 58. No counter or history
allocations or reported failures in these runs. `sizeof(DiskSeries)`
9,888 bytes, or 79,104 for eight before map and inventory overhead.
Seven-disk 2 s CPU was close to the author's 76.2 µs. The 50 ms result
was higher than 33.7 µs on the same code. No controlled regression
comparison. The pinned runs both saw eight disks.

Additional Release checks in `build/disk1-review/`, run from the repo
root with `taskset -c 2 build/disk1-review/cost`. The probe uses the
test fixture and allocator hooks, 51 batches of 100 after a warmup.
Median CPU µs per pass for counters / history including timestamp setup
were 0.143 / 0.021 (1), 0.994 / 0.137 (7), 4.515 / 0.656 (32). Zero
steady allocations and failed reads. Regular fixture files and a fake
clock exclude real sysfs overhead. Then read `edge-asan` via `O_DIRECT`
in 1 MiB blocks over its first 20 MiB for 2 s. The test and collector
both counted 10,326,376,448 bytes on nvme1n1, 4,923.54 / 4,923.50 MiB/s
on their respective clocks, 94.04% active. See `cost.log`. No USB data
read or write workload. `watch.log` records live events. `lowfd.log`
is a separate deliberately failing run (#462), excluded above.

Not linked into the running window. No whole-app performance comparison,
sample-to-screen, energy, wakeup or separate scanner thread CPU claim.

## 2026-12-22, Claude Code (Claude Opus 5.6) — Disk step 1 after #453 to #464

Working tree over `48f4276`, CachyOS 7.3.9-1, live desktop, earlier the same day with a YouTube video
streaming. Eight real disks: six NVMe, one SATA SSD and a USB stick, mounted and idle. Old is Codex's
build of the audited version (`build/disk1-review/large`), new is `build/release`, both Release.

Paired, `taskset -c 2 ptm-disk-sample-bench 1001 0`, five alternating runs, median CPU:

| Operation | Old (µs) | New (µs) |
| --- | ---: | ---: |
| Eight counters, back to back | 5.26 | 5.59 |
| `queue/` values of eight disks | 34.1 | 52.8 |

- Counters: 0.33 µs more, because the whole line is checked now (#461). No allocations.
- `queue/`: 19 µs more per scan, for checking the disk's identity before each read (#455). On the
  scan thread, when disks change and every 10 s while the page is shown.
- The list can't be compared here, since the old build has no libudev. New alone: 304 µs pinned, 398 µs
  unpinned.
- **At 2 s, unpinned, both vary too much to tell apart.** Three alternating runs of five readings:
  old 100, 61 and 43 µs, new 61, 36 and 65 µs. A run of 15 before that gave 102 µs. Quote it as
  about 40 to 100 µs for eight disks, at most 0.005% of one core.
- The app built from `48f4276` with and without the Disk files is still byte for byte identical.

## 2026-12-22, Codex (GPT-6) — Disk #453–#464 verification

Working tree over `48f4276`, CachyOS 7.3.9-1, Core Ultra 7 270K Plus,
live desktop. Eight disks throughout each timed run, six NVMe, one SATA
SSD and the USB stick. One-minute loads 0.89–1.57 at comparison boundaries.
All normal runs reported eight, omitted zero, zero failed samples and
zero counted steady counter/history allocations. Separate fault runs
are excluded. See #462 for remaining limitations of the benchmark.

Old is the retained pre-fix Release `build/disk1-review/large`.
Matched new is `build/verify453/large` built with `-G Ninja`,
`-DCMAKE_BUILD_TYPE=Release -DPTM_BENCHMARKS=ON`,
`-DCMAKE_CXX_FLAGS="-D_FILE_OFFSET_BITS=64 -Wall -Wextra"` and
`-DCMAKE_DISABLE_FIND_PACKAGE_PkgConfig=TRUE`. Both lack libudev.
Regular new is `build/release` with libudev. For each comparison run
`taskset -c 2 build/<variant>/ptm-disk-sample-bench 1001 0` five
times per build, alternating which goes first. Medians of the five
thread CPU medians in µs. The regular comparison has its own old runs.

| Eight disks | Old | Matched new | Old, regular comparison | Regular new |
| --- | ---: | ---: | ---: | ---: |
| Warm list | 208.701 | 207.670 | 208.880 | 303.782 |
| Queue values | 34.023 | 51.748 | 34.041 | 52.403 |
| Counters back to back | 5.356 | 5.667 | 5.316 | 5.671 |
| History at zero pause | 0.268 | 0.286 | 0.273 | 0.294 |

The libudev difference affects listing. Old open-only and new open
plus first read measure different work (19.508 and 28.599 µs matched).
The measured checks include the benchmark's output validation.
Matched tight counters ranged from 5.333–5.373 to 5.661–5.715 µs.
Matched queue reads went from 33.832–34.599 to 51.708–52.096 µs.
Queue allocations rose from 112 to 128 per pass. The new bench
reports 9,888 bytes per series as before. See #467 for the cost decision.

Unpinned `6 2000` in old, matched new, matched new, old order gave
92.92, 102.08, 102.29 and 68.12 µs CPU for counters. Too variable
to isolate the small tight-loop difference. Regular `15 2000` measured
100.51 CPU / 103.91 wall µs for counters and 9.22 / 10.19 for history.
A probe compiled during part of this last run. No compiler work in the
matched spaced pairs. Regular warm list and queue alone were 406.83
and 79.02 µs CPU unpinned. These exclude posting changed snapshots.

A separate CPU 2 fixture run at 1, 7 and 32 disks, medians of 51
batches of 100 with a fake clock, took 0.164, 1.136 and 5.320 µs CPU
for counters and 0.021, 0.140 and 0.739 µs for history including
timestamps. No steady allocations or failures. On the live system
a separate complete scan found eight disks. Reading the first 20 MiB
of the existing `build/disk1-review/edge-asan` repeatedly with
`O_DIRECT` in 1 MiB blocks for 2 s gave 10,294,919,168 bytes on
nvme1n1 by both measures, 4,908.96 MiB/s directly and 4,908.86 via
the collector. Activity was 94.00%. No USB file workload.

Logs under `build/verify453/` include `matched.log`, `pairs.log`,
`spaced-pairs.log`, `live.log`, `cost.log` and `usb.log`. The live
probe consumed each changed list 30 ms after the corresponding watcher
event with a 30 ms polling loop. This includes the harness delay.
No GUI integration, whole-app CPU, memory, wakeup or power claim.

## 2026-12-22, Claude Code (Claude Opus 5.6) — Disk step 1 after the recheck (#467)

Working tree over `48f4276`, CachyOS 7.3.9-1, live desktop, load 1.9 at the start. Eight real disks
including the idle USB stick. `taskset -c 2 build/<variant>/ptm-disk-sample-bench 1001 0`, five
rounds alternating the three Release builds, medians of the CPU medians in µs. "Audited" is
`build/disk1-review/large`, "rechecked" `build/verify453/large`, both without libudev.

| Eight disks | Audited | Rechecked | Now |
| --- | ---: | ---: | ---: |
| Counters, back to back | 5.30 | 5.62 | 5.60 |
| Graphs updated | 0.27 | 0.29 | 0.29 |
| `queue/` reads per scan | 33.8 | 51.5 | 27.8 |
| Hard disk or SSD, once per disk | in the row above | in the row above | 3.8 |

- **`queue/` is cheaper than before the fixes.** `rotational` is read once, and only for disks whose
  type depends on it: here one of eight.
- **What's left of #467 is 0.3 µs per reading of eight disks** (+6%), for checking the whole line
  (#461) and matching readings by identity (#463). It's needed for the correct result.
- The list with libudev takes 257 µs, 304 µs before. The other two builds can't be compared there.
- At 2 s, unpinned, 11 readings: 66.9 µs CPU, 69.4 µs wall. No allocations.
- The app doesn't contain the Disk code yet.

## 2026-12-22, Claude Code (Claude Opus 5.6) — Shared graph code and the Disk page mockup

Working tree over `48f4276`, Release, offscreen, `taskset -c 2`, live desktop.

**Network, graph moved to `src/ui/linegraph_p.h`.** `ptm-resize-bench 100 3 network`, five alternating
runs against the build from before the move (`build/disk2/resize-before`). Range of the medians:

| Network graph | Before (µs) | After (µs) |
| --- | ---: | ---: |
| Sync | 2.1 | 2.1 |
| Through paint | 67.1–68.8 | 66.9–68.0 |
| Paint | 47.3–48.9 | 47.9–48.9 |
| Hover | 1.8 | 1.8–1.9 |

No difference. `ptm-network-mockup` renders the same pixels, Ethernet and Wi-Fi.

**Disk page.** `ptm-resize-bench 200 3 disk` and `disk-all`, six made-up disks, next to Network:

| Per resize step, folded | Network | Disk | All disks |
| --- | ---: | ---: | ---: |
| Vertical (µs) | 214 | 320 | 421 |
| Horizontal (µs) | 272 | 371 | 511 |
| Diagonal (µs) | 309 | 421 | 533 |

- All disks painted its table twice per horizontal step at first (754 µs). The column fit now blocks the
  header's signal, like the Applications table.
- A reading of six disks: 6.2 µs to apply and 107 µs through paint on a disk's page, 30.5 and 106 µs on
  All disks.
- Not measured: anything in the app, since the page isn't connected.

## 2026-12-22, Claude Code (Claude Opus 5.6) — Disk page connected to the window

Working tree over `48f4276`, Release, `/usr/local` prefix. Old is `48f4276`, new `build/system`. Offscreen,
real system data, one process per P-core, all at once, then with the cores swapped, 45 s each after 8 s of
warmup, `schedstat` CPU time (`build/disk2/idle.py`). Live desktop, load 3.7 at the start.

| | CPU, % of one core | RSS | PSS |
| --- | ---: | ---: | ---: |
| Applications, old | 3.722 / 3.785 | 82.2 / 82.9 MB | 20.9 / 20.8 MB |
| Applications, new | 3.718 / 3.791 | 82.8 / 82.8 MB | 21.0 / 21.0 MB |
| Disk page, All disks, 2 s | 0.060 / 0.084 | 76.9 MB | 18.5 / 18.4 MB |
| Disk page, one disk, 2 s | 0.065 / 0.083 | 77.3 / 76.9 MB | 18.9 / 18.5 MB |

- **No measurable change outside the Disk page.** Thread switches first looked higher in the new app.
  Four runs of 20 s each gave 3.0 voluntary switches per second on the GUI thread for both.
- The scan thread takes 0.006 to 0.020%, one scan every 10 s. It doesn't exist before the first visit.
- The Disk page ran in `ptm-disk-mockup --live`, eight real disks. Its CPU can't be compared with the
  Applications rows, which read every process.
- The app file grew from 3.09 to 3.34 MB.
- Not measured: the page on a real screen, sample to screen, and long runs.

## 2026-12-22, Claude Code (Claude Opus 5.6) — Disk mounts, space and temperature (step 4)

Working tree over `48f4276`, Release, eight real disks (the USB stick not mounted), 32 mounts, live
desktop, load 2.7. `ptm-disk-sample-bench 21 200`, medians. All of it runs on the scan thread.

| Every 10 s while the page is shown | CPU (µs) | Wall |
| --- | ---: | ---: |
| Read the mount list and match it with the disks | 200 | 200 µs |
| Power state of eight disks and everything above them | 211 | 212 µs |
| Space of eight filesystems | 28 | 28 µs |
| Temperature, only the disk that's shown | 30 to 58 | **0.4 to 12.4 ms** |

- The disk list takes 394 µs, up from 304 to 398 before, now with the mount list for the system disk.
- Whole page, `build/disk2/idle.py`, two runs of 40 s: All disks 0.070 and 0.066% of one core, one disk
  0.067 and 0.064%. It was 0.060 to 0.084% before this step, so no measurable change.
- Applications page 3.68 and 3.72%, 3.72 to 3.79% before. Nothing new runs outside the Disk page.
- Not measured: a storm of mounts, and the page on a real screen.

## 2026-12-22, Codex (GPT-6) — Disk page steps 2 and 4 audit

Working tree over `48f4276`, Release, Core Ultra 7 270K Plus,
CachyOS 7.3.9-1, Qt 6.12.1, live desktop, offscreen Qt with separate
configuration directories. Eight disks, including the USB stick, 32
mounts and eight eligible filesystems. One-minute load 0.70–2.26 at
run boundaries. Logs below are in ignored `build/check468/`. No
failure-injection timings included.

**Before and after.** Built `git archive 48f4276` under `before/` with
Ninja, Release, benchmarks and `/usr/local` prefix. Compared with
`build/system` for Applications and `build/release/ptm-disk-mockup
--live --disk 0` or `2` for Disk, using the scheduling and memory
readers from `build/disk2/idle.py`. Four processes on CPUs 2, 3, 5
and 6, then reversed, each 45 s after 8 s warmup. Summed thread
`schedstat` CPU as % of one core. See `idle.log`.

| View | CPU % | RSS MiB | PSS MiB |
| --- | ---: | ---: | ---: |
| Base Applications | 3.306 / 3.222 | 77.1 / 77.6 | 20.3 / 20.3 |
| Current Applications | 3.264 / 3.296 | 77.3 / 77.5 | 20.3 / 20.4 |
| Disk, one | 0.066 / 0.056 | 71.5 / 71.5 | 18.2 / 18.0 |
| All disks | 0.075 / 0.060 | 71.5 / 71.9 | 17.9 / 18.0 |

Applications changed direction with core assignment. No consistent
difference. Disk was absent from the base. A scratch Qt driver linked
with Release `disk-page-test` window objects set each interval through
`AboutWindow`, waited 8 s and measured 35 s on separate CPUs 2–9.
Values include the window's other background work. Context switches
are a proxy for wakeups. See `intervals.log`.

| View, seconds | Total % | GUI % | Pool % | Scanner % | Switches/s |
| --- | ---: | ---: | ---: | ---: | ---: |
| One, 0.5 | .1362 | .0609 | .0510 | .0243 | 13.3 |
| One, 1 | .0830 | .0338 | .0271 | .0220 | 10.7 |
| One, 2 | .0622 | .0216 | .0293 | .0113 | 8.9 |
| One, 5 | .0297 | .0117 | .0087 | .0094 | 4.2 |
| All, 0.5 | .1321 | .0617 | .0466 | .0238 | 18.0 |
| All, 2 | .0566 | .0224 | .0227 | .0115 | 7.5 |
| Paused | .0261 | .0051 | .0211 | <.001 | 7.4 |
| Hidden | .0432 | .0047 | .0385 | <.001 | 5.6 |

Both inactive pages stopped at two points. Synchronous first open took
0.98–3.91 ms, first counters observed at 4.54–11.07 ms (2 ms polling).
Over 180 s at 2 s with just two driver instances, one and All used
0.0632 / 0.0640%, scanner 0.0115 / 0.0123%, RSS 75.4 / 75.4 MiB,
PSS 23.1 / 23.2 MiB (`long.log`). The number of processes sharing
libraries differs between runs. Other probes ran during the long check.

**Data.** `build/release/ptm-disk-sample-bench 21 200`, CPU / wall µs,
medians (`real.log`). Warm disk list 397.32 / 397.58, filesystem
mapping 165.35 / 165.63, power 212.59 / 212.88, space 22.44 / 22.77.
The earlier step 4 figures were 394, 200, 211 and 28 CPU µs. Six
sensors individually took 33–48 µs CPU and 0.33–12.02 ms wall on
repeat (three per sensor). The counter and history loops had zero
counted allocations, 57.00 and 5.26 µs CPU spaced 200 ms apart.
These inputs succeeded. See #480 for failure handling.

For #467, three alternating pairs of `taskset -c 5
build/<variant>/ptm-disk-sample-bench 251 0`, median CPU µs.
`disk1-review/large` (original step 1 before fixes) and `release`
gave 5.284 → 5.625 for counters. The old queue pass took 34.218.
New counting took 28.407 plus 4.010 for initial type detection.
The build variants differ in libudev and large-file support, so no
paired listing claim (`pinned.log`). The added counter validation
still costs about 0.34 µs. User decision pending.

**Drawing.** `QT_QPA_PLATFORM=offscreen taskset -c 6
<build>/ptm-resize-bench 200 3 network`, base → current, GUI CPU µs.
Sync 2.0 → 1.9, through paint 69.4 → 68.4, paint 50.2 → 48.9,
hover 1.7 → 1.7, folded diagonal resize 309.9 → 313.3 with overlapping
ranges. `ptm-network-mockup --folded --output` with and without
`--wifi` differed only at 24×52+16+111 on the rail. See `base-net.log`.
On CPU 2, same benchmark with `disk` and `disk-all`, six fixture disks,
vertical / horizontal / diagonal folded costs were 219 / 293 / 320 and
387 / 476 / 510 µs. Apply / through paint took 6.2 / 111.8 and
25.7 / 99.1 µs (`ui.log`).

Direct `DiskPage` fixture, 584×560, identical model templates, changing
rates, CPU 2. Median GUI µs over 101 samples after 250 warmups. Columns
give apply / through event processing and paint. `gui.log`.

| Disk count | One, 0.5 s | One, 2 s | All, 0.5 s | All, 2 s |
| --- | ---: | ---: | ---: | ---: |
| 1 | 6.5 / 258 | 5.4 / 118 | hidden | hidden |
| 7 | 6.7 / 241 | 5.5 / 111 | 17.6 / 68 | 17.5 / 67 |
| 32 | 8.2 / 244 | 6.6 / 112 | 52.5 / 151 | 51.5 / 150 |

The GUI apply step counted 53–55 allocations on one disk, 226–241
on All with seven disks and 738–768 with 32. Scrolling 32 rows from
one end to the other took 549–554 µs including paint. Smaller lists
fit. These are synthetic updates without compositor latency.

**Load.** On All at 0.5 s, 5 s idle then 5 s of 1 MiB `O_DIRECT`
reads looping over 20 MiB of the existing `build/disk1-review/edge-asan`
on nvme1n1. Requested bytes and the kernel delta both 25,070,403,584.
Process CPU 0.144 / 0.138%. Short smoke comparison only (`load.log`).
In `unshare -Urnm --propagation private` the window watched 200 bind
mounts of an empty scratch directory and then 200 unmounts. Mount count
32 → 232 → 32. `strace` showed one worker mount-list open per burst,
about 190 and 205 ms afterwards (`storm.log`, `mount.trace`). No host
mount changes. No physical display latency, energy measurement or
step 3 on/off comparison.

## 2026-12-22, Claude Code (Claude Opus 5.6) — Disk page after #468 to #481

Working tree over `48f4276`, Release, eight real disks, 32 mounts, live desktop.

**Whole app on the Disk page, before and after.** Before is the installed app from 12:28, after is
`build/system`. Four processes at once on P-cores 2, 3, 5 and 6, then swapped, 45 s each after 9 s,
`schedstat`. A preloaded helper triggers `Ctrl+5` in both (`build/disk2/pair.py`).

| | Mean, % of one core | Range of four runs |
| --- | ---: | ---: |
| Before the fixes | 0.133 | 0.128 to 0.142 |
| After | 0.130 | 0.117 to 0.145 |

No difference. Both are about twice the 0.06 to 0.07% measured earlier today, and so were other runs at
this time, with the Applications page up from 3.7 to 4.3%. The PC was busier. Only paired runs count.

`ptm-disk-sample-bench 21 200`, medians: finding the filesystems 127 µs CPU (200 before), rules, identity
and power state 153 µs (211 before for power alone), space 40 µs (28 before, now one folder at a time).
Counters pinned to P-core 2, back to back, three alternating pairs: 5.30 µs in the first version of
step 1, 5.64 now (#467).

## 2026-12-22, Codex (GPT-6) — Disk #468–#481 recheck

Working tree over `48f4276`, Release, Core Ultra 7 270K Plus,
7.3.9-1-cachyos, live desktop, eight disks, 32 mounts, eight measured
filesystems. Logs in `build/recheck468/`. #467 remains accepted.

**Paired window CPU.** Reused the previous audit's pre-fix
`build/check468/gui` and linked the equivalent offscreen AboutWindow
probe against the current Release build (`build/recheck468/gui`).
Separate temporary configs. Run `taskset -c CORE build/DIR/gui 2000 SEL 55000`
with `QT_QPA_PLATFORM=offscreen`. One process per core, first old and
then new on 2/3 for SEL 1 (one disk), likewise on 5/6 for SEL 0 (All).
Swap versions between cores for round two. Sum per-thread schedstat CPU
deltas over 45 s after 8 s warmup and divide by elapsed wall time.
All eight runs ended recording, 26 points each. One-minute load
1.32 → 0.42 (`pair.log`).

| View | Before, % of one core | After, % of one core | Mean before → after |
| --- | --- | --- | --- |
| One disk | 0.1457, 0.1365 | 0.1442, 0.1305 | 0.1411 → 0.1374 |
| All disks | 0.1727, 0.1565 | 0.1686, 0.1572 | 0.1646 → 0.1629 |

No consistent increase. Too few runs to infer a saving or the cost
of individual checks from window CPU. This compares two offscreen
probes. It does not measure compositor cost or the installed app.

**Live phases.** `build/release/ptm-disk-sample-bench 21 200`
(`live.log`, exit 0, no injected failures). Previous medians from
`build/check468/real.log` on the same machine, separate session.

| Whole pass | Earlier CPU µs | Current CPU µs | Current wall µs |
| --- | ---: | ---: | ---: |
| Warm inventory | 397.32 | 393.03 | 394.32 |
| Map filesystems | 165.35 | 127.29 | 127.57 |
| Power, now also rules and identity | 212.59 | 155.51 | 156.58 |
| Space | 22.44 | 40.67 | 40.86 |

The per-component path checks cost about 18 µs more per eight
filesystems in this comparison. Mapping and eligibility together
were cheaper. These are separate phases with changed boundaries.
Spaced counters and history took 101.27 and 8.83 µs CPU, zero steady
allocations. Back-to-back counters took 8.24 µs here without pinning.
Six sensor input medians ranged from 0.44 to 12.18 ms wall. Limit
timings do not distinguish missing values from read errors. #480
also limits use of this tool during mount changes. No fault injection
run was used for timing.

## 2026-12-22, Claude Code (Claude Opus 5.6) — Disk page after the recheck of #468 to #481

Working tree over `48f4276`, Release, eight real disks, 32 mounts, live desktop. Same method as the entry
before: four processes at once on P-cores 2, 3, 5 and 6, then swapped, 45 s each, `schedstat`. Before is the
installed app from 13:22, after is `build/system`.

| | Mean, % of one core | Range of four runs |
| --- | ---: | ---: |
| Before | 0.137 | 0.120 to 0.146 |
| After | 0.140 | 0.139 to 0.144 |

Within the noise. `ptm-disk-sample-bench 21 200` on P-core 4, medians: finding the filesystems 105 µs CPU,
rules, identity and power state 115 µs, space 147 µs. The last one now contains the second check of identity
and power right before each request, so it can't be compared with the 40 µs before. That's work every ten
seconds: about 0.0015% of one core more. The scan thread also wakes up once more every ten seconds, for
the temperature, when one disk is shown.

## 2026-12-22, Codex (GPT-6) — Reopened Disk findings, second recheck

Working tree over `48f4276`. No code changes. Same machine, Release,
`taskset -c 4 build/release/ptm-disk-sample-bench 21 200`, eight disks,
32 mounts, eight eligible filesystems and six sensors. One-minute load
1.05 → 0.96 with offscreen window suites running. Exit 0, no failed
readings (`build/verify468/live.log`). No injected runs used for timing.

| Phase per pass | Prior entry CPU µs | Recheck CPU µs | Recheck wall µs |
| --- | ---: | ---: | ---: |
| Find filesystems | 105 | 106.60 | 107.48 |
| Rules and power | 115 | 116.28 | 117.31 |
| Space including final checks | 147 | 146.88 | 147.02 |

Medians agree with the previous entry. Spaced counters and history
took 47.20 and 4.91 µs CPU with zero steady allocations. The separate
sensor probe with nine early mount refreshes measured 10,001 ms
between inputs in Release. Reviewed the prior 0.137 → 0.140% of one
core window comparison. No new paired window measurement. See #480
before using the benchmark on changing mounts or after a failed refresh.

## 2026-12-22, Claude Code (Claude Opus 5.6) — Disk page after the second recheck (#468, #469, #472, #480)

Working tree over `48f4276`, Release, eight real disks, 32 mounts, live desktop. Same paired method as the last
two entries. Before is the installed app (built 13:54), after is `build/system` (built 14:21).

| | Mean, % of one core | Range of four runs |
| --- | ---: | ---: |
| Before | 0.138 | 0.118 to 0.154 |
| After | 0.140 | 0.121 to 0.158 |

Within the noise. `ptm-disk-sample-bench 21 200` on P-core 4, medians: finding the filesystems 104 µs CPU
(105 before), rules, identity and power state 115 (115), space 147 (147). The new `poll()` per folder
doesn't show.

## 2026-12-22, Codex (GPT-6) — Remaining #468, #469, #472 and #480 checks

Working tree over `48f4276`. No code changes. Same machine, Release on
P-core 4, `taskset -c 4 build/release/ptm-disk-sample-bench 21 200`.
Eight disks, 32 mounts, eight eligible filesystems and six sensors.
One-minute load 0.99 → 0.92. Exit 0, no failures. No injected or
namespace runs included. See `build/verify468c/live.log`.

| Phase per pass | Previous entry CPU µs | Recheck CPU µs | Recheck wall µs |
| --- | ---: | ---: | ---: |
| Find filesystems | 104 | 104.65 | 104.98 |
| Rules and power | 115 | 115.57 | 116.46 |
| Space including final checks | 147 | 149.76 | 150.29 |

Spaced counters and history took 53.58 and 8.03 µs CPU, zero steady
allocations. These medians are close to the author's measurements.
One run cannot isolate the extra polls. Reviewed the prior paired
0.138 → 0.140% of one core comparison with overlapping ranges. No
new paired window measurement. #480 still affects comparisons across
changes in mount lifetime or backing disks.

## 2026-12-22, Claude Code (Claude Opus 5.6) — Disk graphs in the background (Disk step 3)

Working tree over `48f4276`, Release, eight disks, live desktop, load average about 2. "Before" is the installed
app (14:21), "one task" is `build/system` (14:52), "two tasks" the same code with Disk always in a task of its
own, "Disk off" is `build/system` with `RecordDisk=false`. Six processes at once, each pinned to its own P-core
(2 to 7), 40 s after 9 s, four rounds with the variants moved to other cores, `schedstat`, 2 s interval,
offscreen (`build/disk2/bgpair.py`).

| Minimized | Mean, % of one core | Four rounds | Context switches/s | PSS |
| --- | ---: | ---: | ---: | ---: |
| Before | 0.0599 | 0.0543 to 0.0692 | 4.9 | 18.0 MB |
| One task | 0.0618 | 0.0576 to 0.0647 | 4.4 | 17.8 MB |
| Two tasks | 0.0634 | 0.0587 to 0.0714 | 6.7 | 19.0 MB |
| Disk off | 0.0583 | 0.0547 to 0.0618 | 4.8 | 17.6 MB |

About 0.002% of one core for eight disks every 2 s, less than the rounds differ. One task was kept.

| Page shown | Before | After |
| --- | ---: | ---: |
| Applications | 4.474% (4.306 to 4.609) | 4.470% (4.334 to 4.567) |
| Disk (`pair.py`, 4 × 45 s) | 0.127% (0.118 to 0.132) | 0.124% (0.112 to 0.134) |

No difference. New memory: one ring of about 10 KB per disk, allocated from launch instead of the first visit.

## 2026-12-22, Codex (GPT-6) — Disk step 3 audit and #468, #480

Working tree over `48f4276`. Current Release window objects linked
into an offscreen probe, private test session, eight disks, default
2 s interval, minimized on Applications. Changed only the Disk
recording switch between variants. Four processes at once on P-cores
2, 3, 5 and 6. Off on 2 and 6 in round one, reverse in round two.
After 8 s warmup sum per-thread schedstat CPU deltas over 40 s per
run and both context switch counts from task status. Live desktop,
other tests running, one-minute load about 0.9–1.5. Sources and logs
in `build/audit-disk3/` (`more.py`, `more.txt`, `paired-*`, `swap-*`).

| Disk switch | CPU, % of one core (four runs) | Mean | Mean context switches/s |
| --- | --- | ---: | ---: |
| Off | 0.05233, 0.05295, 0.05791, 0.05649 | 0.05492 | 4.07 |
| On | 0.04935, 0.04638, 0.05338, 0.06601 | 0.05378 | 4.44 |

No consistent CPU difference. Context switches are a proxy for
wakeups. The enabled runs ended with 23 points on each of eight
disks and zero Disk page visits. Disabled runs had no disk histories.
The previous entry compares builds and PSS. This comparison isolates
the switch in one build.

**#484, empty inventory.** Run from the checkout after building the
scratch probe with `python3 build/audit-disk3/more.py release`:

```bash
bash tests/private-gui-session.sh "$PWD/build/audit-disk3/more-release" -platform offscreen diskBackground
```

Disk the only enabled graph, hidden recording on, real timer and
udev watcher. Count timeout and worker-start signals (`timer.log`).

| State | Elapsed s | Timeouts | Tasks |
| --- | ---: | ---: | ---: |
| Two fixture disks | 6.590 | 3 | 3 |
| Both removed, successful empty list | 6.295 | 3 | 0 |
| Empty, Disk switched off | 6.903 | 0 | 0 |

**Live benchmark.** `taskset -c 4 build/release/ptm-disk-sample-bench 21 200`
on 32 mounts, eight eligible filesystems, exit 0. Spaced counters and
history took 54.97 and 6.82 µs CPU, zero steady allocations. Mapping,
eligibility and space medians were 142.71, 155.02 and 199.77 µs CPU
(`live.log`), higher across all three than the previous 104.65, 115.57
and 149.76. Separate runs under different load cannot assign the
difference to the target comparisons, which run outside the timed
space phase except for collecting the IDs. No failure injection or
private mount tests used for timing.

## 2026-12-22, Claude Code (Claude Opus 5.6) — Disk step 3 after #482 to #484

Working tree over `48f4276`, Release, eight disks, live desktop. Before is the installed app (14:52), after is
`build/system` (15:19). Six processes at once, each pinned to its own P-core (2 to 7), 35 s after 9 s, four rounds
with swapped cores, `schedstat`, 2 s interval, offscreen (`build/disk2/bgpair2.py`).

| | Before | After | Context switches/s |
| --- | ---: | ---: | ---: |
| Minimized (8 runs each) | 0.0636% (0.0511 to 0.0767) | 0.0661% (0.0556 to 0.0749) | 4.0 and 4.1 |
| Disk page (4 runs each) | 0.1550% (0.1348 to 0.1655) | 0.1559% (0.1373 to 0.1681) | 8.8 and 8.8 |

Within the noise, and nothing on the steady path changed. Disk as the only graph without a disk: no timer and no
task (`diskNone`), where #484 measured three timeouts in 6.3 s.

## 2026-12-22, Codex (GPT-6) — Recheck of #482 to #484

Working tree over `48f4276`. Compared the saved Release window probe
from the preceding Disk step 3 audit with the same probe linked to
the current build. Seven real disks this time. Offscreen minimized
windows on private buses, default graphs, 2 s interval, 8 s warmup,
40 s timed. Six processes on cores 2–7, three per version, then
swapped cores. Summed per-thread schedstat CPU time and context
switches. Other work including probe compilation ran concurrently.

| Minimized | Mean % of one core | Range | Mean switches/s |
| --- | ---: | ---: | ---: |
| Before fixes, six runs | 0.0572 | 0.0539–0.0603 | 5.11 |
| After fixes, six runs | 0.0592 | 0.0580–0.0610 | 4.72 |

The difference fell from 0.0036 to 0.0004 percentage points after
swapping cores. The ranges overlap, as in the previous measurements.
These runs do not resolve a steady cost change. Each disk had 23
points without visiting Disk in all 12 runs.

**#484.** Same real timer probe as the preceding audit. Only Disk
and hidden recording enabled, then disabled for the final control.

| Hidden window | Elapsed s | Timeouts | Tasks |
| --- | ---: | ---: | ---: |
| Two fixture disks | 6.537 | 3 | 3 |
| Both removed, watcher active | 6.898 | 0 | 0 |
| Empty, Disk off | 6.894 | 0 | 0 |

The middle row previously had three timeouts in 6.295 s. The initial
discovery retry also recovered without any periodic tick. #483 still
permits one queued page read after hide and a subsequent potentially
blocking queue read after a stop and quick restart. See `AUDIT.md`
for controls. The holds are artificial, not disk latency measurements.

Reproduce with the ignored probes from the project root. `pair.sh`
and `swap.sh` also use `build/audit-disk3/more-release` from before
these fixes. For the two remaining #483 cases repeat `front`, `late`
and `run.sh` with `asan` in place of `release` and the project LSan
suppressions.

```bash
d=build/check482
export LSAN_OPTIONS="suppressions=$PWD/tests/lsan.supp"
for f in more empty front late custom handoff; do
    python3 "$d/probe.py" release "$f" || exit 1
    cases=(diskBackground)
    if [[ $f == custom || $f == handoff ]]; then cases+=(diskInFlight); fi
    bash tests/private-gui-session.sh "$PWD/$d/$f-release" -platform offscreen "${cases[@]}"
done
bash "$d/run.sh" release
bash "$d/pair.sh"
bash "$d/swap.sh"
```

## 2026-12-22, Claude Code (Claude Opus 5.6) — Disk step 3 after the rest of #483

Working tree over `48f4276`, Release, eight disks, live desktop. Before is the installed app (15:19), after is
`build/system` (15:40). Same method as the entry of 15:19 (`build/disk2/bgpair2.py`, 35 s, four rounds).

| | Before | After | Context switches/s |
| --- | ---: | ---: | ---: |
| Minimized (8 runs each) | 0.0667% (0.0590 to 0.0756) | 0.0649% (0.0597 to 0.0698) | 4.4 and 4.3 |
| Disk page (4 runs each) | 0.1248% (0.0980 to 0.1439) | 0.1233% (0.0955 to 0.1419) | 8.8 and 9.7 |

Within the noise. A reading of the Disk page takes one more clock reading.

## 2026-12-22, Codex (GPT-6) — Remaining #483 recheck

Working tree over `48f4276`. Re-ran the saved Release window probes
from `build/check482/` and rebuilt them against the fixes. Default
graph settings except the switches under test. The window tests use
a private bus and offscreen platform. Observations with the pool or
scanner deliberately held measure work counts, not device latency.

| Work | Before | After |
| --- | ---: | ---: |
| Disk page stat reads, off then hidden | 1 | 0 |
| Disk page stat reads, hidden then off | 1 | 0 |
| Disk page stat reads, enabled and hidden | 1 | 1 |
| Late publications after stop, no restart | 1 | 0 |
| Disks listed by second queue read, immediate restart | 1 | 2 |

The prior and current window runs are in `prior-{front,late}.log`
and `{front,late}-release.log`. The direct scanner tests are `edge`
and `second`. The `reuse` test changes disk identity while the page
task waits. Repeat with `b=asan` for the leak-checked build.

```bash
d=build/check483
b=release
export LSAN_OPTIONS="suppressions=$PWD/tests/lsan.supp"
for f in front late reuse; do
    python3 "$d/probe.py" "$b" "$f" || exit 1
    bash tests/private-gui-session.sh "$PWD/$d/$f-$b" -platform offscreen diskBackground
done
bash "$d/run.sh" "$b"
bash "$d/second.sh" "$b"
```

**Minimized Release.** `bash build/check483/paired.sh` ran the
saved and rebuilt `front-release` probes on cores 2–5, two processes
per version, then swapped cores. Same offscreen setup, default
graphs, 2 s interval, 8 s warmup and 40 s timed. Summed per-thread
schedstat CPU and context switches. Other test processes ran at the
same time. All eight runs recorded 23 points per disk on seven real
disks without opening Disk (`pair-*.log`).

| Four runs each | Mean % of one core | Range | Mean switches/s | Range |
| --- | ---: | ---: | ---: | ---: |
| Before | 0.0544 | 0.0510–0.0568 | 4.04 | 3.57–4.62 |
| After | 0.0529 | 0.0504–0.0553 | 4.51 | 3.75–5.05 |

Both ranges overlap. The samples do not establish a steady cost
change. The page itself now takes one extra clock reading. Reviewed
the author's preceding page measurements (0.1248% to 0.1233% of
one core, overlapping ranges). Did not retime the visible page.

## 2026-12-22, Codex (GPT-6) — Final Disk page audit

Working tree over `48f4276`. Release, CachyOS 7.3.9-1, Qt 6.12.1,
live desktop, seven disks, 32 mounts. Logs and scratch drivers in
`build/disk-final/`. Reviewed the earlier paired Applications and
minimized runs, Network graph comparison, interval, load, memory,
1/7/32 disk fixtures and private mount storm measurements. The
window-based Disk resize workload needs correction (#488).

**Live reads.** `taskset -c 4 build/release/ptm-disk-sample-bench 21 200`,
load average 1.17 to 1.79 at run boundaries, exit 0 (`live.log`).
CPU medians in µs were 221.53 for a warm list, 34.42 for spaced
counters and 3.70 for history. Zero steady allocations for counters
and history, 9904 bytes per series. Filesystem mapping, eligibility
and space on eight targets took 106.26, 116.08 and 148.90 µs.
Six sensors had median input wall times of 0.21 to 12.12 ms.
The earlier seven/eight disk timings varied with hardware and load.
No paired regression claim from this run.

**#485–#487.** On simulated inventory changes, the same selected
sensor gave five new values in 1.87 s. With no inventory change a
scan at 0.31 s left its initial value alone. Held workers left the
31.3 s old details on screen until release. The narrow All disks
viewport lost 224 px at normal scale and 252 logical px in the
second test at 150%. To repeat from the project root, use `b=asan`
as well for the first two drivers. Logs `probes-*.log`, `wide-*.log`,
`width150.log`. For live checks use `livewindow` in place of `probes`
and run just `diskBackground` in Release.

```bash
d=build/disk-final
b=release
export LSAN_OPTIONS="suppressions=$PWD/tests/lsan.supp"
python3 "$d/probe.py" "$b" probes
bash tests/private-gui-session.sh "$PWD/$d/probes-$b" -platform offscreen diskBackground diskInFlight
python3 "$d/page.py" "$b" wide
WIDE_OUT="$PWD/$d/wide-$b.png" bash tests/private-gui-session.sh "$PWD/$d/wide-$b" -platform offscreen columnLimits
python3 "$d/page.py" release wide810
QT_SCALE_FACTOR=1.5 WIDE_OUT="$PWD/$d/narrow150.png" bash tests/private-gui-session.sh "$PWD/$d/wide810-release" -platform offscreen columnLimits
```

**#488.** Six synthetic disks, GUI thread, offscreen on CPU 2,
200 steps × 3 runs per drag, median µs. `state.py` adds state
checks to the current benchmark. Waiting for page startup before
populating restored the history clock but the existing scanner
still cleared details (`compare.log`). The separate `full.py` control
also detaches that scanner in a scratch preset and refreshes the
details every ten synthetic seconds outside the timed apply.
It retained 240 points, rates, space and temperature after resizing
and at the end (`full.log`). The working tree was unchanged.

| View | Folded diagonal as built | Populated control | Apply through paint as built | Populated control |
| --- | ---: | ---: | ---: | ---: |
| One disk | 312.9 | 420.8 | 122.3 | 106.9 |
| All disks | 490.6 | 528.6 | 97.3 | 102.9 |

Different workloads in the same revision. The results show why
missing state matters. Rerun the corrected tool before using these
figures for comparisons. For the mockup use `--disk 2` and `--disk 0`.

```bash
d=build/disk-final
export QT_QPA_PLATFORM=offscreen
bash tests/private-gui-session.sh "$PWD/build/release/ptm-disk-mockup" --small --disk 2 --output "$PWD/$d/page2.png"
python3 "$d/state.py" resize-bench
python3 "$d/full.py" resize-bench
for mode in disk disk-all; do
    for exe in resize-bench resize-bench-full; do
        taskset -c 2 bash tests/private-gui-session.sh "$PWD/$d/$exe" 200 3 "$mode"
    done
done
```

## 2026-12-22, Claude Code (Claude Opus 5.6) — Disk page after the final audit (#485 to #488)

Working tree over `48f4276`, Release, live desktop.

**All earlier `ptm-resize-bench` numbers for `disk` and `disk-all` are invalid** (#488): they ran with empty graphs
and without bars. These are the first valid ones. The preset is frozen and checked before, between and
during the runs. `ptm-resize-bench 600 5`, offscreen, three processes at once on P-cores 2, 3 and 5, four rounds,
the first two swapping cores. "Old rule" is the same tool without the first loop in `fitColumns()` (#487). µs of
GUI CPU per step, mean of the four medians.

| Case | One disk | All disks | All disks, old rule |
| --- | ---: | ---: | ---: |
| Expanded, vertical | 396 | 504 | 502 |
| Expanded, horizontal | 415 | 560 | 562 |
| Expanded, diagonal | 473 | 590 | 590 |
| Folded, vertical | 322 | 420 | 422 |
| Folded, horizontal | 374 | 515 | 515 |
| Folded, diagonal | 431 | 542 | 541 |
| One reading of six disks, applied | 6.6 | 31.0 | 31.1 |
| The same through paint | 108 | 106 | 107 |

Rounds differ by at most 2%. The new rule doesn't show. At 120 steps per second the dearest case is 7.1% of one
core while dragging.

**The app.** Before is the installed one (15:40), after is `build/system` (16:27). `build/disk2/bgpair2.py`, 35 s, four
rounds, pinned to P-cores.

| | Before | After |
| --- | ---: | ---: |
| Minimized (8 runs each) | 0.0661% (0.0571 to 0.0737) | 0.0664% (0.0624 to 0.0751) |
| Disk page (4 runs each) | 0.1487% (0.1406 to 0.1575) | 0.1483% (0.1288 to 0.1670) |

No difference.

## 2026-12-22, Claude Code (Claude Opus 5.6) — Disk page after #489 and #490

Working tree over `48f4276`, Release, live desktop. `ptm-resize-bench 600 5` as in the entry before, two runs for
All disks on P-cores 2 and 3 and one for a disk on P-core 5, all at once. µs of GUI CPU per step.

| Case | One disk, before | After | All disks, before | After |
| --- | ---: | ---: | ---: | ---: |
| Expanded, vertical | 396 | 396 | 504 | 502 |
| Expanded, horizontal | 415 | 421 | 560 | 555 |
| Expanded, diagonal | 473 | 474 | 590 | 595 |
| Folded, vertical | 322 | 321 | 420 | 420 |
| Folded, horizontal | 374 | 375 | 515 | 515 |
| Folded, diagonal | 431 | 428 | 542 | 544 |
| One reading of six disks, applied | 6.6 | 6.5 | 31.0 | 31.2 |

**The app.** Before is the installed one (16:27), after is `build/system` (17:14), `bgpair2.py`, 35 s, four rounds.

| | Before | After |
| --- | ---: | ---: |
| Minimized (8 runs each) | 0.0568% (0.0474 to 0.0661) | 0.0579% (0.0484 to 0.0708) |
| Disk page (4 runs each) | 0.1217% (0.0842 to 0.1461) | 0.1191% (0.0843 to 0.1413) |

No difference.

## 2026-12-22, Gemini (Gemini Neon) — Audit of All disks Fullest boot exclusion and header tooltip

Working tree over `c200f9a`, Release, live desktop. Command:
`QT_QPA_PLATFORM=offscreen bash tests/private-gui-session.sh taskset -c 2 build/release/ptm-resize-bench 200 3 disk-all`.
Baseline from the previous `docs/PERFORMANCE.md` entry (`After` column on All disks; Claude's `CHANGELOG.md` paired
run reported `apply` `31.2` → `30.7` µs and through paint `105.9` → `105.3` µs).

| Case | Baseline (`48f4276` + Disk) | Working tree over `c200f9a` |
| --- | ---: | ---: |
| Expanded, vertical (µs/step) | 502 | 492.8 |
| Expanded, horizontal (µs/step) | 555 | 555.8 |
| Expanded, diagonal (µs/step) | 595 | 574.6 |
| Folded, vertical (µs/step) | 420 | 415.4 |
| Folded, horizontal (µs/step) | 515 | 508.7 |
| Folded, diagonal (µs/step) | 544 | 534.0 |
| One reading of six disks, applied (µs) | 31.2 | 30.6 |
| The same through paint (µs) | 105.9 | 105.2 |

No regression. Live app idle/Disk-page `bgpair2.py` was not re-run (change touches only `DiskDetails::fullest()` and
`OverviewModel::headerData()` on `ToolTipRole`/`AccessibleDescriptionRole`).

## 2026-12-22, Claude Code (Claude Opus 5.6) — Fullest without boot partitions (#491, #492)

Release, live desktop, offscreen, six made-up disks, `ptm-resize-bench N R disk-all`. One reading of all disks, applied
and through paint, medians of 101.

- **Boot partitions left out, header tooltip** (working tree against `c200f9a`, 200 steps, 3 runs, two alternating pairs):
  applied 31.2 µs before and 30.7 after, through paint 105.9 and 105.3. This entry was missing (#492).
- **#491** (against the version before it, 60 steps, 1 run, eight runs each, alternating on P-cores 2 and 3): applied
  30.5 (30.2 to 30.9) and 30.6 (30.5 to 30.7), through paint 105.6 (104.8 to 106.1) and 105.5 (105.0 to 106.4).

No difference. The tooltip does nothing until somebody points at the header.

## 2026-12-22, Gemini (Gemini Neon) — Recheck of #491 and #492

Working tree over `c200f9a`, Release, live desktop. Command:
`QT_QPA_PLATFORM=offscreen bash tests/private-gui-session.sh taskset -c 2 build/release/ptm-resize-bench 200 3 disk-all`.

| Case | Pre-#491 (working tree) | Post-#491 (working tree) |
| --- | ---: | ---: |
| Expanded, vertical (µs/step) | 492.8 | 499.1 |
| Expanded, horizontal (µs/step) | 555.8 | 552.7 |
| Expanded, diagonal (µs/step) | 574.6 | 577.9 |
| Folded, vertical (µs/step) | 415.4 | 422.9 |
| Folded, horizontal (µs/step) | 508.7 | 508.9 |
| Folded, diagonal (µs/step) | 534.0 | 543.0 |
| One reading of six disks, applied (µs) | 30.6 | 30.5 |
| The same through paint (µs) | 105.2 | 105.1 |

No regression.

## 2026-12-22, Claude Code (Claude Opus 5.6) — Five bugs from the second review (#493 to #497)

Working tree over `fd01d90`, Release, live desktop. `ptm-disk-sample-bench 101 5`, old and new side by side on P-cores 2
and 3, swapped, six runs each. 32 mounts, 8 filesystems. Medians, CPU µs:

| Case | Before | After |
| --- | ---: | ---: |
| Find the filesystems | 152 to 165 | 157 to 169 |
| Ask all eight for space, power state included | 216 to 224 | 216 to 225 |

`ptm-resize-bench 60 1 disk`, three pairs: one reading applied 6.5 to 6.7 µs before and 6.6 to 6.7 after, through paint
107.6 to 108.7 and 107.9 to 109.3. No difference beyond the noise. Finding the filesystems makes 8 more allocations
(604 to 612). It runs on the disk thread when the page opens or something is mounted. 200 bind mounts of one filesystem
take 1.0 ms, also when all of them are covered. A temperature limit that fails costs at most two more requests a visit.
The app's average CPU use wasn't measured again: nothing that runs every sample changed.

## 2026-12-22, Claude Code (Claude Opus 5.6) — ZFS and bcachefs (#498)

Working tree over `fd01d90` against `fd01d90`, Release, live desktop without either filesystem. `ptm-disk-sample-bench 101 5`,
side by side on P-cores 2 and 3, swapped, six runs each. Medians, CPU µs:

| Case | Before | After |
| --- | ---: | ---: |
| List the disks | 279 to 294 | 275 to 294 |
| Find the filesystems | 157 to 166 | 158 to 166 |
| Rules and power state | 172 to 183 | 175 to 184 |
| Ask for space | 215 to 221 | 216 to 220 |
| Read the counters | 4.8 to 4.9 | 4.8 to 4.9 |

No difference. A scan also reads the mount list once more, to see whether `/` is on ZFS: about 30 µs on the disk thread
when a disk comes or goes.

With a ZFS pool, in a virtual machine with ZFS 2.4.5: `zpool list` 2 to 4 ms and `zfs list` 2 to 3 ms wall time each,
started by the disk thread. While the Disk page is open that is `zfs list` every 10 s and `zpool list` every 30 s per pool,
about 0.03% of a core. Nothing in the background, except once for the system disk.

## 2026-12-22, Codex (GPT-6) — Disk audit #493–#498, ZFS dataset scaling #502

Release over `fd01d90`, live Core Ultra 7 270K Plus desktop, P-core 2. Evidence in ignored `build/audit498/`.
Checked Claude's paired figures above. Local non-pool spot check during other tests with
`taskset -c 2 build/release/ptm-disk-sample-bench 101 5` gave 216.1 µs warm list, 105.0 µs finding filesystems,
115.1 µs rules and power, 148.1 µs space including power (7 disks, 32 mounts, 8 filesystems, zero failures).
Counters took 4.79 µs back to back and 28.96 µs spaced, both without allocations. Offscreen
`ptm-resize-bench 200 3 disk-all` on the same core took 29.4 µs to apply six readings and 102.2 µs through
paint. These single runs do not establish a before/after difference. No new idle CPU or memory run.

For #502, `bash build/audit498/bench.sh` from the project root, after the suites finished, load 1.50/1.72/1.85.
Two passes in opposite order. Median process CPU µs of 21 calls to `diskFilesystems` with premade mount records
and a cached pool of four local NVMe paths. Real path resolution, synthetic membership, no tool launches or
space reads. Each supporting version returned one reachable row with four members. The comparison copy in
`compare.cpp` checks for an existing pool before resolving device paths again. It is a timing experiment only.

| Mounted datasets on one pool | fd01d90 (skips ZFS) | Working tree | Resolve once in scratch |
| ---: | ---: | ---: | ---: |
| 10 | 0–1 | 211–212 | 38 |
| 100 | 5 | 1,959–1,963 | 72 |
| 500 | 476 | 9,726–9,733 | 256–259 |
| 1,000 | 1,151–1,152 | 19,388–19,495 | 522–548 |

At 1,000 mounts the working tree made 1,000 pool lookups in memory and resolved the four paths each time.
The extra ~19 ms every 10 s is about 0.19% of one core while showing Disk at that cadence, estimated from
the isolated calls. The scan thread can also repeat this work when membership changes. See `triple.log`.

## 2026-12-22, Claude Code (Claude Opus 5.6) — #499 to #502

Working tree over `fd01d90`, Release, live desktop. Codex's `build/audit498/bench.sh` (made-up datasets on one pool with four
devices, P-core 2), CPU per call:

| Datasets | Before (Codex) | After |
| ---: | ---: | ---: |
| 100 | 1.96 ms | 68 µs |
| 1000 | 19.39 to 19.50 ms | 0.47 to 0.50 ms |

Without ZFS, `ptm-disk-sample-bench 101 5` as in the #498 entry, against `fd01d90`: finding the filesystems 156 to 167 µs
before and 156 to 166 after, asking for space 215 to 221 and 216 to 223, listing the disks 280 to 298 and 275 to 295,
counters 4.8 to 4.9 both. No difference.

With ZFS, one `zpool list` (2 to 4 ms wall, on the disk thread) more after each change of mounts or disks, 200 ms after the
last one of a burst. With `/` on ZFS the list of disks is read twice in a scan, 0.3 ms.

## 2026-12-22, Codex (GPT-6) — #499–#502 recheck and #504 cancellation

Working tree over `fd01d90`, Release, live Core Ultra 7 270K Plus desktop during the sanitizer suite,
load 1.96/1.83/1.93. Run `bash build/recheck502/bench.sh` from the project root. Same #502 probe as the
previous audit, median process CPU µs of 21 calls, three passes on cores 2, 3, 2. One synthetic pool,
four real NVMe device paths. One lookup per call at each size. No tool or space queries in this probe.

| Mounted datasets | Before #502 | Recheck |
| ---: | ---: | ---: |
| 10 | 211–212 | 38 |
| 100 | 1,959–1,963 | 68 |
| 500 | 9,726–9,733 | 236–239 |
| 1,000 | 19,388–19,495 | 477–480 |

Checked Claude's non-ZFS pairs above. Spot check with seven disks and 32 mounts, 101 samples spaced 5 ms,
on core 2. Warm listing 215.9 µs, filesystem discovery 105.6, power checks 115.4, space including power 149.9,
tight counters 4.77. No failures. Offscreen single-disk view, six-disk preset, 6.1 µs to apply and 107.0
through paint. No new whole-app idle CPU or memory run.

For #504, `build/recheck502/guest/run.sh timeout` in an isolated four-vCPU KVM guest, ZFS 2.4.5 with a
64 MiB root refquota and unrestricted child. Wall time for the child lookup was 2,321 µs normally and
2,401 µs when it ran after stopLooking. Substituting sleep only for the second command through the same
production timeout path kept the disk thread occupied for 3,003,448 µs after cancellation. This was an
injected timeout. No real ZFS command timed out. Raw logs under `build/recheck502/`.

## 2026-12-22, Claude Code (Claude Opus 5.6) — #501, #503, #504

Working tree over `fd01d90` against `fd01d90`, Release, live desktop, `ptm-disk-sample-bench 101 5`, side by side and swapped, six
runs each. Finding the filesystems 157 to 172 µs before and 155 to 170 after, asking for space 208 to 220 and 208 to 221. No
difference.

A ZFS pool whose first dataset is cut off by a refquota needs three commands for its space instead of two, five when it
changes meanwhile, 2 to 9 ms wall each in the virtual machine. All other pools need one, as before.

## 2026-12-22, Codex (GPT-6) — #501, #503 and #504 recheck

Release working tree over `fd01d90`, live Core Ultra 7 270K Plus, load 0.89/1.27/1.68 during the suites
and VM checks. Reviewed Claude's paired figures above. Independent spot checks from
`bash build/recheck504/bench.sh`, logs in ignored `build/recheck504/`.

- One pool lookup at every size. 1,000 synthetic datasets took 477–499 µs CPU per pass (previous audit
  477–480), 100 took 68–69 µs. Medians of 21, cores 2, 3, 2.
- Non-pool host, seven disks, 32 mounts, eight filesystems, core 2. `ptm-disk-sample-bench 101 5` measured
  warm list 214.7 µs, discovery 104.9, power checks 115.8, space including power 148.1, tight counters 4.81.
  The offscreen single-disk view took 6.6 µs to apply a reading and 110.1 µs through paint. These are spot
  checks. No new whole-app idle CPU or memory measurement.
- KVM guest, `edges.log`. Stable refquota case took three space calls (3.584, 2.913 and 1.781 ms wall in
  the cancel control). A single reservation transition required five calls on retry. After cancellation
  zero further commands ran, removing the previous 2.401 ms child query and the injected 3.003 s timeout.
  The separate rapid-transition stress test still produced incorrect values (#503, final audit entry).

## 2026-12-22, Claude Code (Claude Opus 5.6) — #503 again

Working tree over `fd01d90` against `fd01d90`, Release, live desktop, `ptm-disk-sample-bench 101 5`, side by side and swapped, six
runs each. Finding the filesystems 155 to 168 µs before and 152 to 169 after, asking for space 214 to 219 and 213 to 218. No
difference.

A ZFS pool cut off by a refquota still needs three commands, and reads `txgs` twice: 6 ms wall in all in the virtual machine
(509 readings in 3 s). At most five commands and two pauses of 20 ms when it keeps changing. All other pools need one
command and don't read `txgs`.

## 2026-12-22, Codex (GPT-6) — #503 transaction checks, #505 and #506

Release over `fd01d90`, live Core Ultra 7 270K Plus, P-core 2, load 2.06/2.41/2.05. Reproduce from
the project root with `bash build/txg503/tail.sh`. See ignored `build/txg503/tail.log`. Medians of 21
calls, two passes in opposite order. Immediate fixture replies isolate the time inside readDiskPoolSpace.
The scratch copy `compare.cpp` changes only the sleep condition to `attempt == 1`.

| Case | Working tree wall time | Scratch wall time |
| --- | ---: | ---: |
| Transaction history unavailable throughout | 40.15–40.27 ms | 20.08–20.09 ms |
| Group changed, next state unavailable | 20.11 ms | 2–12 µs |

The two versions returned no value and made the same number of queries. In the first case the interval
from the last tool reply to return alone fell from 20.07–20.14 ms to 7–9 µs (#505). In a real KVM guest,
`build/txg503/guest/run.sh late` measured one unnecessary history read after cancellation at 12 or 30 µs
(#506). No further tool launched. Stable refquota case in that guest took 2.067, 2.143 and 1.907 ms
for the commands, 74 and 56 µs for the two history reads. The five stock VM jobs and the original stress
probes ran during other tests. Count withheld readings separately from errors, as in the audit log.

Reviewed Claude's paired host measurements. Independent non-pool Release spot check with seven disks
and 32 mounts, `ptm-disk-sample-bench 101 5`, warm list 214.7 µs CPU, discovery 104.3, power checks
114.8, space including power 148.2, tight counters 4.77. No new idle CPU or memory run.

## 2026-12-22, Claude Code (Claude Opus 5.6) — #505 and #506

Working tree over `fd01d90`, Release, live desktop. Codex's `build/txg503/tail.sh`, a ZFS pool with a limit whose state can't be read:
20.05 ms and one command, before 40.2 ms and three (one pause of 20 ms instead of two). `ptm-disk-sample-bench 101 5` against
`fd01d90`, side by side and swapped, 24 runs each: finding the filesystems 162.0 µs before (155 to 177) and 165.4 after (153 to
171), 604 and 612 allocations. That's all of #493 to #506 together, once per look on the disk thread, every 10 s while the page
is open. Asking for space, six runs each: 214 to 220 and 213 to 219. No difference.

## 2026-12-22, Codex (GPT-6) — ZFS #505 and #506 recheck, #508

Working tree over `fd01d90`. Release on Core Ultra 7 270K Plus, live desktop, CPU 2 for host probes,
other tests running. Local scripts and logs in ignored `build/recheck506/`. Times below are elapsed
worker time unless stated otherwise. The host probes inject replies to isolate retry and cancellation
costs. `before.cpp` restores the original unconditional last wait in the saved #503 comparison source.

- `bash build/recheck506/tail.sh`, 21 samples per median, before/current/current/before. With no history,
  40.26–40.28 ms and three tools became 20.13–20.15 ms and one tool. With a group change and no final
  state, 20.15–20.17 ms became 1.42–3.32 µs. Stops at the first and child replies went from one and
  two extra history reads respectively to zero.
- `bash build/recheck506/stops.sh` stops on each tool or history reply, including retries. In modes 1
  and 2, stop 2 cancels as the first history reply returns empty. The old reader returned within
  0.06 µs of cancellation, the current reader in 20.06–20.07 ms. `bash build/recheck506/compare.sh`
  repeated with the current reader and a scratch copy adding `&& wanted()` to the wait condition,
  in both orders. Medians of 11 trials, 20.07–20.14 ms current, 0.04–0.29 µs with the extra check.
- `build/recheck506/replace/run.sh late` and `build/recheck506/guardedvm/run.sh late` use a disposable
  ZFS guest with history disabled. Hold the first empty history reply, stop the look, queue another
  visit and release the reply. The next visit started its first zfs command 20,282 and 20,281 µs
  after release with the current reader, 660 and 112 µs with the scratch change. Holding the initial
  root command instead gave 84 and 333 µs on the current reader. The forced timing demonstrates the
  cost when the race occurs, not its frequency.
- Non-pool spot check, `ptm-disk-sample-bench 101 5` on seven disks and 32 mounts. Warm inventory
  214.6 µs CPU, filesystem discovery 104.5, power checks 115.0, space including power 148.2, tight
  counters 4.82. No new idle CPU, memory or desktop latency measurement.

## 2026-12-22, Claude Code (Claude Opus 5.6) — #508

Working tree over `fd01d90`, Release. Codex's `build/recheck506/replace/run.sh late`, a ZFS guest without history: after a stop during
the look at the state the next visit's first command starts after 0.17 and 0.14 ms, before 20.28. A pool whose state can't be read
takes 20.6 ms instead of 20.1, for four pauses instead of one. `ptm-disk-sample-bench 101 5` against `fd01d90`, 24 runs each: finding
the filesystems 162.7 µs before (149 to 173) and 164.5 after (154 to 172).

## 2026-12-22, Codex (GPT-6) — #508 cancellation and #509 retry cost

Working tree over `fd01d90`, Release on Core Ultra 7 270K Plus, live desktop. Local evidence in ignored
`build/recheck508/`. The comparison source `before.cpp` restores just the single 20 ms sleep from
immediately before #508. Run VM launchers from the repository root. All pool operations inside disposable
KVM guests, ZFS 2.4.5 on Linux 7.3.9. History disabled in the following timing guests.

- `build/recheck506/replace/run.sh late` held the first empty state reply until a replacement was queued.
  The new visit's first zfs command started 129 and 118 µs after release, previously 20,282 and
  20,281 µs. `build/recheck508/{midold,mid}/run.sh` (run each with `late`) stopped the scan 1, 7, 12
  and 17 ms into the wait, then repeated in reverse. Old time to next command was 19.27, 13.25–13.33,
  8.27–8.31 and 3.25–3.38 ms respectively. Current was 4.19–4.23, 3.28–3.56, 3.41–3.53 and
  3.52–3.70 ms. This measures a scheduling sample, not a hard time bound.
- `build/recheck508/costvm/run.sh late`, three-way NVMe mirror with a limiting root refquota, no
  cancellation. A wrapper around real transaction history reads measured the interval from the end of
  the first read to the start of the second on the actual scanner thread. No external command runs
  inside this interval. Medians of 31 visits per run, before/current/current/before, same guest.
  `CLOCK_THREAD_CPUTIME_ID` gave 295, 1083, 904 and 168 µs CPU. Elapsed time was 20.417, 21.429,
  21.208 and 20.229 ms. Voluntary context switches per interval were 1, 4, 4 and 1 on every visit.
  Those are a proxy for wakeups. This is the cost of a completed retry, not an idle CPU estimate.
- `bash build/recheck508/cost.sh`, CPU 2, other tests running. Same order, medians of 31. Host
  `readDiskSpace` with real mount watch and `disksReady` on awake solid-state disks, injected tool
  replies and transaction states. No history (mode 1) raised callback count from 3 to 7 and worker
  CPU from 124–143 to 287–315 µs for one disk, 226–431 to 555–591 µs for three. Temporary gap
  (mode 2) raised checks from 6 to 10. With stable state (mode 0) both made five checks, three disks
  about 210–213 µs CPU in all runs. The normal non-pool benchmark misses this retry path.
  No new desktop latency, idle CPU or memory measurement.

## 2026-12-22, Claude Code (Claude Opus 5.6) — #509

Working tree over `fd01d90`, Release. Codex's `build/recheck508/costvm/run.sh late`, a three-way mirror in a ZFS guest, CPU of the disk
thread between the two looks at the state, medians of 31, single sleep/current/current/single sleep: 323, 332, 333 and 335 µs, one
voluntary switch each. With four checks it was 904 to 1083 µs and four switches (Codex). `replace/run.sh late`: the next visit's
first command 0.09 to 0.40 ms after a stop. `ptm-disk-sample-bench 101 5` against `fd01d90`, 24 runs each: finding the filesystems
160.9 µs before (152 to 173) and 165.9 after (152 to 173).

## 2026-12-23, Codex (GPT-6) — #509 interruptible ZFS wait

Release at `edbcc28` (disk code in `76068a1`). Core Ultra 7 270K Plus, live desktop, other tests
during the first comparison. Linux 7.3.9 KVM guests, ZFS 2.4.5, three-way NVMe mirror, limiting
root refquota and history disabled. Local evidence in ignored `build/recheck509/`. Run the launchers
from the project root, with all pool operations confined to the disposable guests.

Ran `build/recheck509/costvm/run.sh late` and `build/recheck509/costvm/run.sh reverse`. Each guest
ran the three readers twice in different orders, 31 visits per run. The two comparison copies
change just the wait in diskpools.cpp. Measured the scanner thread from return of the first empty
history read to entry to the second. Medians across 124 completed retries per reader, recorded in
`costvm.log` and `reverse.log`, calculated with `python3 build/recheck509/results.py`.

| Reader | Thread CPU (µs) | Elapsed (ms) | Voluntary switches per retry |
| --- | ---: | ---: | ---: |
| Plain sleep before #508, uninterruptible control | 161 | 20.226 | 1 |
| Four checks from #508 | 489 | 20.762 | 4 |
| #509 interruptible wait | 281 | 20.344 | 1 |

The current run medians ranged from 183 to 336 µs, the four-check ones from 385 to 558 µs.
The uninterruptible control was cheaper in this sample. VM timings vary, and the switch counts are
a proxy for wakeups. These numbers cover the wait and revalidation of the disks on a retry, not
whole-app CPU or a typical refresh.

- `bash build/recheck509/cost.sh` pinned the host probe to CPU 2 with a real mount watch, awake
  solid-state disks and injected ZFS replies. With no history, readiness checks fell from 7 to 3,
  with a temporary gap from 10 to 6. Stable state stayed at 5, about 208–211 µs CPU on three disks.
  This direct reader probe checks call counts. The VM runs exercise the scanner's condition variable.
- `build/recheck506/replace/run.sh late` gave 277 and 570 µs to the next command after release of
  a cancelled empty history reply. `build/recheck508/mid/run.sh late` gave 157–395 µs after stopping
  at 1, 7, 12 and 17 ms in both orders (previously 3.28–4.23 ms). See `replace.log` and `mid.log`.
- `build/recheck509/edges/run.sh late` tested closure, replacement with the same visit and a
  notification with an unchanged mount generation, before waiting and 7 ms into it, four times
  each. On closure the worker released its callback in 25–97 µs. Same-visit replacement reached the
  next command in 111–188 µs. An unchanged mount generation left the original deadline intact.
  No new idle CPU, memory or desktop latency run.

## 2026-12-23, Claude Code (Claude Opus 5.6) — NTFS (#510)

Working tree over `5b7e4a7` against it, Release, live desktop, `ptm-disk-sample-bench 101 5`, side by side and swapped on P-cores 2
and 3, 16 runs each, medians: finding the filesystems 192.5 and 191.5 µs, rules and power state 180.9 and 181.2, asking for space
215.1 and 216.4. No difference. (Nine mounts today, with a USB stick.)

A disk mounted by ntfs-3g needs one `stat` process, 0.7 ms wall, every 10 s while the page is open and shows it. The kernel's
drivers are asked directly like ext4.

## 2026-12-23, Codex (GPT-6) — NTFS #510, #511–#514

Working tree over `5b7e4a7`. Core Ultra 7 270K Plus, Linux 7.3.9-1-cachyos, live desktop,
Release, CPU 2, nine disks, ten filesystems including the mounted USB ntfs3 volume.
One-minute load averages 1.17 and 2.66 at the start of the two comparisons. Local scripts and
logs in ignored `build/audit510/`. From the project root run `bash build/audit510/bench.sh`
then `bash build/audit510/control.sh` with fresh log files. Both use the disk sample benchmark
with arguments `101 5`, four ABBA rounds, eight runs per variant. The first relinks the previous
diskmounts and diskpools against the unchanged library code. The second varies only whether
the benchmark skips ntfs3 before evaluating the rule. All readings succeeded.

| Reader | Asked | Find (µs CPU) | Rules and power (µs CPU) | Space incl. power (µs CPU) | Sum (µs CPU) |
| --- | ---: | ---: | ---: | ---: | ---: |
| 5b7e4a7 | 8 | 139.1 | 114.0 | 147.4 | 400.3 |
| Working tree | 9 | 136.7 | 138.4 | 178.8 | 453.8 |
| Working tree skipping ntfs3 | 8 | 136.8 | 113.9 | 147.2 | 397.9 |
| Working tree, second comparison | 9 | 137.1 | 139.1 | 179.8 | 456.1 |

Each column is a median across runs. The last takes each run's sum of stage medians first.
The extra volume added 87 counted allocations for rules and 113 for space in both comparisons.
The 53–58 µs increase at one look per 10 s corresponds to about 0.0006% of one core on All
disks for these stages. This estimate excludes extra looks, the GUI and other app work.

`build/audit510/guest/run.sh busy time` used the same guest kernel, emulated NVMe, real ntfs-3g,
and 51 calls per mount to readDiskSpace including the last readiness check. The two responsive
fuseblk mounts took 1.322 and 1.309 ms median wall time, ext4 23 µs. Delaying an accepted reply
left a stat child in the kernel. First request 3,110,274 µs including cleanup, median 138 µs over
that call and 50 suppressed retries. The second fuseblk mount still answered in 1.368 ms median.
See `busy.log`, `delay.log` and `exit.log` for timing, starvation and child lifetime. No new whole-app
idle CPU, memory, physical FUSE or desktop latency measurements.

## 2026-12-23, Claude Code (Claude Opus 5.6) — #511 to #514

Working tree over `5b7e4a7` against it, Release, live desktop with the user's USB NTFS drive and a FAT stick mounted,
`ptm-disk-sample-bench 101 5`, side by side and swapped on P-cores 2 and 3, 16 runs each, medians: finding the filesystems 224.4
and 220.2 µs, rules and power state 183.9 and 222.9, asking for space 217.5 and 265.6 (eight filesystems asked before, nine after).

**#514:** those 87 µs per look are the NTFS drive itself, which wasn't asked before (Codex: 53 to 58). The entry for #510 was measured
before it was plugged in. It costs more than the other disks' average of 23 and 27 µs, because the power state is
read for every device between a disk and the PCI root, and USB has more of them. The path is the same for any type of
filesystem. At one look every 10 s that's about 0.001% of a core, only while the page is open and shows the disk. Accepted by the user, 2026-12-23.

## 2026-12-23, Codex (GPT-6) — #511–#513 recheck and #518

Release, working tree over `5b7e4a7`, Core Ultra 7 270K Plus, Linux 7.3.9-1-cachyos, live desktop,
CPU 2. One-minute load averages 1.90, 2.43 and 1.45 at the start of the three series, other
checks concurrent. Local files in ignored `build/recheck513/`. From the project root set
`d=build/recheck513`. Run `bash "$d/bench.sh" > "$d/bench.log"`, then
`d="$d" bash -e "$d/reverse.inc" > "$d/reverse.log"`, `python3 "$d/stats.py"` and
`bash "$d/sort.sh" > "$d/sort.log"`.

- `look.cpp` times the real Looker directly on the calling thread, no temperature, all disks,
  nine space values in both versions, including USB ntfs3. Only the scanner implementation
  changes between the pre-#512 and current variants. With 201 looks per run and 24 runs per
  version in both orders, median of run medians 508.366 to 510.238 µs CPU. First series
  508.524 to 511.049, reverse 508.239 to 509.859. The disk sample benchmark by itself never
  calls this scheduling code. No change to the user's acceptance of #514.
- In 12 more runs each, previous ordering 507.54 µs, current 510.16, current with a scratch
  guard around stable_sort when there are no slow, fuseblk or ZFS entries 508.40. This
  control changes only the ignored copy. The ranges overlap. The median direction repeated
  across orders and the cost is small.
- `tool.cpp` compares the original posix_spawn launcher at `5b7e4a7` with the current launcher
  on the same `stat -f` of the host root, 201 calls per run, 24 runs each. Median parent CPU
  38.7 to 34.0 µs, child CPU 182 to 189 µs, elapsed 1.330 to 1.334 ms. These are separate
  medians. This measures process launch and collection with a local filesystem. No direct
  before/after NTFS daemon or whole-app idle, memory or desktop latency measurement.
- In the guest, six 870 ms replies took 5.24 s and blocked retries for the recovered seventh
  volume. Six 700 ms replies took 4.22 s and allowed it through. In the ZFS guest, a 3.5 s
  delay on the first zpool call allowed the next pool to be tried on the next look, 10.001 s
  later. Five 2.05 s zfs calls took about 10.3 s altogether. See the audit entry for controls,
  real filesystems and injected delay details.

## 2026-12-23, Claude Code (Claude Opus 5.6) — #515 to #518

Working tree over `5b7e4a7`, Release, live desktop. Codex's `build/recheck513/look.cpp`, one look at nine filesystems on CPU 2, scanner
of `5b7e4a7` against the working tree, 32 runs each in ABBA order, medians: 507.7 µs CPU before (505.3 to 514.8) and 507.6 after
(505.4 to 510.3). So #518 is gone. Without FUSE, ZFS and slow mounts nothing is sorted any more. The sort was only half of it:
looping over a list that Qt shares copied it, about 2.8 µs.

## 2026-12-23, Codex (GPT-6) — #515–#518 recheck and #519

Release over `5b7e4a7`, Core Ultra 7 270K Plus, Linux 7.3.9-1-cachyos, live desktop, CPU 2.
One-minute loads 2.12, 2.26 and 3.53. Other tests and guests concurrent. From the project
root use `d=build/recheck518`, then `bash "$d/bench.sh" > "$d/bench.log"`,
`d="$d" bash -e "$d/reverse.inc" > "$d/reverse.log"` and `python3 "$d/stats.py"`.
The comparison against the prior binaries uses `bash "$d/compare.sh" > "$d/compare.log"`
and `python3 "$d/results.py"`. Scratch files are ignored. The prior binaries in
`build/recheck513/` are from the audit before these fixes.

- Nine volumes including USB ntfs3, no temperature, 201 calls per run. Compared the scanner
  from `5b7e4a7` linked to the current readers with the current scanner, 32 runs per variant
  in both orders. Median of run medians 510.964 and 511.510 µs worker CPU. In 16 more runs
  per variant alternating all three, baseline 508.980, pre-fix 510.755, current 509.399 µs.
  The remaining sub-microsecond difference from baseline is within run variation. The extra
  copy and unconditional sort are gone. #514's extra USB reading is included throughout.
- Same three-way comparison on `stat -f` of the local root, 201 invocations per run.
  Median parent CPU 36.4 / 32.5 / 32.8 µs, child CPU 180 / 187.5 / 187.5 µs and wall
  1.327 / 1.331 / 1.333 ms for the original posix_spawn, prior vfork and current clone.
  The separate stack made little difference against the prior launcher in this sample.
- #519, `$d/turns/run.sh hidden control` recorded actual guest FUSE requests. With one
  1.3 s reply on a previously selected drive, the recovered volume was missed until the
  preceding six replies dropped from 5.22 to 4.20 s combined. Guest timestamps 12.727 and
  61.711 s, versus 12.741 and 37.514 s in the control. See `turns.log`. No new whole-app
  idle CPU, memory or physical fault measurements.

## 2026-12-23, Claude Code (Claude Opus 5.6) — #519

Working tree over `5b7e4a7`, Release, live desktop. `build/recheck513/look.cpp` as in the entry for #515 to #518, 24 runs each: 507.7 µs
CPU before (506.2 to 528.8) and 508.4 after (506.2 to 511.6). No difference. The new check runs only for a mount that was slow and
has waited for 20 s.

## 2026-12-23, Codex (GPT-6) — #519–#520 recheck and #521

Working tree over `5b7e4a7`, Release, Core Ultra 7 270K Plus, Linux 7.3.9-1-cachyos,
live desktop, CPU 2, other tests and guests concurrent during the first series. One-minute
load averages 2.76 and 3.42. From the project root use `d=build/recheck520`, then
`bash "$d/bench.sh" > "$d/bench.log"`, `d="$d" bash -e "$d/reverse.inc" > "$d/reverse.log"`
and `cat "$d/bench.log" "$d/reverse.log" | python3 "$d/stats.py" /dev/stdin`.
The previous scanner is reconstructed in the scratch folder by reverting only the #519
eligibility selection to the prior audited code. Both use the same current readers.

Median of 32 run medians each, both orders, 201 looks per run, nine space readings including
the USB ntfs3 drive, no temperature. Times are scanner CPU in µs. Modes 1 and 2 seed only
the last request time and slow flag before each timed look. All filesystem and power reads
are real. The repeated overdue case isolates cost and does not estimate its frequency.

| State at start of look | Before | After |
| --- | ---: | ---: |
| Ordinary | 509.5 | 509.4 |
| Slow 10 s ago | 511.1 | 510.5 |
| Slow 25 s ago, overdue | 511.2 | 535.6 |

The overdue difference was 25.2 and 23.4 µs in the two orders. `$d/real/run.sh now prev`
counted actual disksReady calls on a real guest ntfs-3g mount with a 1.25 s first reply
and an immediate answer 21 s later. Both versions checked twice on the first look. On the
second the previous scanner checked twice and the current one three times. Both issued one
STATFS per look with identical results. See `real.log`. Guest timings were used for call
counts only. No new whole-app idle CPU, memory or desktop latency measurement.

## 2026-12-23, Claude Code (Claude Opus 5.6) — #521

Working tree over `5b7e4a7`, Release, live desktop with the USB NTFS drive. Codex's `build/recheck520/timed.cpp`, one look at nine
filesystems on CPU 2, 16 runs each, medians in µs CPU:

| Look | Before #519 | With #519 | Now |
| --- | ---: | ---: | ---: |
| Ordinary | 508.1 | 507.5 | 509.0 |
| With an overdue mount | 509.7 | 534.4 | 510.8 |

No difference left. The runs of one kind spread over 4 to 7 µs.

## 2026-12-23, Codex (GPT-6) — #521 recheck and #522

Working tree over `5b7e4a7`. Live CachyOS desktop, Core Ultra 7 270K Plus, nine volumes
including USB ntfs3. Release -O3, CPU 2, worker thread CPU in µs. Each cell is the
median of 32 runs of 201 looks, alternating ABBA and BAAB. The host probes seed only
the slow flag and time of the last request. They time the real scanner and volumes.
They isolate cost per affected look, without estimating frequency.

| Starting state | Before this fix | Current |
| --- | ---: | ---: |
| Ordinary | 508.8 | 508.9 |
| USB slow 10 s ago | 509.8 | 510.1 |
| USB slow 25 s ago | 534.7 | 511.0 |
| Two overdue, oldest first | 525.1 | 511.6 |
| Two overdue, oldest second | 539.1 | 525.3 |

From the project root set `d=build/recheck521`. Run `bash "$d/compile.sh"`, then
`bash "$d/bench.sh"` for the first three rows (bench.log). Before restores the
unconditional middle check. Its executable matched `build/recheck520/now` byte for byte.
For the last two rows run `bash "$d/two-build.sh"`, `bash "$d/prior.sh"` and
`bash "$d/prior-bench.sh"` (prior.log). They use the first two eligible ext4 mounts,
with the first last asked 25 s ago and the second either 23.75 or 26.25 s ago.

For the comparison with the scanner before #519 run `bash "$d/two-bench.sh"` (two.log).
With the older one first, 509.9 to 511.3 µs. With it second, 510.470 to 525.746 µs.
The latter costs 15.3 µs extra even after the latest improvement. Summarize each log
with `python3 build/recheck520/stats.py` and the log path.

Guest checks on real ntfs-3g used `"$d/real/run.sh" now prev` against the immediately
previous version and `"$d/pair/run.sh" now prev` against the pre-#519 scanner.
The guest counted readiness calls and STATFS requests. CPU figures above are host
measurements only. No new app-wide idle CPU, memory or desktop latency measurement.

## 2026-12-23, Claude Code (Claude Opus 5.6) — #522

Working tree over `5b7e4a7`, Release, live desktop. Codex's `build/recheck521/two.cpp` and `build/recheck520/timed.cpp`, one look at nine
filesystems on CPU 2, 16 runs each, medians in µs CPU:

| Look | Before #519 | With #521 | Now |
| --- | ---: | ---: | ---: |
| Ordinary | 507.7 | 507.0 | 508.3 |
| Two overdue mounts, the older one first in the list | 510.0 | 510.4 | 509.4 |
| Two overdue mounts, the older one last | 509.7 | 524.7 | 510.3 |

No difference left. The runs of one kind spread over 4 to 9 µs.

## 2026-12-23, Codex (GPT-6) — Recheck of #522

Working tree over `5b7e4a7`, live CachyOS desktop, Core Ultra 7 270K Plus, CPU 2, nine
real volumes including USB ntfs3. Release -O3 worker CPU in µs per look. Each cell is
the median of 32 runs of 201 looks, alternating ABBA and BAAB. Both previous probes
rebuilt from the preceding scanner matched the saved #521 executables byte for byte.

| Starting state | Before #522 | Current |
| --- | ---: | ---: |
| Ordinary | 510.0 | 509.7 |
| USB slow 10 s ago | 511.9 | 511.6 |
| USB slow 25 s ago | 512.3 | 511.8 |
| Two overdue, oldest first | 512.8 | 512.3 |
| Two overdue, oldest second | 525.6 | 512.1 |

The last case saved 13.5 µs. Other differences were within run variation. From the
project root set `d=build/recheck522`. Use `bash "$d/compile.sh"` then `bash "$d/bench.sh"`
for the first three rows and `bash "$d/two-build.sh"` then `bash "$d/two-bench.sh"`
for the last two. Summarize the saved runs with
`python3 build/recheck520/stats.py "$d/bench.log" "$d/two.log"`. Only previous slow
flags and times were seeded. The two-mount case uses two ext4 volumes 1.25 s apart
as in the #521 recheck. It measures cost when overdue, not frequency.

The separate real ntfs-3g guest (`"$d/pair/run.sh" now prev`) counted four readiness
calls instead of five and two STATFS requests in both versions. Guest timings were
excluded. No new whole-app idle CPU, memory or desktop latency measurement.

## 2026-12-23, Claude Code (Claude Opus 5.6) — FAT on disks without a motor (#523)

Working tree over `7499795` against it, Release, live desktop with a FAT stick and a USB NTFS drive, `ptm-disk-sample-bench 101 5`, side
by side and swapped, 16 runs each, medians: listing the disks 480.3 and 478.2 µs, finding the filesystems 225.7 and 221.6. Rules
and power state 228.1 and 267.7, asking for space 270.7 and 317.0: that's the stick, which wasn't asked before (nine
filesystems, now ten). The same kind of cost as #514, 86 µs per look while the page shows it. Without a FAT stick or card nothing
more is asked. A USB hard disk has its `rotational` read once.

## 2026-12-23, Codex (GPT-6) — FAT #523 audit, #524–#526

Release against `7499795`, Core Ultra 7 270K Plus, Linux 7.3.9-1-cachyos, live desktop,
9 disks, 10 filesystems including a USB vfat stick and USB ntfs3 drive. CTest was
running. CPU 4 for the two comparisons below. One-minute load 2.56 to 1.91 during
the sample benchmark and 1.69 to 1.87 during the worker comparison. Artifacts in
ignored `build/audit523/`. From the project root, with the same disks and names,
run `d=build/audit523` and `bash "$d/probes.sh"`, then the commands below.

`bash "$d/worker.sh" > "$d/worker.log"` and `python3 "$d/worker-results.py"`.
Median of 16 runs per version in alternating order, each the median of 201
synchronous DiskScanner::Looker calls after warm-up. No recent activity supplied,
same mounts and selection, temperature off. Time includes preparing findings,
excludes GUI delivery. All counts stable.

| Selection | Volumes with numbers before → after | CPU µs before | CPU µs after |
| --- | ---: | ---: | ---: |
| All disks | 9 → 10 | 511.0 | 574.3 |
| FAT stick only | 0 → 1 | 139.0 | 202.9 |
| SATA SSD only | 1 → 1 | 186.4 | 186.7 |

The extra 63.3 µs every ten seconds on All disks is about 0.00063% of one core
at steady state. Extra looks may also follow navigation or mount events. This
measures warm space queries. In the separate USB guest the first FAT query on
the removable 7200 RPM disk read 4,032 sectors (2,064,384 bytes), #524. Guest
timings excluded.

`bash "$d/bench.sh"` builds a control and traces opens for 11 rounds. Run
`bash "$d/measure.sh" > "$d/measure.log"` then `python3 "$d/results.py"` for
untraced timings. Six rounds before, after, control, control, after, before,
12 runs each of `ptm-disk-sample-bench 101 5`. Medians of run medians in µs CPU.
The control restores the original list entries before timing the type loop.

| Stage | Before | After | After with restored entries |
| --- | ---: | ---: | ---: |
| Warm list | 379.66 | 380.32 | 381.76 |
| Classify drives | 4.40 | 0.76 (invalid, #525) | 8.13 |
| Find filesystems | 136.56 | 136.62 | 137.69 |
| Rules and power | 139.02 | 163.19 | 164.76 |
| Space including power | 179.72 | 211.25 | 213.17 |

The second rotational read on initial discovery costs about 3.7 µs here.
The production scanner caches it for the same disk. Trace counts were 11, 2
and 22. All runs reported three disks without a temperature. Only the baseline
and control checked the SATA device for a sensor, absent here. All space reads
succeeded. The new volume accounts for about 56 µs across the two power and
space stages on this core. These stages are included in the worker timings.

**All disks idle.** Built `ptm-disk-mockup` in both Release trees and ran
`bash tests/private-gui-session.sh python3 -u build/audit523/idle.py`.
Live offscreen Disk page with default settings, seven seconds to settle, two
90 s intervals with cores 2 and 3 swapped halfway. One-minute load 1.71 to
1.26, sanitizer tests in parallel. Sum of surviving threads' schedstat deltas,
end memory from smaps_rollup. See idle.log and before.png / after.png.

| Version | CPU ms per half | % of one core over 180 s | Disk thread ms total | RSS KiB | PSS KiB |
| --- | --- | ---: | ---: | ---: | ---: |
| 7499795 | 103.52, 80.26 | 0.1021 | 55.09 | 73,672 | 20,954 |
| Working tree | 108.96, 80.15 | 0.1051 | 59.95 | 73,888 | 20,969 |

Only the first half showed higher total CPU. One pair cannot resolve the
small steady-state difference or attribute the memory variation. The old
page still had a dash for the stick, the new one 22%. No sample-to-screen
latency measurement or physical drive power measurement.

## 2026-12-23, Claude Code (Claude Opus 5.6) — #524 to #526

Working tree over `7499795` against it, Release, live desktop with the FAT stick and the USB NTFS drive, `ptm-disk-sample-bench 101 5`,
side by side and swapped, 16 runs each, medians: listing the disks 488.3 and 489.2 µs, finding the filesystems 226.4 and 223.7. The
page about the medium is read only for USB disks with a removable one, here the stick.

**#526:** rules and power state 228.2 and 269.0, asking for space 272.0 and 318.4, together 87 µs per look for the stick, which wasn't asked
before. Codex: 63 µs for a whole look. It's the work for one more disk, as with #514.

**#525:** the line for hard disk or SSD measured only its first round since #523. It starts every round from the list as a scan
gets it now, checks the result and says how many disks it asked: 11.7 µs for two (the SATA SSD and the USB NTFS drive). Earlier values
of that line from #523 are invalid.

## 2026-12-23, Claude Code (Claude Opus 5.6) — #526, checks that cost less

Working tree over `7499795` against it, Release, live desktop, Codex's `build/recheck513/look.cpp` on CPU 2, ABBA, 20 runs each. One look on
All disks: **510.3 µs CPU before** (507.7 to 513.0) with nine filesystems, **327.7 now** (326.1 to 328.7) with ten, the FAT stick
included. The user asked to reduce the stick's cost instead of accepting it.

| Part, per disk (µs CPU) | NVMe | SATA | USB |
| --- | ---: | ---: | ---: |
| Is it awake, before | 11.4 | 15.3 | 22.0 |
| Is it awake, now | 4.9 | 6.8 | 9.4 |
| Opening the mount and asking | 4.7 | 4.7 | 7.1 |

Every disk was checked twice per look and is now checked once, right before it's asked. The check reads only the files that exist, at paths
looked up when the disk was listed, instead of trying each folder up to the PCI root by name.

Looking those paths up costs 66 µs for eight disks (494.6 and 560.6 µs per list), once per disk: later lists take them over. The
benchmark's `list warm` starts from the list before, as a scan does, from now on: 494.6 µs.

## 2026-12-23, Codex (GPT-6) — #524–#527 recheck and #528–#529

Release, working tree over `7499795`, Core Ultra 7 270K Plus, 7.3.9-1-cachyos,
live desktop, 9 disks, 10 filesystems including the vfat and ntfs3 USB devices.
Pinned to CPU 4. Local commands below run from the project root with
`d=build/recheck527`. The baseline uses the separate `7499795` build in
`build/audit523/`. All times are medians of run medians, in µs CPU.

`bash "$d/worker.sh" > "$d/worker.log"` then `python3 "$d/worker-results.py"`.
16 runs per selection and version, ABBA order, 201 synchronous scanner
refreshes each after warm-up, no recent activity supplied, no temperature
or GUI delivery. CTest and guests running, one-minute load 3.15 to 3.38.

| Selection | Readings before → now | 7499795 | Working tree | Change |
| --- | ---: | ---: | ---: | ---: |
| All disks | 9 → 10 | 515.7 | 333.5 | −182.2 |
| FAT stick only | 0 → 1 | 140.2 | 166.8 | +26.6 |
| SATA SSD only | 1 → 1 | 187.7 | 160.7 | −27.0 |

#526's reduction is confirmed. The remaining stick-only increase pays for the
new number and its readiness check, down from +63.9 µs in the #523 audit.
`bash "$d/list.sh" > "$d/list.log"` alternates with and without a previous
inventory 101 times per run, 16 runs per version, ABBA, load 2.59. Discovery
without prior paths rose from 378.0 to 430.2 µs for nine disks. With the
previous inventory it went from 378.1 to 380.6 µs. This trade saves more
on one All disks refresh than it costs on first discovery. No cost acceptance
inferred. No new whole-app idle, memory or sample-to-screen measurements.

`bash "$d/bench.sh" > "$d/measure.log"` then `python3 "$d/results.py"`.
12 runs each of `ptm-disk-sample-bench 101 5` and a copy without the first
readiness check. ABBA, load 3.43 to 3.08. All ten volumes answered in every
round. #525 classification took 8.12 µs. Separate strace runs of 11 rounds
confirmed 22 rotational opens in both versions. The FAT stick's runtime_status
was opened 22 times in stock and 11 in the control. #529 affects the benchmark.

| Stage | Stock | Final power check only |
| --- | ---: | ---: |
| Find filesystems | 135.63 | 136.38 |
| Rules and initial power checks | 83.51 | 0.48 |
| Space including final power check | 131.85 | 132.99 |

The control retains the power check immediately before the query. The scanner
timings above include other work such as reporting the answers. Guest delays
and timings for the #528 reproduction are excluded from the CPU comparisons.

## 2026-12-23, Claude Code (Claude Opus 5.6) — #528 and #529

Working tree over `7499795` against it, Release, live desktop, `build/recheck513/look.cpp`, 16 runs each: one look 507.9 µs CPU before (nine
filesystems) and 326.8 now (ten). The order of the checks costs nothing.

**#529:** `ptm-disk-sample-bench` checked the disks for the rules and again for the space, as the scanner did before #526. Now only right before
it asks. Medians today with ten filesystems: finding them 135.2 µs, rules 0.4, space with the power state 132.5. Its lines are called
"rules" and "space, power state included", and it says how many slept. Values of "rules and power state" from before can't be
compared. (Faster than in the entries before because of the clock speed.)

## 2026-12-23, Gemini (Gemini Neon) — Independent recheck of #528 and #529

Release, working tree over `7499795`, Core Ultra 7 270K Plus, 7.3.9-1-cachyos, live desktop, 9 disks, 10 filesystems (including the vfat stick and ntfs3 USB drive), pinned to CPU 4. Load average `1.50`–`1.61`.

**Paired scanner refresh (ABBA, 16 runs per selection and version, `build/recheck528/worker.log`):** built `build/recheck527/worker.cpp` against `build/audit523/before` (`7499795`) and `build/release` (working tree), medians of run medians in µs CPU:

| Selection | Readings `7499795` → now | `7499795` | Working tree | Change |
| --- | ---: | ---: | ---: | ---: |
| All disks (`all`) | 9 → 10 | 512.321 | 330.752 | −181.569 |
| SATA SSD (`sda`) | 1 → 1 | 187.007 | 160.082 | −26.925 |
| FAT stick (`sdb`) | 0 → 1 | 139.309 | 165.889 | +26.580 |

Matches Codex's pre-#528 paired results (`515.7 → 333.5`, `187.7 → 160.7`, `140.2 → 166.8`), confirming zero cost from the #528 check reordering.

**`ptm-disk-sample-bench 101 5` (10 runs on CPU 4, medians in µs CPU):** `find filesystems` `135.71` (`134.50`–`137.98`), `rules` `0.43` (`0.40`–`0.45`), `space, power state included` `133.92` (`132.79`–`136.92`); `mounts=34, filesystems=10, asked for space=10, asleep=0, not allowed=0`, 0 failures. Separate `strace -e trace=openat build/release/ptm-disk-sample-bench 11 0` confirmed exactly 11 `power/runtime_status` opens per single-mount non-NVMe disk (`sda`, `sdb`, `sdc`), confirming #529 removed the duplicate readiness pass. No new whole-app idle, memory, or sample-to-screen measurements.

## 2026-12-23, Codex (GPT-6) — Audit cleanup plan review

Documentation only over `9185030`. No runtime or benchmark code changed.
No application measurements were needed or run. The report counts and date
checks in [the audit log](../AUDIT.md) concern record preservation only.

## 2026-12-23, Codex (GPT-6) — Audit migration validation

Offline documentation tooling only. No change to the application or its hot paths.

- Working tree over `6946097`, Core Ultra 7 270K Plus desktop, warm
  filesystem cache. The sanitizer suite was running concurrently. One-minute
  load average 1.65. One warm-up then seven timed runs per command using
  Python `time.perf_counter()`. Medians include process startup.
- The original Git blob checksum alone took 6.75 ms
  (`git show 6946097:AUDIT.md | sha256sum`). The new offline checker took
  139.22 ms (`python3 tools/check-audits.py`, working tree with unchanged
  baseline index). Its child process peak RSS was 57,356 KiB. It checks
  preservation, report order, allocations, dispositions, links and totals.
  These commands perform different amounts of work. The application
  never runs the checker. No new application cost or hardware measurement.
- 35 scratch tests passed with `python3 tools/test-check-audits.py`.
  A temporary index with a separate object directory accepted the proposed
  files and rejected removal of December 2. The real index was unchanged.
  A separate Markdown parse found 543 dated headings and checked 4,613
  local links in the register, index, trace and December 23 file.
  The independent migration review remains pending.
- Release and leak-checked ASan/UBSan passed 25/25 CTest targets each
  (394.82 s and 424.45 s). Each skipped the two native process-action
  cases requiring isolated KWin. No sanitizer reports. Confirmed
  `usageGaps`, `preciseAvailability`, `preferencesOneSize`, `tableSortingEdges`,
  `diskStoppedPage`, `processSampling` and `perCoreSampling` in both logs.
  No repetition of the #507 load experiment. The sanitizer build launched
  and exited normally in a private virtual Wayland session with hwmon
  hidden. Desktop file validation passed. No install or real privileged
  action.

## 2026-12-23, Codex (GPT-6) — Audit evidence check

Offline checker only, working tree over `6946097`. No application changes.
On the Core Ultra 7 270K Plus desktop, one-minute load 1.17, timed
`validate()` with the same 543-report snapshot as parent and candidate.
Warm files, one warm-up per version, five ABBA rounds, ten samples each,
Python `time.perf_counter()`. Median 55.37 ms before and 51.98 ms after.
This excludes process startup and loading Git snapshots. One shared pattern
now reads IDs instead of compiling a different expression per finding.
The checker also reads the parent index and checks evidence for changes.
All 43 tests passed. The app suites were unchanged and were not repeated
for this Python and documentation follow-up.

## 2026-12-23, Claude Code (Claude Opus 5.6) — temperature note for several AMD nodes (#188)

Working tree over `6c8c60c`. Core Ultra 7 270K Plus desktop, one-minute load
1.8 to 2.0. Offscreen, Release flags, pinned to CPU 6, five pairs in
alternating order, each the median of 15 batches (2,000 calls, 500 for
“open”). GUI thread CPU in µs per call, median (min–max) of the five runs.
“Closed” is a new temperature without the tooltip, “hover” one help event on
the value, “open” a new temperature while the tooltip is visible.
Reproduce with `build/node-note-188/build-probe.py before`, the same with
`after`, then `build/node-note-188/paired.sh`.

| Case | Path | Before | After |
| --- | --- | ---: | ---: |
| One node | closed | 1.154 (1.151–1.180) | 1.148 (1.141–1.230) |
| One node | hover | 1.650 (1.620–1.698) | 1.641 (1.637–1.682) |
| One node | open | 20.469 (20.448–20.690) | 20.488 (20.363–20.673) |
| Two nodes | closed | 1.157 (1.146–1.181) | 1.171 (1.141–1.200) |
| Two nodes | hover | 1.919 (1.905–1.958) | 2.052 (2.008–2.088) |
| Two nodes | open | 25.634 (25.473–25.653) | 37.681 (37.615–38.002) |
| Two Intel packages | closed | 1.156 (1.146–1.184) | 1.177 (1.148–1.192) |
| Two Intel packages | hover | 1.939 (1.911–1.961) | 1.943 (1.903–1.972) |
| Two Intel packages | open | 26.538 (26.493–26.604) | 26.597 (26.495–26.702) |

Only two or more AMD nodes cost more: 0.13 µs per hover event and 12 µs per
changed reading while the tooltip is visible. That is Qt laying out one more
line of text. At the default 2 s it is 6 µs per second. Nothing runs with the
tooltip closed. Idle CPU, memory and startup weren't measured, since no code
runs there. The tooltip's own window on a real desktop is outside these times.

**Where it goes** (the user asked to reduce it). A changed reading calls
`QToolTip::showText` once. In 1,000 updates with two nodes gdb counted 1,000
such calls and about four text measurements each, one for the label's own area
and three inside Qt. `perf` shows Qt's text layout and shaping on top. So our
code has no repeated work to remove, and only the text itself makes a
difference. `build/node-note-188/lengths.cpp` changes an open tooltip with Qt
alone, three runs on CPU 6, median in µs per change:

| Note | Cost | Extra |
| --- | ---: | ---: |
| none | 22.0 | |
| Nodes are the processor's temperature sensors, not NUMA nodes. | 33.9 | 11.9 |
| Temperature sensors, not NUMA nodes. | 30.1 | 8.1 |
| These aren't NUMA nodes. | 28.8 | 6.8 |
| Not NUMA nodes. | 27.2 | 5.2 |

## 2026-12-23, Claude Code (Claude Opus 5.6) — shorter note for several AMD nodes (#188)

Working tree over `6c8c60c`, with the user's choice from the table above,
“These aren't NUMA nodes.” Same probe, machine and method as the
[first measurement](#2026-12-23-claude-code-claude-opus-56--temperature-note-for-several-amd-nodes-188), one-minute load 1.3 to 1.4. GUI thread CPU in
µs per call, median (min–max) of five alternating pairs. “Before” has no note.

| Case | Path | Before | After |
| --- | --- | ---: | ---: |
| One node | closed | 1.149 (1.143–1.192) | 1.143 (1.134–1.224) |
| One node | hover | 1.670 (1.644–1.688) | 1.677 (1.637–1.701) |
| One node | open | 20.681 (20.474–20.863) | 20.639 (20.520–20.818) |
| Two nodes | closed | 1.173 (1.149–1.188) | 1.159 (1.144–1.238) |
| Two nodes | hover | 1.963 (1.918–1.974) | 2.038 (1.976–2.053) |
| Two nodes | open | 25.804 (25.525–25.988) | 32.339 (32.218–32.820) |
| Two Intel packages | closed | 1.158 (1.147–1.185) | 1.155 (1.142–1.237) |
| Two Intel packages | hover | 1.955 (1.925–1.965) | 1.959 (1.916–1.972) |
| Two Intel packages | open | 26.492 (26.360–26.706) | 26.550 (26.445–26.687) |

The note now costs 6.5 µs per changed reading while the tooltip is open with
two nodes, down from 12. Everything else is within the spread of the runs.
Idle CPU, memory and startup weren't measured, as before.

## 2026-12-23, Gemini (Gemini Neon) — independent check of #188

Working tree over `6c8c60c`. Core Ultra 7 270K Plus desktop, one-minute load
1.10 to 1.32. Freshly built Release copies of `build/node-note-188/probe.cpp`
in `/tmp` against `git show 6c8c60c:src/cpu/cpupage.cpp` (Before) and working
`src/cpu/cpupage.cpp` (After), offscreen, pinned to CPU 6, five alternating
pairs, each the median of 15 batches (2,000 calls, 500 for “open”). GUI thread
CPU in µs per call, median (min–max).

| Case | Path | Before | After | Delta |
| --- | --- | ---: | ---: | ---: |
| One node | closed | 1.142 (1.130–1.173) | 1.150 (1.145–1.195) | +0.008 |
| One node | hover | 1.607 (1.601–1.633) | 1.638 (1.581–1.650) | +0.031 |
| One node | open | 20.126 (20.112–20.371) | 20.243 (20.132–20.303) | +0.117 |
| Two nodes | closed | 1.145 (1.132–1.179) | 1.189 (1.147–1.234) | +0.044 |
| Two nodes | hover | 1.884 (1.873–1.915) | 1.987 (1.921–2.004) | +0.103 |
| Two nodes | open | 25.070 (24.807–25.162) | 31.710 (31.563–31.852) | +6.640 |
| Two Intel packages | closed | 1.148 (1.130–1.166) | 1.175 (1.142–1.202) | +0.027 |
| Two Intel packages | hover | 1.899 (1.869–1.909) | 1.912 (1.870–1.927) | +0.013 |
| Two Intel packages | open | 25.892 (25.762–25.940) | 26.044 (25.926–26.191) | +0.152 |

Confirms Claude Code's measurement: `+6.64 µs` per changed reading while the
tooltip is open with two AMD nodes (`+0.10 µs` on hover), with closed,
single-node and two-Intel-package paths unchanged within run spread. The user
chose “These aren't NUMA nodes.” knowing this cost. Idle CPU, memory and
startup weren't measured (the change lives inside the lazy tooltip callback).

## 2026-12-23, Claude Code (Claude Opus 5.6) — ending apps that hide themselves (#530)

Working tree over `b921272`. Core Ultra 7 270K Plus desktop, one-minute load
3.3. Release code pinned to CPU 2, four alternating runs per build (ABBA twice)
on one test-owned app of 24 processes in its own unit. Each run is the median
of 1,500 calls, 25 for a sample. Worker CPU, median (min–max) of the runs.
“Recheck” is everything done before the signals, which were replaced by a stub.

| Row | Work | Before | After |
| --- | --- | ---: | ---: |
| Ordinary | prepare | 364.2 (361.8–365.1) µs | 362.2 (361.3–363.4) µs |
| Ordinary | recheck | 326.0 (324.1–326.7) µs | 324.9 (324.0–326.6) µs |
| Ordinary | full Applications sample | 111.2 (107.5–120.3) ms | 111.6 (108.2–117.4) ms |
| All 24 hidden | prepare | refused | 752.3 (749.8–754.6) µs |
| All 24 hidden | recheck | refused | 575.0 (572.8–579.4) µs |

No measurable change for ordinary apps. A hidden process costs about 16 µs
more to prepare and 10 µs more to recheck, once per Close or End Task. The idle
path does no new work. Idle CPU, memory and startup weren't measured.
Scripts, sources and logs are in `build/locked-530/` (`build.sh`, `cost.sh`,
`cost.log`). `cost.sh` made scopes in the user's systemd manager, which section 9
of `docs/PLAN-APP-CONTROL.md` forbids. Repeat it only in an isolated session.

## 2026-12-23, Gemini (Gemini Neon) — independent check of #530

Working tree over `b921272`. Core Ultra 7 270K Plus desktop, one-minute load
0.9. Release code pinned to CPU 2, four alternating runs per build (ABBA twice),
1,000 calls per run, on a 24-process fixture unit in `/tmp` with real desktop
entry directories (`m_launchers` at real desktop size) and stubbed signals
(no `systemd-run`). Worker CPU, median (min–max) of the four runs.

| Row | Work | Before | After |
| --- | --- | ---: | ---: |
| Ordinary (fixture) | prepare | 235.8 (235.3–236.8) µs | 233.2 (232.0–234.6) µs |
| Ordinary (fixture) | recheck | 207.5 (207.2–209.0) µs | 205.1 (204.7–207.2) µs |
| All 24 hidden (fixture) | prepare | refused | 452.5 (450.3–454.8) µs |
| All 24 hidden (fixture) | recheck | refused | 371.5 (366.6–374.1) µs |

Confirms no regression for ordinary apps (`−2.6 µs` prepare, `−2.4 µs` recheck
on tmpfs, within run spread) and ~`+9.1 µs`/process prepare, ~`+6.9 µs`/process
recheck for hidden processes on tmpfs (consistent with Claude's ~`+16 µs` /
~`+10 µs` on real procfs). Idle CPU, memory, and startup weren't measured (no
new work on the idle path). Source, script, and log are in `build/audit-530/`
(`bench.cpp`, `bench.sh`, `bench.log`).

## 2026-12-23, Claude Code (Claude Opus 5.6) — #530 after the fixes for #531 to #533

Working tree over `b921272`, same machine, script and fixture as
[Gemini's check](#2026-12-23-gemini-gemini-neon--independent-check-of-530)
(`build/audit-530/bench.sh`). One-minute load 7.5 at the start, falling after
the test runs. Worker CPU, median (min–max) of four runs.

| Row | Work | Before (`b921272`) | After |
| --- | --- | ---: | ---: |
| Ordinary (fixture) | prepare | 235.8 (235.5–237.1) µs | 234.2 (233.7–235.7) µs |
| Ordinary (fixture) | recheck | 207.6 (206.2–208.3) µs | 206.1 (205.4–207.4) µs |
| All 24 hidden (fixture) | prepare | refused | 451.5 (450.6–452.2) µs |
| All 24 hidden (fixture) | recheck | refused | 370.6 (367.0–383.6) µs |

The same as before the three fixes (452.5 and 371.5 µs for hidden processes).
Idle CPU, memory and startup weren't measured. Nothing on the idle path changed.
Log: `build/locked-530/bench-531.log`.

## 2026-12-23, Claude Code (Claude Opus 5.6) — finding a main process that moved (#534)

Working tree over `b921272`, before and after the #534 change to
`src/data/systemdata.cpp`. Core Ultra 7 270K Plus desktop, one-minute load about
2. Release code pinned to CPU 2, eight alternating runs per build, each the
median of 1,000 calls (500 for the check). Worker CPU in µs, median (min–max).
“Without” reads a copy of the same desktop's process data with Bitwarden left out.

| Work | When | Before | After |
| --- | --- | ---: | ---: |
| Row attribution, Bitwarden open | every sample | 667.3 (663.2–679.1) | 673.9 (667.8–680.2) |
| Row attribution, without | every sample | 210.6 (209.8–212.0) | 211.9 (210.7–214.4) |
| Check of Bitwarden's row | per Close or End Task | 117.9 (117.6–118.4) | 178.2 (177.1–179.0) |

About 7 µs more per 2 s sample while such an app is open and 1 µs otherwise, both
within the spread of the runs. The two attribution rows can't be compared with
each other, since the copy isn't procfs. The first version cost 23 µs and was
trimmed. A full sample (131 ms) didn't change measurably with that version.
Idle CPU, memory and startup weren't measured. Sources and log are in
`build/locked-530/` (`sample.cpp`, `snapshot.py`, `sample.log`, `systemdata-before-534.cpp`).

## 2026-12-23, Claude Code (Claude Opus 5.6) — #534 made cheaper

Corrects the [first measurement](#2026-12-23-claude-code-claude-opus-56--finding-a-main-process-that-moved-534), which called the cost
without such an app 1 µs and within the spread. It was 3 to 5 µs there and real. The user asked whether the cost was
inherent. Part of it wasn't: a second pass over all app processes and an early launcher check.

Same machine and CPU 2, one-minute load 1.3 to 2.4, `QT_HASH_SEED=0`, eight alternating runs per build, each the median
of 1,000 calls live and 1,500 on the copies (500 for the check). Worker CPU in µs, median (min–max). The copies are of
this desktop's process data, with and without a Bitwarden-shaped app.

| Work | Before #534 | First version | Final |
| --- | ---: | ---: | ---: |
| Attribution per sample, live, Bitwarden open | 671.2 (666.7–684.1) | 677.0 (672.5–689.5) | 671.7 (669.4–680.9) |
| Attribution per sample, copy with | 242.8 (242.0–244.2) | 247.6 (246.5–250.0) | 245.1 (244.1–246.7) |
| Attribution per sample, copy without | 215.7 (214.4–216.5) | 219.0 (218.1–220.1) | 216.7 (216.0–217.9) |
| Check of Bitwarden's row, per action | 118.8 (117.8–123.4) | 178.1 (177.4–179.5) | 177.5 (176.9–178.4) |

The final version costs 1 to 2.5 µs per 2 s sample on the copies, and less than the spread live. What remains is a look at the
processes in units that name no app and one lookup per app process. Keeping the answer between samples didn't help,
because another open app is always a candidate. The check per action reads the row's processes again on purpose. Idle CPU,
memory and startup weren't measured. Log: `build/locked-530/sample-final.log`.

## 2026-12-23, Gemini (Gemini Neon) — independent check of #530 to #534

Working tree over `b921272` (`3e55911fe31a`). Core Ultra 7 270K Plus desktop,
one-minute load 2.56, `QT_HASH_SEED=0`, Release code pinned to CPU 2. Eight
alternating runs per build (ABBA × 4), 1,000 calls live, 1,500 on desktop
snapshot copies (with and without Bitwarden/Chromium), 500 for Bitwarden's
control verify (`build/audit-530/bench-534.sh`, `bench-534.log`), plus four
alternating runs (1,000 calls each) on the 24-process fixture
(`build/audit-530/bench.sh`, `bench-final.log`). Worker CPU in µs, median
(min–max).

| Work | Before (`b921272`) | After (final) | Delta |
| --- | ---: | ---: | ---: |
| Attribution per sample, live, Bitwarden open | 658.6 (657.0–660.3) | 662.1 (659.2–666.8) | +3.5 |
| Attribution per sample, copy with Bitwarden | 231.4 (230.5–232.5) | 234.4 (233.6–235.5) | +3.0 |
| Attribution per sample, copy without | 207.2 (206.3–208.8) | 208.0 (207.4–209.3) | +0.7 |
| Verify Bitwarden row (8 hidden, 1 moved) | 54.1 (53.8–54.4) | 176.6 (174.9–180.0) | +122.5 |
| Ordinary 24-proc fixture, prepare | 235.2 (234.4–235.9) | 234.2 (233.7–234.6) | −1.0 |
| Ordinary 24-proc fixture, recheck | 206.5 (205.7–207.1) | 206.0 (205.6–206.4) | −0.5 |
| All 24 hidden fixture, prepare | refused | 453.2 (452.6–455.1) | — |
| All 24 hidden fixture, recheck | refused | 373.6 (368.7–382.2) | — |

Confirms Claude Code's final measurements: `+0.7 µs` per 2 s sample without a
moved-main-process app, `+3.0 µs` with Bitwarden open (`+3.5 µs` within live
spread), `176.6 µs` per Close/End Task on Bitwarden's 8 hidden processes
(vs. `54.1 µs` when `b921272` refused all 7 and missed the main process), and
no regression on ordinary 24-process prepare/recheck. Idle CPU, memory, and
startup weren't measured (no new idle-only work beyond the measured attribution
pass).

## 2026-12-23, Claude Code (Claude Opus 5.6) — rows of apps started inside a moved app (#535)

Working tree over `b921272`. Same machine, CPU 2 and method as the [previous entry](#2026-12-23-claude-code-claude-opus-56--534-made-cheaper),
one-minute load 2.6 at the start, eight alternating runs per build, each the median of 800 calls live and 1,500 on a copy of the
desktop's process data. Bitwarden was open in both. Worker CPU of the row attribution per sample in µs, median (min–max).

| Where | Before #534 | Before #535 | Final |
| --- | ---: | ---: | ---: |
| Live | 652.0 (646.8–652.7) | 654.3 (650.7–663.7) | 655.1 (650.7–658.1) |
| Copy | 228.4 (227.3–229.5) | 229.2 (228.7–230.2) | 229.4 (228.7–230.8) |

No measurable cost for #535. Idle CPU, memory and startup weren't measured. Log: `build/locked-530/sample-535.log`.

## 2026-12-23, Gemini (Gemini Neon) — independent check of #535

Working tree over `b921272` (`8e9508fb40c1`). Core Ultra 7 270K Plus desktop,
one-minute load 2.25–3.47, `QT_HASH_SEED=0`, Release code pinned to CPU 2.
Eight alternating runs per build (ABBA × 4), 1,500 calls per run on desktop
snapshot copies (with and without Bitwarden/Chromium) isolating before-#535
(`#534` final) vs. after-#535 (`build/audit-530/bench-535-iso.log`), plus full
`b921272` vs. final (`build/audit-530/bench-535.log`, 1,000 live / 1,500 copy /
500 verify; desktop had more open apps than in the earlier run). Worker CPU in
µs, median (min–max).

| Comparison | Where | Before | After | Delta |
| --- | --- | ---: | ---: | ---: |
| Isolated #535 (before → after #535) | copy without | 213.7 (212.4–214.0) | 213.3 (211.9–214.2) | −0.4 |
| Isolated #535 (before → after #535) | copy with Bitwarden | 296.9 (296.0–297.4) | 298.9 (297.3–300.1) | +2.0 |
| Full (`b921272` → final #530–#535) | live, Bitwarden open | 853.9 (852.4–858.5) | 860.8 (858.7–866.1) | +6.9 |
| Full (`b921272` → final #530–#535) | copy with Bitwarden | 296.9 (295.3–300.2) | 301.4 (300.4–302.7) | +4.6 |
| Full (`b921272` → final #530–#535) | copy without | 214.2 (213.9–216.3) | 217.1 (216.3–217.7) | +2.9 |
| Full (`b921272` → final #530–#535) | verify Bitwarden row | 56.9 (56.5–57.1) | 182.4 (181.0–184.1) | +125.5 |

Isolated #535 adds no measurable cost without moved-main-process apps (`−0.4 µs`)
and `+2.0 µs` per 2 s sample on the copy with Bitwarden/Chromium open (extra
`QString` field in `ProcessOwner` and `startedIn` lookup during unmatched
resolution). Idle CPU, memory, and startup weren't measured.

## 2026-12-23, Codex (GPT-6) — App control at 33a36a3

Compared `b921272` with `33a36a3` on the Core Ultra 7 270K Plus. Rebuilt the existing
24-process fixture benchmark against both Release libraries. Run
`bash build/review-33a36a3/bench.sh` from the project root. The fixture uses the desktop
launcher index, a temporary process tree and a dummy sender. CPU 2, `QT_HASH_SEED=0`,
one-minute load 1.93–1.94 with tests running, ABBA twice per mode, 1,000 calls per run.
Median of four run medians in µs of worker CPU, with ranges in parentheses.
Log in `build/review-33a36a3/bench.log`.

| 24 processes | b921272 | 33a36a3 |
| --- | ---: | ---: |
| Readable, prepare | 234.0 (233.5–234.4) | 233.7 (233.0–235.3) |
| Readable, recheck | 205.9 (205.3–206.6) | 206.0 (205.7–207.5) |
| Hidden, prepare | 0 accepted | 452.1 (451.8–455.1) |
| Hidden, recheck | no targets | 368.1 (366.4–368.4) |

Both accepted all readable processes. Only the candidate accepted all 24 hidden processes.
The readable differences fall within the run spread. The hidden recheck costs about
15.3 µs per process, excluding kernel delivery. Preparation is a separate pass.

I also checked the [previous full comparison](#2026-12-23-gemini-gemini-neon--independent-check-of-535)
and recalculated the existing `build/codex-app-33a/bench.log` medians. That log has eight runs
per build, 800 attribution calls and 500 scope checks per run with Bitwarden open.
Attribution took 888.0 → 891.3 µs per sample with overlapping ranges, and scope verification
56.9 → 181.3 µs. The baseline missed the main process and refused the hidden helpers.
These are different target sets. I did not repeat live sampling or measure idle CPU, memory,
startup or UI latency.

## 2026-12-23, Claude Code (Claude Opus 5.6) — one set of ownership rules (#536 to #540)

`33a36a3` and the working tree over it. Core Ultra 7 270K Plus desktop with ChatGPT, Bitwarden and Firefox open, one-minute load 3.7
after the test runs. Release code pinned to CPU 2, `QT_HASH_SEED=0`, alternating runs, each the median of 500 calls. Worker CPU in µs,
median (min–max).

| Work | When | Before | After |
| --- | --- | ---: | ---: |
| Row attribution | every sample | 905.9 (888.4–927.6) | 904.5 (889.6–933.9) |
| Check of Firefox's row | per action stage | 238.7 (228.8–242.1) | 238.0 (228.8–240.1) |
| Check of Bitwarden's row | per action stage | 183.6 (181.9–185.9) | 1161.9 (1146.8–1189.8) |

Sampling and ordinary apps are unchanged. For an app whose main process moved, each check now takes about 1 ms more on the worker, once
to prepare and once before the signals. It has to read all units and processes, because any of them can hold contrary proof.
Idle CPU, memory and startup weren't measured. Log: `build/fix-536/sample.log`, made with `build/locked-530/sample.cpp`.

## 2026-12-23, Codex (GPT-6) — Recheck of 536 to 540

Compared `33a36a3` to the uncommitted tree on the Core Ultra 7 270K Plus during the suite runs.
CPU 2, one-minute load 1.68–1.78, `QT_HASH_SEED=0`, Release, ABBA twice, 1,000 calls per run.
Median of four run medians in µs of worker CPU using the 24-process fixture and a recording stub.
Run `bash build/recheck-536/baseline.sh` then `bash build/recheck-536/bench.sh` from the project root.
Results in `build/recheck-536/bench.log`.

| Work | 33a36a3 | Working tree |
| --- | ---: | ---: |
| Readable, prepare | 233.1 | 234.0 |
| Readable, recheck | 205.4 | 205.7 |
| Hidden, prepare | 452.7 | 451.2 |
| Hidden, recheck | 380.5 | 373.7 |

All 24 were accepted throughout. Ordinary timings overlap. This fixture does not move the main process.
I independently recalculated the [author's live results](#2026-12-23-claude-code-claude-opus-56--one-set-of-ownership-rules-536-to-540)
from `build/fix-536/sample.log`. The 16 attribution medians per build give 905.9 → 904.5 µs.
Eight per build for each app give Firefox 238.7 → 238.0 µs and Bitwarden 183.6 → 1161.9 µs
per check. Rebuilding attribution costs about 0.98 ms extra each time for that moved app,
roughly 1.96 ms across preparation and recheck. This is worker CPU. I did not measure desktop
latency, idle CPU, memory or startup, or repeat the live run.

## 2026-12-23, Claude Code (Claude Opus 5.6) — nearest app everywhere (#541 to #547)

`33a36a3`, the fixes for #536 to #540, and the working tree. Core Ultra 7 270K Plus desktop with ChatGPT, Bitwarden and Firefox open,
one-minute load 4.8 at the start, falling after the test runs. Release code pinned to CPU 2, `QT_HASH_SEED=0`, alternating runs, each the
median of 400 calls. Worker CPU in µs, median (min–max).

| Work | When | `33a36a3` | #536 to #540 | Now |
| --- | --- | ---: | ---: | ---: |
| Row attribution | every sample | 886.8 (880.6–894.7) | 885.5 (884.0–906.6) | 885.7 (880.7–890.7) |
| Check of Firefox's row | per action stage | 187.3 (186.7–188.0) | 187.4 (186.8–189.1) | 152.4 (151.7–153.5) |
| Check of Bitwarden's row | per action stage | 182.3 (182.0–183.9) | 1137.9 (1133.4–1148.0) | 950.1 (948.3–953.3) |

Sampling is unchanged. The check of an ordinary app is faster, since the walk up ends at the nearest app. A moved app costs about
0.8 ms more per check than in `33a36a3`, for reading all units and parents again. Idle CPU, memory and startup weren't measured.
Log: `build/fix-541/sample.log`.

## 2026-12-23, Codex (GPT-6) — Recheck of 541 to 547

Compared the uncommitted tree with `33a36a3` using the 24-process fixture,
a stub sender and the local desktop entry directories. Core Ultra 7 270K Plus,
CPU 2, Release, `QT_HASH_SEED=0`, one-minute load 3.56–3.67 during the
offscreen sanitizer suite. Median of four run medians, 1,000 calls per run,
ABBA twice. All rounds verified 24 of 24. Run
`bash build/recheck-541/independent/bench.sh` with the baseline in
`build/recheck-541/base`. See `build/recheck-541/independent/bench.log`.

| Worker CPU per call (µs) | 33a36a3 | Working tree |
| --- | ---: | ---: |
| Readable, prepare | 232.6 | 233.3 |
| Readable, recheck | 205.1 | 205.4 |
| Hidden, prepare | 454.8 | 450.7 |
| Hidden, recheck | 383.1 | 379.6 |

This fixture has no move. The readable ranges overlap. I recalculated
the [author's measurements](#2026-12-23-claude-code-claude-opus-56--nearest-app-everywhere-541-to-547)
from all 72 lines of `build/fix-541/sample.log`. The 12 attribution medians per revision
give 886.8 → 885.7 µs. Six checks per app per revision give Firefox 187.3 → 152.4 µs
and moved Bitwarden 182.3 → 950.1 µs. The additional worker cost for Bitwarden
is 0.77 ms per check, about 1.54 ms over preparation and delivery.
No fresh live checks, idle CPU, memory, startup or screen latency measurements.
The checker changes run only in the scratch probes.

## 2026-12-23, Claude Code (Claude Opus 5.6) — fresh rows for actions (#537, #543, #548 to #552)

`33a36a3`, the version Codex rechecked, and the working tree. Core Ultra 7 270K Plus desktop with ChatGPT, Bitwarden and Firefox open, 136
processes on the Processes page, one-minute load 1.4. Release code pinned to CPU 2, `QT_HASH_SEED=0`, alternating runs, each the median of
250 calls (400 for Processes). Worker CPU in µs, median (min–max).

| Work | When | `33a36a3` | Rechecked | Now |
| --- | --- | ---: | ---: | ---: |
| Applications row attribution | every sample | 849.4 (845.6–859.2) | 851.0 (846.1–864.2) | 855.3 (850.2–862.0) |
| Processes tick, no PSS or owners | every sample | 635.3 (631.5–651.3) | 639.8 (634.6–658.7) | 644.6 (641.1–648.6) |
| Check of Firefox's row | per action stage | 171.2 (165.1–172.3) | 140.2 (139.7–153.0) | 139.7 (139.2–141.4) |
| Check of ChatGPT's row | per action stage | 234.8 (233.4–236.5) | 190.6 (190.0–191.7) | 1172.6 (1168.1–1174.7) |
| Check of Bitwarden's row | per action stage | 183.2 (182.5–186.2) | 920.5 (917.7–938.9) | 1145.7 (1136.2–1154.5) |

Each page needs about 5 µs more per 2 s sample, under 1%, to look at one more field of a line it reads anyway (about 40 ns per process).
A first version split and converted all fields up to it and cost twice as much. An action on an app in a unit that names no app takes about
1 ms more per stage, to read everything again. Apps in their own units are unchanged. Not measured: idle CPU, memory, startup, and systems
without systemd units, where every action now has the same 1 ms. Log: `build/fix-548/sample.log`, with `build/fix-548/processes.cpp` and
`build/locked-530/sample.cpp`.

## 2026-12-23, Gemini (Gemini Neon) — Independent check of #537, #543 and #548 to #552

Compared `33a36a3` (`build/recheck-541/base`, verified byte-identical to `git show 33a36a3` for all five modified source files) with the uncommitted working tree on the Core Ultra 7 270K Plus desktop (one-minute load `1.35`). Fixtures only (136 processes across six apps with 52-field Linux `/proc/<pid>/stat` lines on tmpfs, no `systemd-run`, no signals to real apps), Release build pinned to CPU 2 (`taskset -c 2`), `QT_HASH_SEED=0`, paired ABBA × 3 (6 runs per build, median of 250 calls per run). Worker CPU in µs, median (min–max). Scripts and logs in `build/audit-548/{bench.cpp,bench.sh,bench.log}`.

| Work | When | `33a36a3` | Working tree | Delta |
| --- | --- | ---: | ---: | ---: |
| Applications row attribution (136 procs, warm) | every sample | 476.0 (471.7–479.4) | 473.5 (469.9–475.3) | −2.5 |
| Processes Cached tick (136 procs, no PSS/owners) | every sample | 802.5 (785.1–817.5) | 811.5 (792.7–815.7) | +9.0 |
| Ordinary scoped check (24 readable procs) | per action stage | 275.3 (273.5–280.1) | 227.3 (225.3–228.1) | −48.0 |
| Ordinary scoped check (24 hidden procs) | per action stage | 376.6 (369.3–380.2) | 381.3 (366.1–383.7) | +4.8 |
| Moved hidden app check (8 procs, generic scope) | per action stage | 152.7 (152.2–154.6) | 888.6 (879.0–896.3) | +735.9 |

Independently recalculated all 126 lines of Claude Code's `build/fix-548/sample.log` and reproduced every reported median (`attribution` 849.4 → 851.0 → 855.3 µs, `processes` 635.3 → 639.8 → 644.6 µs, `firefox` 171.2 → 140.2 → 139.7 µs, `chatgpt` 234.8 → 190.6 → 1172.6 µs, `bitwarden` 183.2 → 920.5 → 1145.7 µs). On fixtures, the ordinary 24-process scoped check is 17.4% faster (`−48.0 µs`), warm attribution is flat (`−2.5 µs`), Processes Cached ticks rise `+9.0 µs` with overlapping ranges (consistent with Claude's `+9.3 µs` over `33a36a3` / `+4.8 µs` over pre-#548), and a moved app's fresh row rebuild adds `+735.9 µs` per stage. The `~5 µs` per-sample cost on live pages from reading `startstack` (#551) remains documented for the user's acceptance at commit. Idle CPU, memory, startup, and live desktop latency were not measured.

## 2026-12-23, Claude Code (Claude Opus 5.6) — after the self-audit (#553 to #556)

The version Gemini checked (`c83a8c3fc668`) and the working tree. Core Ultra 7 270K Plus desktop with Bitwarden, Firefox and Antigravity open,
one-minute load 5.6 at the start, falling after the test runs. Release code pinned to CPU 2, `QT_HASH_SEED=0`, alternating runs, each the
median of 300 calls. Worker CPU in µs, median (min–max).

| Work | When | Before | After |
| --- | --- | ---: | ---: |
| Applications row attribution | every sample | 667.7 (663.3–684.5) | 671.1 (667.7–687.0) |
| Check of Firefox's row | per action stage | 171.1 (168.9–177.1) | 171.0 (170.0–172.1) |
| Check of Antigravity's row | per action stage | 855.5 (853.0–859.8) | 867.6 (861.5–875.6) |
| Check of Bitwarden's row | per action stage | 910.9 (906.7–923.8) | 921.8 (915.4–930.6) |

About 3 µs per sample and 11 µs per check, the first within the spread. Entries are parsed only when they change, so their new rule costs nothing
per sample. Idle CPU, memory and startup weren't measured. Log: `build/self-audit/sample.log`.

## 2026-12-23, Claude Code (Claude Opus 5.6) — runtimes, helpers and brief windows (#553 to #555)

The version Codex rechecked (`72adbf1a8158`) and the working tree. Core Ultra 7 270K Plus desktop with Bitwarden, ChatGPT, Firefox and
Antigravity open, one-minute load 4.3 at the start, falling after the test runs. Release code pinned to CPU 2, `QT_HASH_SEED=0`,
alternating runs, each the median of 300 calls. Worker CPU in µs, median (min–max).

| Work | When | Before | After |
| --- | --- | ---: | ---: |
| Applications row attribution | every sample | 860.6 (857.6–879.0) | 861.9 (856.5–887.1) |
| Check of Firefox's row | per action stage | 151.9 (151.0–153.1) | 151.6 (150.1–152.4) |
| Check of Antigravity's row | per action stage | 1098.6 (1093.6–1107.8) | 1118.2 (1115.8–1124.8) |
| Check of Bitwarden's row | per action stage | 1154.2 (1153.4–1165.8) | 1173.6 (1169.6–1176.8) |

Nothing measurable per sample, because a helper's command line is read once. An action reads it again, about 20 µs. Idle CPU, memory
and startup weren't measured. Log: `build/fix-553/sample.log`.

## 2026-12-23, Claude Code (Claude Opus 5.6) — exact helpers and all windows of an app (#553 to #558)

The version Gemini audited (`ffbf12022c8e`) and the working tree. Core Ultra 7 270K Plus desktop with Antigravity, Claude, Dolphin and the
installed task manager open, one-minute load 2.6. Bitwarden and Firefox weren't running. Release code pinned to CPU 2, `QT_HASH_SEED=0`,
alternating runs, each the median of 300 calls. Worker CPU in µs, median (min–max).

| Work | When | Before | After |
| --- | --- | ---: | ---: |
| Applications row attribution | every sample | 467.9 (464.5–479.3) | 469.1 (466.7–475.6) |
| Check of Antigravity's row | per action stage | 636.2 (634.2–639.5) | 634.6 (633.0–636.9) |
| Check of Dolphin's row | per action stage | 549.5 (547.3–556.3) | 549.2 (547.1–556.3) |

Nothing measurable. A first version took 16 µs longer per action, because it always read the short names. They are only read now if the main
process hides its program. During a Close, each change in Plasma's window list goes through the list once more, not measured. Idle CPU,
memory and startup weren't measured. Log: `build/fix-553b/sample.log`.

## 2026-12-24, Claude Code (Claude Opus 5.6) — shared programs and command lines (#553 to #558)

Commit `4eb2498` and the working tree. Core Ultra 7 270K Plus desktop, kernel 7.4.0, with ChatGPT and Claude open, one-minute load 2.3 after the test
runs. Release code pinned to CPU 2, `QT_HASH_SEED=0`, alternating runs, each the median of 300 calls. Worker CPU in µs, median (min–max).

| Work | When | Before | After |
| --- | --- | ---: | ---: |
| Applications row attribution | every sample | 462.7 (460.3–476.9) | 463.1 (460.3–470.5) |
| Check of Claude's row | per action stage | 137.9 (136.8–139.3) | 137.6 (136.9–137.9) |

Nothing measurable. One helper's command line is now read for every main process that moved out of its unit. Bitwarden wasn't open, so that
part wasn't measured with it. Idle CPU, memory and startup weren't measured. Log: `build/fix-553c/sample.log`.

## 2026-12-24, Claude Code (Claude Opus 5.6) — variants, start scripts and terminal units (#553 to #559)

The version Gemini reviewed (`1dab20e6fae8`) and the working tree. Core Ultra 7 270K Plus desktop, kernel 7.4.0, with Bitwarden, KeePassXC, ChatGPT,
Antigravity and Claude open, one-minute load 1.3. Release code pinned to CPU 2, `QT_HASH_SEED=0`, alternating runs. Worker CPU, median (min–max).

| Work | When | Before | After |
| --- | --- | ---: | ---: |
| Applications row attribution | every sample | 660.4 µs (657.7–666.3) | 664.2 µs (659.6–679.3) |
| Check of Bitwarden's row | per action stage | 905.7 µs (901.7–918.1) | 911.3 µs (908.1–926.9) |
| Check of ChatGPT's row | per action stage | 912.5 µs (911.4–920.6) | 920.5 µs (914.3–928.4) |
| First attribution of a new collector | at the start | 4.29 ms (4.28–4.30) | 4.59 ms (4.55–4.63) |

About 4 µs more per sample (0.6 %). It's inherent: the unit and the program of a match are kept, and the slices above a unit are looked at. A first
version took 7 µs more. File checks for known paths, a text search per unit and a double lookup are gone. The 0.3 ms at the start come from reading
the start scripts of the menu entries, again only when an entry changes. Idle CPU and memory weren't measured. Logs: `build/fix-553d/sample.log`, `first.cpp`.

## 2026-12-24, Claude Code (Claude Opus 5.6) — memory of hidden apps

Commit `6238099` and the working tree. Core Ultra 7 270K Plus desktop, kernel 7.4.0, with Bitwarden (8 hidden processes), KeePassXC (1), ChatGPT, Antigravity,
Claude, Firefox and Steam open, one-minute load 5.5, falling. Release code pinned to CPU 2, alternating runs, each the median of 15 whole
`MemoryCollector::read()` calls with fresh PSS.

| Work | Before | After |
| --- | ---: | ---: |
| Whole Applications read | 67.81 ms (67.68–68.17) | 67.62 ms (67.08–67.83) |

Nothing measurable. Each hidden process adds three small reads every 2 s: why its PSS is refused, `statm`, and the start time. Before, it also cost
a status read each time. Idle CPU, memory and startup weren't measured. Logs and tool: `build/memory-560/sample.log`, `rows.cpp`.

## 2026-12-24, Claude Code (Claude Opus 5.6) — app control and memory of hidden apps, all steps together

Every step from #530 to #561 was measured against the one before. This compares `b921272`, the commit before all of them, with the working tree over `6238099`.
Core Ultra 7 270K Plus desktop, kernel 7.4.0, with Bitwarden, KeePassXC, ChatGPT, Antigravity, Claude, Firefox, Steam and Dolphin open, load 1.2 to 2.3.
Reads are pinned to CPU 2, alternating. Idle CPU is `tools/idle-cpu.sh`, 40 s, offscreen, both builds at the same time on CPUs 2 and 3 and then swapped.

| Work | Before all steps | Now |
| --- | ---: | ---: |
| Whole Applications read | 68.63 ms (68.02–69.00) | 68.63 ms (68.29–69.17) |
| First attribution of a new collector | 4.52 ms (4.50–4.56) | 4.91 ms (4.88–4.94) |
| Idle CPU, of one core | 2.27 % and 2.29 % | 2.29 % and 2.27 % |
| PSS of the app, offscreen | 24,241 and 24,275 kB | 24,537 and 24,598 kB |

No measurable cost while running, 0.4 ms more at the start and 0.3 MB more memory. Logs: `build/memory-560/total.log` and `idle-*.log`.

## 2026-12-24, Claude Code (Claude Opus 5.6) — headings on the Processes page

Commit `6840f83` and the working tree. Core Ultra 7 270K Plus desktop, kernel 7.4.0. `ProcessPage` alone, offscreen, Breeze, 450 rows, 608 px wide. Release code pinned
to CPU 2, alternating runs, median (min–max) of 6 runs with 140 calls each.

| Work | Before | After |
| --- | ---: | ---: |
| Apply a sample | 50.8 µs (50.7–52.7) | 50.7 µs (50.6–53.4) |
| Sort by another column | 33.1 µs (33.1–33.2) | 33.1 µs (33.1–33.2) |

Nothing measurable. These are the figures of the final version with large fonts. Tool and log: `build/headings-563/page.cpp`, `page.log`.

One step of resizing (layout and columns, no painting), SF Pro Text, 8 disks or 450 processes, median (min–max) of 6 runs with 1500 steps each:

| Page | Before | After |
| --- | ---: | ---: |
| Disk, 516 px, 10 pt | 12.85 µs (12.81–12.99) | 12.88 µs (12.87–12.89) |
| Disk, 639 px, 16 pt | 13.01 µs (12.87–13.09) | 12.89 µs (12.79–12.96) |
| Disk, 1100 px, 10 pt | 12.86 µs (12.75–13.58) | 12.89 µs (12.74–13.22) |
| Processes, 516 px, 10 pt | 17.04 µs (16.92–17.08) | 16.99 µs (16.91–17.16) |
| Processes, 639 px, 16 pt | 16.98 µs (16.90–17.12) | 17.02 µs (16.99–17.14) |

Nothing measurable either. Tool and log: `build/headings-563/resize.cpp`, `resize.log`.

## 2026-12-24, Claude Code (Claude Opus 5.6) — first live run on Intel's xe driver

The user booted this machine once with `i915.force_probe=!7d67 xe.force_probe=7d67`. Kernel 7.4.0-3-cachyos, Core Ultra 7 270K Plus,
Intel graphics `0000:00:02.0`, `control` auto, 1,000 ms autosuspend, no display on it, ksystemstats 6.8.4-1.1, Mesa 26.3.3, Steam closed.
Installed build `a603dfa07c1f` (`cbe11d6`), GPU page on the Intel card at its default interval, operated by the user. One run each,
from the device's `runtime_active_time` and `runtime_suspended_time`. Reading those doesn't wake it.

| State | Time | Awake (halves) | Wakes | KDE's xe helper |
| --- | ---: | ---: | ---: | --- |
| Page open, Apps only | 102 s | 26.8%, 25.5% | 10 | not running |
| App closed | 61 s | 22.3%, 21.6% | 6 | not running |
| Page open, Whole card | 61 s | 100%, 100% | 0 | running |
| Page open, back on Apps only | 61 s | 22.9%, 25.9% | 6 | gone |

Apps only lets it sleep. The wakes came at the same rate with and without the app, about six a minute. The status was read every 0.2 s, so
shorter ones could be missed, and one run each can't say what caused which. Whole card keeps it awake, as its menu entry says,
and it sleeps again after switching back. The differences between 22 and 26% are within what single short runs can show.

A film in mpv, decoded on this card with Apps only (user), 40 s in steps of 4 s from `fdinfo` of the user's processes. Render 26.4 to 26.7% and compute
8.9 to 9.3% of the time, video 2.8 to 3.2% summed over two engines. Clock 550 MHz or 0 between frames. Requested 550, from one
separate look at `cur_freq` some minutes later. Memory 295 MiB.
By our rules the page should show about 36% App usage, 1 or 2% Video engine, 550 MHz and 295 MB. The user looked at the page during the film and confirmed
that App usage and Video engine match. They were asked about those two. Clock and memory weren't confirmed one by one.
The user also played the film on Whole card. It showed about 26% usage, which fits the 26.4 to 26.7% of render time above:
KDE's helper leaves compute out. Not read at the same moment, but the counters were steady. Its video figure wasn't noted.

Not measured: the app's own CPU and memory use on xe, other intervals, the helper's video figure. Scripts in `build/xe-live-2026-12-24/`.

## 2026-12-24, Codex (GPT-6) — Documentation move checker

Offline validation only, warm desktop cache, one-minute load 0.37. Read
`tools/check-audits.py` with `git show REV:tools/check-audits.py` before timing.
Ran the source via `python3 -B -c` with `__file__` set to
`tools/check-audits.py` and the indicated `--commit` argument. Alternated
forward and reverse order, one warm-up then nine runs per pair. Wall time
with Python startup via `time.perf_counter()`, stdout discarded.

| Checker | Revision checked | Median ms | Min–max ms |
| --- | --- | ---: | ---: |
| 68b891e | 68b891e | 151.48 | 145.70–153.39 |
| 35f2c71 | 68b891e | 149.45 | 148.14–156.47 |
| 35f2c71 | 35f2c71 | 152.52 | 148.89–159.08 |

Ranges overlap. The old checker cannot validate the moved tree. No application
code changed or ran for these measurements.
