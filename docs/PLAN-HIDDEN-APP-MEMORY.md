# Plan: a memory figure for apps that hide themselves

Written 2026-12-23 by Claude Code (Claude Opus 5.6) at the user's request.
**Next task, after everything up to #558 is checked and committed.** Not
started, not audited. It's a small addition during the feature freeze, wanted by the
user. Keep it in a commit of its own.

## 1. Today

KeePassXC and Bitwarden show "Unavailable" for memory on the Applications page.
They set `PR_SET_DUMPABLE` to 0, so the kernel refuses `smaps_rollup`, the only
source of PSS. This is older than #530. Their memory isn't lost. It stays in the
system's row, because `MemoryCollector::read()` can't subtract it.

The Processes page already shows RSS for such a process, with a mark and a tooltip
(user, 2026-12-08, decision 29, choice 2 in `docs/PLAN-PROCESSES-PAGE.md`).

**Mission Center 1.2.0** shows 118 MiB for KeePassXC and 635 MiB for Bitwarden
(user's screenshots, 2026-12-23). Its backend (gng `a5272b3c`,
[`mem_hybrid.rs`](https://gitlab.com/mission-center-devs/gng/-/blob/a5272b3c/platform-linux/src/processes/mem_hybrid.rs))
adds `RssAnon`, `RssShmem` and `RssFile` divided by how many processes map the
same files. That comes from `/proc/<pid>/maps`, which a hidden process refuses
too. Then it counts all files in full, which is plain RSS, without saying so.
Its Bitwarden figure matches 7 of the 8 processes. The main process seems to be
missing, as in our #534.

## 2. The idea

The processes of one app mostly share the same files: Bitwarden's eight all map
the same Electron. So count the shared part only **once per app**:

    app = PSS of its readable processes
        + own memory of each hidden process
        + the largest shared part among its hidden processes

Both parts come from `/proc/<pid>/statm`, which stays readable: field 2 is
resident, field 3 is shared (files and shmem), in pages. Own memory is
resident minus shared.

Measured on this desktop on 2026-12-23, one snapshot, in MiB. "Exact" is PSS.
The figures came from `/proc/<pid>/status` (`RssAnon`, `RssFile`, `RssShmem`).

| App | Processes | Exact | Own memory only | Shared once | Full RSS |
| --- | ---: | ---: | ---: | ---: | ---: |
| Antigravity | 13 | 1222 | 861 (−30%) | 1136 (−7%) | 2384 (+95%) |
| Claude | 19 | 1282 | 1054 (−18%) | 1371 (+7%) | 2398 (+87%) |
| Firefox | 22 | 5555 | 5224 (−6%) | 6136 (+10%) | 9478 (+71%) |
| Dolphin | 1 | 83 | 50 (−40%) | 185 (+123%) | 185 (+123%) |
| Plasma shell | 1 | 458 | 382 (−17%) | 756 (+65%) | 756 (+65%) |
| Bitwarden | 8 | hidden | 225 | **455** | 936 |
| KeePassXC | 1 | hidden | 25 | **118** | 118 |

- With many processes it's within about 10%, on three apps.
- With one process it is plain RSS and much too high, because nothing shows what is
  shared with other apps. It's then the same as on the Processes page.
- "Own memory only" was suggested first, as "at least". It's worse for most apps.

## 3. What the user sees

- The figure instead of "Unavailable", with the mark the Processes page uses for
  RSS ("≈ 455 MB"), and a tooltip: approximate, this app doesn't let others read its exact memory,
  shared memory is counted once and can make it look larger than it is.
- The same for screen readers. The share bar and sorting use the figure as usual.
- "Unavailable" stays for processes that can't be measured at all.
- The system's row gets smaller by the hidden processes' own memory only, never by
  the shared part, like today's rule for PSS without files.

## 4. Building it

- `src/data/systemdata.{h,cpp}`: `AppMemory` gets `approximate`, separate from
  `partial`. In the PSS loop of `MemoryCollector::read()`, only a refusal (`EACCES` or
  `EPERM`) leads to `statm`. Any other error stays as today. Check the start time after
  the read, as for PSS, so a reused PID never counts.
- Use the real page size. Ignore a line where shared is larger than resident.
- `src/app/aboutwindow.cpp`: text, tooltip, accessible text, and the change
  detection that compares `partial` today.
- Read as often as PSS (every 4 s), not on every tick. Today such an app can't be
  cached, because the cache wants `smaps_rollup` to open.
- `tests/systemdata-test.cpp`: all hidden, mixed, one process, refused compared with
  missing, exit during the read, reused PID, odd lines, the system's row.
  `tests/aboutwindow-test.cpp`: text, tooltip, sorting, change from exact to
  approximate and back.
- Expected cost: one small read per hidden process, nothing for other apps. Measure
  the sample before and after, with and without hidden apps.

## 5. To settle first

1. The user's OK on the figure: "shared once", marked as approximate.
2. Does the Processes page stay as it is? A single process can't share "once", so
   its RSS remains right for it. The rows of Bitwarden there add up to more than
   its app row. Suggestion: leave it.
3. Kernels without `smaps_rollup`: the Processes page uses RSS there. Should
   Applications use this estimate too, or stay "Unavailable"?
4. Repeat the comparison with more apps, `statm` instead of `status`, and at another
   time. One snapshot isn't much.
5. Look at a second project before building, as `AGENTS.md` asks: KDE System
   Monitor or htop.
