# Platinum Task Manager: agent guide

Shared instructions for every AI agent working on this project. Codex reads this
file directly; Claude Code reads it through `CLAUDE.md`, Gemini through
`GEMINI.md`. Anything an agent needs to know lives in this folder, never only in
one agent's private memory. If you learn something the next agent needs, write
it here, in `PLAN.md`, or in `docs/`.

## What this is

**Platinum Task Manager**: a low-overhead, accurate task manager for
Linux desktops, written in C++ with Qt 6 Widgets and KDE Frameworks. Today it
is a system information window; it grows into a full task manager step by
step. **Performance is the primary goal of this project** (see Goals). It started as the About This Computer window of the user's
Mac OS 9 Plasma theme (`~/Files/Archive/projects/macos9-theme`,
`apps/about-this-computer/`), was copied out on 2026-12-02, and was renamed the
same day (user's choice of name and folder). It no longer belongs to the theme
and has no Mac OS 9 fidelity rules: it uses whatever widget style and window
decoration the desktop has.

Project folder: `~/Files/Archive/projects/platinum-task-manager/platinum-tm`.

What it does today:

- Banner with Tux and the distribution's name, `PRETTY_NAME`, kernel release,
  and the session's desktop with its version, KDE Plasma or LXQt. Nothing for others.
- System Information shows the processor, core and thread counts, GPU
  names, total and available memory, and swap (devices, files, zram).
- Running applications grouped by systemd unit and the nearest visible app,
  each with icon, name, PSS memory, and a memory bar,
  plus one row for the system itself. The CPU column shows each row's
  percentage of total machine CPU capacity.
- Menus (File, Edit, View, Help), PNG screenshot of the window, Ctrl+M to hide
  the menu bar, End Task, and Close Application through an on-demand
  window list (`windowtasks.*`, loaded only for Close). KWin uses
  LibTaskManager. On labwc the user chooses the windows to close.
- One window per graphical session (session-scoped D-Bus name; a second launch
  raises the first window).
- Sampling on a worker thread every 2 s, with exact PSS normally refreshed
  every 4 s. Only graph readings continue while the window is hidden,
  minimized or not exposed, and Preferences can turn each one off
  (decisions 42 and 43).

## Goals

Set by the user, 2026-12-02.

### Primary goal: an accurate, low-overhead task manager

This is the reason the project exists, and it outranks every feature. The
user's words: stability, correctness, accuracy, performance, latency, and CPU
and memory usage optimization. In practice:

- **Never trade away stability, correctness, or accuracy for speed.** A fast
  task manager that crashes, shows wrong numbers, or signals the wrong process
  is useless. Within those limits, the fastest and leanest design wins.
- **Performance beats features and polish.** A feature that costs noticeable
  CPU, memory, wakeups, or latency waits, gets redesigned, or is opt-in, and
  the user decides. Say what it costs when proposing it.
- **No change is too small to measure.** A one-line layout change counts. The
  resize fix `cc976bf` shipped with tests and sanitizers but no performance
  numbers, and the user called that out: that's the mistake this rule exists
  to prevent. See Performance rules.
- **A task manager that shows up in its own process list as a heavy user has
  failed.** Idle cost (window open, nothing changing) matters as much as cost
  under load.

### Features, in service of the primary goal

1. **Show CPU and GPU.** Model, usage, frequency, temperature, power, and for
   the GPU also VRAM, read from the kernel the cheapest way available.
2. **Grow it, step by step, into a task manager**: bars and graphs for CPU
   usage and the like, per-process and per-application details, and the
   controls that go with them.

### Target

User's decision, 2026-12-02: **x86_64** first. Arm
matters and comes later; virtual machines (passthrough GPUs, guest
hardware) are not a goal. Don't build Arm- or VM-specific handling yet, but
don't break those systems either: fall back to something honest ("Unknown
processor", plain counts) and write the gap down in the plan's known limits
(see `docs/plans/PLAN-SYSTEM-INFORMATION.md`).

Desktops, user's decision, 2026-12-25 (PLAN decision 48):

- **KDE Plasma is the primary target. LXQt is the secondary target.** All others
  are not supported.
- **This is a Wayland application.** XWayland is the only X11 support. Full support
  for X11 sessions is never planned. Don't build it or file its absence as a
  finding. `DISPLAY` still matters, because XWayland apps name it.
- **systemd is required.** Without a user manager, show only the system row
  (decision 48).

Order and scope of each step are in `PLAN.md`. The user decides what comes next
and anything that changes how the app looks or behaves.

## Read first

1. `PLAN.md`: where things stand, the suites to run, the Claims table, the next
   work and what waits on the user, and the user's decisions.
2. [Changelog](CHANGELOG.md): unfinished work and the newest sessions. Open the
   newest entries it links to for what was done and what's next.
3. [Audit register](AUDIT.md) for active findings and reservations.
   [Finding index](docs/audits/INDEX.md) for current dispositions and evidence.
4. `docs/PERFORMANCE.md` before changing anything on the sampling or painting
   path: how to measure and the current baselines table. Daily logs live in
   `docs/performance/YYYY/MM/DD.md`.
5. [`docs/WORKAROUNDS.md`](docs/WORKAROUNDS.md): the introduction and "Look at these first". Consult
   the relevant entries before changing code (rule: [Workarounds and assumptions](#workarounds-and-assumptions)).

`PLAN.md`, `CHANGELOG.md`, and `AUDIT.md` were started on 2026-12-02 with
the move out of the theme. Record sampling and painting baselines in
`docs/performance/YYYY/MM/DD.md` (and link current ones from
`docs/PERFORMANCE.md`) before changing code. Earlier history is in the theme
repo: `docs/ABOUT-THIS-COMPUTER-PLAN.md` and
`docs/ABOUT-THIS-COMPUTER-MENU-PLAN.md` (data sources and design decisions),
`AUDIT.md` findings #382–#414, and `CHANGELOG.md`. Read them there; don't copy
them wholesale.

## Layout

Production C++ lives under `src/`. Use a bare filename for a sibling
header and a path from `src/` elsewhere (e.g. `"cpu/cpudata.h"`).
In the table, an unqualified stem denotes its .cpp and .h pair.

| Folder | Contents |
| --- | --- |
| `src/app/` | `main.cpp` (single-instance activation), `aboutwindow` (window and sampling), `foreignclose` (window picker), `screenshot` (KWin capture) |
| `src/cpu/` | `cpudata`, `cpupage`, `clockcounters.cpp` and `clockcounters_p.h` (interval clocks), `raplselect` (Qt-free RAPL selection shared with the helper) |
| `src/gpu/` | `gpudata`, `gpuhistory` (window-owned cards and histories), `gpupage`, `gpuclients.cpp` and `gpuclients_p.h` (Intel DRM clients), `gpuhelper` (KDE helper) |
| `src/memory/` | `memdata`, `mempage`, `memreaders_p.h` (shared memory readers) |
| `src/network/` | `netdata`, `nethistory` (window-owned adapters and histories), `netpage`, `netlink_p.h` (netlink parsing) |
| `src/disk/` | `diskdata` (local disks, counters and udev watcher), `diskmounts` (which mount is on which disk, what may be asked for space, temperature), `diskpools` (ZFS pools, through `zpool` and `zfs`), `diskscanner` (the thread for everything that can wait for a disk), `diskhistory` (disks, graphs, details and selection for the window's life), `diskpage` |
| `src/processes/` | `procdata` (processes, and `ProcessNames` for their apps), `procreader` (the thread for them), `procpage`, `appcontrol` (target checks, and `SignalGuard`, which every signal goes through), `actionjobs` (the threads of actions), `loginsessions` (logind lookups), `windowtasks` (KWin and wlr lists, see PROTOCOL.md) |
| `src/preferences/` | `preferences`, `prefwidgets` (cards, status pills and switches), `interval.h` (shared rates), `clocksettings` (all saved app settings), `privaction`, `privlauncher`, `privlauncher_prod.cpp` (production app only) |
| `src/helper/` | `helpermain.cpp`, `privhelper` (system changes), `privprotocol` (shared protocol) |
| `src/data/` | `systemdata` (system information, Applications and PSS), `commandapps` (login scope and Chromium commands), `programwatch` (changes of the files that menu entries start), `evidence` (reads files that decide about apps, and tells errors from missing files), `detached` (every thread that nobody waits for, counted for the end of the program), `stallreader` (one thread for requests, which notices when it's stuck), `appreader` (the only way to `MemoryCollector` for the window and actions), `progress_p.h` (what reading code tells that thread), `limits_p.h` (all time limits), `samplefile_p.h` (shared reader) |
| `src/ui/` | `iconfiles` (icons with a full path, read on a thread), `detaillabel_p.h` (shortening label), `graphcolors_p.h`, `graphhover_p.h`, `historyring.h`, `labeltips_p.h`, `linegraph_p.h` (Network and Disk graphs), `memorysize_p.h`, `temperaturecolors_p.h` |

Keep the meminfo and swap readers declared in `memory/memreaders_p.h`
implemented in `data/systemdata.cpp` so the short read path stays with
Applications. Both belong to `about-system-data`. GPU, Processes and
Preferences also use shared timing, tick, temperature and counter types
from `cpu/cpudata.h`. Folder names do not imply separate build targets.

- Root `CMakeLists.txt` defines all targets. It configures the launcher
  `io.github.orlfman.PlatinumTaskManager.desktop.in` and
  `cmake/uninstall.cmake.in`. Local builds go in ignored `build/`.
- `tests/` holds collector and offscreen page/window tests, network and
  screenshot fixtures, `fixtures/clock-replay/`, `fixtures/screen-*.json` (offscreen screens for the
  150% and small screen runs), `private-gui-session.sh`,
  fake GPU and pkexec helpers, the test launcher, quit probe, install and
  preview checks, `hang.h` (a folder that doesn't answer), `barrier.h` (one kind of read that doesn't, also from open files),
  `namedprocesses.h` (rows with their apps on one thread), `closing-test.sh` with `closing-preload.cpp`
  (how the real program ends), and `lsan.supp`. Window tests and tools link
  `tests/privlauncher_test.cpp` in place of the production launcher.
- `tools/` holds sample, clock and resize benchmarks plus page mockups and
  presets (`PTM_BENCHMARKS=ON`), `idle-cpu.sh`, `precise-clocks-live.py`
  and the nested KWin previews (`preview-plasma*.sh`). `tools/pools-vm/` runs the
  Disk code on real ZFS, bcachefs and NTFS in a virtual machine (its README).
  Put the disks of test machines in `/tmp`, or without enough memory in the
  folder that `build/pools-vm/fallback` names, not in `build/`: they write
  gigabytes to the user's drive (user, 2026-12-23).
- `AUDIT.md` is the short register. `docs/audits/` holds `INDEX.md`,
  append-only daily reports (`YYYY/MM/DD.md`), `legacy-status.md` and
  `MANIFEST.tsv`. The [migration trace](docs/FINDING-RECONCILIATION-2026-12-23.md)
  explains the initial rows. `tools/check-audits.py` validates the audit,
  performance and changelog archives and `PLAN.md`'s status.
- `CHANGELOG.md` is the short page with unfinished work, the newest sessions and
  one line per day. The entries are in `docs/changelog/` (append-only daily
  files `YYYY/MM/DD.md`, oldest first). Until 2026-12-25 all of them were in
  `CHANGELOG.md`, newest first.
- `PLAN.md` holds only what is current. `docs/STATUS-HISTORY.md` has the status
  notes up to 2026-12-25, when the file was shortened, and never changes. `docs/NEXT-WORK.md` only leads
  older links to `PLAN.md`.
- `docs/` holds `PERFORMANCE.md` (measurement guide, replay note, historical
  lookup commits, and current baselines), `docs/performance/` (append-only
  daily measurement logs `YYYY/MM/DD.md`), and `WORKAROUNDS.md`. [`docs/README.md`](docs/README.md) lists every
  plan with its state. A new plan, or one whose state changes, gets its line there
  in the same change. New plans go in `docs/plans/`
  (`PLAN-*.md`), new handoffs in `docs/handoffs/` (`HANDOFF-*.md`). Until 2026-12-24 both
  were directly in `docs/`, so older reports and notes name them there. `screenshots/` holds
  published screenshots. `tux/` holds the embedded artwork and credits.

Update this section in the same session as any source reorganization.

## Relationship to the Mac OS 9 theme

- This is a separate project. The theme keeps its own copy in
  `apps/about-this-computer/` and its installer still builds and installs it
  as `platinum-about`. **No automatic sync in either direction.** Don't edit
  the theme repo from here; porting a change back is a separate task the user
  starts.
- **Both must install and run side by side, at the same time, without
  conflicting** (user's requirement, 2026-12-02). Every external name is
  distinct from the theme's copy:

  | What | Platinum Task Manager | Theme's About This Computer |
  | --- | --- | --- |
  | App ID, desktop file, Wayland app_id | `io.github.orlfman.PlatinumTaskManager` (`.desktop`) | `platinum.about` |
  | D-Bus service (plus `.session_<hash>`) and interface | `io.github.orlfman.PlatinumTaskManager` | `org.platinum.AboutThisComputer` |
  | D-Bus object path | `/io/github/orlfman/PlatinumTaskManager` | `/AboutThisComputer` |
  | Executable | `platinum-task-manager` | `about-this-computer`, installed as `platinum-about` |
  | Window-task plugin | `libplatinum-task-manager-tasks.so` | `libplatinum-about-tasks.so` |
  | Plugin interface ID | `io.github.orlfman.PlatinumTaskManager.WindowTasks/2` | `org.platinum.About.WindowTasks/1` |
  | Qt application name (config and cache dirs) | `platinum-task-manager` | `about-this-computer` |
  | Screenshot file prefix | `Platinum Task Manager` | `About This Computer` |

  Any new external name (config file, cache folder, socket, D-Bus object,
  icon, install path, package name) uses the `platinum-task-manager` or
  `io.github.orlfman.PlatinumTaskManager` prefix, never `platinum-about`,
  `platinum.about`, `org.platinum`, or `macos9-theme`. The theme's copy shows
  up in this app as an ordinary application and may be ended like one.
- Internal C++ names (`namespace About`, `AboutWindow`, `about-system-data`,
  file names like `aboutwindow.cpp`) are still the old ones. They don't
  conflict with anything; rename them when that code is reworked anyway, not
  as a separate churn commit.
- The Help menu's GitHub Repository item opens this project's repo
  (https://github.com/orlfman/platinum-task-manager), not the theme's.
- Prior work to learn from (the user's own code, read-only from here):
  `~/Files/Archive/projects/htop-gpu` (patched htop 3.5.3: AMD GPU usage, VRAM,
  fan, temperature; Intel iGPU through i915 and xe; CPU package power through
  RAPL powercap, MSR, and MMIO; its `AGENTS.md`, `PLAN.md`, and `CHANGELOG.md`
  record what worked and which kernel interfaces were unreliable). Reuse its
  findings; its code is GPL-2.0-or-later like htop, so it may be adapted
  here (Reference projects, licensing).

## Reference projects

The user's only hardware is the machine in Test machine facts. Every other CPU,
GPU, kernel, distro and desktop is only as right as our reading of how it
behaves. Other system monitors have already been tried and fixed on far more
hardware, so study them heavily, the same way htop-gpu does (its `AGENTS.md`,
Reference projects). This is the user's standing instruction from 2026-12-05.

Before adding a page, a column or a value, changing how a value is read or
computed, or claiming support for hardware we can't test, look at how these
projects get the same value. Use the upstream repositories below; GitHub
mirrors and forks can be years out of date.

- **Mission Center** (GPL-3.0-or-later,
  https://gitlab.com/mission-center-devs/mission-center): the closest Linux
  take on a Windows-style task manager: CPU, memory, disk, network and GPU
  pages, per-app and per-process usage. Installed (`mission-center`,
  `missioncenter`).
- **htop** (GPL-2.0-or-later, https://github.com/htop-dev/htop) and the
  user's own **htop-gpu** (`~/Files/Archive/projects/htop-gpu`, installed as
  `htop-gpu`): `/proc` parsing, memory accounting (used, buffers, cache,
  shared, ZFS ARC, zram), per-process columns, and htop-gpu's AMD and Intel
  GPU and CPU power work. Installed (`htop`, `htop-gpu`).
- **KDE System Monitor** (`plasma-systemmonitor`, `ksystemstats`,
  `libksysguard`; GPL-2.0-or-later / LGPL-2.1-or-later,
  https://invent.kde.org/plasma): what Plasma users already see; sensor
  names, units, and per-process memory. Installed.
- **procps-ng** (GPL-2.0-or-later / LGPL-2.1-or-later,
  https://gitlab.com/procps-ng/procps): `free`, `top`, `vmstat`, `ps`; the
  reference meaning of "used", "available", "buff/cache". Installed.
- **btop** (Apache-2.0, https://github.com/aristocratos/btop), **Resources**
  (GPL-3.0-or-later, https://github.com/nokyan/resources), **GNOME System
  Monitor** (GPL-2.0-or-later,
  https://gitlab.gnome.org/GNOME/gnome-system-monitor): more Linux monitors
  to compare against. Not installed; read their source.
- For the GPU page later: **MangoHud**, **nvtop**, **amdgpu_top** and
  Intel's **intel_gpu_top** / **gputop**, as listed in htop-gpu's
  `AGENTS.md`. MangoHud, nvtop and amdgpu_top are installed.
- **Windows Task Manager** (Windows 11) is the user's layout reference for
  pages like Performance > Memory. Look only: match the information and
  layout ideas, but use no Microsoft code, icons, artwork or product names,
  and keep this app's own look (Legal).

How to use them:

- Read their source at a pinned tag or commit, and link it from `PLAN.md`,
  a `docs/plans/PLAN-*.md` or a dated report next to the decision it supports. Their
  handling of other hardware and kernels (quirks, fixed bugs, issue reports)
  is our best evidence for systems we can't test.
- Compare at least two of them where they cover the same value. When they
  disagree with each other or with us, find out why before choosing. The
  kernel source and its documentation (`Documentation/filesystems/proc.rst`,
  `Documentation/admin-guide/cgroup-v2.rst`, `Documentation/gpu/`) break
  ties, since these tools have bugs too.
- Use the installed ones for live side-by-side checks on this machine, and
  record their versions with the numbers. Never signal or change anything
  through them.
- Installing a reference tool that isn't installed needs the user's OK.
- Licensing: this project is GPL-3.0-or-later (Legal), chosen so code from
  every project above may be adapted: GPL-3.0-or-later (Mission Center,
  Resources), GPL-2.0-or-later (htop, htop-gpu, KDE, procps-ng), LGPL,
  Apache-2.0 (btop) and MIT (MangoHud, amdgpu_top). Never adapt GPL-2.0-only
  code: it can't be combined with GPL-3. Still prefer studying how they work
  and writing our own. If a piece is adapted, keep its copyright and
  license notice in the file, add its `SPDX-FileCopyrightText` line, and
  name the source and version in the commit message.

## Working together (multiple agents)

Agents on this project: Codex, Claude Code, Gemini (Antigravity), sometimes more
than one session of each, and subagents started by any of them.

### Claims

`PLAN.md` starts with a status block containing a **Claims** table: one row per
area (`data` = data layer and collectors, `ui` = windows, widgets, graphs,
`control` = process actions, `packaging`) plus `shared` for project-wide files
and `audit` for the register, index and daily reports.

- Before starting, read the Claims table. If the area you need is claimed by
  someone else, stop and ask the user. Don't take over a claim on your own,
  even if it looks stale.
- When starting, put your claim in the row:
  `<agent> (<model>), <session or short task>, <date>`.
- Only edit files inside your claimed area. A problem found elsewhere becomes
  a finding in the audit workflow below.
- `shared` covers `AGENTS.md`, `PLAN.md` outside the status block and Next work,
  `CMakeLists.txt`, `docs/PERFORMANCE.md` outside its Current baselines table,
  `tools/`, and `.gitignore`. The checker and its tests are under `shared`.
  Any agent may append its entry to today's `docs/changelog/YYYY/MM/DD.md` and
  update `CHANGELOG.md` for it, edit its Claims row, replace the status note and
  update Next work in `PLAN.md`, append a
  measurement to today's `docs/performance/YYYY/MM/DD.md`, or update the
  Current baselines row in `docs/PERFORMANCE.md` that its measurement replaces.
- `audit` is independent of `shared`. Hold it only for the short register,
  index and report edits described below. Reading, reviewing and drafting
  need no claim. Release it between reservation and publication.
- Default is **one agent at a time**. Parallel work only when the user started
  it, and only on areas with disjoint files.
- Subagents work under their parent's claim and report back to the parent.
  They don't edit `PLAN.md`, `CHANGELOG.md`, `docs/changelog/`, or `AUDIT.md`.

### Finishing a session

When finishing or stopping, even partway:

1. Append a dated entry to the end of today's `docs/changelog/YYYY/MM/DD.md`
   and update `CHANGELOG.md` (see below).
2. Replace the note in `PLAN.md`'s status block, at most 20 lines, starting with
   `**<Title>, YYYY-MM-DD (<Agent>, <model>).**`. Don't keep
   the old one: before replacing it, make sure that your or an earlier changelog
   entry has what it says, and move anything still open to Next work. Link to the
   [register](AUDIT.md) instead of repeating totals. Update Next work: add what
   came up, remove what is done or dropped. Clear your Claims row (`nobody`).
3. Publish audits, re-tests and measurements as below, including a link
   to the measured entry in `docs/performance/YYYY/MM/DD.md`.
4. Describe uncommitted or half-done work in the changelog entry: which files,
   what state, what's next. Give it a row under Unfinished work in
   `CHANGELOG.md`. The next agent must be able to continue without
   asking you.

### Changelog entries

Heading: `## YYYY-MM-DD, <Agent> (<model>) — <short title>`, different from the
other headings of the day. Newest last, at the end of the daily file. Links
start from that file, e.g. `../../../../AUDIT.md`.

Body: what changed (files and why), check results with numbers, performance
before and after when the hot path changed, what wasn't verified, what's left.
No marketing tone. Dates and times in America/Phoenix.

Committed entries stay as they are: put corrections in a new entry and link the
original. Removing private material needs the user's OK and a listed redaction
in `tools/check-audits.py`, as for performance entries.

With every entry, update `CHANGELOG.md` in the same change:

- **Unfinished work:** add a row if the session leaves something uncommitted or
  half done. Remove or correct the rows that this session finished or changed.
  A commit that contains the work also takes "not committed" out of its row, or
  removes the row if nothing else is left.
- **Recent sessions:** put the entry first with its outcome in one sentence, and
  drop the last row so that ten remain.
- **Days:** correct the count of the day, and its summary if the day brought
  something new. A new day gets its row at the top.
- **Last updated:** today's date.

Never put entries on that page. Then run `python3 tools/check-audits.py`.

## Audits

Any agent may audit any area. A review grants no editing rights there.
The [index](docs/audits/INDEX.md) holds current status. The
[register](AUDIT.md) mirrors active IDs. Old labels are historical.

1. Before writing a new finding, take `audit`, re-read the register, reserve
   the next ID with author, Phoenix date and subject, and advance the next
   number in the same edit. Release `audit`. Never reuse an ID. Move unused
   reservations to Abandoned reservations with a reason. Label outside IDs
   explicitly, e.g. macos9-theme #382.
2. Draft the report outside the claim. Use a unique level-two heading
   `## YYYY-MM-DD, Agent (model) — Title`. Use level three or deeper for
   subsections. Include the checks below even if no findings. Give each
   new finding its own numbered line. Name the ID on each new decision
   line used by the index. A priority or status change must point to
   a new report appended since the previous commit. A later line in an
   already committed report cannot justify the change. Link to the
   performance entry.
3. Take `audit` again and refresh the files. Append a complete report to
   today's America/Phoenix file in `docs/audits/YYYY/MM/DD.md`. Put
   corrections in today's file and link the original report and ID.
   Preserve previous reports, imported bytes, the manifest and the
   original trace. Never squash or rewrite audit history.
4. Replace completed reservations with index rows. Keep the ID anchor
   `<a id="finding-530"></a>#530` for a new ID. Link first and latest
   evidence to the exact report heading, giving the daily line number
   in the label, e.g. `[12/23 L855](2026/12/23.md#…)`. Update existing
   rows in place, including reopenings. Record the verifier or explicit
   user decision and scope in the report. Refresh the calendar, active
   rows, counts, register date and five newest report links. No earlier
   status paragraphs. Run `python3 tools/check-audits.py` and release
   `audit`. Check both staged and working versions again before a commit.
   For a past migration or later revision use `--commit REV`. Retain Git
   history through the baseline. Run `python3 tools/test-check-audits.py`
   after changes to the checker.

### Dispositions

Use one state per ID. Open includes partial fixes and required work.
Plan recheck and Code recheck mean fixed in the relevant place and awaiting
independent verification. User decision means only the user's choice remains.
Needs reconciliation identifies missing or conflicting evidence. Count each
active state separately by priority. Reservations have no priority or state.

Verified in code requires independent verification of the whole implementation
and any required user review. Verified in plan covers an independently
verified plan-only correction. Accepted and Deferred require explicit user
decisions. Record the reason and revisit condition for deferrals. Not an issue
requires a documented dismissal. Keep closed IDs in the index and reopen them
under their original number. See [counting rules](docs/plans/PLAN-AUDIT-CLEANUP.md#counting-rules).

### Evidence

- Record every audit or re-test without being asked: date, auditor (agent +
  model), what was audited (git commit or "working tree"), findings or
  explicitly "none", checks run with results, and the limits of the test.
- Findings get a running number that starts at 1 in this project and is never
  reused (the theme's #382–#414 stay in the theme's AUDIT), a severity, and a
  status:
  - P1: broken (crash, wrong process killed or signalled, data shown for the
    wrong process, hang, runaway CPU or memory).
  - P2: wrong values, a real usability problem, a measurable performance
    regression, or a change shipped without performance numbers.
  - P3: small inaccuracies, polish, docs.
  - Give the disposition above and its evidence, including the fix revision.
- A performance finding gives the numbers, the machine state, and the command
  that reproduces it.
- Every audit checks performance of what it audits, not only correctness:
  measure it, or check the author's numbers in `docs/performance/YYYY/MM/DD.md`
  (and `docs/PERFORMANCE.md` for baselines and how to measure). A change
  with no numbers is a P2 finding. If the audit itself couldn't measure, it
  says so as a limit of the test.
- When another agent reports a finding against your work and you verify it, fix
  it in the same session if you hold the claim. If you disagree, say why in
  the dated report and leave it for the user.
- When a finding is verified, delete the compiled files and build trees made
  for it in `build/`. Keep the logs, scripts, probe sources and results that
  the documents name.

## Performance rules

These are requirements, not suggestions. They serve the primary goal.

- **Measure, don't assume.** Every code change records before and after
  numbers in today's America/Phoenix file `docs/performance/YYYY/MM/DD.md` with
  a unique `## YYYY-MM-DD, <Agent> (<model>) — <title>` heading, however small:
  sampling, parsing, models, painting, layout, event handling (resize, scroll,
  mouse, timers), startup, and anything else that runs while the app is open.
  Measure what the change touches, at least: CPU time per sample or per event,
  the app's own average CPU % idle and at the default interval, RSS and PSS
  after a few minutes, sample-to-screen latency, and, for interactive paths,
  the cost during the interaction (e.g. CPU % and frame time while dragging
  the window edge). Use `perf stat`, `/proc/self/stat` and `smaps_rollup`, or
  a benchmark in `tools/`. Release builds only for numbers, with the machine
  state noted. Write home paths as `~/` rather than paths under `/home/`.
  Committed daily performance files are append-only: put corrections in today's
  file and link the original entry; removing private material from a committed
  entry requires the user's OK and an explicit listed redaction in
  `tools/check-audits.py`. Whoever measures an area that has a row in
  `docs/PERFORMANCE.md`'s Current baselines table must update that row (giving
  the base commit, marking working-tree runs explicitly) or state in the
  measurement entry why the previous baseline stays. Link entries directly as
  `docs/performance/YYYY/MM/DD.md#…` from audits, changelog entries, and session
  summaries, and run `python3 tools/check-audits.py` after adding or updating
  performance records.
- **Source move only (user, PLAN decision 41).** For the one migration
  in `docs/plans/PLAN-SOURCE-LAYOUT.md`, a recorded byte-for-byte match of all
  four staged Release files against the immediate baseline satisfies the
  performance rule. Otherwise measure as usual. All other checks remain.
- **Unmeasured is not done.** A change without numbers can't be called done,
  finished, or fixed, even with tests passing. If it can't be measured in the
  session, the changelog entry and `PLAN.md` status say "performance not
  measured" plainly and it stays open as next work. Never present untested
  performance as fine.
- **Regressions.** Any measurable regression needs a reason in the changelog
  and the user's OK before commit. Prefer the design that does no new work
  over one that does cheap new work.
- **Cheap per-event work.** Handlers for frequent events (paint, resize,
  mouse move, scroll, timers) do the minimum: coalesce, cache font metrics
  and other derived values, skip work when the input didn't change, and never
  allocate or touch the filesystem per event.
- **Nothing on the GUI thread that touches the filesystem.** Collect on a
  worker; hand the GUI a finished snapshot. Never block painting on a read.
- **Anything that can wait for a drive runs through `Detached`** (`data/detached_p.h`), never through
  `QtConcurrent` or a `std::thread` of its own, or the program can't end. Ask for apps through
  `AppReader` and for processes through `ProcessReader`, and give each step of an action to `ActionJobs`.
  Every wait has a limit from `limits_p.h`. Before every single access that can
  wait, a new read on these threads asks `Evidence::begin()` whether to go on (`Progress` for `/proc`). See `docs/plans/PLAN-NETWORK-DRIVES.md`.
- **Do no work nobody sees.** Pause sampling while hidden, minimized, or not
  exposed (already done; keep it working for every new view). Collect only
  what the visible tabs and columns need. Expensive sources (per-process
  `smaps_rollup`, GPU fdinfo walks) are sampled only while their view is open.

  **One exception (user, 2026-12-20, Disk since 2026-12-22).** While the window
  is hidden, the CPU, Memory, Disk, Network and GPU graphs keep recording, unless the user turns that
  off in Preferences. Only the graph readings run, nothing else.
- **Cheap reads.** Keep `/proc` and `/sys` files that are read every sample
  open and `pread` them from offset 0. Parse in place without per-line
  allocations (the existing zero-allocation parser is the model). Cache
  anything that rarely changes (desktop entries, CPU topology, GPU model,
  device paths) and invalidate it on a cheap signal, not on a timer.
- **No surprises from hardware.** Never wake a sleeping device to read it:
  some sysfs reads resume a runtime-suspended GPU (seen with amdgpu and xe; see
  htop-gpu's notes). Check `power/runtime_status` first and show the device as
  idle instead. No root, no setuid helpers, no polkit for read-only data; show
  "unavailable" when something needs privileges.
- **The two exceptions (user, 2026-12-14, PLAN decision 38).** Preferences may
  change exactly two system settings, and nothing else: `perf_event_paranoid`
  (0 for hardware counters on all CPUs, back to the value it had before) and
  read access to the RAPL energy counters (a udev rule). Only when the user
  clicks, through `pkexec` with whatever authorization the system's polkit
  policy requires (normally an administrator password; user, 2026-12-15),
  always reversible, with the security warning shown. Reading data still
  never needs privileges, and the app never changes system settings on its
  own. Design in
  `docs/plans/PLAN-PREFERENCES.md`. Any further exception needs the user's OK.
- **Graphs.** History lives in fixed-size ring buffers allocated once. Paint
  with `QPainter` on a plain widget, repaint only what changed, no animation
  timers when nothing changed. Don't add QtCharts, QML, or a web view for
  graphs without the user's OK; they cost far more than they show here.
- **Dependencies.** Each new library or KDE Framework is justified in
  `PLAN.md` by what it saves. Prefer reading the kernel interface directly.
- **Startup.** Window on screen fast, data filled in after. Don't load what the
  first view doesn't need (the on-demand task plugin is the model).
  Network and GPU recording starts after the first page result and settings
  load. Keep the page widgets lazy.

## Accuracy rules

- Every value names its source (file and field) in `PLAN.md` or a code comment,
  and its unit. Memory is PSS unless stated otherwise; the reasons are in the
  theme's `docs/ABOUT-THIS-COMPUTER-PLAN.md`.
- CPU usage comes from deltas of the aggregate `/proc/stat` counters and
  either cgroup v2 `cpu.stat` usage or `/proc/<pid>/stat` process ticks. A
  process born within a measured interval can contribute its lifetime ticks
  because its start time places all of them in the interval. Handle CPUs
  going offline, counter rollback, cgroup recreation, and PID reuse.
- End Task and future process controls act only on the selected
  application's own processes, owned by the current user and verified by
  unit. Include only the login scope of the same user’s Wayland display
  owner. A PID seen in two units is excluded for that sample. An outside
  parent must pass the unit and owner checks itself. On LXQt, Close on
  PCManFM-Qt asks only file windows and sends no signal. Check both display
  variables against the current session. If neither has a display, require
  exactly one graphical session from logind during preparation. The task
  manager's PID may be targeted only from its own row. Keep the prepared
  pidfds and re-check owner, row membership, executable and session before
  every signal. Signalling the wrong process is a P1.
- Keep Steam game units separate on both pages and in actions. Exclude
  reaper and its descendants from Steam even across mount namespaces.
  Follow ancestors outside the inventory too. Share their results within
  one inventory only. Check Steam ancestry before each signal and verify
  each pending Steam or game window again on KWin. Apply these vetoes
  to existing packaged Steam rows too. Close on a game can only
  ask windows to close. Never offer Ask to Quit or send SIGTERM for that
  row. See [the Steam rules](docs/plans/PLAN-LXQT-STARTS.md).
- With a display login scope, only new command and script lookups have a
  mount guard. Keep the earlier named-unit proof intact (#653). Recheck
  command-dependent ownership on the worker for both signals and KWin.
  Shell script evidence requires the host root and mount namespace.
  A hidden interpreter cannot use its script as direct executable proof.
- If KWin offers its list, stay with it even on failure. On labwc a name
  can suggest a tick, never authorize Close. Ask only confirmed handles.
  A later dialog, a changed window or a reset must never inherit a tick.
  Keep the wlr handles until the manager sends finished. A quit signal
  requires a separate Cancel-focused question and the original verified
  processes. Cancel stops everything. None of These can lead to that
  question, except for the LXQt desktop and Steam game rows. See
  [the rules and two decision tables](docs/plans/PLAN-LXQT-GAPS.md#43-the-rule-the-user-picks-the-windows).
- Test new parsers against fixture trees under `tests/` (the data layer takes a
  root directory for this), including missing files, odd values, and
  LXQt, the only supported desktop besides KDE Plasma.

## Workarounds and assumptions

`docs/WORKAROUNDS.md` lists what the code relies on in other people's software
(user, 2026-12-24). Before changing a function, search the record for its name
and the file it belongs to. The same change then updates the record:

- **Add** an entry for a new workaround or assumption. For a workaround, also
  say why a proper fix isn't possible.
- **Correct** the entry if its conditions, numbers, fallback, check or places
  change, or if another place now relies on the same thing. A function that
  keeps its name is no sign that its entry is still right.
- **Remove** the entry when the code no longer relies on it.

This is for knowing about them. A new workaround doesn't need extra permission
because of this rule.

## Legal

- Tux is Larry Ewing's, created with The GIMP. Keep `tux/CREDITS.md` and the
  credit in the README.
- No Apple material, names, or artwork; this app no longer imitates Mac OS.
- License: **GPL-3.0-or-later** (user's choice, 2026-12-05), full text in
  `LICENSE`. Copyright holder `orlfman`. Every source file, script and CMake
  file starts with
  `SPDX-FileCopyrightText: 2026 orlfman` and
  `SPDX-License-Identifier: GPL-3.0-or-later` (as `//` or `#` comments,
  after a script's `#!` line); new files get the same two lines.
- Third-party code only with a GPL-3.0-compatible license recorded next to
  it (Reference projects, licensing).

## README

`README.md` is for people who want to install and use the app, not for
developers or agents. Plain and short: what it does, how to build and install
it, how to remove it. No internals, finding numbers, or measurement logs. Don't
make it sound AI-written: no stacked headings for one paragraph, no
"seamlessly", "robust", "ensure", "leverage", no em dashes, no bold on every
other phrase.

## General rules

- This folder is its own git repo, branch `main`, remote `origin` =
  https://github.com/orlfman/platinum-task-manager (created private
  2026-12-02, **public** since 2026-12-07 at the user's request). The `gh` CLI is
  logged in as `orlfman` and git uses it for github.com over HTTPS. Never
  create, delete, or change GitHub repos or their visibility without asking.
- Commit and push only when the user asks. Small commits with an area prefix
  (`data: read amdgpu busy percent`) and a body explaining why. Every
  AI-assisted commit ends with a `Co-Authored-By:` trailer naming the agent
  and model, e.g. `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>` or
  `Co-Authored-By: Gemini <176961590+gemini-code-assist[bot]@users.noreply.github.com>`.
  Git identity is set per repo (`orlfman` with the GitHub noreply address).
  Don't change it.
- Licensed GPL-3.0-or-later since 2026-12-05 (Legal). The theme repo is
  separate and has its own licensing.
- Build into `build/` (or another ignored folder), never into the source tree.
- Never install into `~/.local`, `/usr` or `/usr/local`, register launchers,
  or change the user's desktop configuration without the user's OK.
  **The app is installed system-wide since 2026-12-16** (user's decision;
  `docs/plans/PLAN-PREFERENCES.md` §4.0): built in `build/system` (Release,
  `CMAKE_INSTALL_PREFIX=/usr/local`, a fresh folder, never `build/release`),
  installed by the user with
  `sudo cmake --install ~/Files/Archive/projects/platinum-task-manager/platinum-tm/build/system`:
  `/usr/local/bin/platinum-task-manager`,
  `/usr/local/lib/platinum-task-manager/libplatinum-task-manager-tasks.so`,
  `/usr/local/share/applications/io.github.orlfman.PlatinumTaskManager.desktop`
  and the root helper `/usr/local/libexec/platinum-task-manager-helper`
  (root:root 0755). The old `~/.local` copy was removed the same day.
  Updating needs no new OK, but it needs root: build `build/system`, check a
  `DESTDIR` staging install, then give the user the `sudo cmake --install`
  command for the Terminal panel. Never install into `~/.local` again (its
  launcher would hide the system one). Test installs go to a `DESTDIR` in
  a scratch folder.
- Install layout: the executable finds the plugin at
  `<bindir>/<PTM_PLUGIN_RELDIR>` (relative path set by CMake), falling back to
  its own folder for the build tree. The launcher is generated at configure
  time with `Exec=` set to the installed executable, quoted per the Desktop
  Entry spec when needed. Without the launcher installed, Qt logs a harmless
  portal warning ("App info not found").
- Ask before installing packages or changing system configuration. Commands
  that need root go to the user, to run in the app's Terminal panel. This
  still holds for agents with the two Preferences exceptions above: agents
  never click them or run their commands on the real system. Test the root
  helper's code in process against fixture directories, and the launcher
  with a fake `pkexec`; the user tries the real thing.
- Commands handed to the user use absolute paths (their terminal opens in `~`).
- Never kill, signal, or renice the user's real processes while testing. Test
  process controls on processes the test started.

## Checks

Before finishing any session that changed code:

```bash
cd ~/Files/Archive/projects/platinum-task-manager/platinum-tm
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/release
ctest --test-dir build/release --output-on-failure
```

- Builds with no warnings (also with `-Wall -Wextra`), and the tests pass.
- Performance measured and recorded in today's `docs/performance/YYYY/MM/DD.md`
  (Performance rules), with any matching Current baselines row in
  `docs/PERFORMANCE.md` updated (or the reason it stays noted in the entry) and
  `python3 tools/check-audits.py` passing, or the changelog and `PLAN.md` say
  plainly that it wasn't.
- Run the tests and one launch under ASan/UBSan
  (`-DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"`
  in `build/asan`) **with leak checking on**: plain
  `ctest --test-dir build/asan`, never `ASAN_OPTIONS=detect_leaks=0`. CTest
  passes `tests/lsan.supp`, which holds only accepted third-party leaks (#4,
  Qt's PNG writer). A new suppression needs an audit finding proving the
  leak isn't ours and the user's OK; never suppress our own code.
- Hot path changed: performance numbers recorded (Performance rules).
- `.desktop` output passes `desktop-file-validate`.
- Install changes: `DESTDIR=<scratch> cmake --install` then the `uninstall`
  target leaves nothing of ours behind.
- Visual changes: check them in stock Plasma light and dark
  (`tools/preview-plasma-light.sh`, `tools/preview-plasma-dark.sh`, with
  `--screenshot FILE`), not only in the user's own theme (Platinum).
- When the user says that they tried or saw something, write it down in the
  same session, in the changelog entry: what they tried, the result in their words,
  and the date. Remove it from Next work. Otherwise later agents ask again.
- A change isn't "done" until the user has seen it on screen. Offscreen and
  nested-KWin tests don't count; say plainly when they haven't.

## Test machine facts

This is the user's machine, listed here because it is the only one available
for testing. It is not the target: the app is built for x86_64 Linux systems
in general, and no hardware or distro matters more because it is the one here.
Use these facts to know what can be tested live and what can't. Checked
2026-12-02 unless noted.

- CachyOS, kernel 7.4.x (linux-cachyos), KDE Plasma 6.8.4 on Wayland, Qt 6.12,
  KF6 (checked 2026-12-24). fish is the login shell.
- CPU: Intel Core Ultra 7 270K Plus, hybrid: P-cores = CPUs 0–7 (favored 1 and
  4), E-cores = CPUs 8–23. A CPU view should show P and E cores apart.
- GPUs: AMD Radeon RX 9070 XT 16 GB (RDNA 4, amdgpu, PCI 0000:04:00.0) drives
  the displays; the Intel iGPU is `renderD128` and idles. Don't assume card0
  or renderD128 is the main GPU: find devices by PCI path and driver.
  `amdgpu.runpm=0` is set here, so the dGPU never runtime-suspends on this
  machine, but other machines do.
- 64 GB DDR5 (2 × 32 GB G.Skill DDR5-6000 in 2 of 4 slots, `spd5118`
  sensors on SMBus). Swap: zram (`/dev/zram0`, about 62 GB, priority 100)
  plus a 16 GB NVMe partition (priority 10; its `nvmeN` number changes
  between boots), checked 2026-12-24.
- iGPU (PCI 0000:00:02.0): i915 by default. The user booted it on xe on
  2026-12-24 with `i915.force_probe=!7d67 xe.force_probe=7d67` for the
  [live run](docs/performance/2026/12/24.md#2026-12-24-claude-code-claude-opus-56--first-live-run-on-intels-xe-driver).
  Check which one is bound before a live test.
- Sensors with hwmon drivers: `coretemp`, `amdgpu`, `nvme` (×6), `asus`,
  `acpitz`. `spd5118` (DIMMs) worked on 2026-12-05 but was missing on
  2026-12-24 with kernel 7.4.0-3; cause not known.
- Two 3840×2160 displays at 120 Hz, scale 1 (the 32" is sometimes scaled up).
  Graphs must stay sharp and cheap at 4K and at fractional scales.
- Board sensors (Nuvoton NCT6701D, ASUS EC) have no working kernel driver yet;
  `lm_sensors` is unconfigured. CPU temperature comes from `coretemp`, GPU from
  amdgpu's hwmon.
