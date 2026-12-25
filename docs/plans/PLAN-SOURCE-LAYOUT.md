# Organizing the C++ source tree

Implemented on 2026-12-18 against `41e2413` after
reviews #365–#368. All four staged Release files matched byte for byte
([comparison and reproduction steps](../performance/2026/12/18.md#source-layout-comparison)).
See [the project guide](../../AGENTS.md#layout) for ongoing work.

The 28 production translation units and 34 headers are grouped by feature
under `src/`. For example, the GPU collector, helpers and page share a
folder. The existing CMake targets keep their original responsibilities.

## Source inventory

Each `.{cpp,h}` means both existing files. Keep all filenames, including
private header suffixes.

| Folder | Files |
| --- | --- |
| `src/app/` | `main.cpp`, `aboutwindow.{cpp,h}`, `screenshot.{cpp,h}` |
| `src/cpu/` | `cpudata.{cpp,h}`, `cpupage.{cpp,h}`, `clockcounters.cpp`, `clockcounters_p.h`, `raplselect.{cpp,h}` |
| `src/gpu/` | `gpudata.{cpp,h}`, `gpupage.{cpp,h}`, `gpuclients.cpp`, `gpuclients_p.h`, `gpuhelper.{cpp,h}` |
| `src/memory/` | `memdata.{cpp,h}`, `mempage.{cpp,h}`, `memreaders_p.h` |
| `src/network/` | `netdata.{cpp,h}`, `netpage.{cpp,h}`, `netlink_p.h` |
| `src/processes/` | `procdata.{cpp,h}`, `procpage.{cpp,h}`, `appcontrol.{cpp,h}`, `windowtasks.{cpp,h}` |
| `src/preferences/` | `preferences.{cpp,h}`, `clocksettings.{cpp,h}`, `privaction.{cpp,h}`, `privlauncher.{cpp,h}`, `privlauncher_prod.cpp` |
| `src/helper/` | `helpermain.cpp`, `privhelper.{cpp,h}`, `privprotocol.{cpp,h}` |
| `src/data/` | `systemdata.{cpp,h}`, `samplefile_p.h` |
| `src/ui/` | `graphcolors_p.h`, `graphhover_p.h`, `historyring.h`, `labeltips_p.h`, `memorysize_p.h`, `temperaturecolors_p.h` |

Use `data/` for system-wide collection and shared readers, and `ui/` for
widgets and display helpers used by several pages. Keep feature-specific
helpers beside their caller. For example, RAPL selection belongs under
`cpu/` even though the privileged helper also uses the standalone library.
The Preferences launcher runs in the app. Only the helper entry point,
helper implementation and shared protocol go under `helper/`.

Keep `ptm-rapl` Qt-free with AUTOMOC off. Both helper sources that use
RAPL will include `"cpu/raplselect.h"`. The shared UI folder also contains
non-widget helpers such as `historyring.h` and `memorysize_p.h`.

Preserve two existing dependencies during the move.

- `memory/memreaders_p.h` declares the meminfo and swaps readers that
  `data/systemdata.cpp` implements. This keeps the short read path with
  Applications. Memory headers also use `data/systemdata.h` and
  `data/samplefile_p.h`. Both directions stay within `about-system-data`.
- `cpu/cpudata.h` supplies shared types to GPU (`CpuSampleTime`,
  `CpuTemperatureLimits`, `CpuCollector::Clock`), Processes (`CpuTicks`)
  and Preferences (`CounterAccess`). Keep those includes explicit.

Leave the root CMake file, launcher template, license and project documents
where they are. Keep `cmake/`, `tests/`, `tools/`, `tux/`, `screenshots/`,
`docs/` and all local build directories in place. No generated files move.

## Migration checklist

These steps record the original procedure. The move itself is complete.

1. Coordinate a quiet point between feature changes, especially the planned
   Preferences work. If the move lands first, update source references in
   `docs/handoffs/HANDOFF-PREFS-NEW-LOOK.md` in the same change. If Preferences
   lands first, include any new files in the inventory.
   Check the working tree and reserve all affected claims.
   Refresh the file list and capture a passing baseline on the chosen revision.
2. Move the files directly to their final folders with `git mv`. Keep the move,
   includes and CMake paths in one buildable change. Avoid formatting, renames,
   target splits and behavior edits so Git can follow file history.
3. Keep one root `CMakeLists.txt`. Prefix production source paths in libraries,
   helper, plugin, app, `ptm_window_sources` and standalone memory, process,
   network and GPU page tests. Leave resource paths and output locations alone.
4. Use `src/` as the target-scoped include root. Keep sibling includes local
   and qualify cross-folder and test/tool includes, e.g. `"cpu/cpudata.h"`.
   Export the include root from `about-system-data` and `ptm-priv` and supply
   it on other targets where needed. For `"tools/…"` includes, add the
   repository root privately to `memory-data-test`, `memory-page-test`,
   `network-page-test`, `gpu-page-test` and `cpu-page-test`. In
   `tests/aboutwindow-test.cpp`, include the sibling `"privlauncher_test.h"`
   directly so this target needs no repository-root include path.
   Keep generated `.moc` includes unchanged.
5. Preserve the production-only launcher and helper path checks. Verify that
   tests and mockups still use the test launcher and that the privileged
   executable gains no Qt or GUI dependencies. Keep plugin loading unchanged.
6. Rebuild the Layout section of `AGENTS.md` from the resulting tree.
   The old list covered only 26 of 62 production files. Account for
   every source and header by folder, explain the two dependencies above
   and refresh the test, fixture, tool and CMake template descriptions.
   Check the guide against tracked files. Update current handoffs, active
   source links and scripts that compile files directly.
7. Near the top of both `docs/PERFORMANCE.md` and `AUDIT.md`, explain how
   to replay older commands. Record the last pre-move revision in the
   migration and add the move commit ID once it exists. Preserve historical
   entries. For exact reproduction use the entry’s original revision and
   artifacts. To adapt a probe, use `-Isrc`, qualify headers such as
   `"app/aboutwindow.h"` and update explicit source and object paths
   (e.g. `ptm-resize-bench.dir/src/app/aboutwindow.cpp.o`).

## Verification checklist

- Check that each original path has exactly one destination, no production
  C++ files remain at the root, and the diff contains only moves, include
  changes, build wiring and documentation. Check for stale paths in tests
  and tools, including fixture lookup.
- Build the immediate baseline and actual move in separate fresh Release
  directories with the same toolchain, dependencies, flags (`-Wall -Wextra`),
  CMake options (`PTM_BENCHMARKS=ON`) and install prefix. Stage each in its
  own empty `DESTDIR`. Preserve the modification time as well as the
  contents of `tux/sit3-shine.7.gif` when copying the baseline. Qt embeds
  that timestamp. Leave the system installation and manifest untouched.
- Check that both stages have exactly the same four paths and permissions.
  Run `cmp` on each pair of unmodified files (app, task plugin, helper and
  `.desktop` launcher). Record revisions, configuration, paths, sizes and
  comparison results in `docs/PERFORMANCE.md`.
- **One-time user decision #41 (#366).** For this source move alone, a
  complete match of all four staged files counts as the performance check.
  If any comparison fails or cannot be made, investigate and record the
  discrepancy and run the normal Release measurements, including startup,
  sampling, idle CPU, RSS/PSS and sample-to-screen latency. Resolve unexpected
  changes before accepting the move. The exception excludes feature edits.
- In either case, reconfigure and rebuild `build/release` and `build/asan`.
  Run full Release and leak-checked ASan/UBSan CTest and a sanitizer launch.
  Run `desktop-file-validate` on the staged launcher and check `Icon=computer`.
  Launch the staged executable directly and check the embedded Tux banner.
  Record pending desktop review. Uninstall each stage with its own build
  and original `DESTDIR`, then verify all four files are gone.

If verification fails, keep the migration isolated and reverse only its
moves and edits together. Reconfigure the affected development builds.
