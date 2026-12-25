# Plan: a memory figure for apps that hide themselves

Written 2026-12-23 by Claude Code (Claude Opus 5.6) at the user's request.
**Built on 2026-12-24**, not yet checked independently. The user settled the
choices in section 5 on 2026-12-24. Gemini reviewed the design the same day
(`build/design-memory/gemini.md`), section 6 says what changed. It's a small addition during the feature freeze, wanted by the
user. Keep it in a commit of its own.

## 1. Today

KeePassXC and Bitwarden show "Unavailable" for memory on the Applications page.
They set `PR_SET_DUMPABLE` to 0, so the kernel refuses `smaps_rollup`, the only
source of PSS. This is older than #530. Their memory isn't lost. It stays in the
system's row, because `MemoryCollector::read()` can't subtract it.

The Processes page already shows RSS for such a process, with a mark and a tooltip
(user, 2026-12-08, decision 29, choice 2 in `docs/plans/PLAN-PROCESSES-PAGE.md`).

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
        + the largest shared part among its hidden processes,
          less the shared part in the PSS of its readable ones, never below 0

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
- Repeated on 2026-12-24 with `statm`, three times within 12 seconds with almost no change:
  Antigravity (12 processes) −3%, Claude (17) −7%, Firefox (12) +11%.
- Resident memory in `statm` matched `Rss` in `smaps_rollup` to within 0.1% for all 65 readable
  processes (kernel 7.4.0).
- KDE System Monitor (libksysguard `8960db91`, `readProcStatm()`) and htop (`069c4dda`,
  `LinuxProcessTable_readStatmFile()`) also take own memory as resident minus shared from `statm`.
  htop shows no PSS for a process that refuses it. Neither adds it up per app.
- "Own memory only" was suggested first, as "at least". It's worse for most apps.

## 3. What the user sees

- The figure instead of "Unavailable", with the mark the Processes page uses for
  RSS ("≈ 455 MB"), and a tooltip: approximate, this app doesn't let others read its exact memory,
  shared memory is counted once.
- An app with one process looks the same (KeePassXC "≈ 118 MB"). Its tooltip says that the true
  figure is probably smaller. With several processes it can be larger or smaller.
- The same for screen readers. The share bar and sorting use the figure as usual.
- "Unavailable" stays for processes that can't be measured at all.
- The system's row gets smaller by the hidden processes' own memory only, never by
  the shared part, like today's rule for PSS without files.
- The rows can add up to more than the memory in use, by the shared part. System can be a bit too
  low: processes that start as copies share some of their own memory too, and each reports all of it.
  Measured on 2026-12-24 for readable apps: 30 to 136 MB for each large one.
- An app with only some hidden processes gets the ≈ if the estimated part is at least 1 % of the figure (user,
  2026-12-24). That part is the own memory of the hidden ones and the shared memory added for them. Below that the figure
  has no mark and the tooltip says that a small part is estimated. Seen with our own row: `ksystemstats_intel_helper`,
  which reads the Intel GPU, has a file capability and hides, with 0.2 of 42.3 MB.
- System's tooltip mentions approximate figures only if an app has the mark.
- Only the memory column explains the figure (user, 2026-12-24, #561). The name shows the name, and the share its
  percentage, with "approximately" for a marked app. The heading's tooltip explains the ≈.

## 4. Building it

- `src/data/systemdata.{h,cpp}`: `AppMemory` gets `estimate` (none, small, part or all), separate from
  `partial`. In the PSS loop of `MemoryCollector::read()`, only a refusal (`EACCES` or
  `EPERM`) leads to `statm`. Any other error stays as today. Check the start time after
  the read, as for PSS, so a reused PID never counts.
- Use the real page size. Ignore a line where shared is larger than resident.
- `src/app/aboutwindow.cpp`: text, tooltip, accessible text, and the change
  detection that compares `partial` today.
- Read on every tick and never cache an approximate row. That costs 10 to 25 µs (Gemini's measurement),
  and nothing can go stale. An exact row is cached as before.
- The memory column has to fit the longest approximate figure. It fits today at 10 pt, but not with
  larger fonts in Breeze.
- Always compare the start time, also without PSS tracking, and don't count a process whose start
  time wasn't recorded (#560).
- `tests/systemdata-test.cpp`: all hidden, mixed, one process, refused compared with
  missing, exit during the read, reused PID, odd lines, the system's row.
  `tests/aboutwindow-test.cpp`: text, tooltip, sorting, change from exact to
  approximate and back.
- Expected cost: one small read per hidden process, nothing for other apps. Measure
  the sample before and after, with and without hidden apps.

## 5. Settled by the user, 2026-12-24

1. The figure is "shared once", marked with ≈, for apps with one process too. "Up to 118 MB" was
   the alternative for those.
2. The Processes page stays as it is. Bitwarden's processes add up to more there than its app row.
3. Kernels without `smaps_rollup` keep "Unavailable" on the Applications page.

## 6. After the design review, 2026-12-24

- Shared memory counted twice in apps with readable and hidden processes. Corrected in section 2. With one
  process at a time treated as hidden, the worst error of four apps fell from +13 to +20 % to
  −13 to +11 %, the typical one from about +5 % to within 1 %.
- "System never shows too little" was wrong, see section 3.
- The largest shared part doesn't jump when another process takes the lead. It can drop when the
  leading process exits.
- Left out, agreed with the user: reading files through an open process folder, because the start time already
  shows that both reads hit the same process. Known limit: a hidden process that fills much memory and
  then makes many copies of itself is counted many times over, and System can fall to 0.
- Measured with four test processes of a known size (2026-12-24): 260 MB, of it 120 MB in one shared file. Readable, they added
  259 MB to a row of 1373 MB. Hidden, they added 142 MB, because the row's other shared memory was already larger than that
  file. So a row with some hidden processes can miss up to their shared part. Nothing readable shows which files they use.
- Our own row is close to the limit on a lean desktop: the helper's 0.24 MB are 0.6 % of 42 MB, but 1 % of 23.8 MB.
