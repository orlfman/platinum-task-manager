# Hand-off: cut idle CPU

Written 2026-12-02 by Claude Code (Claude Opus 5.5) for Codex, at the user's
request. Read `AGENTS.md` first, especially **Goals → Primary goal** and
**Performance rules**: this task is exactly what they are about.

## The problem

With the window open and nothing changing, Platinum Task Manager uses about
3–5% of one CPU core. A task manager should be close to invisible in its own
process list. Get the idle cost down as far as it can go without giving up
stability, correctness, or accuracy.

## What is already measured (2026-12-02, `111a88a`)

`tools/idle-cpu.sh build/release/platinum-task-manager 60 2`, offscreen, 2 s
sampling, about 580 processes on the system, the user's usual apps open
(Firefox, Claude desktop, ChatGPT, Antigravity, Kwi, ffmpeg-converter-gtk, …):

| Thread | User | Kernel |
| --- | --- | --- |
| GUI thread (model update, layout, painting) | 0.02–0.03% | 0.00% |
| Sampling worker (`Thread (pooled)`) | 0.05–0.07% | **3.4–5.2%** |

So the cost is almost entirely **kernel time in the sampler**, not painting
and not our own parsing. It moves with what the user has open (3.4% in one
run, 5.2% in another).

Under `strace -f -T` (6,387 traced calls over about 8 samples):

- `read` of `/proc/<pid>/smaps_rollup`: **95.3%** of all traced syscall time.
  About 97 PIDs per sample (every process in the user's app scopes), roughly
  68 ms of reads per sample under strace.
- Everything else (cgroup walks, `cgroup.procs`, `meminfo`, `/proc/<pid>/stat`,
  desktop files) is under 1% each.
- The cost per PID scales with the process's memory, because the kernel walks
  its page tables to compute PSS. Top ten per sample: Firefox content process
  (RSS 986 MB) 5.5 ms, Firefox main (1.55 GB) 5.2 ms, claude-desktop (740 MB)
  4.1 ms, then ChatGPT, Antigravity, ffmpeg-converter, claude, more Firefox
  content processes at 2–2.7 ms each.

The reads happen in `MemoryCollector::read()` (`systemdata.cpp`, the loop over
`groups`): one `smaps_rollup` per PID per sample. PSS feeds each app row and
`appNonFileTotal` (Σ PSS − Pss_File), which the **system row** subtracts from
used memory. Why PSS and not `memory.current`: see the theme repo's
`docs/ABOUT-THIS-COMPUTER-PLAN.md` → "App list and memory" (page cache made
`memory.current` read 2.47 GiB against 1.9 GiB PSS for Firefox).

## Directions to evaluate (none decided)

Measure before choosing. Anything that changes what number the user sees, or
how fresh it is, is the **user's decision**: write up the options with their
cost and accuracy effect and ask.

1. **Skip unchanged processes.** `/proc/<pid>/statm` and `/proc/<pid>/stat`
   are cheap (counters, no page-table walk). If a process's resident size and
   CPU time haven't changed since the last sample, reuse its cached PSS. Catch:
   PSS also changes when *another* process maps or unmaps pages it shares, so
   a cached value can drift. Bound it with a forced refresh every N samples or
   on any process exit in the group, and say how large the drift can get
   (measure it).
2. **Split cadence.** Keep the cheap numbers (meminfo, swap, the process list)
   at 2 s and refresh PSS less often, or one app group per tick in rotation.
   Rotation spreads the cost but doesn't cut the total; a longer PSS interval
   does. Both change freshness (user decision).
3. **Different metric from the cgroup.** `memory.stat` per app scope is O(1)
   per cgroup (anon, file, shmem counters). It's a different number from PSS
   (no sharing split; file pages need care) and a different system-row
   formula. Only with the user's OK, and compare the values on real apps.
4. **Do less when nobody's looking at it.** Sampling already pauses when the
   window is hidden, minimized, or not exposed. Check whether partly covered
   windows or rows scrolled out of view could skip work.

Probably not worth it: making the parser faster (user time is about 0.05%),
or reading `smaps_rollup` in parallel (same kernel work, more cores).

Also check, but don't expect much: per-sample allocations in the collector
(`QDir`, `QString` paths per PID, `QSet` and `QHash` rebuilt every sample).
They're user time, which is already tiny.

## Constraints

- **Accuracy:** values stay correct and labeled. If PSS gets cached or
  replaced, the UI and docs say what the number is. Partial readings (exited
  or unreadable processes) keep working (`row.partial`).
- **Correctness:** PID reuse (compare start time from `stat` field 22 before
  reusing a cached value), processes exiting between reads, cgroup changes
  between samples.
- **Tests:** extend `tests/systemdata-test.cpp` fixtures (they use a fake
  `/proc` tree under a temporary root). Any cache needs tests for reuse,
  invalidation, PID reuse and forced refresh.
- No root, no new dependencies, nothing that wakes devices.

## How to measure

- **Idle, whole process and per thread:** `tools/idle-cpu.sh <binary> [secs]
  [cpu]`. It gives the instance its own `WAYLAND_DISPLAY` and kills it on exit
  (see `docs/PERFORMANCE.md` for why that matters: a leftover instance once
  hid the user's window). Compare builds in one session, side by side on
  different P-cores (e.g. 2 and 3), then swap cores once; idle numbers vary
  by about ±0.5 points between rounds and with what's open.
- **Which files cost what:** `kernel.yama.ptrace_scope` is 1, so strace can't
  attach to a running process. Launch it under strace instead:
  `WAYLAND_DISPLAY=ptm-strace QT_QPA_PLATFORM=offscreen timeout 16 strace -f -T
  -e trace=openat,read,pread64,getdents64 -o out.txt <binary>`, then sum
  `<time>` per path (map fds from `openat`).
- **perf:** `perf_event_paranoid` is 2, so user space only (`-e cycles:u
  --user-callchains`). Kernel time can't be profiled; strace timings and
  `stime` are the tools for it.
- **Freshness/accuracy of any cache:** log, for a few minutes of normal use,
  cached PSS against a fresh read for the same PIDs and report the maximum
  and typical difference per app.
- Record everything in `docs/PERFORMANCE.md` (before/after table, machine
  state, open apps, limits).

## Done means

- Idle CPU measured before and after with `tools/idle-cpu.sh`, same session,
  and recorded. Target: as low as the accuracy rules allow; say what's left
  and why.
- Accuracy effect measured and stated. Any change in what the user sees was
  approved by the user first.
- Tests cover the new behavior; Release with `-Wall -Wextra` clean; ctest
  passes in Release and ASan/UBSan **with leak checking on**.
- `AUDIT.md`, `PLAN.md` status, `CHANGELOG.md` updated per `AGENTS.md`;
  Claims row `data` set while working and cleared at the end.
- No leftover test instances (`pgrep -af platinum-task-manager`).
- Commit and push only when the user asks.
