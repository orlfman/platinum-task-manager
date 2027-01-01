# Documentation

For the people and agents who work on Platinum Task Manager. How to install and
use the app is in the [project README](../README.md).

## Used all the time

| Document | What it's for |
| --- | --- |
| [Project guide](../AGENTS.md) | The rules for working on this project. Read it first. |
| [Status and decisions](../PLAN.md) | Where things stand, who works on what, what waits to be done, and the user's decisions |
| [Changelog](../CHANGELOG.md) | Unfinished work, the newest sessions and what happened on each day. The entries are in [changelog/](changelog/). |
| [Audit register](../AUDIT.md) | Findings that are still open. All of them are in the [index](audits/INDEX.md). |
| [Performance](PERFORMANCE.md) | How to measure and current baselines. Daily logs are in [performance/](performance/). |
| [Workarounds and assumptions](WORKAROUNDS.md) | What the code relies on in other software. Look here before changing code, and after updates of Qt, Plasma or the kernel. |

## Plans

A plan says why something works the way it does. The states are from
2026-12-24. What was built later or differently is in
[Status and decisions](../PLAN.md).

### Pages

| Plan | What it covers | State |
| --- | --- | --- |
| [System Information](plans/PLAN-SYSTEM-INFORMATION.md) | Processor and graphics cards in the box on the Applications page | Built |
| [Menu](plans/PLAN-MENU.md) | Settings row in the sidebar, right-click menu on applications | Built |
| [Processes](plans/PLAN-PROCESSES-PAGE.md) | The list of single processes, with filter and actions | Built |
| [CPU](plans/PLAN-CPU-TAB.md) | The sidebar, the CPU graph, details and the view of every core | Built |
| [Memory](plans/PLAN-MEMORY-PAGE.md) | Graph, details and the composition bar | Built |
| [Disk](plans/PLAN-DISK-PAGE.md) | Disks, activity, free space and temperatures | Built |
| [Network](plans/PLAN-NETWORK-PAGE.md) | Ethernet and Wi-Fi. For recording on other pages, the background graphs plan applies. | Built |
| [GPU](plans/PLAN-GPU-PAGE.md) | AMD, Intel and NVIDIA graphics cards | AMD and Intel built, NVIDIA postponed |

### Readings and hardware

| Plan | What it covers | State |
| --- | --- | --- |
| [Update interval](plans/PLAN-UPDATE-INTERVAL.md) | How often the CPU page updates. The next plan replaces parts of it. | Built |
| [Default update interval](plans/PLAN-DEFAULT-UPDATE-INTERVAL.md) | The saved default for CPU, Memory, Disk, Network and GPU. Applications and Processes don't follow it. | Built |
| [Background graphs](plans/PLAN-BACKGROUND-GRAPHS.md) | Graphs that keep recording on other pages | Built |
| [CPU clocks](plans/PLAN-CPU-CLOCKS.md) | P-core and E-core speeds, Precise clocks | Built |
| [Temperature colours](plans/PLAN-TEMPERATURE-COLOURS.md) | Colours at the high and critical limits | Built |
| [AMD CPU temperature](plans/PLAN-AMD-CPU-TEMPERATURE.md) | `k10temp` and `zenpower` | Built, not tried on AMD hardware |
| [AMD CPU power](plans/PLAN-AMD-CPU-POWER.md) | Power on AMD processors, with and without RAPL | RAPL built, the AMD sources wait until after the feature freeze |

### App control and settings

| Plan | What it covers | State |
| --- | --- | --- |
| [App control](plans/PLAN-APP-CONTROL.md) | Close Application and End Task for every app | Built |
| [Apps on LXQt](plans/PLAN-LXQT-APPS.md) | Login scope, safe actions, desktop warnings and duplicate PIDs (#606, #630, #637) | Built and audited (`6d266b3`), user trial pending |
| [Missing apps on LXQt, Close on labwc](plans/PLAN-LXQT-GAPS.md) | Apps known by their command, and labwc's window list (#640, #641) | Both parts built over `bf558aa`, audited and tried on LXQt in part ([handoff](handoffs/HANDOFF-LXQT-GAPS.md)) |
| [Paint.NET, Steam and tray apps on LXQt](plans/PLAN-LXQT-STARTS.md) | Shell launchers, Steam and its games, and the question for tray apps on labwc (#668 to #679) | Built and narrowed after self-audit, awaiting independent review and user trials |
| [Drives that don't answer](plans/PLAN-NETWORK-DRIVES.md) | Menu entries on a drive whose server is gone (#654) | All three steps installed and tried by the user. [Later fixes of #775 through #777](audits/2026/12/31.md#2026-12-31-codex-gpt-6--independent-recheck-of-drive-errors-during-cancellation-777) verified in code and committed, not installed yet |
| [Close without a window list](plans/PLAN-CLOSE-WINDOW-LIST.md) | Close when it can't see any windows (#603, #607) | Built |
| [libsystemd](plans/PLAN-LIBSYSTEMD.md) | Session counts and login scope warnings through libsystemd (#609) | Built |
| [Memory of hidden apps](plans/PLAN-HIDDEN-APP-MEMORY.md) | An approximate figure for apps that hide themselves | Built |
| [Preferences](plans/PLAN-PREFERENCES.md) | The Preferences window, CPU power and hardware counters | Built |
| [Screenshots](plans/PLAN-SCREENSHOT-DECORATION.md) | Take Screenshot with title bar and shadow | Built |

### Project upkeep

| Plan | What it covers | State |
| --- | --- | --- |
| [Source layout](plans/PLAN-SOURCE-LAYOUT.md) | The folders in `src/` | Done |
| [Build cleanup](plans/PLAN-BUILD-CLEANUP.md) | Old compiled files in `build/` | Done |
| [Audit history](plans/PLAN-AUDIT-CLEANUP.md) | The daily audit reports and the index | Done, still the guide for counting findings |
| [Record of workarounds](plans/PLAN-WORKAROUNDS.md) | How the record of workarounds came about | Done |
| [Docs layout](plans/PLAN-DOCS-LAYOUT.md) | This folder | Done |
| [Performance layout](plans/PLAN-PERFORMANCE-LAYOUT.md) | Daily files for `docs/PERFORMANCE.md` and the current baselines table | Done |

## History

- [Handoffs](handoffs/) describe one step of a plan. The [independent audit of #609](handoffs/HANDOFF-LIBSYSTEMD-AUDIT.md)
  is complete. See the [audit register](../AUDIT.md) for current findings.
- [Audit reports](audits/) are sorted by day. The [index](audits/INDEX.md) finds
  a finding by its number.
- [Changelog entries](changelog/) are sorted by day (`YYYY/MM/DD.md`), oldest
  first and append-only once committed.
- [Earlier status notes](STATUS-HISTORY.md) are what stood in
  [Status and decisions](../PLAN.md) until 2026-12-25. Nothing is added there.
- [Performance logs](performance/) are sorted by day (`YYYY/MM/DD.md`),
  append-only once committed. [Performance](PERFORMANCE.md) holds the measurement
  guide and current baselines.
- The [migration trace](FINDING-RECONCILIATION-2026-12-23.md) shows where the
  first 529 findings in the index come from.

**Old links:** until 2026-12-24 the plans and handoffs were directly in `docs/`.
Audit reports and the migration trace aren't changed afterwards, so 24 links in
reports and four in the trace lead to the old place. The file names are the
same, and the tables above have the new links.
