# Hand-off: Processes page step 1, the data layer

Written 2026-12-08 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request. Build **step 1 only** of `docs/PLAN-PROCESSES-PAGE.md`,
the data layer, then stop and hand back to the user. If something can't
work as written, stop and ask.

The plan (`d0812bf`, decision 29) adds a Processes page directly under
Applications. Step 1 builds everything the page will read, with **no UI
changes and nothing wired in.** Step 2 is the page, and step 3 the
actions (Ask to Quit, End Process, Show Command Line, critical
detection).

Privacy is a hard requirement. Command lines can hold secrets.
**Never** print, log or store command-line text in output, tests or
docs, and **never** read `environ`.

## Read first

1. `AGENTS.md`:
   - **Performance rules** (no idle work, the Startup rule);
   - **Accuracy rules** (CPU deltas, PID reuse, the process-control
     rule);
   - **Reference projects** and their licensing rules;
   - **Checks**, **Legal**.
2. `docs/PLAN-PROCESSES-PAGE.md`, all of it. Sections **1**, **2**
   (choices 1, 2, 6 and 7), **4** and **9** are this step. Section 6 has
   the measurements.
3. `AUDIT.md`:
   - #148–#154, with Gemini's reference notes (htop, KDE System
     Monitor, Mission Center, procps) and my review and revision
     entries;
   - the "staggered PSS reads" entry;
   - #5 and #6 (PSS cache and access re-checks);
   - #131 and #135 (the identity cache and attribution).
4. Code at `d0812bf`:
   - `systemdata.{h,cpp}`:
     - `MemoryCollector` (`systemdata.h:136`), `read()` (`:150`), and
       its PSS cache and reuse rules;
     - `CachedProcessIdentity` (`:204`) and `m_processIdentities`
       (`:248`), keyed by PID, start time and comm hash;
     - `processStatSample()` (`systemdata.cpp:1513`), which drops
       zombies;
     - `processExe()` (`:1580`);
     - `cpuInterval()` (`:1153`) and the Applications CPU method;
     - the attribution code (`cgroupApps()`, `attributeProcesses()`,
       `launcherOwner()`, the step 1 move rule).
   - `memorysize_p.h`, and `tests/systemdata-test.cpp` for the fixture
     style.
   - `tools/memory-sample-bench.cpp`, `sample-bench_p.h` and
     `allocation-counter_p.h`.

## What to build

**A process collector** (`procdata.{h,cpp}` in `about-system-data`).
Design the API for step 2's page:
- **Snapshot:** a list of the user's processes, each with:
  - PID and start time;
  - the display name, and the program path when readable;
  - status, from the full state table (plan section 4);
  - threads;
  - CPU percent, or "not yet" after a seed;
  - memory: PSS, marked RSS, or hidden, with the reason;
  - the owning app's ID, if any.
- **Which processes:**
  - `/proc/<pid>` with `st_uid == getuid()`, checked before opening
    anything inside;
  - kernel threads (`PF_KTHREAD`) skipped;
  - setuid-root programs excluded by the owner rule;
  - zombies kept;
  - processes that vanish mid-walk skipped quietly.
- **`stat` parsed once:**
  - the state, parent, threads, `utime + stime` and start time;
  - RSS from field 24 × the page size;
  - zombies included, which `processStatSample()` drops, so add an
    option or a separate parser;
  - no `statm`.
- **CPU:**
  - the Applications method, per `(pid, start time)`;
  - against a system CPU sample the caller passes in (step 2 captures
    `/proc/stat` first);
  - clamped, with a rollback guard;
  - lifetime ticks for processes born in the interval;
  - "not yet" until a regular tick after a seed.
- **Memory:**
  - `smaps_rollup` PSS;
  - `EACCES` or `EPERM` gives marked RSS;
  - `ESRCH` hides the value, and never marks it as locked;
  - `ENOENT` means the process exited.
- **The PSS cache:**
  - per `(pid, start time)`;
  - re-check access with an open on cached ticks, and re-check the start
    time after a read (#5, #6).
- **Staggered reads** (choice 7):
  - The collector takes "full sweep" or "half N".
  - A half covers PIDs with `pid & 1 == N`.
  - A new process is read on its first tick whatever its half.
  - A full sweep reads everyone.
  - Step 2 decides when to ask for which.
- **Name** (plan section 4):
  - `comm`;
  - `cmdline[0]`'s base name when it starts with `comm` and extends it;
  - otherwise the executable's base name with " (deleted)" stripped;
  - handle `/proc/self/exe`, a leading `-` and space-flattened command
    lines;
  - keep `PR_SET_NAME` names;
  - zombies and empty command lines use `comm`;
  - no `argv[1]` guessing.

  Read the command line with a bounded read (4 KiB) **only to work out
  the name**. Keep the derived name, never the text.
- **The name and path cache,** keyed by `(pid, start time, comm hash)`.
  Steady ticks read no executables and no command lines.
- **The owning app:** an **attribution-only** entry on `MemoryCollector`
  that returns process-to-app ownership, using:
  - the cgroup inventory, the desktop entries and the launcher index;
  - the shared identity cache;
  - the step 1 move rule.

  It does no `smaps_rollup`, `/proc/swaps` or `cpu.stat` work. It must
  agree with what `read()` attributes. **Ask first** if `systemdata.*`
  needs changes beyond adding this entry.
- **Command-line reader for the dialog** (choice 6, used in step 3):
  - one bounded read (4 KiB);
  - invalid UTF-8 replaced;
  - control and bidirectional characters stripped;
  - elided past 512 characters;
  - returned as text for the dialog only, never cached or logged.
- **Seams:** the `/proc` root (fixtures), the uid, the page size and the
  clock.

## Traps

- **Privacy:**
  - No command-line text in any output, log, test assertion message,
    bench output or doc.
  - Test fixtures use made-up command lines.
  - Never read `environ`.
- **No idle work and no startup work.** Nothing runs until the page
  calls it in step 2.
- **Don't change Applications.** `MemoryCollector::read()`, its PSS
  cadence and attribution behave exactly as at `d0812bf`, and all its
  tests pass unchanged.
- **Accuracy:**
  - `utime + stime` only;
  - PID reuse handled by start time;
  - an `exec` handled by the comm hash;
  - zombies never shown as locked.
- **Tests change on purpose, never loosened.**

## Tests

Fixture trees under the `/proc` root seam, at least:
- **Owner and kernel threads:**
  - other users' processes and kernel threads excluded;
  - a setuid-root program excluded;
  - setgid and capability-raised programs included;
  - processes vanishing mid-walk.
- **Status:** every state in the plan's table, plus an unknown letter.
- **Zombies and dead:** listed, with no memory and no CPU surprises.
- **Memory:**
  - `EACCES` and `EPERM` give marked RSS;
  - `ESRCH` hides;
  - `ENOENT` means exited;
  - one, several and all processes locked;
  - `hidepid` (a locked process's directory unreadable or missing, so
    it's not listed).
- **Staggering:**
  - half 0 and half 1 read only their PIDs;
  - a new process is read at once;
  - a full sweep reads all;
  - the access re-check runs on cached ticks;
  - counts are taken with a read counter.
- **CPU:** deltas, rollback, PID reuse with a new start time, newborn
  lifetime ticks, and "not yet" after a seed.
- **Names:**
  - truncated `comm` extended by `cmdline[0]`;
  - " (deleted)";
  - `/proc/self/exe`;
  - a login shell;
  - a space-flattened command line;
  - `PR_SET_NAME`;
  - a `#!` script;
  - a locked process with an unreadable `exe`;
  - a zombie;
  - an `exec` with the same PID and start time but a new `comm`.
- **Cache:** steady ticks read no `exe` or `cmdline`, counted.
- **Attribution-only entry:**
  - agrees with `read()` on every existing attribution fixture,
    including the ChatGPT-shaped scope and step 1's move rule;
  - does zero `smaps_rollup`, `swaps` and `cpu.stat` reads.
- **Command-line reader:** the bound, UTF-8 replacement, stripping of
  control and bidi characters, elision, and a missing or unreadable
  file.

**Mutation:** show these failing, then restore and byte-compare:
- treat `ESRCH` as locked, and the zombie case fails;
- drop the comm hash from the cache key, and the `exec` case fails;
- read every PID on a half tick, and the staggering case fails.

## Measure

Add `ptm-process-sample-bench` (Release). It prints **timings and
counts only, never names or command lines.** Paired against `d0812bf`,
record in `docs/PERFORMANCE.md`:
- **The walk with `stat`,** cold and steady, for the user's processes.
- **PSS:** a full sweep, half 0 and half 1. Report the per-tick spread
  between the halves, and compare the largest staggered tick with a full
  sweep. Expected about 98 ms for a full sweep and about half that per
  half.
- **The attribution-only entry** against `read()`'s attribution part.
- **Steady-state allocations,** and steady `exe` and `cmdline` reads
  (expected 0).
- **Startup and idle unchanged,** since nothing is wired in yet.

## Check

- Release `-Wall -Wextra` with no warnings, and
  `ctest --test-dir build/release` passes.
- `ctest --test-dir build/asan` passes with leak checking on.
- The no-libudev build and its tests.
- **Live, read-only:** run the bench and report process counts, how many
  have PSS, marked RSS or hidden memory, and the state counts. **No
  names, no command lines.**

## Claims

Take `data` (the new `procdata.*`; `systemdata.*` only for the
attribution-only entry, asking first if more is needed), `tests` and
`shared` (`CMakeLists.txt`, `tools/`). Don't take `ui`. Clear the claims
when you hand back.

## Your sandbox

- Open the Codex chat on the project folder. **Never enable network
  access in the sandbox.**
- **Never signal or kill the user's real processes.** This step sends no
  signals.
- **Never print or record command lines or environments** of real
  processes.
- If something can't run, write "not measured: sandbox" with the exact
  commands for the user. Never present unmeasured work as done.
- Check `pgrep -af "platinum-task-manager|ptm-"` before you finish.

## Hand back

- Update:
  - `CHANGELOG.md`, with an entry.
  - `PLAN.md` status, with the Claims cleared.
  - `docs/PERFORMANCE.md`.
  - `AUDIT.md`, with the data-layer parts of #149–#152 and #154 marked
    built in the working tree.
- Don't commit, push or install unless the user asks. Stop after
  step 1.
