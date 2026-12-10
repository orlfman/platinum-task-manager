# Audit log

Status: open P1 0, P2 2, P3 3. Claude Code verified the temperature colour build (2026-12-10): a Disabled-cap mutation was caught by temperatureContrast(low-contrast-to-white), only the two planned tooltip assertions changed, Release 13/13, light and dark 100% contact sheets checked by eye; #190–#194 closed, the costs are real work. Decision 32 (`#190–#194`) implementation verified by Gemini 4 Neon (2026-12-10) in the working tree on `791a9c8`: Intel `coretemp` signed-millidegree discovery limits rounded to whole °C (`Chip` / `Derived` `crit − 15` / `Default` `80/95`), rounded-°C state classification, AMD fixed `80/95` with zero limit-file opens (`inotify` `IN_OPEN`), hottest-core fallback tracking both hottest °C and more-severe core with limits, `KColorScheme::Window` (Details) vs `KColorScheme::View` (`CpuCoresView`), all three `QPalette::ColorGroup`s (`Active`, `Inactive`, `Disabled`) cached on construction/`PaletteChange` with zero-recompute deactivation switching, bounded 100-step contrast guard against each widget's own `palette()` background sharing `relativeLuminance`/`contrastRatio` with `contrastingUsageText()`, black/white low-contrast fallback and `Disabled` `min(4.5, normalRatio)` cap, Details resets (`setPalette(QPalette())`, `accessibleDescription`), `aboutwindow.cpp:3021–3024` core-state reset, `CpuCoresView` online-leader-only colouring + shared SMT sibling tooltip/accessible text + combined parenthetical + shared/inline limits + `LanguageChange`/`LocaleChange`, `KF6::ColorScheme` in all 8 CMake targets & `README.md` (`ldd` confirms no new runtime library), `tools/cpu-presets.h` & `tools/cpu-sample-bench.cpp`, `CpuDataTest` 67/67 + `CpuPageTest` 30/30 (only planned `:1021, :1027` updates; `:773` & `:1035` preserved; zero loosened assertions), 6 independent Release mutations (`strict-gt`, `drop-derived`, `raw-milliC`, `view-uses-window`, `active-only-pens`, `drop-black-white`) failing exact targeted assertions with byte-identical restore (`cpudata.cpp` `sha256=f8b7840791ee...`, `cpupage.cpp` `sha256=2621cb410d85...`), raw `build/temperature-colours/` logs recomputed and matching `docs/PERFORMANCE.md` (Intel discovery `+1.47–1.48 ms` wall / `+120–122 µs` CPU / `+150` temp allocs; steady ticks flat at `0` allocs; warning Per core paint `+0.4–0.6 µs`; threshold crossing `+4.7–4.8 µs`; focus/startup/idle flat) plus independent P-core 5 bench spot-check and visual inspection of all 8 light/dark 100%/150% Total/Per core contact sheets (56 captures), SPDX/Claims/`desktop-file-validate`/scope clean, and warning-clean Release (`-Wall -Wextra -DPTM_BENCHMARKS=ON`, 0 warnings, 13/13), leak-checked ASan/UBSan (`UBSAN_OPTIONS=halt_on_error=1`, 13/13), and no-libudev (`0` `PTM_HAVE_LIBUDEV`, 13/13) CTest suites all verified passing; no new findings (closure, commit, cost acceptance, and regular desktop review remain pending). CPU temperature colours (decision 32, #190–#194) are built and exercised in the working tree on `791a9c8` (Codex, 2026-12-10). The paired `1084c1d` measurements and visual checks are recorded in `docs/PERFORMANCE.md`. Regular desktop review is pending. #189 (P3, open): RAPL zone ids are hex in sysfs but parsed as decimal, so top-level zones 10 and up (intel-rapl:a, …) would be skipped; Xeon 6 TPMI zones otherwise already work. #188 (P3, open, decided): the AMD tooltip's "Node N" can be read as a NUMA node on EPYC; the user chose to keep "Node N" and add a clarifying line. Claude Code verified the AMD CPU temperature build (2026-12-09): a duplicate-PCI-slot mutation was caught by amdTemperatures(pci-fallbacks), the four replaced test lines are the planned ones (#63 item 1 kept), Release 13/13, and the dark 150% contact sheet checked by eye; #182–#187 closed, real Ryzen check pending. Decision 31 (`#182–#187`) implementation verified by Gemini 4 Neon (2026-12-09) in the working tree on `6efde55`: driver-group priority (`coretemp > k10temp > zenpower`), `Tdie`-over-`Tctl` label matching including `zenpower` `"cpu<N> "` prefixes, pre-Zen unlabelled `temp1_input` guard (never on labelled hwmons or `zenpower`), zero `Tccd` opens (verified via `inotify` `IN_OPEN`), PCI-slot node parsing (`readlink(device)` + `device/uevent` `PCI_SLOT_NAME=`, `0x18..0x1f`, deterministic numeric-`hwmon` fallback on missing/invalid/duplicate slots) and `CpuTemperatureKind` (`Package`/`Node`), `hasCoreTemperatureSensors` (`any(sensor.core >= 0)`), all four `aboutwindow.cpp` core-read gates (`:2346, :2759, :2991–2995, :2998–3009`) and hotplug transitions, `CpuCoresView` geometry/decision-23 `usageRoom`/fixed minimum height/paint/tooltip/`shares`/accessibility gating, Details `Reading…` before discovery + Power relocation into `(2..3, 0)` spanning 2 cols when no sensors + `QToolTip::hideText()` on hide + preserved sensor presence across `setSampleView(nullptr, …)`, `tools/cpu-presets.h` & `tools/cpu-sample-bench.cpp --root` & `docs/PLAN-CPU-TAB.md` §6, `CpuDataTest` 47/47 + `CpuPageTest` 22/22 + `AboutWindowTest::absentCoreTemperatureSampling()` (only the planned 5 existing test updates; decoy `cpudata-test.cpp:511` & `#63 item 1` preserved; zero loosened assertions), 6 independent Release mutations (`prefer-tctl`, `ignore-zenpower-prefix`, `drop-driver-priority`, `open-tccd`, `forget-null-sample`, `ungate-restart-sampling`) caught on exact intended assertions with byte-identical restore (`cpudata.cpp` `sha256=d5d26607...`, `cpupage.cpp` `sha256=d4349a33...`, `aboutwindow.cpp` `sha256=9fce084c...`), raw `build/amd-temps/` logs recomputed and matching `docs/PERFORMANCE.md` (live Intel flat at `19.13 → 19.16 µs` Total / `23.95 → 24.04 µs` Per core, `0` allocs; AMD fixture `+0.6–0.7 µs`/node; Per core paint `−4.6–4.8 µs` on AMD; startup/idle flat) plus independent P-core 5 bench spot-check and visual inspection of all 4 light/dark 100%/150% contact sheets + individual captures (`Intel` pixel-identical `4/4`), SPDX/Claims/`desktop-file-validate`/scope clean, and warning-clean Release (`-Wall -Wextra -DPTM_BENCHMARKS=ON`, 13/13), leak-checked ASan/UBSan (`UBSAN_OPTIONS=halt_on_error=1`, 13/13), and no-libudev (`0` `PTM_HAVE_LIBUDEV`, 13/13) CTest suites all verified passing; no new findings (closure, commit, Intel desktop review, and real Ryzen hardware check remain pending). Decision 31 (#182–#187) is built in the working tree on `6efde55` (Codex, 2026-12-09). Release, leak-checked ASan/UBSan and no-libudev each passed 13/13, and all eleven mutations failed their targeted checks and were restored byte-for-byte. Paired Release results against `c8db184` and stock Plasma mockups are recorded in `docs/PERFORMANCE.md`. The user’s Intel desktop review and real AMD verification are pending. Claude Code verified the #177–#181 fix (2026-12-09): a cooldown-reset mutation was caught by ownershipRefreshFailureRestartsCooldown and all six ownershipSetupFailures rows, the three changed existing assertions are the planned tightenings, Release 13/13; #177–#181 closed. `#177–#181` implementation verified by Gemini 4 Neon (2026-12-09) in the working tree on `04eee36`: explicit `lastWatchFailure` health tracking (zero `watchClock` calls on healthy disabled/non-systemd/systemd ticks, 30 s cooldown with immediate `refreshOwners` retry and cooldown reset on failed retry, owner polling while unhealthy), fail-closed `cgroupsChanged()` (`std::memcpy` header copy, overflow-safe `remaining`/`event.len` bounds, `event.mask == IN_MODIFY && event.wd >= 0` allowlist covering `IN_UNMOUNT`/unexpected masks, full drain to `EAGAIN`/`EWOULDBLOCK` on `Modified` and immediate `Topology` return on topology/malformed/EOF/error), `ProcessDataTest` 84/84 passing (including strict `UBSAN_OPTIONS=halt_on_error=1`, 3 planned tightened updates + 18 new rows, zero loosened assertions), 6 independent Release mutations (`retry-every-tick`, `modify-as-topology`, `ignore-IN_IGNORED`, `denylist-no-IN_UNMOUNT`, `watch-fd-lt-zero`, `drop-wd-check`) failing exact intended assertions with byte-identical restore (`sha256=5011aad79d3a224ca7e5d2b6bb48a0be3254fb68bfcd5bb34c4d3e6489e7e776`), all 16 raw `build/cgroup-177/pairs/*.csv` logs recomputed and matching `docs/PERFORMANCE.md` (modify-only `−528.66 µs` wall / `−76.33 µs` CPU / `0` rebuilds; persistent failure `−542.80 µs` wall / `−105.75 µs` CPU / `1,680 → 112` retries; unchanged flat at `3` allocs/tick and `0` clock calls) plus independent 30-tick P-core 6 spot-check, SPDX/Claims/scope clean, `desktop-file-validate` clean, and warning-clean Release (`-Wall -Wextra -DPTM_BENCHMARKS=ON`), leak-checked ASan/UBSan, and no-libudev (`0` `PTM_HAVE_LIBUDEV`) CTest suites all verified passing (12/12 binary/GUI suites each plus `preview-plasma` 1/1); no new findings (closure, commit, and desktop review remain pending). #177–#181 fixed in the working tree on `04eee36` (Codex, 2026-12-09). All five mutations failed and were restored byte-for-byte. Release, leak-checked ASan/UBSan and no-libudev each passed 13/13. Paired Release results are in `docs/PERFORMANCE.md`. Claude Code reviewed Gemini's #177/#178 plan audit (2026-12-09): #179–#181 accepted as P3 and folded into one revised plan for #177–#181, in that entry. #177 and #178 fix plans audited by Gemini 4 Neon (2026-12-09) on `04eee36` (working-tree `AUDIT.md`): core direction sound, 3 P3 findings logged (#179–#181) covering explicit unhealthy-watch state (never `watch.value < 0`, which would regress non-systemd/disabled `#171`) + dedicated clock seam & zero healthy-tick clock calls (`#179`), fail-closed `event.mask == IN_MODIFY && event.wd >= 0` allowlist (covering `IN_UNMOUNT`/unexpected masks) + `std::memcpy`/overflow-safe UBSan parsing & drain rules (`#180`), and the broken `IN_IGNORED` mutation on normal scope removal (still caught by parent `IN_DELETE`), naming the 3 existing tests in `tests/procdata-test.cpp` that intentionally change, missing edge-case rows, and benchmark/check gaps (`#181`). #177 and #178 (P3, original findings): while watch setup keeps failing, the watch rebuild is retried every Processes tick; and a modify-only cgroup event rebuilds every watch. Both verified in the code by Claude Code 2026-12-09; both paths are rare (an idle desktop saw zero cgroup events in 90 s). Claude Code verified the #173–#176 fix (2026-12-09): a move-assignment mutation was caught by fdOwnership(move-assign) and 16 ownership rows, Release 13/13, no existing test line removed; #173–#176 closed. `#173–#176` implementation verified by Gemini 4 Neon (2026-12-09) in the working tree on `43d7ac6`: shared `About::Detail::Fd` in `samplefile_p.h` (`Fd() noexcept = default`, `explicit Fd(int) noexcept`, deleted copy ops, `noexcept` move ops, self-reset guard + `noexcept` on `reset()`, 5 `static_assert`s), `procdata.cpp` using `Detail::Fd` across all 12 sites with `watch.reset()` before `ops.init` and `watch = std::move(next)` preserving all 5 `watchCgroups()` paths plus `Ownership` copy `static_assert`s, `NetworkEventTransport` copy ops deleted in `tests/aboutwindow-test.cpp` (`netdata.h` untouched), 5 new `ProcessDataTest::fdOwnership` rows (66/66 passing, zero existing test lines modified/removed), 4 independent mutations (`self-reset`, `moved-from`, `move-assign`, and dropping `explicit`) failing exact intended assertions/compile checks with byte-identical restore (`sha256=e30777f51df5af104f1b7456fd50d56f564e7023b9dd8aa4c2164cb4e1e0c296`), all 80 paired numbers across 16 raw `build/fd-173/pair-*.log` files matching `docs/PERFORMANCE.md` (no repeatable shift; `procdata.cpp.o` `.text` `86,428 → 86,392` B) plus independent 5-sample P-core 6 spot-check, SPDX/Claims/scope clean, `desktop-file-validate` clean, and warning-clean Release (`-Wall -Wextra -DPTM_BENCHMARKS=ON`) 13/13, leak-checked ASan/UBSan 13/13, and no-libudev (`0` `PTM_HAVE_LIBUDEV`) 13/13 CTest runs all verified; no new findings (closure and commit remain pending). #173–#176 fixed in the working tree on `43d7ac6` (Codex, 2026-12-09). Release, leak-checked ASan/UBSan and no-libudev passed 13/13 each. All three targeted mutations failed and the restored header byte-matched. Paired Release sweep timings were within run-to-run variation. Claude Code verified the #168–#172 fix (2026-12-09): two extra mutations (missing app.slice treated as a failure; watch after opening) were caught, Release 13/13, no existing test line removed; #168–#172 closed. `#168–#172` implementation verified by Gemini 4 Neon (2026-12-09) in the working tree on `d356572`: decoupled `Ownership::rebuildWatches` (zero rebuilds on process churn and desktop edits, rebuild before `readProcessOwners()` on first setup/cgroup events/`refreshOwners`/incomplete prior setup), `cgroup.procs` `IN_MODIFY` watch for occupied-scope moves (`#169`), explicit-stack watch-before-scan `opendir()`/`readdir()` walk skipping symlinks and exposing errors (`#170`), exact `ENOENT`/disabled/non-systemd/idle-systemd/fatal-`read()`/EOF/partial-fd-cleanup state machine (`#171`), 20 new `ProcessDataTest` rows (61/61 passing; `ownershipInvalidation()` byte-identical to `d356572`; `/proc/self/fd` & `fdinfo` leak checks; sandbox-clean), all 5 independent Release mutations failing exact intended assertions with byte-identical restore (`sha256=0735ac5c0502bb78e5381261640f7a77d97c6587cf224a6d7002978a6c805178`), all 16 raw `build/cgroup-watch/pairs/*.csv` logs matching `docs/PERFORMANCE.md` (churn `−513.35 µs` median wall / `4,375 → 476 µs` p90 / `0` rebuilds; unchanged flat at `3` allocs/tick; cgroup change `+5.25 µs` median CPU / `−459` allocs/tick) plus independent 20-tick spot-check and off-page `processSampling()` zero-walk verification, SPDX/Claims/scope clean, `desktop-file-validate` clean, and warning-clean Release (`-Wall -Wextra`) 13/13, leak-checked ASan/UBSan 13/13, and no-libudev 13/13 CTest runs all verified; no new findings (desktop verification and closure remain pending). #168–#172 are fixed in the working tree on `d356572` (Codex, 2026-12-09). Release, leak-checked ASan/UBSan and no-libudev passed 13/13 each. Claude Code reviewed Gemini's #168 plan audit (2026-12-09): #169 and #171 accepted as P2, #170 confirmed (QDirIterator lookahead reproduced on Qt 6.12.1) and lowered to P3, #172 accepted, including the correction to Claude's "+25%" wording; the revised #168 plan is in that entry and #168–#172 were assigned to Codex as one fix. #168 fix plan audited by Gemini 4 Neon (2026-12-09) on `d356572`: core direction sound, 4 findings logged (#169–#171 P2, #172 P3) covering silent moves between occupied scopes without `cgroup.procs` (`IN_MODIFY`), `QDirIterator` lookahead watch-after-scan race (replace with watch-before-scan `opendir`/`readdir`), missing `ENOENT` boundary rules (idle-spin regression on non-systemd, idle systemd, and empty `appSlice`, plus existing `ownershipInvalidation()` fixture without `cgroup.events`), unhandled fatal `read()` errors and partial-watch cleanup on `ENOSPC`, and measurement/test/mutation/sandbox-benchmark gaps. #168 (P3, original finding): the Processes cgroup watches are rebuilt on every process-set change and watch setup errors are ignored; verified and measured by Claude Code 2026-12-09. Claude Code verified the screenshot decoration build (2026-12-09): a transient-check mutation failed both dialog rows, and a full Release run under a read-only monitor on the user's real session bus saw zero ScreenShot2 or getWindowInfo calls; #161–#167 closed as built and verified, the user's desktop check pending. Screenshot decoration build (decision 30, working tree on `4f8743e`) audited by Gemini 4 Neon (2026-12-09): `#161–#167` implementation verified across privacy/identity (unique-owner pinning confirmed live `:1.10`, pre-read `getWindowInfo` with strict `QMetaType` checks on PID/desktopFile/hasTransientParent/type/caption, fail-closed pipe close unread, zero peer metadata logging, single-flight), real-KWin isolation (`offscreen` gate, `tests/private-gui-session.sh` activation-free private bus, direct-run guard failing before any test on real session bus, and read-only `dbus-monitor --session` recording `0` `ScreenShot2`/`getWindowInfo` calls across full 13/13 Release CTest), safe pipe reading and lifetime (`pipe2(O_CLOEXEC)` + `O_NONBLOCK`, RAII `Fd`, synchronous `toDBusMessage()` verified in `libQt6DBus.so.6` before `takeFileDescriptor()`, bounded 25 ms `poll()` slices with `std::stop_token`, C++20 `std::stop_callback` destruction order before `QEventLoop`, overflow-safe 256 MiB / 16384 px / 6-format allow-list / stride padding / exact-EOF validation), user-approved trigger order & clean-frame fence (`QWaylandShmBackingStore::flush()` -> `QWaylandWindow::commit()` synchronous commit and GUI-thread `QWaylandDisplay::flushRequests()` dispatch verified in `libQt6WaylandClient.so.6`, `wl_display_sync` 250 ms bounded fence, double `active()` check), silent fallback + preserved disk-error warnings + `#145` all-5-page saves, 8-target `ptm-screenshot` / `Qt6::DBus` / `libwayland-client` linkage and desktop key (`desktop-file-validate` clean), 44 `decoratedScreenshot` rows + 150% DPR `success`/`padded` + byte-identical `screenshotSaves()` (zero loosened assertions), all three independent Release mutations failing intended assertions with byte-identical restore (`sha256=5d329c9e7a1a559d470140589bedb90f3ea10dd904aa8c0cb7bae5ce58406200`), raw `build/screenshot-decoration/` JSONL/bus logs matching `docs/PERFORMANCE.md` (flat startup/idle/fallback, real on-demand decorated work), SPDX/GPL-3.0-or-later licensing, and warning-clean Release (`-Wall -Wextra`, `-DPTM_BENCHMARKS=ON`) 13/13, leak-checked ASan/UBSan 13/13 (only accepted `#4` `QImage::save` suppression), and clean no-libudev 13/13 CTest runs all verified; no new findings (desktop review, `#161–#167` closure, and decorated-path cost acceptance remain pending). Decision 30 builds #161–#167 in the working tree on `4f8743e` (Codex, 2026-12-09). Desktop review and acceptance of the decorated-path cost are pending. Claude Code reviewed Gemini's screenshot plan audit (2026-12-09): #161–#167 confirmed at Gemini's severities (#164's removed permission check verified in the installed KWin 6.8.4 binaries; getWindowInfo present); #161–#167 addressed in the revised `docs/PLAN-SCREENSHOT-DECORATION.md` (Claude Code, 2026-12-09). Screenshot decoration plan (`docs/PLAN-SCREENSHOT-DECORATION.md`, decision 30, working tree on `a11bf00`) audited by Gemini 4 Neon (2026-12-09): 7 findings logged (#161–#163 P1, #164–#166 P2, #167 P3) against KWin `v6.8.4` (`0fc378024a`), Spectacle `v6.8.4` (`1a3305b78c`), live read-only D-Bus introspection (`Version = 5`), and current code, covering opaque `windowId` + impossible/unsafe size-based identity check + focus/dialog races (`getWindowInfo` pre-read PID/transient/type/desktopFile/caption verification and fail-closed rule), pipe-read hang / fd & shutdown lifetime / raw-metadata validation (including Spectacle's traps), existing `screenshotSaves()` calling real KWin unless isolated + missing test matrix, KWin 6.8.4 having dropped `X-KDE-DBUS-Restricted-Interfaces` in `0ea31ae72` (while Plasma ≤ 6.7 still enforces it via `/proc/<pid>/exe` + `Exec=` full path), Wayland vs D-Bus socket ordering race at `singleShot(0)` capturing the floating rail, missing `Qt6::DBus` linkage on 7 test/bench targets + GUI-thread D-Bus traps + incomplete Section 5 measurement matrix, and minor code/KWin 6.8.4 doc inaccuracies. #159 closed as a non-issue by the user (2026-12-09): blank icons when the theme lacks every name is the same freedesktop icon-theme limit most Linux apps share, and it never triggers on a normal Plasma desktop. Claude Code verified the #160 fix (2026-12-09): both sites now fill placeholders once; Release 13/13; Processes step 3 ready to commit. #160 fix verified by Gemini 4 Neon (2026-12-09) in the working tree on `c67e406`: single multi-argument `.arg()` in `ProcessPage::confirmAction()` (`procpage.cpp:773`) and `ApplicationMemoryModel::data()` (`aboutwindow.cpp:495`), full-tree grep of all 192 `.arg()` lines (all remaining chains use only integers/hex/translated labels; zero variable-receiver second-pass substitutions on formatted strings) and rich-text/HTML audit (`Qt::PlainText` on `QMessageBox`/labels and `toHtmlEscaped()`/`textTooltip`/`plainTooltip`/`tipText` on tooltips across `procpage.cpp`, `aboutwindow.cpp`, `netpage.cpp`, `mempage.cpp`, `cpupage.cpp`), zero loosened test assertions, both independent Release mutations (chained `.arg()` restored in `procpage.cpp` and `aboutwindow.cpp` failed `processConfirmationPreservesPlaceholders` 2/2 and `cpuColumnDisplayAndSteadyState`; byte-compared restore), clean scope, and warning-clean Release 13/13, leak-checked ASan/UBSan 13/13, and no-libudev 13/13 CTest runs all verified; no new findings. #160 is fixed in the working tree (Codex, 2026-12-09). Claude Code reviewed Processes step 3 (2026-12-09) and closed the Network findings #136–#142 and the Processes findings #148–#154 and #156 as built and verified across their steps; #160 (P3, the confirmation's chained .arg() lets a process name containing %1 alter the text) logged; #159 stays open; Release 13/13. Processes page step 3 (actions, working tree on `c67e406`) audited by Gemini 4 Neon (2026-12-09): `#149` preparation and pre-signal identity checks (`pidfd_open(pid, 0)` without `PIDFD_THREAD`, `pid <= 1` / `> INT_MAX` refused, `liveness()` `POLLIN|POLLHUP` → `ESRCH`, pinned `/proc/<pid>` directory fd, `st_uid`, `status` `Tgid == Pid` and `ruid == euid == suid == uid` checked before and after fingerprint, `stat` startTime + non-terminal state, readable `exe` `(path, st_dev, st_ino)` vs locked `(comm, SHA-256(cmdline <= 4 KiB))` with post-read `stat` recheck and in-memory-only hash, silent `ESRCH` refresh vs warning message on verification/`EPERM` failure, shared `EndTaskSource`/`SignalGuard::deliver()` seams), `#82` `(pid, startTime)` pinning across sort/filter/sample/exit/selection/hide/teardown and single-flight gating, `#148` structural desktop-critical detection (systemd `init.scope`, `session.slice`, logind graphical `session-<id>.scope`, `background.slice/plasma-*.service`, `dbus.service`/`dbus-broker.service` + bus peer, `app.slice` precedence, pre-delivery re-classification on ordinary targets, non-systemd `SO_PEERCRED` + `getsid(0)`/windowing ancestry and documented undetectable fallback, zero name matching, live read-only host counts confirming `Manager: 2`, `SessionSlice: 17`, `SessionScope: 2`, `BackgroundService: 7`, `SessionBus: 2`, `Windowing: 0`, `None (app.slice): 80`, `None (other): 0`), confirmations (no confirmation for ordinary Ask to Quit, process+PID End Process, strong session-loss warning for critical Ask to Quit & End Process, Cancel default everywhere, `Qt::PlainText`), Show Command Line (0-byte access probe on menu open, fresh bounded/sanitized/512-elided selectable read on worker, cleared on close, disabled when unreadable/terminal, zero `environ` reads), own-process injected quit/SIGKILL, zombie/dead disabled actions with tooltips (`setToolTipsVisible(true)`), focus-scoped Delete/Shift+F10/Menu, `SampleKind::ProcessKeep` (`Sweep::Cached` + `CpuUpdate::Keep`), unchanged Applications/CPU/Memory/Network pages and justified `docs/PLAN-PROCESSES-PAGE.md` diff, privacy and 24 synthetic mockup screenshots, existing test diffs (zero loosened assertions, zero `systemd-run`/systemd-manager calls), 50/50 non-skipped `ProcessPageTest` checks (including real `QProcess` children, non-dumpable child, and isolated PID-namespace reuse), three independent Release mutations (saved-uid, `background.slice`, locked fingerprint; byte-compared restore), raw `build/processes-step3/` logs matching `docs/PERFORMANCE.md` (real on-demand costs, flat idle), SPDX headers, `desktop-file-validate`, and warning-clean Release 13/13, leak-checked ASan/UBSan 13/13, and no-libudev 13/13 CTest runs all verified; no new findings (action parts of `#148`, `#149`, `#153`, `#154` verified; regular desktop review and `#148–#156` closure remain pending). Claude Code reviewed the #158 fix and Codex's audit (2026-12-08): #158 verified (Option C); #159 reproduced and reclassified P3 (pre-existing, only when the icon theme lacks every name in a chain and the widget style has no standard icon); Release 13/13. Codex (GPT-6) independently audited #158 on `01dc5b7` (2026-12-08). The Option C pairing, lazy lookups, six folded mockups and paired startup results are verified. Release and leak-checked ASan/UBSan passed 13/13 each. #159 (P2) tracks blank rail rows when Breeze widget style has no matching themed or standard icon. Regular desktop review is pending. #158 is fixed in the working tree on `01dc5b7` (Gemini 4 Neon, 2026-12-08): user picked Option C (Applications `view-list-icons` → `applications-other` → `SP_DesktopIcon`; Processes `view-list-details` → `system-run` → `SP_FileDialogDetailedView`, both through `RailIconEngine`), all rail fallbacks made lazy, verified by `railProcessAndAppIcons` and two byte-compared mutations (identical icon and eager fallback), paired 21-launch first-paint GUI CPU `−0.185 ms` (`33.08 → 32.90 ms`), and warning-clean Release 13/13 and leak-checked ASan/UBSan 13/13 CTest. The user accepted the Processes step 2 costs after a closer look (2026-12-08): Processes idle about 7% above Applications at a 4 s PSS refresh, and #157's +0.27 ms first paint (closed); the eager fallback-icon lookup is folded into #158 (Gemini). Claude Code reviewed Processes step 2 (2026-12-08): sound; #158 (P3, the Applications and Processes rail icons look identical in Breeze) logged; #157 is a measured cost (real work) awaiting the user's acceptance with the Processes idle cost; Release 13/13. Processes page step 2 (the page, working tree on `01dc5b7`) audited by Gemini 4 Neon (2026-12-08): page shift (`Page::Processes` at index 1, `Ctrl+1`–`Ctrl+5` in rail/Settings menu/window actions, `reloadIcons()`, accessible names, `tools/resize-bench.cpp` `Ctrl+3`, `tools/cpu-presets.h`, `tools/memory-preset.h`, and all test indexes/keys), explicit Settings submenu allow-list (hidden on Applications/Processes, shown on CPU/Memory/Network, Share Applications-only, Take Screenshot everywhere `#145`), fixed 2 s on-page sampling (zero off-page/startup reads, full sweep + CPU seed on entry/resume/suspend, alternating balanced halves, `/proc/stat` → `meminfo` → walk → PSS capture order, commit-only-if-not-stopped, CPU/Memory histories filling, unchanged Applications/Network rules), `#156` cached ownership with desktop/cgroup/identity invalidation and minimal approved `systemdata.*` changes (unchanged `read()` and `tests/systemdata-test.cpp`, zero extra per-process opens with captured `ns/mnt`), `procpage.{h,cpp}` against plan section 3 (7 sortable columns, mixed PSS/RSS/hidden sort + empty Application last + PID tie-breaker, case-insensitive name/exact PID filter with no re-reads and empty state, `Ctrl+F` Processes-only, Esc/Delete isolation `#45`/`#53`, Memory text/accessible text/reason tooltips, `"—"` CPU after seed, path-only HTML-escaped name tooltip, `(pid, startTime)` selection preservation, diffed model updates without resets, 548 px German/Russian widths `#43`/`#48`/`#78`, language/locale/font/style/palette reformatting `#100`/`#105`, 150% DPR, `view-process-all`/`system-run` rail icon `#119`), privacy and mockup screenshots, existing test diffs (zero loosened assertions), three independent mutations (byte-compared restore), raw `build/processes-step2/` logs matching `docs/PERFORMANCE.md` (with `#157` +0.266 ms first-paint GUI CPU and Processes idle cost awaiting user acceptance), SPDX headers, `desktop-file-validate`, and warning-clean Release 13/13, leak-checked ASan/UBSan 13/13, and no-libudev 13/13 CTest runs all verified; no new findings (page parts of `#151`–`#154` and `#156` verified; `#157`, Processes idle cost, regular desktop review, and step 3 actions remain open). Processes page parts of #151–#154 and #156 are built in the working tree on `01dc5b7`. #157 records a small first-paint GUI CPU increase awaiting user acceptance. Claude Code verified the #155 fix live (2026-12-08): halves 47.5 / 45.8 ms against a 89.8 ms full sweep (about 47% smaller bursts); Release 11/11; Processes step 1 ready to commit, #156 carried into the step 2 handoff. #155 fix verified by Gemini 4 Neon (2026-12-08) in the working tree on `76c16d9`: greedy cost-balanced cycle assignment (`assignSweepHalves()`), scaled RSS proxy for unmeasured processes, shared-boundary `rollupClock`, cycle/cancellation state machine (`m_nextHalf`), 3 new `ProcessDataTest` cases (41/41 passing, zero loosened assertions), independent PID-parity mutation (failed at `172 ms` spread; byte-compared restore), raw `build/pss-155/` logs matching `docs/PERFORMANCE.md`, independent live bench spot-check (`54.5` vs `55.4 ms` wall, `0.87 ms` spread, 3 steady allocations/tick, 0 steady `exe`/`cmdline` reads), zero `ProcessCollector` symbols in `platinum-task-manager`, and warning-clean Release, leak-checked ASan/UBSan, and no-libudev 5/5 data suites all verified; no new findings. #155 is fixed in the working tree on 76c16d9 (Codex, 2026-12-08). Claude Code reviewed Processes step 1 (2026-12-08): sound; #155 (P3, PID-parity halves are uneven, 31 vs 72 ms) and #156 (P3, attribution allocates about 10,000 times per call; the Processes page must not run it every tick; pre-existing on Applications) logged; Release 11/11. Processes page step 1 (data layer, working tree on `76c16d9`) audited by Gemini 4 Neon (2026-12-08): owner-first `fstatat`/`fstat` walk, unsigned `PF_KTHREAD` skip, single-pass `stat` parser with zombies and field-24 RSS (zero `statm`), full state table, CPU deltas/rollback/newborn/seed/keep, `smaps_rollup` error map (`EACCES`/`EPERM` vs `ESRCH` vs `ENOENT` + legacy-kernel `self/smaps_rollup` fallback), staggered parity + per-`(pid, startTime)` PSS cache with `#5`/`#6` access and start-time rechecks, `(pid, startTime, commHash)` name/path cache (`cmdline[0]` prefix, `" (deleted)"`, `/proc/self/exe`, space-flattened, login shell, `PR_SET_NAME`), bounded/sanitized 4 KiB → 512-char dialog reader (zero `environ` reads), attribution-only `MemoryCollector::readProcessOwners()` matching `read()` with zero `smaps_rollup`/`swaps`/`cpu.stat` opens, zero `ProcessCollector` symbols in `platinum-task-manager`, SPDX headers, scope, 38-case `ProcessDataTest` and 3 independent mutations (byte-compared restore), raw `docs/PERFORMANCE.md` logs, live read-only bench spot-check, and warning-clean Release 11/11, leak-checked ASan/UBSan 11/11, and no-libudev 5/5 data suites all verified; no new findings (data-layer parts of `#149`–`#152` and `#154` and sanitization primitive for `#153` verified; page and action parts remain open for steps 2–3). Processes step 1 builds the data-layer parts of #149–#152 and #154 in the working tree on 76c16d9 (Codex, 2026-12-08). Release, leak-checked ASan/UBSan and no-libudev passed 11/11 each. Page and action findings remain open. Claude Code reviewed Gemini's Processes plan audit (2026-12-08): #148–#154 confirmed at Gemini's severities (key claims reproduced live); #148–#154 addressed in the revised `docs/PLAN-PROCESSES-PAGE.md` (Claude Code, 2026-12-08), with the user's call that command lines show only on request; the fixes are plan text until built. Processes page plan (`docs/PLAN-PROCESSES-PAGE.md`, decision 29, working tree on `0da9c16`) audited by Gemini 4 Neon (2026-12-08): 7 findings logged (#148–#149 P1, #150–#153 P2, #154 P3) covering missing `session-<N>.scope` (`startplasma-wayland`), `background.slice` (`plasma-polkit-agent.service`) and non-systemd desktop-critical detection; `readlink("/proc/<pid>/exe")` `EACCES` breaking actions on all four locked processes plus `execve()`/`kill_ok_by_cred` identity gaps; wrong Yama `ptrace_scope` / `hidepid` / setuid kernel reasoning and avoidable `statm` reads (`stat` field 24 already carries `get_mm_rss`); misattributed `htop` naming rule, locked-process `exe` fallback, `argv[1]` flag trap, stale `(pid, startTime)` cache on `execve()`, and incomplete `stat` states/CPU edge cases; shared-walk contradiction, unrealistic idle cost target (`+4.6%` live `smaps_rollup` delta over `app.slice`), and missing `SettingsMenu::popupAbove()` / `collect()` / `NavigationRail` / `tools/resize-bench.cpp` / test touchpoints; command-line hover-tooltip privacy risk (needs user call), 7-column `W_page` fit, and Qt `QMenu::setToolTipsVisible(true)` / `#82` / focus-isolation traps; and `#72`→`#5`/`#6` reference fix plus missing Section 6–8 tests and measurements. #146 fix (`dfa9bee`, audited on `ea98e77`) verified by Gemini 4 Neon (2026-12-08): all five preset addresses are non-routable allowed private/ULA/link-local with exact kinds and non-EUI-64 binary IIDs, `mockupAddressesPassFilter()` exercises the real `NetworkCollector::readInventory()` filter over every adapter/address and failed all three independent mutations (RFC 5737 IPv4, global IPv6 `2001:db8:2::31`, mislabelled ULA kind; byte-compared restore), hidden-address tests in `tests/netdata-test.cpp` unchanged, all 25 retaken screenshots verified present with inspected step 2/3 captures showing only the new private addresses and made-up SSID, scope clean, and warning-clean Release and leak-checked ASan/UBSan 10/10 CTest runs clean; no new findings. #147 closed (2026-12-08): the user checked the real desktop at 150% and 200% and the Update Interval submenu doesn't overlap the Settings menu; the offset is specific to the nested test session. Claude Code verified the #146 fix (2026-12-08): a global IPv6 put back into the preset fails `mockupAddressesPassFilter`; screenshots now show allowed private addresses; Release 10/10; Network step 3 ready to commit, #147 awaits the user's 150% check. #146 is fixed in the working tree on `90ab759` (Codex, 2026-12-08). Claude Code reviewed Network step 3 (2026-12-08): sound; #146 (P3, mockup addresses the real filter would hide, from Claude's handoff) and #147 (P3, pre-existing submenu overlap at 150%) logged; the user accepted Codex's in-flight-call limit (2026-12-08) and will check #147 at 150% on the real desktop; Release 10/10. Network page step 3 (update interval on Network, working tree on `90ab759`) audited by Gemini 4 Neon (2026-12-08): explicit three-page `switch`es with zero crossed state, Network Paused freeze/watcher-close/resume-break/visit-survival, running-interval seed without break, 0.5 s event-driven inventory & sleeping-NIC skip, Settings submenu (`#99`, `#126`, `#127`, `#145`), unchanged CPU/Memory/Applications/`#121`/`#113`/`#118`, existing test diffs and three independent mutations (byte-compared), raw `docs/PERFORMANCE.md` logs, mockup screenshots and privacy, scope, and warning-clean Release, leak-checked ASan/UBSan, and no-libudev 10/10 CTest runs all verified; no new findings (interval and Paused parts of `#140` and `#142` verified; desktop review and `#136–#142` closure remain with Claude/user). Claude Code corrected its #145 test-gap note (2026-12-08): `screenshotSaves()` already drives `takeScreenshot()` with a temporary Pictures folder; Network step 2 ready to commit. #145 fix verified by Gemini 4 Neon (2026-12-08) in the working tree on `d6da399`: zero remaining Network screenshot blocks, `m_screenshotAction` visibility never toggled/stuck, `takeScreenshot()` identical to `d6da399`, `networkNavigation()` update and independent mutation (byte-compared), step 2 privacy intact, and warning-clean Release and leak-checked ASan/UBSan 10/10 CTest runs all verified; no new findings. #145 fixed by Claude Code at the user's call (2026-12-08): Take Screenshot works on the Network page again; verified by mutation; Release 10/10. Claude Code reviewed Network step 2 (2026-12-08): sound. Network step 2 builds the page and fixed-interval sampling parts of #136–#142 in the working tree on `d6da399` (Codex, 2026-12-08); the user accepted the fourth rail row's measured resize cost. Network page step 2 (the page, working tree on `d6da399`) audited by Gemini 4 Neon (2026-12-08): zero off-page/startup/hidden network work, watcher lifecycle, capture order and rate/history/stop rules (`#67`, `#70`, `#113`, `#118`), page layout/formatting/cache/150% DPR (`#100`, `#105`, `#117`), rail icon/Ctrl+4/Settings submenu (`#99`, `#119`, `#126`, `#127`), privacy and mockup screenshots, existing test diffs and three independent mutations (byte-compared), raw `docs/PERFORMANCE.md` logs, live read-only private check (counts only), scope, and warning-clean Release, leak-checked ASan/UBSan, and no-libudev 10/10 CTest runs all verified; no new findings (page and fixed-2 s sampling parts of `#136–#142` verified; step 3 Update Interval on Network and desktop review remain open). Claude Code verified #143 and #144 by mutation (2026-12-08); Network step 1 ready to commit. #143 and #144 fixes verified by Gemini 4 Neon (2026-12-08) in the working tree on `bff2a11`: `rtm_src_len == 0` route filter and whole-byte `readableSize(ByteSize)` formatting, caller grep, test diffs against `bff2a11` and step 1, both independent mutations (byte-compared), scope, and warning-clean Release (37/37 `NetworkDataTest`), leak-checked ASan/UBSan, and no-libudev 8/8 CTest runs all verified; no new findings. #143 and #144 fixed in the working tree on `bff2a11` (Codex, 2026-12-08). Claude Code reviewed Network step 1 (2026-12-08): sound; #143 (P3, source-specific IPv6 default routes) and #144 (P3, sub-KiB totals shown as "321.0 B") logged from Gemini's non-blocking notes; an extra MAC-name filter mutation failed `privacy()`; Release 8/8. Network page step 1 (data layer, working tree on `bff2a11`) audited by Gemini 4 Neon (2026-12-08): privacy, plan/reference compliance (including the user-approved `NL80211_ATTR_STA_DUMP_LINK_STATS` plan update), netlink parser invariants, sleeping-device skip, licensing, scope, 33-check fixture suite and three independent mutations (byte-compared), raw `docs/PERFORMANCE.md` logs, live read-only bench and sanitized sysfs/proc/iw checks, and warning-clean Release, leak-checked ASan/UBSan, and no-libudev 8/8 CTest runs all verified; no new findings (data-layer parts of #136–#141 verified; page/sampling/cost parts of #136–#142 remain open for steps 2–3). Network step 1 builds the data-layer parts of #136–#141 in the working tree on `bff2a11` (Codex, 2026-12-08). Claude Code reviewed Gemini's Network plan audit (2026-12-08): #136–#142 confirmed at Gemini's severities (#137's counter cost and #138's MLO nesting reproduced live); #136–#142 addressed in the revised `docs/PLAN-NETWORK-PAGE.md` (Claude Code, 2026-12-08), with the user's call that counters are read only on the Network page; the fixes are plan text until built. Network page plan (`docs/PLAN-NETWORK-PAGE.md`, decision 28, working tree on `d3ca6bd`) audited by Gemini 4 Neon (2026-12-08): 7 findings logged (#136 P1, #137–#141 P2, #142 P3) covering MAC-name fallback / netlink fixture privacy & IPv6 rules, 2× sysfs `dev_get_stats()` cost (`183.4 µs` live on `eno1`) & runtime-PM wakeups, `nl80211` MLO/TDLS/32-bit-rate/netlink-parser gaps, physical-adapter/operstate/speed/default-route bugs, `#113`/`#118`/netlink-threading/code-alignment gaps, overfitted hwdb name shortening & graph scaling/totals/wrap contradictions, and Section 7–10 measurement/icon/test completeness. #128–#134 fixed and verified across app control steps 1–3 (Claude Code, 2026-12-08); decision 27 is complete in the working tree. Claude Code reviewed app control step 3 (2026-12-08): no new findings; an extra grace-window cancel mutation failed two cancellation rows. Step 3 measured costs (the deliberate Close waits; selection RSS 7.8 MiB lower; idle flat) accepted by the user (2026-12-08). App control step 3 (working tree on `a7227f4`) audited by Gemini 4 Neon (2026-12-08): Close state machine, target-PID window matching, SIGTERM parent-before-child ordering and identity/session re-checks, own-row handling, model/timer/pidfd lifetime, raw performance logs, live read-only window matching, existing test diffs and independent mutations (byte-compared), scope, and warning-clean Release and leak-checked ASan/UBSan 7/7 CTest runs all verified; no new findings (step 3 measured costs and regular desktop review await the user). App control step 3 implements the Close parts of #128–#134 in the working tree on `a7227f4` (Codex, 2026-12-08). Release and leak-checked ASan/UBSan 7/7, three mutations and the approved nested KWin cases passed. Independent verification and regular desktop review are pending. Claude Code reviewed app control step 2 (2026-12-08): no new findings; an extra DISPLAY-check mutation failed both cross-session rows; Release 7/7. App control step 2 (working tree on `5d783a4`) audited by Gemini 4 Neon (2026-12-07): target identity and session rules, logind runtime-state lookup, own-row handling, scope, tests and independent mutations (byte-compared), raw performance logs, read-only live preparation dry run, and warning-clean Release and leak-checked ASan/UBSan 7/7 CTest runs all verified; no new findings (regular desktop review and step 3 Close Application remain). App control step 2 implements the End Task parts of #128, #129, #133 and #134 in the working tree. The user accepted the remeasured preparation and enabled-item menu costs (2026-12-07). Claude Code verified the #135 fix (2026-12-07): its own probe (a ChatGPT-only Chromium-named scope with Chromium installed) now lands in ChatGPT; Release 7/7. Step 1 measured costs (idle CPU within noise, RSS +80–152 KiB, PSS about +100–130 KiB, one-time cold index build about 0.6–0.9 ms) accepted by the user (2026-12-07). #135 is fixed and verified (Gemini 4 Neon, 2026-12-07) in the step 1 working tree on `05b2f4e`: single-process and single-executable unit checks, cross-app edge cases, `singleExecutableScope` tests and independent mutation (byte-compared), raw performance logs and inotify stat trace, live read-only desktop check, and warning-clean Release and leak-checked ASan/UBSan 7/7 CTest runs all verified; no new findings. Paired measurements (including #135's cold singleton index build) and desktop review remain part of the step 1 handback. Claude Code reviewed app control step 1 (2026-12-07): #135 (P1, a mislabelled unit holding only one executable is never checked, so a ChatGPT-only scope named for Chromium counts as Chromium when Chromium is installed) found and reproduced; caused by the plan's own cost rule, now corrected in `docs/PLAN-APP-CONTROL.md` 3.1. Step 1's costs await the user's acceptance. App control step 1 (working tree on `05b2f4e`) audited by Gemini 4 Neon (2026-12-07): move rule, unit CPU accounting, autostart, live ChatGPT scope, tests and independent mutations (byte-compared), raw performance logs, scope, and warning-clean Release and leak-checked ASan/UBSan 7/7 CTest runs all verified; no new findings (step 1 measured costs and regular desktop review await the user, and the process-control parts of #128–#134 remain open). #128–#134 addressed in the revised `docs/PLAN-APP-CONTROL.md` (Claude Code, 2026-12-07), with the user's call on autostarted apps (decision 27.5); the attribution part of #128 and autostart part of #132 are built in the step 1 working tree. #131's attribution measurements and remaining acceptance are recorded below. The process-control parts of the findings remain open. Claude Code reviewed Gemini's app control plan audit (2026-12-07): #128–#134 confirmed at Gemini's severities. `docs/PLAN-APP-CONTROL.md` (decision 27, working tree on `829a9b4`) audited by Gemini 4 Neon (2026-12-07): 7 findings logged (#128–#130 P1, #131–#133 P2, #134 P3) covering mislabelled-scope child helpers and Flatpak/Snap collisions, Electron NUL-clobbered `environ` and cross-session Wayland/X11 checks, Close Application async `WindowTasksModel` / 2 s wait races, on-demand desktop indexing to avoid idle work, `@autostart.service` / shared-launcher gaps, testability without `systemd --user`, and own-row / code-reference fixes. Claude Code reviewed the #127 fix (2026-12-06): agreed fixed, MouseMove mutation fails all 12 new rows; #126 and #127 ready to commit. #127 fix verified by Gemini 4 Neon in the working tree on `0c4c9c3` (2026-12-06): both Qt 6.12.1 MouseMove close paths, 12-row MouseMove mutation test (12/12 fail without `case QEvent::MouseMove:`, 30/30 pass restored, byte-compared), zero existing test edits, and warning-clean Release/ASan 7/7 CTest clean; no new findings. #127 fixed by Codex in the working tree on `0c4c9c3` (2026-12-06), with both Qt MouseMove paths covered and verified by mutation. Claude Code verified #126 by mutation per guarded event. #126 fix verified by Gemini 4 Neon in the working tree on `0c4c9c3` (2026-12-06): Qt 6.12.1 close paths, 18-row mutation test (all 18 fail pre-fix, pass post-fix, byte-compared), test diffs, raw bench and 36 KWin replay logs, and warning-clean Release/ASan 7/7 CTest clean; no new findings. #126 fixed and verified by Codex in the working tree on `0c4c9c3` (2026-12-06), with offscreen mutations and native KWin replays. The user's desktop review of the fix is pending. #125 also verified by Claude Code by mutation (2026-12-06). #125 fix and #123–#124 documentation updates verified by Gemini 4 Neon in the working tree on `bdf9a65` (2026-12-06): code, tests, raw logs, Release/ASan 7/7 CTest, and `ptm-memory-sample-bench` spot-check clean; no new findings. #125 fixed and verified by Codex in the working tree on `bdf9a65` (2026-12-06), with all six allocation cases failing before the fix. #123 and #124 documentation is fixed. Codex verified #121 and #122 by mutation. #111, #112 and #114 await final user review. Claude Code reviewed Memory step 4 (2026-12-06): #121 confirmed P2, #122 and #123 confirmed as P3 (test and measurement gaps; the code is right), #124 confirmed P3. Codex's Memory step 4 audit on `bdf9a65` added #121–#124. #120 (Memory details GUI cost) accepted by the user (2026-12-05). Memory step 3 reviewed by Claude Code (2026-12-05): no new findings; #120 resize cost measured as inherent (Memory now matches the CPU Total page per step). Memory page step 3 (working tree on `30600a1`) audited by Gemini 4 Neon (2026-12-05): code, tests, builds (Release and leak-checked ASan/UBSan 7/7 each, plus 150% DPR offscreen tests), `docs/PERFORMANCE.md` numbers against `build/memory-step3/summary.log`, `#107–#110`/`#114` step-3 requirements, and screenshots verified; no new findings (`#120` GUI cost and user desktop review remain open). Memory step 3 verified the page parts of #107–#110 and #114 in the working tree on `30600a1`. The measured Memory GUI cost awaits acceptance (#120). #117–#119 fixed by Codex in the Memory step 2 working tree on `3fde337` and verified (Gemini 4 Neon; Claude, 2026-12-05, #118 and #119 by mutation). Memory step 2 reviewed by Claude Code (2026-12-05): #118 (P2, page switch breaks the memory line) found and reproduced; #117 agreed; #119 (P3, selected rail icons white on pale highlight, pre-existing) logged. Memory page step 2 (working tree on `3fde337`) audited by Gemini 4 Neon (2026-12-05): code, tests, builds (Release and leak-checked ASan/UBSan 6/6 unit tests each), `docs/PERFORMANCE.md` numbers, `#112`/`#113` step-2 requirements, and screenshots verified; one minor P3 visual finding logged (`#117`, graph top border clipped at 150% scale). Memory step 2 implements the #113 data, page-indexing, stop and menu rules for the current three pages and exercises #112 cancellation. #115 and #116 fixed by Codex in the working tree and verified (Gemini 4 Neon; Claude, 2026-12-05). Memory page step 1 (working tree on `e44d952`) audited by Gemini 4 Neon (2026-12-05): code, fixtures, builds (Release, ASan/UBSan with leak checking, no-libudev), live bench spot-check, and `#107–#114` step-1 data parts verified; two minor P3 findings logged (`#115`, `#116`). Memory page plan (`f4680c0`) audited by Gemini 4 Neon (2026-12-05): #107–#114 verified by Claude and written into `docs/PLAN-MEMORY-PAGE.md` (2026-12-05), with the user's calls on #108 (keep GB/MB) and #112 (DIMM temperature every 10 s); data fixes now exercised in the Memory step 1 working tree. The remaining page and sampling work is tracked below. Update interval steps 1–2 done; #99 verified, #103 and #106 accepted by the user. Update interval step 1 audited in the working tree on `8dbed5e` (Gemini 4 Neon, 2026-12-04): #93–#98, #101–#102 and #104 verified; #100 verified. Per core `LocaleChange` (#105, P2) fixed by Codex in the working tree and verified (Claude, 2026-12-04: the new `cachedPerCoreLocaleChange` test fails in both rows with the fix removed and passes with it; Release 5/5). #99 is fixed in the step 2 working tree (Codex, 2026-12-04) and verified (Gemini 4 Neon; Claude, 2026-12-04). #106 (first-use popup buffers, +320 KiB shared RSS) accepted by the user (2026-12-04). #103 (0.5 s Total resize, about +200 µs per folded step) accepted by the user (2026-12-04); native numbers are in `docs/PERFORMANCE.md`, and the user's desktop review is pending. Menu plan steps 1–2 built and verified (#80–#92), step 2 costs accepted by the user (2026-12-03). #90 and #91 fixed (Codex) and verified (Claude, 2026-12-03); the step 1 readiness increase was the test harness, not the app. #89's step 1 readiness isolation is recorded in `docs/PERFORMANCE.md`. Menu step 1 addresses #80–#82 and the Close/End part of #86 in the working tree (Codex, 2026-12-03). #89's step 1 measurements are recorded. #83–#88 have offscreen and native verification. #92 found and fixed native outside dismissal of the Settings overlay. #89 has paired offscreen and Wayland measurements. Cost acceptance and the user's regular desktop review are pending. #79 (Per core paint text cost) fixed (Codex) and verified (Claude, 2026-12-03). #77 (P-core label contrast) fixed (Codex) and verified (Claude, 2026-12-03). #76 and #78 were accepted by the user and committed with decision 23. #75 fixed in the step 5 working tree (Claude, 2026-12-03). #66's Per core cases fixed in the step 5 working tree (Codex) and verified (Gemini, 2026-12-03). #72–#74 fixed in the step 4 working tree (Codex) and verified (Claude, 2026-12-03). #71 (live Total resize cost) accepted by the user (2026-12-03). #65 fixed and #66's Total view cases fixed in the step 4 working tree (Codex, 2026-12-03). #67–#70 fixed in the step 3 working tree (Claude, 2026-12-03). #60–#64 (CPU step 2 audit findings) fixed (Gemini) and verified (Claude, 2026-12-03); step 2's measured costs accepted by the user. #58–#59 (CPU layout) fixed and verified in the step 2 working tree. #57 (overlay destruction crash, P1) fixed in the working tree (Gemini) and verified (Claude, 2026-12-03). #54–#56 fixed in `6f269d7` and verified (Gemini, 2026-12-03). #50 (CPU rail resize cost) accepted by the user; #51–#53 (rail polish) and collapsed start committed in `e9be321` (#51–#52 verified, #53 completed by #54). #44–#49 (CPU page plan audit) verified and addressed in the plan (Claude, 2026-12-03); #45 and #48 by the user's choices. #42 accepted by the user; #41 and #43 fixed in `9eda6c9`. #36 is documented in the CPU tooltips,
#39–#40 are fixed in the working tree and verified (Claude), and the user accepted #37–#38. #28–#32 and #34–#35 fixed
in `1b03680` and verified (Claude); #31 accepted by the user (the
meter cache was reverted, the resize cost stays). The user accepted #33. #26–#27 fixed in `108724c`.
#16–#19 and #21 addressed in
`608e4c5` (#20 accepted by user); #22–#24 fixed in `86746d8`; #25 fixed in
`b386a67` and verified. Network step 3 (Codex, 2026-12-08) builds the interval and Paused parts of #140 and #142 on `90ab759`. The collector cancellation decision, desktop review and tracepoint limits are recorded below.

Findings are numbered from 1 in this project. Earlier findings for this code
(#382–#414) are in the macos9-theme repo's `AUDIT.md`.

## 2026-12-02, Codex (GPT-6) — idle PSS sampling at `2e825ec`

- **#5 (P2, addressed in the working tree).** The pristine Release build
  used 3.47% of one core across 120 s offscreen. In a separate 20 s trace,
  fresh `smaps_rollup` reads represented 95.52% of traced syscall time.
  The approved 4 s cadence cut paired idle CPU by 35–42% while preserving
  the PSS metric and keeping app inventory, RAM and swap on the 2 s tick.
- Fixture tests cover exact and cached ticks, fresh System calculation,
  PID reuse, joining and leaving a group, forced refresh and unreadable
  PSS. The window suite verifies the label, and the existing hide and
  minimize checks pass. Both CTest suites passed in Release and ASan/UBSan
  with leak checking on. The leak-checked app launch and graceful quit
  passed on nested KWin, where the label was visible.
- Fully covering the window in nested KWin still left it sampling. In a
  controlled shared mapping, PSS changed by 32 MiB with identical PID start
  time, CPU counters and RSS. The per-process reuse candidates were only
  replayed. The measured workloads, commands and display latency scope are
  in `docs/PERFORMANCE.md`. Regular desktop review is pending.

## 2026-12-02, Codex (GPT-6) — window resize audit of `cc976bf`

- **#1 (P3, fixed in the working tree).** The resize test checked the outer
  width and the Application column. It could miss changes to the two fixed
  columns, a system label that stayed elided when there was enough space, or a
  return to the minimum width after a font change. The tests now cover fixed
  column widths, elision on shrink and expansion, and retention of the chosen
  width when the font shrinks.
- In nested KWin 6.8.3 on native Wayland, at both 100% and 150% scale, a
  right-edge drag changed the client from 548×330 to 698×330 logical pixels.
  Dragging inward stopped at 548×330. Dragging the in-window grip then reached
  683×385. No runtime resize defect reproduced.
- Release with `-Wall -Wextra` and ASan/UBSan passed both CTest suites. The
  sanitizer launch ran for six seconds offscreen without a report. Leak
  detection was disabled. `desktop-file-validate` passed. User review in the
  regular desktop session is pending.

## 2026-12-02, Claude Code (Claude Opus 5.5) — performance gap in `cc976bf`

- **#2 (P2, fixed in the working tree, 2026-12-02; see below).** The horizontal resize fix (`cc976bf`, mine) was
  committed with tests and sanitizers but no performance numbers, against the
  Performance rules. New work it adds: while the window width changes, the
  label resize events schedule `updateLayout()` (coalesced to one pass per
  event-loop turn), which rebuilds fonts, re-elides the banner, system and swap
  text, and reactivates the layout. Before, the width never changed, so this
  never ran during a drag. Idle and sampling cost are unchanged (no sampling
  code touched). To close: measure CPU % and per-pass cost of `updateLayout()`
  during a sustained edge drag, Release build, before (`a5ff2fa`) and after,
  and record in `docs/PERFORMANCE.md`; cut the work if it's measurable.
- Codex's audit of the same commit (above) also recorded no performance
  numbers.

## 2026-12-02, Claude Code (Claude Opus 5.5) — #2 measured and fixed

- **#2 fixed (working tree).** Measured `cc976bf` against `a5ff2fa`: a
  horizontal drag step cost 666 µs offscreen and 1283 µs on nested-KWin
  Wayland (15.4% of a core at 120 Hz), against 407 and 670 µs for a vertical
  step. Cause: the table and header painted twice per width change (Qt's
  0 ms-timer stretch and column-repaint paths), and `updateLayout()` ran a
  redundant pass from the window's own Resize event. After the fix: 426 µs
  offscreen and 671 µs on Wayland horizontally; vertical also improved, to
  368 and 633 µs. Numbers, method and limits in `docs/PERFORMANCE.md`.
- No new findings. Checks: Release with `-Wall -Wextra` no warnings; ctest 2/2
  in Release and ASan/UBSan, including Codex's column-width and elision tests;
  idle CPU and memory unchanged. Not seen on the user's desktop.

## 2026-12-02, Antigravity (Gemini 4 Neon) — window resize audit of `cc976bf`..`3e8fccf`

- Audited Claude's horizontal resize and single-paint changes (`cc976bf`,
  `3e8fccf`, and `d966de2`) in `aboutwindow.{h,cpp}`, `CMakeLists.txt`,
  `tools/resize-bench.cpp`, and `docs/PERFORMANCE.md`.
- **#3 (P3, fixed in `e81de9b`, verified 2026-12-02 by Antigravity (Gemini 4 Neon)).** On every 1 px horizontal resize step, the label `Resize`
  events trigger `updateLayout()`, which recomputes font metrics, formats
  `typicalZram`, calls `setColumnMinimumWidth()`, re-measures `Memory`/`Share`
  headers, calls `fitColumns()` again, and calls `layout()->activate()`, even
  though only label elision/banner stretch depends on width. Offscreen
  (`ptm-resize-bench -platform offscreen 1000 5`, pinned to P-core 2):
  horizontal is 298.4 µs/step vs 241.8 µs/step vertical (+56.6 µs/step, matching
  the +58 µs offscreen / +38 µs Wayland delta in `docs/PERFORMANCE.md`). Not a
  regression from `3e8fccf` (which cut horizontal cost roughly in half and
  verified 1.00 paints/step per widget), just leftover per-step work to split
  from font/DPR/style updates when optimizing `updateLayout()` / idle cost.
- Edge-case verification (offscreen probe against `3e8fccf`):
  - `Qt::WA_StaticContents` is false on both `m_apps->viewport()` and
    `header->viewport()`, and a +1 px widen repaints the full viewport rect
    (`515×88`) once (`vpPaints=1`, `hdrPaints=1`), so blocking `header` signals
    in `fitColumns(true)` does not cause partial-repaint smearing of `Memory`
    or `Share of RAM`.
  - Vertical scrollbar appearing without a window resize (+30 rows, 14 px
    scrollbar) and disappearing on a tall resize both keep
    `Application + Memory + Share == viewport->width() == header->length()`
    (`501` with scrollbar, `515` without). (Consider adding a regression test
    for scrollbar toggle in `tests/aboutwindow-test.cpp`.)
  - Banner font stretch un-stretches cleanly when widened (48 → 87) and
    re-stretches when narrowed (→ 47); column viewport positions align to the
    exact pixel (`0`, `446`, `536`, total `700 == vp.width`).
- Checks run:
  - Clean Release build with `-Wall -Wextra` and `-DPTM_BENCHMARKS=ON`: 0
    warnings.
  - `ctest --test-dir build/release`: 2/2 passed.
  - `ASAN_OPTIONS=detect_leaks=0 ctest --test-dir build/asan`: 2/2 passed
    (with leak detection enabled, `about-window-test` reports a pre-existing
    2640-byte `QImage::save`/libpng leak in `screenshotSaves()`'s
    `RLIMIT_FSIZE` test, unrelated to resize).
  - `desktop-file-validate build/release/io.github.orlfman.PlatinumTaskManager.desktop`:
    clean.
  - `taskset -c 2 build/release/ptm-resize-bench -platform offscreen 1000 5`:
    vertical 241.8 µs/step, horizontal 298.4 µs/step, diagonal 317.6 µs/step,
    none 1.3 µs/step; all widgets 1.00 paints/step.
  - Confirmed no leftover `platinum-task-manager` or benchmark processes.
- Limits: offscreen only in the sandbox (no nested KWin / live Wayland desktop
  run in this audit; Wayland drag numbers rely on `docs/PERFORMANCE.md` and
  user on-screen review is still pending).

## 2026-12-02, Claude Code (Claude Opus 5.5) — review of Gemini's audit; #3 fixed

- **#3 verified, smaller than reported, fixed.** Instrumented `updateLayout()`
  at `d966de2` (offscreen, P-core 2, 2000 × 5): one call per horizontal step,
  22.2 µs total = 10.7 µs width-independent metrics (fonts, zram column
  minimum, header sections, minimum width, penguin pixmap) + 2.1 µs
  `activate()` + 9.2 µs banner and elision. Gemini attributed the whole
  horizontal-minus-vertical delta (+56.6 µs) to `updateLayout()`; the rest of
  that delta is painting a wider window. The same full pass also ran after
  every 2 s sample. Fix: `updateLayout()` split into `updateMetrics()` (font,
  style, DPR, menu, show) and `fitText()` (label resizes and samples), with
  the banner base font and text width cached until the next metrics pass; a
  cheap check reruns the metrics pass if new sample text ever raises the
  layout minimum. Result (same session, HEAD vs fix): horizontal 465 → 441 µs
  offscreen, 707 → 681 µs on nested-KWin Wayland; vertical unchanged; paints
  per step unchanged (1 per widget); idle CPU unchanged within noise.
- **Scroll bar edge case verified and now under test.** New test
  `columnsFollowScrollbar` (40 apps, scroll bar appears, disappears on a tall
  window, reappears; columns and header length equal the viewport width each
  time). It fails when the viewport-resize `fitColumns(true)` call is
  removed, so it guards the blocked-signal path.
- **#4 (P3, accepted by the user 2026-12-02: suppressed in tests, not worked around in the app; see below).** Gemini's leak note verified: with
  `detect_leaks=1`, `screenshotSaves` leaks 2,640 bytes from `new[]` inside
  `libQt6Gui` under `QImage::save()`, on the test's forced write-failure path
  (`RLIMIT_FSIZE`). Third-party (Qt's PNG writer on libpng's error path), not
  our code; present since `a5ff2fa`. In use it would leak once per failed
  screenshot. Mechanism confirmed with a standalone ASan program saving
  incompressible PNGs into a file capped by `RLIMIT_FSIZE`: the leak is
  exactly 8 bytes × image height (330 → 2,640, 500 → 4,000, 1000 → 8,000
  bytes), i.e. Qt's per-row pointer array, which libpng's `longjmp` on the
  write error skips freeing. Any failed PNG write does it (disk full, quota,
  I/O error), not only this limit. Options: accept, or add an LSan suppression for the test so leak
  checking can be on for the rest of the suite.
- Process notes: Gemini's numbers (vertical 241.8 µs) can't be compared with
  earlier sessions' (368–407 µs for the same code) because machine state
  wasn't recorded; compare builds within one session only. Gemini's other
  checks (desktop entry, no leftover processes, Release and ASan/UBSan) agree
  with mine.
- Checks: Release `-Wall -Wextra` no warnings; ctest 2/2 Release and
  ASan/UBSan (3 resize-related tests now); bench and idle numbers above; no
  leftover processes or D-Bus names afterwards.

## 2026-12-02, Claude Code (Claude Opus 5.5) — #4 accepted and suppressed in tests

- User decision: accept the Qt PNG leak in the app (it only happens when a
  save fails and can't be fixed in our code), suppress it in tests so leak
  checking can stay on. `tests/lsan.supp` (`leak:QImage::save`, with the
  reason) is passed by CTest through `LSAN_OPTIONS` for both tests.
- Verified: the ASan suite passes 2/2 with leak checking on and the
  suppression used exactly once (1 allocation, 2,640 bytes); without the
  suppression `screenshotSaves` reports the leak; a planted leak in
  `AboutWindow::fitText()` failed the suite with a stack into our code, then
  was removed and the suite passed again. Until now every agent ran the ASan
  suite with `detect_leaks=0`, so this is the first leak-checked run of the
  whole suite: no other leaks.

## 2026-12-02, Antigravity (Gemini 4 Neon) — verification audit of `e81de9b` (#3) and `fb2242f` (#4)

- Audited `e81de9b` (`ui: refit text without rerunning the metrics pass (#3)`)
  and `fb2242f` (`tests: keep leak checking on, suppress Qt's PNG error-path
  leak (#4)`). **No new findings.**
- **#3 verified (`e81de9b`):**
  - `scheduleLayout(bool metrics)` coalesces `m_metricsDirty` with logical OR,
    so a label resize (`false`) cannot drop a pending font/style/DPR/menu/show
    metrics pass (`true`).
  - `m_bannerBaseFont` / `m_bannerBaseWidth` are invalidated in
    `updateMetrics()` and computed lazily in `fitText()` once `m_machine` is
    populated; `updateLayout()` also reruns `updateMetrics()` if new sample text
    raises `layout()->minimumSize().width()` above `minimumWidth()`. (Minor
    comment nit on `aboutwindow.cpp:946`: `updateLayout()`, not `fitText()`,
    catches a grown layout minimum.)
  - `columnsFollowScrollbar` in `tests/aboutwindow-test.cpp` covers scrollbar
    appearance and disappearance cleanly.
- **#4 verified (`fb2242f`):** `tests/lsan.supp` scopes suppression to
  `leak:QImage::save`, CTest wires `LSAN_OPTIONS` for both tests, and
  `AGENTS.md` now requires leak-checked ASan runs.
- Checks run (Core Ultra 7 270K Plus, P-core 2, Qt 6.12.1, offscreen):
  - Release build with `-Wall -Wextra -DPTM_BENCHMARKS=ON`: 0 warnings.
  - `ctest --test-dir build/release`: 2/2 passed.
  - `ctest --test-dir build/asan --output-on-failure -V` (leak checking ON):
    2/2 passed (41/41 `SystemDataTest`, 12/12 `AboutWindowTest`); LSan reported
    1 suppression (`2640` bytes in `QImage::save`) and 0 other leaks.
  - `desktop-file-validate`: clean.
  - `taskset -c 2 build/release/ptm-resize-bench -platform offscreen 1000 5`:
    vertical 427.5 µs/step (min 404.0, max 441.8), horizontal 444.8 µs/step
    (min 444.4, max 451.1), diagonal 463.0 µs/step (min 462.4, max 473.4),
    none 1.3 µs/step; 1.00 paints/step per widget on horizontal and diagonal.
    Matches the `fix` numbers in `docs/PERFORMANCE.md` (441 µs offscreen).
  - Confirmed no leftover `platinum-task-manager` or benchmark processes.
- Limits: offscreen only in this audit; Wayland drag numbers rely on
  `docs/PERFORMANCE.md` and user on-screen review is still pending.

## 2026-12-02, Antigravity (Gemini 4 Neon) — audit of Codex's idle CPU work (working tree on `2e825ec`, #5)

- Audited Codex's uncommitted 4 s PSS cadence changes in `systemdata.{h,cpp}`,
  `aboutwindow.{h,cpp}`, `tests/systemdata-test.cpp`,
  `tests/aboutwindow-test.cpp`, and `docs/PERFORMANCE.md`. **No new findings.**
- Correctness & edge cases verified by code review:
  - `m_recentPss` is swapped with `nextPss` at the end of each completed
    `MemoryCollector::read()` and reused groups are not copied into `nextPss`,
    so each group's PSS is reused at most once (and never if
    `sampleStarted - m_previousSample >= PssInterval`, e.g. after a stall or
    suspend). Cancelled reads return before swapping `m_recentPss`.
  - `processStartTime()` parses `/proc/<pid>/stat` field 22 after the last `)`,
    returns `std::nullopt` for `Z`/`X`/`x` states (preventing cache reuse on
    zombies), and `read()` re-checks `processStartTime()` after reading
    `smaps_rollup` so a PID replaced mid-sample never seeds the cache or
    contributes another process's PSS.
  - Reused ticks still verify `smaps_rollup` opens cleanly without triggering a
    page-table walk, falling back to a fresh read on permission/race errors.
  - `AboutWindow::updateSampling()` sets `m_refreshPssOnNextSample = true` when
    resuming from hidden/minimized/unexposed, and `refresh()` consumes it only
    after the `m_refreshActive` guard, handling hide-and-show while a worker is
    in flight.
  - `updateMetrics()` sizes the `Memory` column to the max of `"Memory (4 s)"`
    and `"Unavailable"` + 24 px so neither header nor cell text elides.
  - Small non-blocking note: `processStartTime()` uses `readFile()` (one
    `QByteArray` allocation per call, twice per PID on fresh ticks) rather than
    reusing `m_readBuffer` via `readFileInto()`; negligible next to kernel
    `smaps_rollup` time, worth tidying if touching `systemdata.cpp` again.
- Performance & checks run:
  - Reviewed paired idle measurements in `docs/PERFORMANCE.md` (3.76% → 2.18%
    and 3.40% → 2.21% of one core, swapped P-cores, RSS/PSS_Anon unchanged) and
    replay methodology.
  - Clean Release build with `-Wall -Wextra -DPTM_BENCHMARKS=ON`: 0 warnings.
  - `ctest --test-dir build/release`: 2/2 passed.
  - Plain `ctest --test-dir build/asan --output-on-failure -V` (leak checking
    ON): 2/2 passed (42/42 `SystemDataTest` incl. `appPssCadence`, 12/12
    `AboutWindowTest`); LSan reported 1 expected suppression (`2640` bytes in
    `QImage::save`) and 0 other leaks.
  - `desktop-file-validate`: clean.
  - `taskset -c 2 build/release/ptm-resize-bench -platform offscreen 1000 5`:
    vertical 411.1 µs/step, horizontal 459.9 µs/step, diagonal 493.7 µs/step,
    none 1.3 µs/step; 1.00 paints/step per widget (no resize regression from
    the wider `Memory (4 s)` header).
  - Confirmed no leftover `platinum-task-manager` or benchmark processes.
- Limits: did not re-run `tools/idle-cpu.sh` live in this sandbox (sandboxed
  `/proc` has only a few processes and `QT_QPA_PLATFORM=offscreen` hangs
  `plasmashell --version` in the sandbox); idle CPU reduction relies on Codex's
  paired runs in `docs/PERFORMANCE.md`. Regular desktop review is pending.

## 2026-12-02, Claude Code (Claude Opus 5.5) — review of Gemini's verification audit

- Gemini's verification of `e81de9b` (#3) and `fb2242f` (#4) holds: the
  OR-coalesced `m_metricsDirty`, the lazy banner cache, the min-width guard,
  the scroll bar test and the scoped suppression all read as described.
  Test counts reproduced (SystemDataTest 41/41, AboutWindowTest 12/12 under
  ASan with the suppression).
- Comment nit verified and fixed (working tree): `aboutwindow.cpp:946` now
  says `updateLayout()`, not `fitText()`, catches a grown layout minimum.
  Comment only: the stripped Release binary is byte-identical before and
  after (same SHA-256), so no performance measurement applies. No reinstall
  needed.
- Note on Gemini's numbers: vertical 427.5 µs had a 404–442 µs spread (about
  9%, against under 1% in earlier runs), so that machine was noisy during the
  run; horizontal (444.8 µs, under 2% spread) agrees with the fix numbers.
  Comparing against another session's numbers happened to work here but isn't
  reliable; compare builds within one session.
- No new findings. Open: none.

## 2026-12-02, Claude Code (Claude Opus 5.5) — review of Codex's idle CPU work (#5) and Gemini's audit

- Codex's 4 s PSS cadence holds up on review: each group's PSS is reused at
  most once (2 s old at most, 4 s age bound), never after a gap of 4 s or
  more, never across a PID with a different start time, never from a
  partial reading; hide/show forces fresh PSS; cancelled reads don't touch
  the cache. Gemini's audit agrees and found nothing new; I agree with it,
  with one exception below.
- **#6 (P3, fixed in `e175492`, verified 2026-12-02 by Antigravity (Gemini 4 Neon)).** Exit race in the post-read PID
  check: after a successful `smaps_rollup` read, `read()` re-reads the start
  time to catch a PID replaced mid-sample. If the process exited or became a
  zombie in between, `processStartTime()` returns nothing and the code
  treated that as "replaced": it dropped a valid reading and marked the row
  partial for one tick. Before #5, exited processes were never flagged
  partial. Now only a different start time counts as replaced; a vanished
  process keeps its reading (as before #5) and just isn't cached. Not covered
  by a unit test: the fixture tree can't change between the two reads inside
  one `read()` call.
- Gemini's tidy-up note applied: `processStartTime()` reads into the
  collector's reusable buffer instead of allocating a `QByteArray` per call
  (about 94 calls per tick, twice per PID on fresh ticks).
- Independent idle measurement (Gemini couldn't run it in its sandbox),
  `tools/idle-cpu.sh`, side by side, cores swapped, 60 s: `2e825ec` vs
  Codex's tree 6.55% → 3.73% (heavy load from an ffmpeg encode) and 3.82% →
  2.15% (−43% both rounds). Codex's tree vs this fix: 2.07% vs 2.11% and
  2.07% vs 2.06%, no difference beyond noise.
- Checks: Release `-Wall -Wextra` clean; ctest 2/2 Release and ASan/UBSan
  with leak checking on (42/42, 12/12, one expected `QImage::save`
  suppression). Reinstalled to `~/.local`. No leftover test instances.
- Noted from Codex's report for later: KWin doesn't tell the app when its
  window is fully covered, so sampling continues behind other windows; and
  Codex's extra "reuse unchanged processes" option (about 0.4–0.5 points
  more) is still a user decision.

## 2026-12-02, Antigravity (Gemini 4 Neon) — verification audit of `e175492` (#6)

- Audited Claude's fix `e175492` (`data: keep readings of processes that exit
  mid-sample (#6)`) in `systemdata.cpp`. **No code findings; #6 verified.**
- Verified:
  - Post-read PID check (`systemdata.cpp:877-892`) now distinguishes a replaced
    PID (`now && *now != *start`: drop reading, `cacheable = false`,
    `row.partial = true`) from a vanished/zombie process (`!now`: keep the
    valid reading, `cacheable = false`, do not falsely mark partial).
  - `processStartTime(process, m_readBuffer)` reuses `m_readBuffer` via
    `readFileInto()`, which truncates to 0 while keeping capacity; neither call
    site holds a view into `m_readBuffer` across the call (`parsePss` returns
    `PssReading` by value before the second call).
- Stray file spotted in repo root: untracked 416 KiB stripped ELF binary
  `platinum-tm/-` (likely left by a `strip -o -` check); left untouched for
  cleanup (`rm -- ./-`).
- Checks run:
  - Clean Release build (`-Wall -Wextra -DPTM_BENCHMARKS=ON`): 0 warnings.
  - `ctest --test-dir build/release`: 2/2 passed.
  - Plain `ctest --test-dir build/asan --output-on-failure -V` (leak checking
    ON): 2/2 passed (42/42 `SystemDataTest`, 12/12 `AboutWindowTest`), 1
    expected `QImage::save` suppression (`2640` bytes), 0 other leaks.
  - `desktop-file-validate`: clean.
  - Confirmed no leftover `platinum-task-manager` or benchmark processes.
- Limits: idle CPU neutrality (`2.07%` vs `2.11%`/`2.06%`) relies on Claude's
  paired runs in `AUDIT.md`/`docs/PERFORMANCE.md` (sandboxed `/proc` here);
  regular desktop review is still pending.

## 2026-12-02, Claude Code (Claude Opus 5.5) — review of Gemini's #6 audit; a correction

- Gemini's verification of #6 (`e175492`) holds.
- Gemini's stray-file note was right, and it was mine: the untracked `-` in
  the repo root came from my `strip -o - … | sha256sum` check after
  committing `32cbd79`. `strip` wrote a file named `-` instead of stdout, so
  both checksums were of empty input and my statement that `32cbd79` "matches
  Codex's tested binary" was **not actually verified**. Deleted the file and
  redid the check properly: the stripped binaries differ in the build ID and
  in 4 bytes of `.rodata`, which decode to the Tux GIF's modification time
  that `rcc` embeds (26 Nov in the working tree, the commit time under
  `git archive`). `.text`, `.data`, `.data.rel.ro`, `.init_array`, `.dynsym`
  and `.dynstr` are identical, so `32cbd79` builds the same code Codex tested.
- No findings open.

## 2026-12-02, Antigravity (Gemini 4 Neon) — plan audit of `docs/PLAN-SYSTEM-INFORMATION.md` (`d9b8254`)

- Audited `docs/PLAN-SYSTEM-INFORMATION.md` against `AGENTS.md`, the current
  codebase (`systemdata.{h,cpp}`, `aboutwindow.{h,cpp}`), and live sysfs /
  udev / `amdgpu.ids` files on this machine. Overall architecture (one-shot
  reads in `readMachineInfo()` on the worker thread, zero per-sample cost,
  no new libraries, `boot_vga` ordering, `amdgpu.ids` → NVIDIA proc → udev →
  streamed `pci.ids` fallback, power-safe PCI attributes) is solid. Three
  plan-level findings before implementation:
- **#7 (P2, open).** `cpu_capacity` hybrid fallback can misclassify CPUs with
  favored/preferred cores. Verified on this machine: `cpu1` and `cpu4` report
  `cpu_capacity = 1024`, `cpu0/2/3/5/6/7` report `1012`, and `cpu8–23` report
  `768` — three distinct values, not two. On non-Intel CPUs (or kernels/VMs
  without `cpu_core`/`cpu_atom` PMU masks), a naive "exactly 2 distinct
  `cpu_capacity` values = P and E" rule would falsely label a homogeneous CPU
  with favored cores (e.g., 1024 vs 1012, a 1.2% boost delta) as hybrid P/E,
  or fail to detect a real hybrid CPU that also has favored P-cores. Fix:
  cluster/threshold `cpu_capacity` (e.g., require a meaningful gap such as
  `<= 85%` of max between P and E tiers, grouping values near the top
  together), and explicitly intersect `cpu_core/cpus` and `cpu_atom/cpus`
  with `online` (PMU masks can include offline CPUs).
- **#8 (P2, open).** Layout B UI integration gaps: `AboutWindow` opens at
  `330 px` height (`aboutwindow.cpp:434`), and `m_fields` places the memory
  row at grid rows 0–1. Adding Processor + core-count subtitle + GPU row(s)
  above the memory row without adjusting initial height will squeeze the
  `Running Applications` table to ~2–3 visible rows; inserting labels
  dynamically only in `updateDisplay()` (after the async worker completes)
  will cause a vertical jump on startup and needs explicit handling for
  `QGridLayout` row placement (separate hardware sub-grid or pre-created
  placeholder row), `updateMetrics()` font updates (currently hardcoded to
  `{m_total, m_available, m_swap}`), and `eventFilter()` registration for
  `fitText()` elision. Also worth caching full text widths per label in
  `fitText()` if the 6–8 extra labels raise `ptm-resize-bench` cost.
- **#9 (P3, open).** Plan completeness / device-filtering and struct details:
  - Plan lists reading `device/class`, `subsystem_vendor`, and
    `subsystem_device` without stating how they are used: filter PCI cards to
    display class `0x03` (`(class >> 16) == 0x03`), exclude virtual/non-GPU
    DRM drivers (`vgem`, `vkms`), skip `simpledrm` when a real GPU is
    present, drop unused `subsystem_*` reads, gate `amdgpu.ids` lookup on AMD
    vendor `0x1002` (case-insensitive hex), and allow `power/runtime_status`
    = `unsupported` alongside `active`/missing.
  - `MachineInfo` (plan lines 184–188) omits `cpuRawModel` and `offlineCpus`
    even though the Processor tooltip requires both; specify offline count
    from `present` minus `online` (or `offline` intersected with `present`),
    not `possible` (which includes non-present hotplug slots).
  - Check `stop.stop_requested()` inside `readCpuModel()`/`readGpus()`
    (especially the `pci.ids` fallback), and stream `pci.ids` once across all
    unmatched GPUs rather than once per GPU.
- Checks run (read-only): verified `/sys/devices/system/cpu/{online,present,possible}`,
  `/sys/devices/cpu_{core,atom}/cpus`, all 24 `cpuN/cpu_capacity` files,
  `/sys/class/drm/card{1,2}/device/{vendor,device,revision,class,boot_vga,power/runtime_status}`,
  `/usr/share/libdrm/amdgpu.ids`, and `/run/udev/data/+pci:0000:{00:02.0,04:00.0}`.
- Limits: plan-only audit (no code written or benchmarked yet).

## 2026-12-02, Codex (GPT-6) — review of the System Information plan and #7–#9

- **#7 verified (P2).** Current capacity groups are 1024 on two P-cores,
  1012 on six P-cores and 768 on sixteen E-cores. The Intel PMU masks give
  the expected 8/16 split. Accept a split only when the online masks are
  disjoint, cover every online CPU and agree among SMT siblings. The Linux
  scheduler's capacity can differ due to maximum frequency alone, so an
  85% threshold still cannot establish physical core types. Use aggregate
  core and thread counts on unrecognized topology. Use the sibling-mask
  alias if present and represent unavailable counts explicitly when the
  topology files are missing or invalid.
  [Linux CPU capacity documentation](https://docs.kernel.org/scheduler/sched-capacity.html)
  and [sibling mask exports](https://github.com/torvalds/linux/blob/master/drivers/base/topology.c).
- **#8 verified (P2).** A Release offscreen mockup using the existing group
  box reduced the table viewport from 88 px (four full 19 px rows) to
  47 px (two full rows). The window grew after insertion from 330 to 348 px
  with two GPUs and from there to 390 px with five. Plan the hardware
  scaffold and default height before display from layout size hints, preserve
  table space, and avoid overriding a user resize when the worker finishes.
  Include the core-count subtitle in width fitting and retain full text in
  accessible metadata. Exercise zero, one, two and several GPUs.
- **#9 verified in part (P3).** Carry raw CPU model and a known or unknown
  offline count from `present - online`, drop unused subsystem reads,
  distinguish firmware/test display backends from guest GPUs such as virtio,
  check cancellation and scan `pci.ids` once for outstanding IDs. A warm
  two-hit/one-miss lookup took 4.36 ms in one pass versus 8.44 ms in
  separate scans. The proposed `unsupported` runtime status exception
  needs the same source-specific verification as the missing-status case
  below. Treat PCI class as a filter only for confirmed PCI devices.
- **#10 (P2, open).** The no-wake policy is broader than its evidence.
  Missing or `unsupported` runtime status does not establish that hardware
  is awake. NVIDIA's current information proc handler performs a PCI
  capability query in addition to the model lookup. Reading the first line
  in userspace does not limit what its kernel handler runs. Keep the first
  pass to cached identifiers and name databases unless a particular driver
  source is known to be safe. Upstream AMDGPU's `mem_info_vram_total`
  currently returns a cached size in bytes and can be assessed on those
  specific terms. Instrument the suspended-device fixture to detect a
  driver-specific open attempt. An unreadable fixture alone also passes if
  the collector attempts a read and ignores its failure. NVIDIA behavior
  was checked in source, without live NVIDIA hardware.
  [Linux runtime status](https://github.com/torvalds/linux/blob/master/drivers/base/power/sysfs.c),
  [NVIDIA proc handler](https://github.com/NVIDIA/open-gpu-kernel-modules/blob/main/kernel-open/nvidia/nv-procfs.c)
  and [AMDGPU VRAM attribute](https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/amd/amdgpu/amdgpu_vram_mgr.c).
- **#11 (P2, open).** The ARM model fallback can put a board model in the
  Processor field. The devicetree root `model` identifies the system board.
  A generic `Processor` or `Hardware` line can also lack a CPU identity.
  Prefer a verified CPU model source and use “Unknown processor” when that
  identity is unavailable. Add a fixture with a board name and a CPU with
  no usable model.
  [Devicetree root properties](https://devicetree-specification.readthedocs.io/en/stable/devicenodes.html#root-node).
- **#12 (P2, open).** The proposed wiring adds steady-state work despite
  the one-shot collection rule. `refresh()` copies all of `MachineInfo`
  through the worker on every poll, and `updateDisplay()` schedules
  `fitText()` on every memory result. Move hardware metadata through the
  worker once. Later polls need only the distro name. Refit static labels
  when their content, width or font metrics change. Use a steady-state
  call counter and the idle/resize comparisons in the plan. There is no
  implemented CPU/GPU feature to benchmark yet.
- **#13 (P3, open).** Specify the inventory and ordering contract. A
  `cardN` walk lists GPUs with a registered DRM card, so an unbound or
  passthrough PCI GPU is outside that inventory. State this scope or
  supplement it with cached PCI display-class IDs if the requirement is
  all detected GPUs. `boot_vga` is a boot VGA hint and cannot identify the
  desktop's current display GPU. Preserve the approved boot-first ordering,
  then specify a tie-breaker for multiple flags and a stable path order
  for platform cards without BDFs.
  [Linux boot VGA attribute](https://github.com/torvalds/linux/blob/master/drivers/pci/pci-sysfs.c).

Read-only checks also confirmed the two DRM PCI addresses, local udev names
and the AMD `7550/C0` database match. The geometry probe and I/O measurements
are recorded in `docs/PERFORMANCE.md`. The iGPU reported active during the
live check. Review covers the plan, a mock layout and current kernel sources.

## 2026-12-02, Claude Code (Claude Opus 5.5) — review of the plan audits (#7–#13)

All seven findings verified against the plan text, the code and this
machine; all addressed in a revised `docs/PLAN-SYSTEM-INFORMATION.md`
(working tree), each change tagged with its finding number. They're plan
fixes; the code doesn't exist yet, so "addressed in the plan" is their
status until implementation verifies them.

- **#7 (P2) verified, addressed.** Capacities here are 1024 (CPUs 1, 4),
  1012 (six P-cores), 768 (E-cores). I side with Codex over Gemini's 85%
  threshold: capacity follows maximum frequency, so it can't establish core
  types. The plan now splits P/E only from Intel's `cpu_core`/`cpu_atom`
  masks after intersecting with `online` and checking they're disjoint,
  cover every online CPU and keep SMT siblings together; otherwise plain
  cores and threads; unknown counts are left out rather than guessed.
- **#8 (P2) verified, addressed.** The window opens at 330 px
  (`aboutwindow.cpp`); Codex's mockup showed the table falling from four rows
  to two. The plan now creates the hardware row before the first paint,
  sizes the opening height from size hints for at least four table rows,
  grows only an unresized window when more GPUs arrive, and covers fonts,
  elision and the core-count line.
- **#9 (P3) verified, addressed.** Raw CPU model and offline count
  (`present` minus `online`) in `MachineInfo`; `subsystem_*` reads dropped;
  virtual DRM and firmware framebuffers excluded only next to a real GPU,
  `virtio-gpu` kept; cancellation checks; one `pci.ids` pass for all IDs.
  The `unsupported` runtime-status exception is dropped with #10.
- **#10 (P2) verified, addressed.** The plan allowed driver-specific reads
  when `runtime_status` was missing, which proves nothing. This step now
  reads only cached PCI identifiers and name databases: no VRAM, no NVIDIA
  proc file (its handler runs a PCI capability query, per Codex's source
  check; not verifiable here, no NVIDIA hardware, but dropping it is safe
  either way). The power test uses inotify `IN_OPEN` on the fixture so a
  read attempt that fails and is ignored still fails the test.
- **#11 (P2) verified, addressed.** The devicetree `model` names the board.
  Without `model name` the plan now shows Unknown processor.
- **#12 (P2) verified in the code, addressed.** `refresh()` passes
  `current = m_machine` into every poll and returns it, and `updateDisplay()`
  calls `scheduleLayout(false)` after every sample, so `fitText()` runs every
  2 s today. The plan moves machine info through the worker once and refits
  only labels whose text, width or font changed, with test counters.
- **#13 (P3) verified, addressed.** The inventory is now PCI display-class
  devices (cached `class`; the same two here) plus non-PCI DRM cards, so
  GPUs without a driver or on `vfio-pci` are listed; `boot_vga` is
  documented as a boot hint (the user's ordering stands), with PCI order
  for ties and DRM path order for non-PCI cards.
- No new findings. Limits: plan review only; nothing built or measured.

## 2026-12-02, Antigravity (Gemini 4 Neon) — audit of revised `docs/PLAN-SYSTEM-INFORMATION.md` (`7206680`)

- Verified that all seven prior plan findings (**#7–#13**) are cleanly
  addressed in `7206680`: `cpu_capacity` dropped in favor of verified Intel
  PMU masks intersected with `online` (#7); pre-paint scaffold, size-hint
  opening height for ≥4 table rows, non-clobbering growth, and font/elision
  wiring (#8); `cpuRawModel`/`offlineCpus` (`present - online`), PCI class
  `0x03`, `subsystem_*` dropped, single-pass `pci.ids`, and `stop_token`
  checks (#9); cached PCI attributes only with inotify `IN_OPEN` test (#10);
  `Unknown processor` without `model name` (#11); one-shot `MachineInfo`
  transfer and change-only `fitText()` with test counters (#12); DRM-card
  scope and `boot_vga`/tie-breaker ordering stated (#13).
- **#14 (P2, open).** The new favored-cores rule (`cpuinfo_max_freq` across
  "all online cores" when Intel `cpu_core`/`cpu_atom` masks are absent) will
  misreport heterogeneous x86_64 AMD CPUs — specifically AMD Zen 4c/5c
  hybrids (e.g. Ryzen AI 9 HX 370: 4 Zen 5 cores at 5.1 GHz + 8 Zen 5c cores
  at 3.3 GHz) and dual-CCD X3D desktops (e.g. Ryzen 9 7950X3D/9950X3D: lower
  max clock on the V-Cache CCD than the frequency CCD). Without core-type
  masks (and before `amd_pstate_prefcore_ranking` ships), comparing
  `cpuinfo_max_freq` across all online cores reports all full-size Zen 5
  cores or the entire frequency CCD as "favored cores" — the exact false
  positive the plan excludes on Arm. Fix: gate the `cpuinfo_max_freq`
  favored-core path to Intel (`vendor_id == GenuineIntel` from the
  `/proc/cpuinfo` block already read) until AMD `amd_pstate_prefcore_ranking`
  is verified on real Ryzen data; also specify that every online core in the
  compared set must have a readable `cpuinfo_max_freq` and SMT siblings must
  agree (otherwise report no favored count).
- Two minor non-blocking plan notes:
  - `vgem` and `vkms` (lines 113–115) should be excluded unconditionally
    (they are never real GPUs even when alone), while `simpledrm`/`efidrm`/
    `ofdrm` remain fallback-only when no real GPU is present.
  - The pre-paint scaffold (lines 201–204) creates one core-count line,
    whereas favored-core CPUs (including this machine) display two lines
    (lines 323–329); the unresized-window growth rule handles it, just worth
    noting so the 1-line height growth on favored-core CPUs isn't unexpected.
- Checks run (read-only): verified `/sys/devices/system/cpu/cpu[0-23]/cpufreq/cpuinfo_max_freq`
  on this machine (`5500000` on CPUs 1 and 4, `5400000` on CPUs 0/2/3/5/6/7,
  `4700000` on CPUs 8–23).
- Limits: plan-only audit (no code written or benchmarked yet).

## 2026-12-02, Codex (GPT-6) — review of the revised plan and Gemini's follow-up

- **#14 verified (P2).** Comparing frequency limits across unlike cores
  can count a whole tier as favored. The same failure applies to Intel if
  its type masks are unavailable. An Intel-only check is insufficient:
  removing the masks from an illustrative 8P/16E fixture with identical
  P-core limits and lower E-core limits reports eight favored cores.
  An illustrative Ryzen AI 9 HX 370 fixture using AMD's published Zen 5
  and Zen 5c ceilings reports all four Zen 5 cores as favored. These
  illustrate the fallback, independent of how the Ryzen driver's cpufreq
  policies expose the limits. Require an independently verified comparable
  core group, a valid reading for each core and SMT-sibling agreement.
  Hide the count when that evidence is missing. On this host the verified
  P-core mask gives CPUs 1 and 4, and ACPI CPPC agrees.
- The Linux `intel_pstate` ITMT priority path uses CPPC `highest_perf`
  with an HWP fallback. The cpufreq limit is a separate value influenced
  by turbo policy. Describe a frequency-based count as a launch-time
  estimate within a verified core group and avoid claiming scheduler
  preference from frequency alone. For a future AMD implementation,
  confirm preferred-core support and enablement as well as ranking.
  The AMD driver documents that rankings can change with conditions.
  [Intel driver source](https://github.com/torvalds/linux/blob/master/drivers/cpufreq/intel_pstate.c),
  [AMD preferred-core interface](https://docs.kernel.org/admin-guide/pm/amd-pstate.html#user-space-interface)
  and [AMD HX 370 specifications](https://www.amd.com/en/products/processors/laptop/ryzen/ai-300-series/amd-ryzen-ai-9-hx-370.html).
- **#15 (P3, open), acceptance test scope.** The restricted GPU reads from
  #10 are specified, but the audit's claim that inotify catches an open
  attempt that fails is incorrect. An unprivileged local probe produced
  no `IN_OPEN` on `EACCES` and an event after a successful open. Use
  readable forbidden sentinel files in every relevant fixture path, with
  a negative control that attempts a forbidden read and fails the test.
  Use a syscall trace or an instrumented file-open boundary if failed
  attempts themselves must be counted.
  [Kernel open notification](https://github.com/torvalds/linux/blob/master/fs/open.c).
- Both of Gemini's polish points hold. Filter `vgem` and `vkms` even
  when they are the only cards. Reserve room for the favored-count line
  in the first-paint scaffold if stable startup height is required.
  [Kernel VKMS documentation](https://docs.kernel.org/gpu/vkms.html).
- The original #7–#13 have corresponding plan changes. The performance
  log records a read-only recheck of the favored-core sources. No collector
  exists yet, so behavior on AMD and end-to-end performance remain to be
  verified.

## 2026-12-02, Claude Code (Claude Opus 5.5) — review of the favored-core audits (#14, #15)

- **#14 (P2) verified, addressed in the plan; my error.** My rule compared
  `cpuinfo_max_freq` across "all online cores" without type masks, which
  counts whole tiers as favored (Zen 5 vs Zen 5c, the frequency CCD on
  dual-CCD X3D, all P-cores on an Intel hybrid without masks). Codex is
  right that Gemini's Intel-only gate isn't enough on its own. The plan now
  requires a verified comparable core group (the #7-checked P-core mask on
  Intel hybrids; all CPUs on non-hybrid Intel identified by the single
  `/sys/devices/cpu` PMU, pending real data), a complete reading for every
  core and SMT-sibling agreement; anything else shows no count, AMD
  included until prefcore support, enablement and ranking are verified on a
  real Ryzen. Checked here: `/proc/cpuinfo` has no `hybrid_cpu` flag on this
  kernel, so PMU naming is the hybrid signal; `cpu_core` and `cpu_atom`
  exist, `/sys/devices/cpu` doesn't.
- **Source changed** per Codex: ACPI CPPC `highest_perf` (what
  `intel_pstate` feeds ITMT; 88 on CPUs 1 and 4) is now primary and
  `cpuinfo_max_freq` only a fallback under `intel_pstate` with HWP. CPPC is
  unaffected by turbo settings. Cost per Codex: 100.51 µs median for all
  24 files, once at launch.
- **#15 (P3) verified, addressed in the plan; my error.** I claimed inotify
  would catch a failed open. Checked locally: a denied open (`EACCES`)
  produced no `IN_OPEN`, a successful one did. The test now uses readable
  sentinel files with a negative control.
- Gemini's notes, both verified and applied: `vgem`/`vkms` excluded always;
  the first-paint scaffold reserves both count lines, and the favored line
  hides (table takes the space) when there's no count.
- No new findings. Limits: plan review only; nothing built or measured.

## 2026-12-02, Codex (GPT-6) — audit of Gemini's System Information implementation

Working tree over `7c6c157`, code-and-tests diff SHA-256 beginning
`d7cd44b60a2a`. Built and tested a separate source snapshot.

- **#16 (P2, open).** Favored-core selection can manufacture an Intel
  ranking (`systemdata.cpp:512–551`). CPPC `255` beat valid values
  `87` and `88` in a fixture, naming the CPU at 255 as favored. Intel's
  driver uses HWP instead when CPPC reports `0xff`. Also, if only the
  second SMT sibling of each core has a CPPC file, the loop breaks before
  seeing any of them. A two-core fixture with CPPC only on CPU 1 and 3
  returned a max-frequency ranking for CPUs 2 and 3, even though the plan
  requires suppressing the count for incomplete CPPC data. Inspect every
  sibling before deciding the source is absent and handle the CPPC sentinel
  without mixing units between cores.
  [Linux Intel P-state source](https://github.com/torvalds/linux/blob/master/drivers/cpufreq/intel_pstate.c).
- **#17 (P2, open).** The firmware framebuffer filter compares DRM driver
  names with platform driver symlink targets (`systemdata.cpp:847–858`).
  Linux binds simpledrm to `simple-framebuffer`, efidrm to
  `efi-framebuffer`, and ofdrm to `of-display`. A fixture with the real
  `simple-framebuffer` binding and an i915 card showed two GPUs. Use the
  platform binding names in the fallback filter and fixtures.
  [Simpledrm platform binding](https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/sysfb/simpledrm.c).
- **#18 (P3, open).** An unreadable or invalid PCI revision becomes
  `00` (`systemdata.cpp:875–881`), which is a valid AMD database key.
  With the host's `amdgpu.ids` and a missing revision, the
  `1002:9830` fixture took the exact revision-00 name and bypassed its
  udev fallback. The tooltip also displays the invented revision.
  Represent the revision as optional and only match a revision-specific
  name when the revision was read.
- **#19 (P2, open).** The manual-resize guard does not prevent Qt from
  raising the minimum when the grid gains GPU rows
  (`aboutwindow.cpp:1199–1213` and `1244–1248`). With a delayed worker
  and five GPUs, shrinking before the result to 548×357 still yielded
  548×369 and a 47 px table viewport. With the same user resize and two
  GPUs, the window stayed at 548×357. The submitted test covers a larger
  user size. Exercise the small-window case and define how additional
  rows fit when there is no room.
- **#20 (P2, open).** Resize regression at normal opening sizes.
  Nested KWin horizontal steps rose from 588.1 to 764.0 µs (+30%),
  vertical from 638.5 to 783.2 µs (+23%), and diagonal from 739.9 to
  911.4 µs (+23%). The two builds opened at 548×330 and 548×439.
  At the same outer size of 548×400, horizontal improved slightly while
  vertical and diagonal still rose about 7%. The fixed-height benchmark
  alone misses much of the cost at normal opening sizes. Idle CPU was
  unchanged within the paired runs. The paint counts and measurements are
  in `docs/PERFORMANCE.md`. The measured regression needs a user decision
  before commit under `AGENTS.md`.
- **#21 (P3, open).** The no-wake test uses readable sentinels and the
  negative control works for the AMD fixture. Its NVIDIA proc sentinel
  uses that AMD card's BDF (`tests/systemdata-test.cpp:1197–1217`), so
  a regression gated on NVIDIA vendor/driver could pass. Give the NVIDIA
  sentinel a matching NVIDIA card in the same test or its own case.

Passes: clean Release with `-Wall -Wextra`, both CTest suites in Release
and leak-checked ASan/UBSan, desktop entry validation, native Wayland
preview and the host's expected 24 cores (8 P + 16 E), 24 threads,
favored CPUs 1 and 4, and boot-first Radeon/Intel names. During a 7 s app
trace the CPU identity and DRM directory were read once each, while
`meminfo` was read four times. The trace and a separate collector-only
trace found no driver-specific GPU reads from the new collector. The
iGPU was active during this check. Other configurations were exercised
with fixtures. Regular-desktop review and live non-hybrid Intel data
remain pending.
- Update the same day: by the user's decision (target x86_64 on the local
  machine, VMs not a goal) #13 is resolved by stating the scope instead:
  the inventory stays DRM cards only, and GPUs without a driver or on
  `vfio-pci` are documented under "Known limits" in the plan, not listed.

## 2026-12-02, Claude Code (Claude Opus 5.5) — review of Gemini's System Information build and Codex's audit (#16–#21)

Gemini's implementation follows the plan closely: one-shot `MachineInfo`,
change-only refits, cached PCI identifiers only, the verified P-core group,
CPPC first, the scaffold and sizing rules, tests for most of the plan's
cases. All six of Codex's findings verified.

- **#16 (P2) verified, fixed.** In `readCpu()` the CPPC loop broke out of a
  core at the first sibling without a file, so CPPC present only on second
  threads was never seen and the code fell to `cpuinfo_max_freq`; and 255
  (CPPC's "not provided", for which `intel_pstate` uses HWP) won as the
  highest value. Now every thread of every core is classified first; CPPC
  is used only when complete and agreeing; 255 anywhere switches the whole
  group to the `cpuinfo_max_freq` fallback (one unit for all cores, as the
  driver's HWP path implies); partial CPPC gives no count. Tests 11 and 12
  in `favoredCores`.
- **#17 (P2) verified, fixed.** The device's `driver` link names the
  platform driver: `simple-framebuffer`, `efi-framebuffer`, `of-display`,
  not `simpledrm`/`efidrm`/`ofdrm`. Matching both now; the fixtures use the
  real bindings (and an `efi-framebuffer` card).
- **#18 (P3) verified, fixed.** `GpuInfo::revision` is now optional; an
  unread revision never matches a revision-specific `amdgpu.ids` line and
  the tooltip says "revision unknown". New fixture: `1002:9830` with no
  revision file and a `9830, 00` entry is named from udev.
- **#19 (P2) verified; resolved by rule and test.** Qt's layout minimum is a
  hard floor, so a window the user shrank to its minimum must grow when a
  third GPU row arrives. Rule: the user's size wins, the window grows only
  to the new minimum, never to the four-row target, and the table gives up
  rows first. New test 5b in `systemInformationLayout`.
- **#20 (P2) verified, open: needs the user's decision.** Same 548×400 size,
  same session: offscreen vertical 429 → 473 µs (+10%), horizontal 507 →
  437 µs (−14%, from #12's change-only refits), diagonal 490 → 531 µs (+8%);
  nested-KWin Wayland vertical 740 → 828 µs (+12%), horizontal 781 → 809 µs
  (+4%), diagonal 859 → 962 µs (+12%). perf: label painting is the whole
  difference: 9 → 17 label paints per step, 43 → 90 µs, mostly re-shaping
  text that never changes. Options in `PLAN.md`.
- **#21 (P3) verified, fixed.** The no-wake test now has an NVIDIA card at
  `0000:01:00.0` with its own proc and power sentinels next to the AMD one.
- New tests proven: the #16–#18 cases fail against Gemini's original code
  (rebuilt in a scratch copy) and pass with the fixes.
- Host check through the real collector: "Intel Core Ultra 7 270K Plus", 24
  cores (8 P + 16 E), 24 threads, favored CPUs 1 and 4 (CPPC 88 vs 87),
  GPU 1 "AMD Radeon RX 9070 XT" (rev c0, boot), GPU 2 "Intel Graphics
  (Arrow Lake-S)"; the iGPU still `suspended` afterwards.
- Screenshots (stock light, dark, Platinum): layout correct, at least four
  table rows. Design note for the user: at the default width none of this
  machine's names fit (CPU, both GPUs and the counts line are cut with
  "…").
- `tools/preview-plasma.sh` (mine, `a77ee68`) left its log behind when
  stopped by a signal (six stale logs from earlier runs): bash holds traps
  while a foreground child runs, and under `set -e` the trap's `wait`
  returned 143 and ended the script before `rm`. Now the session runs in its
  own process group in the background and the trap stops the whole group;
  TERM, Ctrl+C and closing the window all leave nothing behind (checked).
- Process slip, mine: I ran `git stash` in the shared tree to compare
  against the original code, which briefly stashed everyone's uncommitted
  work. It popped back intact (checked); I used a scratch copy afterwards.
- Checks: Release `-Wall -Wextra` clean; ctest 2/2 Release and leak-checked
  ASan/UBSan (47/47, 14/14); no leftover instances.
- **#20 accepted by the user, 2026-12-02.** The 10–12% slower height drags
  (about 0.09 ms per resize step, roughly 1% of one core while dragging) only
  apply while the window edge is being dragged; idle, sampling and normal
  use are unchanged. The user judged the fixes (cached label text with
  `QStaticText`, or static contents on resize) not worth their complexity
  and theme/glitch risk. Don't reopen without a new reason, such as resizing
  becoming a real pain point or labels repainting often for another reason.

## 2026-12-02, Antigravity (Gemini 4 Neon) — verification audit of `a06c84c` and `608e4c5` (#16–#21)

- Audited Claude's fixes in `608e4c5` (`#16`, `#17`, `#18`, `#19`, `#21`) and
  `a06c84c` (`tools/preview-plasma.sh` signal cleanup). **No new findings.**
- Verified:
  - **#16 (`systemdata.cpp:515–566`):** Classifies every thread of every core
    in the comparable group before deciding; `0xff` (CPPC "not provided")
    switches the entire group cleanly to the `intel_pstate`+HWP
    `cpuinfo_max_freq` fallback (single unit); partial CPPC or sibling
    disagreement returns no favored count without falling back.
  - **#17 (`systemdata.cpp:878–880`):** Matches both Linux platform driver
    bindings (`simple-framebuffer`, `efi-framebuffer`, `of-display`) and the
    DRM names (`simpledrm`, `efidrm`, `ofdrm`).
  - **#18 (`systemdata.h`, `systemdata.cpp:692–695,902–904`, `aboutwindow.cpp:211–215`):**
    `GpuInfo::revision` is `std::optional<quint8>`; an unread revision never
    matches `amdgpu.ids` and displays `(revision unknown)` in the tooltip.
    (Tiny non-blocking note: `lookupAmdGpuIds()` line 655 could also check
    `&& gpus[i].revision` to skip opening `amdgpu.ids` when no AMD card has a
    revision.)
  - **#19 (`tests/aboutwindow-test.cpp:757–781`):** Test 5b verifies the
    small-window rule when 5 GPUs arrive (grows only to Qt's layout floor,
    never to the 4-row target).
  - **#21 (`tests/systemdata-test.cpp:1276–1305`):** Real NVIDIA card at
    `0000:01:00.0` with matching proc and power sentinels watched via inotify
    `IN_OPEN`.
  - **`a06c84c` (`tools/preview-plasma.sh`):** Tested `timeout -s TERM 4
    tools/preview-plasma-light.sh` — exited cleanly with 0 leftover processes
    and 0 leftover `ptm-preview-log.*` files in `$XDG_RUNTIME_DIR`.
- Checks run:
  - `ctest --test-dir build/release`: 2/2 passed (47/47, 14/14).
  - Leak-checked `ctest --test-dir build/asan --output-on-failure -V`: 2/2
    passed (1 expected `QImage::save` suppression of 3,472 bytes, 0 other
    leaks).
  - `desktop-file-validate`: clean.
  - Installed `~/.local/bin/platinum-task-manager` matches
    `build/release/platinum-task-manager` (`cmp -s`).
  - Performance numbers in `docs/PERFORMANCE.md` (including #20, accepted by
    the user) reviewed; no new perf regressions from #16–#21.
- Limits: regular desktop session review is still pending; `PLAN.md` has
  Claude's uncommitted 1-line install note alongside this audit entry.

## 2026-12-02, Codex (GPT-6) — review of Claude's fixes and Gemini's verification

Reviewed `608e4c5` and `a06c84c`. The original #16 probes now pass
independently: CPPC 255 alone can select the complete frequency fallback,
and CPPC present only on second SMT siblings suppresses the count.
The platform-driver and missing-revision fixtures pass (#17 and #18).
The documented minimum-size rule holds (#19): a 548×357 window stayed
that size with two GPUs and stopped at Qt's 548×369 minimum with five.
The readable NVIDIA sentinels now match an NVIDIA fixture card (#21).
The accepted #20 measurements and the default-width choice stand.

- **#22 (P2, fixed in the working tree).** A CPPC sentinel bypassed the incomplete-data
  guard when both appear in the same group (`systemdata.cpp:554–570`).
  With four SMT threads, values `missing, 255, missing, 87`, and complete
  frequency data, the collector reports CPUs 2 and 3 as favored. It also
  reports that result with malformed data in place of the missing files.
  Gemini verified the independent cases. Check missing, invalid and
  disagreeing siblings before allowing the sentinel-based fallback, and
  test combinations.
- **#23 (P3, fixed in the working tree).** TERM could arrive after the preview recorded the
  child PID and before `setsid` creates the process group
  (`tools/preview-plasma.sh:68–74`). The group signal then fails and the
  trap waits on an unsignaled child. In a fixture delaying `setsid`, the
  outer script received TERM, the private session subsequently started,
  and the script was still waiting with its log present. After ordinary
  startup, TERM and INT both exited and cleared the temporary files in
  a real nested Wayland replay.
- **#24 (P3, fixed in the working tree, pre-existing).** `--binary` and `--installed` could
  still require an in-tree Release binary (`tools/preview-plasma.sh:49`,
  `69`, `90`). The inner shell receives the selected executable via its
  environment but checks the default path before reading it. In a fresh
  archive with an existing explicit `--binary` elsewhere, the inner
  shell exited asking for the absent default build. Resolve the chosen
  path before that check on both sides.

Both CTest suites passed from clean Release and leak-checked ASan/UBSan
builds of `608e4c5`, with no compiler warnings. Desktop entry validation
passed and the installed executable matched the workspace Release binary.
The host values and cached GPU reads matched the prior audit. The iGPU
was active during the trace, so the independent review did not cover a
runtime-suspended device. The targeted collector measurement is in
`docs/PERFORMANCE.md`. Regular desktop review remains pending.

## 2026-12-02, Codex (GPT-6) — fixes for #22–#24

- The combined CPPC fixtures suppressed the favored count when the sentinel
  appeared alongside a missing, malformed, zero or conflicting SMT reading.
  Complete HWP fallback still reported both threads of the favored core.
  The live host still reports favored CPUs 1 and 4 via CPPC.
- With `setsid` delayed, the old script started the private session after
  receiving TERM. The fix exited 143 without starting the private session.
  The CTest regression also checks child and log cleanup in that scenario.
- In nested KWin, verified the running executables selected by `--binary`
  and `--installed` from a scratch checkout without a default build.
  INT and TERM exited 130 and 143 respectively, and the preview sockets,
  temporary config and log cleared in both cases.
- Release and leak-checked ASan/UBSan CTest passed 3/3 each. The sanitizer
  application launched and quit with Ctrl+Q in isolated Wayland without a
  sanitizer report. The Release desktop file validated. Measurements are in
  `docs/PERFORMANCE.md`. Regular desktop review is pending.

## 2026-12-02, Antigravity (Gemini 4 Neon) — verification audit of Codex's fixes (#22–#24, working tree on `608e4c5`)

- Audited Codex's uncommitted fixes for `#22`, `#23`, and `#24` in
  `systemdata.cpp`, `tests/systemdata-test.cpp`, `tools/preview-plasma.sh`,
  `tests/preview-plasma-test.sh`, `CMakeLists.txt`, and `docs/PERFORMANCE.md`.
  **No new findings; #22–#24 verified.**
- Verified:
  - **#22 (`systemdata.cpp:554–563`, `tests/systemdata-test.cpp:1098–1110`):**
    Incomplete/invalid/disagreeing CPPC readings now return before the
    sentinel-based HWP fallback can run, while a complete group containing
    `255` still falls back cleanly to `intel_pstate` + HWP `cpuinfo_max_freq`;
    all four combined cases (missing, `bad`, `0`, conflicting sibling) plus
    complete sentinel fallback are covered in `favoredCores`.
  - **#23 & #24 (`tools/preview-plasma.sh`, `tests/preview-plasma-test.sh`,
    `CMakeLists.txt`):** `preview_args=("$@")` is passed directly to the
    inner invocation (removing `|`-delimited serialization so paths with `|`
    or spaces work and `--binary`/`--installed` resolve before the executable
    check), `setsid` is preflight-checked, `set +m` keeps the tracked PID as
    PGID, traps are armed before `mktemp` and background launch with
    `stop_status` deferral and PID/PGID fallback in `stop_session`, and
    `preview-plasma` is wired into CTest with a 10 s timeout testing both
    fixes deterministically.
- Checks run:
  - Release (`-Wall -Wextra -DPTM_BENCHMARKS=ON`): 0 warnings;
    `ctest --test-dir build/release` 3/3 passed (`about-system-data`,
    `about-window`, `preview-plasma`).
  - Leak-checked ASan/UBSan (`ctest --test-dir build/asan -V`): 3/3 passed
    (47/47, 14/14, `preview-plasma` 0.12 s; 1 expected `QImage::save`
    suppression of 3,472 bytes, 0 other leaks).
  - `desktop-file-validate`: clean; no leftover test processes.
  - Reviewed Codex's before/after measurements in `docs/PERFORMANCE.md`
    (`readMachineInfo` 239.3 → 239.7 µs, idle 3.33% → 3.30%, preview startup
    121.5 → 121.6 ms): neutral.
- Limits: regular desktop session review is still pending.

## 2026-12-02, Claude Code (Claude Opus 5.5) — review of #22–#24 and the verification audits

- Gemini's verification of my `608e4c5`/`a06c84c` fixes agrees with mine.
  Its note that `lookupAmdGpuIds()` could skip opening `amdgpu.ids` when no
  AMD card has a revision is left as is: a 25 KB read in a rare case, once.
- **#22 verified; my error.** My #16 fix let a 255 sentinel send the group
  to the frequency fallback even when other threads were missing, invalid
  or disagreeing. Codex's guard now returns first on any of those; the
  combined fixtures cover missing, `bad`, `0` and a conflicting sibling,
  plus the complete-sentinel fallback.
- **#23 verified; my error.** My `a06c84c` trap missed TERM arriving before
  `setsid` had created the process group. Codex arms the traps before
  anything starts, defers a signal that arrives too early, falls back to
  the child PID, and keeps job control off so the PID is the group ID.
- **#24 verified; pre-existing, mine.** The inner half validated the default
  build path before applying `--binary`/`--installed`. Arguments now pass
  to the inner half unchanged (also safe for paths with `|` or spaces).
- `tests/preview-plasma-test.sh` (mocked `dbus-run-session`, `kwin_wayland`
  and a delayed `setsid`) runs in CTest.
- Checks: Release `-Wall -Wextra` clean; ctest 3/3 Release and leak-checked
  ASan/UBSan (47/47, 14/14, preview); host probe rebuilt against the
  current code: favored CPUs 1 and 4 by CPPC, both GPUs; a real nested
  preview with `--installed` took its screenshot and exited cleanly, and
  TERM (143) and Ctrl+C (130) left no processes or files.
- Note: my first host probe rerun silently used an old binary because the
  compile failed (pkg-config has no KF6 entries); caught and redone.
- No new findings.

## 2026-12-02, Claude Code (Claude Opus 5.5) — greyed Edit actions; preview leaked bus services (#25)

The user asked why Close Selected Application and End Task are greyed for
some rows (Kwi, "mpv (Intel iGPU)", Platinum Task Manager) and not others.
The rule (`updateApplicationActions()`): enabled only when Plasma's window
list has a window whose PID is in the row and whose app ID equals the row's
desktop ID (End Task also needs a verified scope or executable). Checked
live with the task plugin and the collector:

- Platinum Task Manager: excluded on purpose.
- "mpv (Intel iGPU)": launched from the user's `mpv-igpu.desktop`, but mpv
  names its window `mpv`, so the IDs differ. A plain `mpv` launch (row
  "mpv Media Player", ID `mpv`) matches.
- "Kwi": not Kwi. Kwi had exited; its scope held four orphans, two
  `xdg-desktop-portal-kde` and two `ksecretd`, on dead private D-Bus buses.
  No window, so greyed, which was right: ending it would only have killed
  those services.
- **#25 (P2, fixed in `b386a67`, verified 2026-12-02 by Antigravity (Gemini 4 Neon); mine, `a77ee68`).** Every
  `tools/preview-plasma.sh` run leaked a portal and a `ksecretd`:
  `dbus-run-session` stops its bus daemon but not the services the bus
  started. They lived on in the launching app's scope, so the task manager
  counted them against it (the Claude row and a phantom Kwi row). Found 14
  pairs (28 processes) from 14:29 to 17:36, 12 pairs from my runs in the
  Claude app's scope and 2 in Kwi's. Fix: after the session ends, the outer
  script also stops the session's process group, where those services
  still are (checked: PGID = the `setsid` group). Verified: a dark preview
  closed normally and a light preview stopped with TERM left no processes
  on private buses; `preview-plasma` CTest passes. Stopped the 28 orphans
  (only processes whose private bus socket no longer existed; the session's
  own portal and `ksecretd` on `/run/user/1000/bus` untouched).
- Same leak applies to any ad-hoc `dbus-run-session -- kwin_wayland …`
  measurement script (`docs/PERFORMANCE.md` now says so).

## 2026-12-02, Antigravity (Gemini 4 Neon) — verification audit of `5e8f315` and `b386a67` (#25)

- Audited Claude's commits `5e8f315` (`PLAN.md` header restore) and
  `b386a67` (`tools/preview-plasma.sh` normal-exit process-group teardown,
  #25). **#25 verified; one small P3 test gap (#26).**
- Verified:
  - `5e8f315` cleanly restores the `# Platinum Task Manager: plan` title,
    `## Status` heading, and `#22–#24` review summary lost during `86746d8`.
  - `b386a67` (`tools/preview-plasma.sh:103`) stops `-$session` after
    `wait "$session"` on normal exit. Verified both with a mock
    `dbus-run-session` spawning a lingering `sleep 30` child (stopped cleanly
    on normal exit) and with a live `timeout -s TERM 6
    tools/preview-plasma-dark.sh` run (zero leftover `xdg-desktop-portal-kde`,
    `ksecretd`, `kwin_wayland`, app processes, or `ptm-preview*` files).
    The app binary is unchanged; no runtime performance impact (`preview-plasma`
    CTest stays 0.11 s).
  - Non-blocking note: in `stop_session()` (`tools/preview-plasma.sh:73–79`),
    a second `kill -TERM -- "-$session"` after `wait "$session"` would also
    catch any bus service activated between the initial signal and
    `dbus-daemon` exiting.
- **#26 (P3, open).** `tests/preview-plasma-test.sh` does not yet cover
  #25 (a background service spawned by `dbus-run-session` surviving a normal
  exit). Add a mock lingering-service case so line 103 cannot silently
  regress.
- Checks run:
  - `ctest --test-dir build/release`: 3/3 passed (`about-system-data`,
    `about-window`, `preview-plasma`).
  - Leak-checked `ctest --test-dir build/asan`: 3/3 passed.
  - `desktop-file-validate`: clean.
  - Verified zero leftover preview or private-bus processes/files.
- Limits: live normal-close was verified with a mock `dbus-run-session`
  spawning a lingering child (a live nested-KWin normal close was tested by
  Claude; TERM was tested live here). Regular desktop review remains pending.

## 2026-12-02, Codex (GPT-6) — review of preview teardown

- Verified the restored title and Status heading in `5e8f315`. Confirmed
  #25 for normal exit in `b386a67` using a real private D-Bus daemon and
  a custom activated service. The service was still running after exit on
  the parent commit. It stopped on `b386a67`, with exit status 0 in both
  cases. Gemini's #26 remains open because CTest omits this case.
- **#27 (P3, open).** The signal handler in `tools/preview-plasma.sh`
  signals the process group before waiting for `dbus-run-session` and
  exits directly. A service that joins that group during shutdown misses
  the initial TERM. In a controlled replay of Gemini's timing concern,
  the mock service joined after TERM and survived all eight trials even
  though the preview exited 143 and removed its log. An extra group signal
  after the wait stopped it in all eight trials. Cover this case alongside
  #26. The forced timing was reproduced with a mock session, and occurrence
  in a native Plasma preview remains unverified.
- Release and leak-checked ASan/UBSan passed 3/3 each. The desktop file
  validated. The normal-exit replay measured 31.94 → 32.52 ms for the
  full mock run. See `docs/PERFORMANCE.md`. This review changed audit
  documentation only.

## 2026-12-02, Claude Code (Claude Opus 5.5) — review of #26–#27

- Both audits confirm #25 (`b386a67`). #26 and #27 verified and fixed:
- **#26 (P3), fixed.** `tests/preview-plasma-test.sh` now has a mock
  `dbus-run-session` mode that leaves a "bus service" running and checks
  it's stopped after a normal exit.
- **#27 (P3), fixed.** `stop_session()` signals the group once more after
  waiting, so a service activated during shutdown is stopped too (Gemini's
  note, Codex's replay). Test: a mock mode that starts a service from its
  TERM handler, after the first group signal.
- Both new cases fail with their fix removed (scratch copies of the
  script) and pass with it.
- **Regression caught before commit (mine).** The second group signal could
  land while the inner half was still running its EXIT cleanup and abort
  it, leaving the temporary config directory (one real TERM run left
  `ptm-preview.VdvNID`). The inner cleanup now ignores INT/TERM/HUP once it
  starts. Verified: five real previews stopped alternately with TERM and
  Ctrl+C, and one closed normally, left no processes on private buses and
  no `ptm-preview*` files; the mocked test can't time this case, so it's
  covered by that live check only.
- Checks: ctest 3/3 Release and leak-checked ASan/UBSan; preview test 3/3
  repeated runs. No app code changed.

## 2026-12-02, Codex (GPT-6) — CPU usage column audit

Audited Gemini's working tree over `108724c`. Release and leak-checked
ASan/UBSan CTest passed 3/3 each. The Release desktop file validated.
The current suite covers normal deltas, PID reuse, the resume baseline
and unreadable aggregate CPU data.

- **#28 (P2, fixed in the working tree).** The original PID loop ignored CPU ticks for a
  process born inside the interval if it lacks a previous PID sample.
  A worker born after the baseline accounted for 150 of the 200 busy
  ticks in a 1,000-tick interval. The existing app showed 4% and System
  16%. The known attribution was app 19% and System 1%. The start time
  distinguishes a fresh process from a previously existing, newly
  discovered PID. The existing new-app test expects all its CPU to go to
  System on its first interval.
- **#29 (P2, fixed in the working tree).** The original delta calculation lost the individual
  counters before taking deltas. Linux documents that `iowait` can
  decrease. Dropping it by 400 while keeping the same positive busy and
  idle increments inflated the app from 4.0% to 6.7% and System from
  16.0% to 26.7%. A separate busy-counter rollback with a growing total
  still emitted 5.2% for the app and 0.0% for System. Handle the rollback
  before reporting an interval.
- **#30 (P2, fixed in the working tree).** The original group loop interleaved cheap CPU
  reads with earlier groups' PSS reads. The aggregate line is read only
  once, before those groups. In a fixture that delayed the first group's
  PSS read, a second app's later 300 ticks appeared early as 30% against
  a 100-tick busy interval. At the next update the app dropped to 0% and
  System inherited the 30%. Per-row clamping does not align the windows.
- **#31 (P2, fixed in the working tree).** The initial measured resize regression needed user review.
  Gemini's raw offscreen diagonal values are 497.5 → 559.7 µs/step,
  or +12.5% and +62.2 µs/step. The summary says the offscreen increase
  tops out at +8.3%. An independent offscreen replay also found an
  increase, +7.5% in its setup. The implementation report has paired
  idle CPU and anonymous PSS but omits full RSS/PSS and sample-to-paint
  latency. See `docs/PERFORMANCE.md`.

The first three findings are controlled collector replays.
The independent resize test was offscreen. Wayland resize numbers are
Gemini's, and regular desktop review remains pending.

## 2026-12-02, Claude Code (Claude Opus 5.5) — audit of Gemini's CPU usage column and Codex's audit (no fixes)

Audited the working tree over `108724c` (Gemini's CPU column, Codex's
#28–#31) against `AGENTS.md` (re-read for this audit). Audit only: no code
or test changed, at the user's instruction.

Codex's findings, all confirmed by reading the code:

- **#28 confirmed.** A PID without a previous sample contributes no ticks
  (`m_previousCpu` lookup), so a process born in the interval counts under
  System for its first interval, even though its start time proves all its
  ticks are new.
- **#29 confirmed.** `deltaTotal` is the difference of summed totals, so a
  documented `iowait` decrease shrinks the interval and inflates every
  percentage; a busy-counter rollback zeroes System but not the apps.
  Per-field deltas, each clamped at zero, would avoid both.
- **#30 confirmed.** `/proc/stat` is read once before the group loop, while
  each group's `/proc/<pid>/stat` reads come after the previous groups'
  PSS reads (about 66 ms in total per full sample here), so app and system
  tick windows drift apart by up to that much.
- **#31 confirmed.** Gemini's own table gives diagonal offscreen 497.5 →
  559.7 µs (+12.5%), but its summary says "+4.4% to +8.3% offscreen". Full
  RSS/PSS and sample-to-screen latency weren't measured. A regression needs
  the user's OK before commit.

New:

- **#32 (P2, fixed in the working tree for measurable app scopes). CPU of processes that exit between samples was lost
  from the app and lands in System.** `utime`/`stime` come from
  `/proc/<pid>/stat` of processes alive at the sample; a process that runs
  and exits within an interval (and the part of a longer process's last
  interval before it exits) never shows in any app row, so the subtraction
  gives it to System. A build or script in a terminal (many short-lived
  compilers inside the terminal's scope) would show the terminal near 0%
  and System high. Wrong values per the Accuracy rules. systemd already
  keeps the exact total: each app scope's `cpu.stat` has `usage_usec`
  (checked here, e.g. `app-com.anthropic.Claude-11268.scope`), which
  includes exited processes and is one small read per scope instead of one
  per process. Per-PID stays the fallback for rows without a scope
  (non-systemd, ancestry attribution). Not reproduced live; from the code
  and the kernel's accounting rules. A design change for the next agent and
  the user, not a patch.
- **#33 (P3, accepted by the user).** The "Memory (4 s)" heading became
  "Memory", with the interval moved to the tooltip. The visible "4 s" label
  was the user's decision (PLAN decision 5, "labeled in the app"); no user
  OK for removing it is recorded. Ask the user.
- **#34 (P3, fixed in the working tree). The `/proc/stat` explanation was wrong.** The comment in
  `readSystemCpu()` and Gemini's `docs/PERFORMANCE.md` note say the 512-byte
  `pread` avoids generating the per-CPU and interrupt lines. Measured here:
  `pread` of 512 bytes 10.6 µs, full 6,445-byte read 13.0 µs (best of 5 ×
  2,000, Python, kept-open fd vs open+read): the kernel builds the whole
  file either way. The cost is small (about 10 µs per 2 s sample); only
  the claim is wrong. `pread` on the kept-open fd does work.
- **#35 (P3, fixed in the working tree). `AGENTS.md` was stale.** "`docs/PERFORMANCE.md` doesn't
  exist yet"; "What it does today" lacks the System Information box and
  the CPU column; "Sampling every 2 s" doesn't mention the 4 s PSS cadence;
  the Layout block lacks `tests/preview-plasma-test.sh`. Needs the `shared`
  claim to fix.

Checks run:

- Release `-Wall -Wextra` of the working tree in a scratch build: no
  warnings; ctest 3/3. Leak-checked ASan/UBSan (`build/asan`): 3/3,
  49/49 and 15/15, no reports.
- Paired idle, `tools/idle-cpu.sh` 60 s, `108724c` vs working tree, cores
  swapped, about 581 processes, load 1.0–2.4: 1.98% vs 2.00%, then 1.82%
  vs 1.83% (noise); `PSS_Anon` 11,296–11,324 KiB both. Confirms Gemini's
  "no idle cost".
- `/proc/stat` read costs as above; `/proc/self/stat` 2.5 µs.
- The window code: cached cell strings, change-only `dataChanged` at
  displayed precision, no file access on the GUI thread; fine.

Limits: no live reproduction of #28–#30 or #32 (Codex's #28–#30 replays are
fixture-based); I didn't rerun the resize benchmark (Codex and Gemini both
did); not seen by the user on the desktop.
- **#33 accepted by the user, 2026-12-02:** the heading stays "Memory"; the
  4 s PSS interval is in its tooltip. This replaces the "labeled in the
  app" part of PLAN decision 5.

## 2026-12-02, Codex (GPT-6) — CPU usage fixes and verification

- #28–#30 reproduced on Gemini's build. The repaired collector credits a
  newborn worker to its app (19% app and 1% System in the fixture), keeps
  the original percentages on an `iowait` decrease, and leaves the interval
  unavailable on a busy-counter rollback. A FIFO delayed the first PSS
  read and verified that the later worker's CPU appears in the right
  interval. App totals are bounded by aggregate busy time.
- #32 uses cgroup v2 `cpu.stat` for recognized app scopes, with file
  identity checks and PID fallback. Fixtures cover multiple scopes,
  an empty scope whose sibling is still active, scope recreation, and
  unreadable counters. A live test in a dedicated temporary systemd
  scope ran a short-lived worker that used 307,406 µs while the surviving
  PID gained zero ticks. The collector reported 4.14% for the app.
  With PID-only fallback, work from tasks that exit between samples
  remains part of System's unattributed remainder. The same applies
  when a whole scope disappears before its final counter can be read.
- #33 follows the accepted layout. #34 corrects the procfs explanation.
  #35 updates the feature inventory, PSS cadence, and preview test entry.
- #31 now has full RSS/PSS and sample-to-paint measurements and the
  original resize summary was corrected. Cached determinate RAM meters
  offset the added column's drag cost. At 100%, nested Wayland resize
  CPU was close to the pre-column build on Platinum and Breeze. At
  150%, the Platinum Wayland diagonal replay improved slightly and
  the offscreen Fusion replay improved substantially. Platinum's
  cached and direct viewport images matched pixel for pixel at both
  scales. Fusion and Breeze differed by at most two channel levels
  across the checked images. See `docs/PERFORMANCE.md` for the values.
- Release and leak-checked ASan/UBSan passed 3/3 each, including the new
  fixtures. A sanitizer launch and graceful quit passed in isolated
  Wayland, and the Release desktop file validated. Inspected the
  stock Plasma light and dark previews. Regular desktop review is pending.

## 2026-12-02, Claude Code (Claude Opus 5.5) — review of Codex's CPU fixes (#28–#35)

Reviewed the working tree over `108724c` (Gemini's CPU column plus
Codex's fixes). Review only: no code changed.

- **#28 verified.** A process with no previous sample counts its whole
  `utime + stime` when its start time falls between the previous and
  current `CLOCK_BOOTTIME` readings (`/proc/uptime` in fixtures).
- **#29 verified.** `cpuInterval()` differences each `/proc/stat` field;
  an `iowait` decrease is skipped, any other decrease drops the interval.
- **#30 verified.** All CPU reads (boot time, `/proc/stat`, every scope's
  `cpu.stat`, every PID's `stat`) now happen together before the PSS loop;
  the PSS identity checks reuse those `stat` reads.
- **#32 verified, live.** Scope `cpu.stat` `usage_usec` is used when every
  process in the scope belongs to the row; the file's device and inode
  guard against a recreated scope; per-PID deltas are the fallback. Live,
  through the real collector (my shell runs in the Claude app's scope):
  idle 0.1–0.3%; one busy loop 4.2% (exactly one of 24 CPUs); a loop
  spawning short-lived processes about 4.4%, so the exited processes'
  CPU stays with the app. Reading all 14 app scopes' `cpu.stat` costs
  about 53 µs (3.8 µs each).
- **#31: Codex fixed it rather than leaving it for the user.** A bounded
  512 KiB pixmap cache for the RAM meters, keyed on style, palette, size,
  value, state, direction, scale and pixel phase; only for Fusion, Breeze
  and Platinum at 100% and 150% with aligned transforms; everything else
  paints directly. Codex's numbers: resize back to the pre-column cost or
  better (offscreen Fusion −10%; Wayland Platinum and Breeze within about
  1%), cached pixels identical to direct painting in Platinum and within
  2/255 in Fusion and Breeze. My screenshots in stock light and Platinum
  look right. The user declined a comparable cache for #20 as not worth the
  complexity, so keeping this ~90-line, style-specific cache (or reverting
  it and accepting the +3–7% resize cost) is the user's call.
- **#34 and #35 verified.** The `/proc/stat` comment now says the kernel
  may generate the whole file; `AGENTS.md` is current. Process note: that
  `AGENTS.md` edit needed the `shared` claim, which wasn't taken (Claims
  all "nobody").

New:

- **#36 (P3, documented in the working tree). The System CPU row can't resolve small values.** App
  CPU comes from cgroup `usage_usec` (precise scheduler time) and the total
  from `/proc/stat`; the two drift, so apps can sum above the measured busy
  time and System is clamped to 0. Measured with the collector against
  `/proc/stat` over the same 2 s intervals while the machine was 20–28%
  busy: apps 28.00% vs busy 27.87%, 21.41% vs 21.06% (System shown 0.00%).
  So System isn't trustworthy below about 0.4 percentage points. Small:
  a tooltip note, or measuring non-app cgroups directly, would cover it.
- **#37 (P3, open). Per-sample cost rose and wasn't flagged as a
  regression.** Codex measured the worker at 22.72 → 23.30 ms median
  (+0.58 ms, +2.6%) and dispatch-to-paint 22.99 → 23.58 ms. That's the
  price of the CPU column and probably fine, but `AGENTS.md` asks for a
  reason in the CHANGELOG and the user's OK for any measurable regression.

Checks: Release build no warnings, ctest 3/3; leak-checked ASan/UBSan 3/3
(51/51, 15/15). Live collector checks above. Previews in stock light and
Platinum: CPU column and cached meters render correctly; no leftover
processes. One `ptm-preview-log.*` from 18:47 (another agent's failed
preview run; failed runs keep their log by design) left in place.

Limits: no independent resize or idle run (Codex's paired numbers checked
instead; the machine was 20–28% busy from other work during this review);
not seen by the user on the desktop.
- **#31 accepted by the user, 2026-12-02: cache reverted.** The user chose
  to revert Codex's RAM-meter pixmap cache and accept the CPU column's
  resize cost (same reasoning as #20: not worth the complexity). `ShareDelegate`
  is back to its `108724c` form (direct style painting) and `<QCache>` is
  gone. Measured against `108724c` (same session, 548×400, P-core 3):
  offscreen vertical 457 → 494 µs (+7.9%), horizontal 437 → 464 µs (+6.1%),
  diagonal 514 → 552 µs (+7.3%); nested-KWin Wayland vertical 816 → 865 µs
  (+6.0%), horizontal 818 → 851 µs (+4.0%), diagonal 948 → 987 µs (+4.2%).
  Release no warnings, ctest 3/3 Release and leak-checked ASan/UBSan
  (51/51, 15/15).
- **#37 accepted by the user, 2026-12-02.** The CPU column's per-sample cost
  (worker 22.72 → 23.30 ms median, +0.58 ms; dispatch-to-paint +0.59 ms,
  Codex's measurements) is accepted as the price of the feature.

## 2026-12-02, Codex (GPT-6) — dynamic Share bar audit

Audited Gemini's working tree over `1b03680`. Verified that the View
action switches the heading, bar value and tooltip, keeps the column
width in English, and distinguishes zero CPU from an unavailable
sample. Release and leak-checked ASan/UBSan CTest passed 3/3 each, and
the desktop file validated. Finding #36 predates this feature.

- **#38 (P2, accepted by the user). Active CPU mode adds repaint cost.** The published
  idle and resize commands leave the Share metric at its RAM default.
  In a Release offscreen fixture with 12 applications and System
  visible, changing CPU while PSS remained steady generated 52 CPU
  cell notifications per run in either mode and 52 additional Share
  notifications in CPU mode. Median viewport paint CPU was 0.32 →
  1.45 ms per update, about 0.06 percentage points of one core if
  that work recurs every two seconds. The mode is opt-in. Record
  the cost for user review before commit. See `docs/PERFORMANCE.md`.
- **#39 (P3, fixed in the working tree). Translated headings could be clipped.** The model
  translates the heading in the `QAbstractTableModel` context. The
  width calculation in `AboutWindow::updateMetrics()` translates
  the same string in the `QWidget` context. An injected translator
  gave the model a 422 px heading while the section stayed at 164 px.
  Measure both headings using the same source as `headerData()`.
- **#40 (P3, fixed in the working tree). Locale changes omitted the Share column's text roles.**
  The Share value tooltip and accessible text can change when the
  locale changes. The fixture changed `14.0% of CPU` to
  `14,0% of CPU`, but the model notification ended at Memory and
  listed only `Qt::DisplayRole`. Include Share's tooltip and
  accessible roles in the locale notification.

The localization checks used an injected translation and a synthetic
locale event. The paint measurements use a controlled offscreen
workload. Regular desktop review and active CPU-mode Wayland resize
measurements remain pending.

## 2026-12-02, Claude Code (Claude Opus 5.5) — review of Gemini's Share toggle and Codex's audit

Reviewed the working tree over `1b03680`: a View action switches the
meter column between "Share of RAM" and "Share of CPU". Review only, no
code changed.

The design is sound and small: the model holds the metric; switching emits
one header change and one Share-column `dataChanged`; in CPU mode a bar is
re-notified only when its row's displayed CPU tenth changes; the column is
sized for both headings so toggling doesn't move the layout; zero CPU and
"no sample yet" stay distinct. Tests cover the toggle.

- **#38 (P2) confirmed: needs the user's OK.** In CPU mode the bars change
  with CPU every sample, so they repaint; RAM mode repaints them only when
  memory changes. Codex's paired offscreen fixture: viewport paint
  0.32 → 1.45 ms per changing sample, about 0.06 percentage points of one
  core at the 2 s interval. Opt-in (RAM is the default), and inherent to
  showing a live CPU bar, but a measurable cost under `AGENTS.md`. Gemini's
  idle and resize numbers only covered the default RAM mode.
- **#39 (P3) confirmed, partly older.** No class here has `Q_OBJECT`, so
  `ApplicationMemoryModel::tr()` translates in the `QAbstractTableModel`
  context and `AboutWindow::tr()` in `QWidget`'s; the column is sized from
  one and drawn from the other. "Share of RAM" and "Unavailable" already
  had this mismatch in `1b03680`; "Share of CPU" adds one more. Only matters
  once translations exist.
- **#40 (P3) confirmed, partly older.** The `LocaleChange` handler refreshes
  only `Qt::DisplayRole` for the CPU and Memory columns. The Share column's
  tooltip and accessible text use locale number formatting in both modes
  ("14.0% of CPU" vs "14,0% of CPU"; RAM mode's "% of RAM" already did in
  `1b03680`).
- Two notes, not findings: the choice resets to RAM on every launch (fine
  if intended; the user may want it remembered); the header tooltips say
  "Visual share of …", which reads oddly ("Share of total …" would do).

Checks: Release no warnings, ctest 3/3; leak-checked ASan/UBSan 3/3 (51/51,
16/16). Gemini's paired RAM-mode idle (1.91–1.93%, unchanged) and resize
(within noise) results and Codex's CPU-mode paint measurement checked.

Limits: no independent measurement of CPU mode (Codex's fixture is the
only one) and no CPU-mode Wayland resize run; not seen by the user.
- **#38 accepted by the user, 2026-12-02.** CPU mode's extra painting
  (about 1.1 ms per sample, 0.06% of one core, opt-in) is accepted.

## 2026-12-02, Codex (GPT-6) — Share audit follow-up fixes

Reviewed Claude's follow-up. #38's opt-in repaint cost remains covered by
the user decision. The view starts in RAM mode as specified in the plan.

- #39 now uses the model's translations for both Share headings and the
  Memory and CPU placeholders. The injected 422 px heading received a
  446 px section after the fix, up from 164 px. The test also verifies
  stable Share width and minimum window width across toggles.
- #40 now sends tooltip and accessible text notifications for Share in
  both modes and for the CPU column after the locale changes. Tests
  verify the resulting comma-formatted text in both Share modes.
- #36 is documented in the CPU cell and CPU Share tooltip for System.
  The tooltip explains that small amounts can show as zero because the
  system and app counters are sampled separately.
- Release and leak-checked ASan/UBSan CTest passed 3/3 each, including
  51 SystemDataTest and 17 AboutWindowTest results. The Release desktop
  file validated. A sanitizer app launch quit cleanly in isolated
  Wayland. The offscreen resize check was within repeat variation.
  See `docs/PERFORMANCE.md`. Regular desktop review is pending.

## 2026-12-02, Claude Code (Claude Opus 5.5) — review of Codex's #36, #39, #40

- **#39 verified.** `ApplicationMemoryModel::shareHeading()` (a static member,
  so the same `QAbstractTableModel` translation context as the instance
  `tr()`) now both draws and sizes the Share heading; the CPU placeholder
  and "Unavailable" are measured through the model's own strings too.
- **#40 verified.** On `LocaleChange` the model also signals `ToolTipRole`
  and `AccessibleTextRole` for the CPU and Share columns.
- **#36 resolved by documentation**, one of the two options in my finding:
  the System CPU tooltip says small amounts can show as 0% because the
  counters are sampled separately.
- Off the hot path (font, style and locale changes only); Codex's
  horizontal drag check 457.2 → 457.6 µs agrees.
- Checks: Release no warnings, ctest 3/3; leak-checked ASan/UBSan 3/3
  (51/51, 17/17, including a new translator and locale test). No new
  findings.

## 2026-12-02, Antigravity (Gemini 4 Neon) — audit of table sorting (`3fda26b`)

Audited Claude's commit `3fda26b` (`ui: sort the table by clicking its headings`)
in `aboutwindow.{h,cpp}` and `tests/aboutwindow-test.cpp`.

- Implementation review: `lessThan()` defines a strict weak ordering (including
  `nullopt` last in both directions, displayed-tenth CPU sorting so sub-display
  noise does not move rows, and A–Z `QCollator` + `app.id` tie-breaking);
  `resortRows()` follows Qt's `layoutAboutToBeChanged` /
  `changePersistentIndexList` / `layoutChanged` protocol cleanly; `update()`
  sorts before incremental `beginMoveRows` (always moving from `oldRow > row`
  to `row`); `headerClicked()` restores the sort indicator after `Share` clicks
  and sets default sort order on column switch. No P1 or P2 defects found.
- **#41 (P3, open).** `tableSorting` in `tests/aboutwindow-test.cpp` leaves
  three sorting paths untested: (1) `"—"` / `"Unavailable"` rows staying last
  when mixed with rows that have values, in both descending and ascending order
  (all rows in `tableSorting` either have values or are all `"—"`), (2) real
  mouse clicks on `header->viewport()` to exercise `QHeaderView`'s own indicator
  flip before `sectionClicked` (the test emits `sectionClicked` directly), and
  (3) equal-value tie-breaking and `LocaleChange` re-sorting. (Minor note:
  `updateMetrics()` adds `+ 24` px padding without `PM_HeaderMarkSize`; English
  has 20+ px spare because `"100.0%"` and `"Unavailable"` are wider than the
  headings, though a longer translated `CPU`/`Memory` heading could elide when
  sorted.)
- Performance verified independently vs `d6100d4` (`docs/PERFORMANCE.md`):
  paired 60 s swapped idle CPU unchanged (1.18–1.24% vs 1.18–1.20%, `PSS_Anon`
  11,192–11,280 KiB); offscreen resize +1.1%–+1.4% (+4.8–5.4 µs/step from the
  sort arrow, matching Claude's accepted cost); nested-KWin Wayland resize
  within noise (−0.5% to 0.0%), paint counts identical.
- Checks: Release (`-Wall -Wextra`) and leak-checked ASan/UBSan `ctest` 3/3
  each (51/51 `SystemDataTest`, 18/18 `AboutWindowTest`, `preview-plasma`),
  clean 6 s offscreen ASan launch, `desktop-file-validate` clean; visually
  verified in stock Plasma light, stock Plasma dark, and current-theme previews.
- Limits: did not run a live CPU-sort idle measurement (relying on Claude's
  scratch CPU-sort run in `docs/PERFORMANCE.md`) or interactive header clicks
  inside the regular desktop session (user desktop review pending).

## 2026-12-02, Codex (GPT-6) — review of Claude's sorting and Gemini's audit

Reviewed `3fda26b` and the preceding processor-label change `d6100d4`.
The hidden count labels remain hidden with their details in the
Processor tooltip. The existing fixture exercises this behavior. Release
and leak-checked ASan/UBSan passed 3/3 each. The desktop file validated.

- **#41 remains a test-coverage gap.** In a scratch Qt fixture, real mouse
  clicks sorted and toggled Share, unavailable CPU and memory cells
  stayed last in both directions, equal CPU values sorted by name, and
  selection tracked its app when a locale event changed the ordering
  from German to Swedish. These cases passed on `3fda26b`.
- **#42 (P2, open). Active CPU sorting adds repaint cost.** Existing
  measurements covered idle CPU sorting and resize. In an offscreen
  fixture with 12 visible application rows changing ranks, sorting by
  CPU added 41 model row moves over four changes per run. Median
  viewport paint CPU rose from 0.254 to 1.098 ms per changing sample,
  about 0.04 percentage points of a core if repeated every two seconds.
  Header-arrow resize cost was already accepted. Record this separate
  active-mode cost for user review. See `docs/PERFORMANCE.md`.
- **#43 (P3, open). Fixed width omits space for the sort indicator in
  translated headings.** Promoted Gemini's note after reproducing it
  with an injected translation. The translated CPU column was fixed at
  255 px, while Qt's sorted section size hint requested 273–274 px
  across Fusion, Breeze and Platinum. The width calculation in
  `aboutwindow.cpp` should account for the active style's sorted header
  size hint. No clipping was reproduced in the default English UI.

The extra checks used an offscreen Qt fixture. The resize and idle
comparisons come from Claude's and Gemini's documented replays. Regular
desktop review remains pending.

## 2026-12-02, Claude Code (Claude Opus 5.5) — sorting audit fixes (#41, #43); #42 for the user

All three findings are against my `3fda26b` and verified.

- **#41 fixed.** New test `tableSortingEdges`: real mouse clicks on the
  header (Qt flips its own indicator first); a row with neither PSS nor
  CPU ("Unavailable", "—") stays last in both directions for Memory and
  CPU; two apps tied at 3.0% CPU stay in name order both ways; a
  `LocaleChange` from German to Swedish re-sorts ("Äpple" moves after
  "Zebra") and the selection follows; a real click on Share keeps the CPU
  sort and arrow.
- **#43 fixed.** CPU and Memory widths now never go below
  `QHeaderView::sectionSizeHint()`, which includes the style's sort-arrow
  space; `headerClicked()` re-runs the metrics pass so styles that size only
  the sorted section are covered. The test checks both columns against the
  hint once sorted, with long translated headings; it fails without the
  fix (Memory narrower than its hint). English widths unchanged: minimum
  window width still 548 px.
- **#42 confirmed, for the user.** My measurements covered idle and resize,
  not CPU sort while values change. Codex: rows moving each sample add
  about 0.84 ms of painting per changing sample (0.254 → 1.098 ms), about
  0.04% of one core; only while sorted by CPU. Needs the user's OK.
- Checks: Release no warnings; ctest 3/3 Release and leak-checked
  ASan/UBSan (51/51, 19/19). Offscreen resize vs `3fda26b`, two rounds:
  vertical 451.9 → 448.6 µs, horizontal 485.0 → 484.7 µs, diagonal 505.4 →
  504.7 µs (no change).
- **#42 accepted by the user, 2026-12-02.** CPU sort's repainting of moved
  rows while values change (about 0.84 ms per changing sample, 0.04% of one
  core, only while sorted by CPU) is accepted.

## 2026-12-03, Antigravity (Gemini 4 Neon) — CPU page plan audit (`6dca8a3`, `docs/PLAN-CPU-TAB.md`)

Audited `docs/PLAN-CPU-TAB.md` (decisions 12–17 at `6dca8a3`) against
`aboutwindow.{h,cpp}`, `systemdata.{h,cpp}`, `tests/aboutwindow-test.cpp`,
`tools/resize-bench.cpp`, `AGENTS.md`, and live kernel/Qt probes on the host
(Core Ultra 7 270K Plus, kernel `7.3.6-3-cachyos`, Qt 6.12.1; measurements in
`docs/PERFORMANCE.md`). No code changed.

- **#44 (P2, open). Incomplete page-switch, in-flight worker, and graph-gap
  state machine (Sections 1.2, 1.3.1, 3).** Section 3 defines switching
  CPU → Applications in detail, but omits the reverse transition and pause
  edge cases:
  1. **In-flight workers on page switch:** `AboutWindow::refresh()` ignores
     calls while `m_refreshActive` is true (`aboutwindow.cpp:1545`). Switching
     pages (either direction) during an active ~67–75 ms PSS sample will drop
     the immediate refresh and leave the new page blank or stale for up to 2 s
     unless the in-flight worker is cancelled (`m_stop.request_stop()`, which
     `updateDisplay()` already re-triggers) and the 2 s timer is restarted.
  2. **Short-interval `/proc/stat` deltas and graph time-axis honesty:** An
     immediate sample taken 50–200 ms after the previous tick yields coarse
     quantized `/proc/stat` deltas (5–20 ticks at `USER_HZ=100`) and would push
     a sub-second bucket into the 60-sample "2 minutes" ring buffer. Likewise,
     window hide/minimize/unexpose and system suspend pause sampling; appending
     on resume without clearing or inserting gap markers makes the X-axis and
     `"34 s ago"` tooltips misreport old samples as recent.
  3. **Ring-buffer lifetime contradiction:** Sections 1.2/1.3.1/3 say the CPU
     page and its two 60-sample ring buffers are allocated on first show, yet
     also say history keeps filling while hidden because `/proc/stat` is read
     anyway. Pick one model cleanly: either keep the fixed `2 × 60` float
     buffers (480 bytes, zero heap allocation) from startup so first open
     already has history, or pause history while hidden and mark/clear gaps on
     return. Keep the Applications table's `resetCpuBaseline` separate from the
     CPU graph's `/proc/stat` baseline so returning to Applications does not
     drop a graph point.
  4. **Total ↔ Per core switch and hidden-page cleanup:** Per-core temperatures
     are skipped while Total is shown, so switching to Per core needs a defined
     first-view rule (`"—"` until next tick, or a sensor-only refresh that does
     not advance the 2 s usage/RAPL interval or ring buffer). Also handle
     switching to CPU before the first `m_machine` poll lands (`"Reading…"`),
     guard `updateDisplay()` with `std::optional<MemorySnapshot>` so CPU-only
     samples never overwrite Applications labels/rows, and tear down `m_tasks`
     (`LibTaskManager`) while on the CPU page (not only disable Edit actions)
     so KWin window updates are not processed unseen.
- **#45 (P2, open). Auto-fold and manual-unfold width rules conflict with Qt's
  `QLayout` minimum width (`aboutwindow.cpp`, Sections 1.1 & 1.6).** The plan
  sets window `minimumWidth = W_page + W_folded` (~582 px), opening width and
  auto-fold threshold `T = W_page + W_expanded` (~658 px), and states that
  manually unfolding while narrow keeps the rail unfolded while "the page gets
  narrower, down to the window's minimum width". Today `updateLayout()` re-runs
  `updateMetrics()` whenever `layout()->minimumSize().width() > minimumWidth()`
  (`aboutwindow.cpp:1278`), and `updateMetrics()` floors `neededWidth` at
  `layout()->minimumSize().width()` (`aboutwindow.cpp:1370`). In a `QHBoxLayout`
  with an expanded rail, `layout()->minimumSize().width()` includes the
  expanded rail (`396 + 110 = 506 px` at 9 pt English offscreen, larger with
  bigger fonts or longer translations like `#43`). Whenever
  `expandedRail + pageLayoutMin` exceeds `W_page + W_folded` (or `T`), Qt
  raises the Wayland `xdg_toplevel` minimum width, blocking drags across `T`
  (preventing auto-fold) and causing manual unfold to forcibly widen the window
  instead of narrowing the page. Compute window `minimumWidth` with the folded
  rail width only and decouple the page container's horizontal minimum size
  hint so the expanded rail never pushes `layout()->minimumSize()` above
  `W_page + W_folded`. Also update `targetHeightForFourRows()`
  (`aboutwindow.cpp:1307`, currently casting `layout()` to `QVBoxLayout *`),
  keep `m_sizeGrip` outside `QStackedWidget` so both pages keep it, and split
  `ptm-resize-bench` cases so expanded, folded, and threshold-crossing drags
  are measured separately (today it starts at `minimumWidth()` and sweeps
  +200 px, crossing `T` twice per cycle).
- **#46 (P2, open). RAPL package power omits multi-package discovery, MMIO
  deduplication, baseline reset on pause/suspend, and wraparound guards
  (Section 2).** Section 2 hardcodes `/sys/class/powercap/intel-rapl:0/energy_uj`.
  On this host both `intel-rapl:0` and `intel-rapl-mmio:0` report
  `name=package-0` with readable `energy_uj` (`max_energy_range_uj =
  262143328850`, wrapping in ~17.5 min at 250 W). Specify before Step 3
  (matching `htop-gpu`'s RAPL lessons): (1) discover top-level `intel-rapl:<N>`
  zones whose `name` starts with `package-`, excluding subzones
  (`intel-rapl:N:M`) and `intel-rapl-mmio:*` duplicates, and invalidate the
  combined watt reading if any discovered package fails a read; (2) establish a
  baseline on first CPU-page sample (`"—"`, distinct from `"Unavailable"`, with
  `EACCES`/`EPERM` vs `ENOENT` in the tooltip) and clear the baseline whenever
  leaving the CPU page or pausing sampling; (3) detect S3/S4 suspend (comparing
  `CLOCK_BOOTTIME` vs `CLOCK_MONOTONIC` or rejecting large `dt`, e.g. > 60 s)
  because hardware RAPL counters reset to 0 across suspend while
  `CLOCK_MONOTONIC` pauses, and require valid `max_energy_range_uj > prev`
  before applying wraparound math (otherwise discard and re-baseline).
- **#47 (P2, open). Data-layer accuracy and hotplug gaps: `Max clock`,
  multi-socket `coretemp`, kept-open fds on hotplug, and `/proc/stat` sizing
  (Sections 1.3, 1.3.1, 2).**
  1. **`Max clock` contradiction:** Lines 171 and 367 cite `"5.4 GHz P · 4.7 E"`
     on this host, whereas live `cpuinfo_max_freq` is `5500000` kHz (`5.5 GHz`)
     on favored P-cores (CPUs 1 and 4), `5400000` kHz (`5.4 GHz`) on the other
     six P-cores, and `4700000` kHz (`4.7 GHz`) on E-cores (`base_frequency`
     `3.7` / `3.2 GHz`). Define explicitly whether Max clock is
     `max(cpuinfo_max_freq)` per group (`5.5 GHz P · 4.7 GHz E`, with favored
     vs non-favored and base clock in the tooltip), plus non-hybrid and
     no-cpufreq formatting.
  2. **Multi-socket `coretemp`:** `topology/core_id` is only unique per
     physical package, not globally; multi-socket Intel hosts have one
     `coretemp` hwmon per socket (`Package id 0`, `Package id 1`) with
     overlapping `Core <core_id>` labels. Key core sensors by
     `(physical_package_id, core_id)` against the hwmon's `Package id <p>`,
     specify multi-package aggregation for the single `Temperature` value (e.g.
     max package temp with per-package tooltip), and handle `coretemp` without
     `Package id`.
  3. **Topology data and kept-open fds on hotplug/fixtures:** `MachineInfo`
     currently stores only counts, not P/E CPU masks, SMT sibling groups,
     `package_id`/`core_id`, or `cpuinfo_max_freq`. When a CPU goes offline,
     kept-open `cpufreq` and `coretemp` kernfs fds fail permanently even after
     the CPU returns online; close failed fds and reopen only when a CPU
     reappears in `/proc/stat` (never re-probe missing drivers every 2 s). Keep
     `SystemPaths::path()` per-read opening for non-`/` fixture roots so
     atomic fixture replacements work in tests.
  4. **`/proc/stat` buffer size, G3 math, and Speed zero-clock guard:**
     `MemoryCollector::readSystemCpu()` currently uses a 512-byte `pread`,
     whereas `/proc/stat` is 5,746 bytes here and 20–30+ KiB on 128–256 CPU
     hosts; grow/loop into `m_readBuffer` (one 16 KiB `pread` reads the whole
     file here in 10.7 µs warm / 67.5 µs 50 ms-spaced) so high-CPU hosts never
     truncate. Compute P, E, and Total from the same valid per-CPU deltas so
     `P + E == Total` even across `iowait` rollbacks or offline CPUs, define
     the "P-cores full" dashed line as `online P-core logical CPUs / total
     online logical CPUs` (not core counts, which is wrong on SMT hybrids like
     Alder/Raptor Lake where 8 P-cores = 16/32 = 50% of threads), and guard
     Speed when zero CPUs report a clock (`"Unavailable"`, no divide-by-zero).
- **#48 (P2, open). Per-core view (C1) column-width math fails at opening width
  on this 24-core host; SMT ordering and high-core-count behavior unspecified
  (Sections 1.4 & 1.6).** Measured in offscreen 9.0 pt Noto Sans (Plasma Breeze
  defaults to 10 pt, wider still): `'3.9' = 17 px` (`14 px` at 7.5 pt),
  `'41%' = 24 px` (`20 px`), `'100%' = 31 px` (`25 px`), `'GHz' = 23 px`
  (`19 px`). At the expanded opening width (`548 px` page area → ~`516 px`
  inner, minus ~`25 px` unit labels, ~`12 px` divider, ~`46 px` gaps = ~`433 px`
  across 24 columns), average column width is ~`18 px` (and `15–17 px` for
  E-cores if P-cores get wider columns per line 280). Even folded at opening
  width (~`21 px` avg, `18–20 px` E-cores), `"41%"` and `"100%"` (4 chars, not
  3 as line 278 states) do not fit, and at 10 pt `"3.9"` will hide on E-cores
  at expanded opening width. Line 353 also still refers to stale "Per core's 24
  rows" from option A. Before Step 2: consider moving `"%"` to a left row label
  alongside `"GHz"` and `"°C"` (saving ~8–10 px per column), specify the font
  size and all-or-nothing row hiding across groups so row labels stay aligned,
  specify core-grouped column ordering for non-adjacent SMT siblings (e.g.
  CPUs `0, 16` on AMD Zen/Xeon, placing temperature on the first *online*
  sibling), and define a minimum column width with horizontal scroll or wrap
  for 32/64/128-thread CPUs.
- **#49 (P3, open). UI/Qt/Wayland polish, theming, and doc nits (Sections 1.1,
  1.3, 1.3.1, 1.4, 1.5, 4, 5).**
  1. `Ctrl+1` / `Ctrl+2` actions must also be added via `this->addAction(...)`
     so they keep working when `Ctrl+M` hides the menu bar
     (`aboutwindow.cpp:910`).
  2. Reload rail theme icons on `ThemeChange`, `StyleChange`, and
     `KIconLoader::global()->iconChanged` (verified on host: `application-menu`,
     `view-list-details`, and `cpu` exist in Breeze, Breeze Dark, and
     `KDE-Modern-Classic`; `sidebar-collapse` exists in Breeze/Breeze Dark and
     is inherited by `KDE-Modern-Classic`).
  3. `QToolTip::isVisible()` is process-global; track per-widget tooltip
     ownership (cleared on `Leave`/`Hide`/`MouseButtonPress`) before refreshing
     via `QToolTip::showText()`, and also refresh/clear the Total graph's hover
     tooltip when a new sample shifts buckets under a stationary cursor.
  4. Rotating hue on an achromatic/gray `QPalette::Highlight` yields an
     identical color for P and E layers; fall back to a lightness/contrast
     shift when saturation is low. Reconcile graph outline color between line
     249 (`Text` at low opacity) and line 330 (`Highlight`).
  5. Specify hiding the `Favored` row when absent (matching
     `PLAN-SYSTEM-INFORMATION.md` #14, rather than showing `"None"` on AMD),
     unambiguous `Load average` separators for comma-decimal locales, 150%
     fractional-scale screenshots plus CPU-page paint/resize benchmarks in
     Steps 2, 4, and 5, and `tests/aboutwindow-test.cpp` updates where tests
     assume `window.width() == window.minimumWidth()` or fixed View menu
     indices. Clean up stale draft text on lines 10–12, 353 ("24 rows"), 371
     ("Optional extra" for Load average), and 448 ("Still open:").

Checks: read `docs/PLAN-CPU-TAB.md` against `aboutwindow.{h,cpp}`,
`systemdata.{h,cpp}`, `tests/aboutwindow-test.cpp`, and `tools/resize-bench.cpp`;
verified live sysfs/procfs/hwmon/powercap/cpufreq files, icon theme entries,
`pread(fd, ..., 0)` freshness, data-source timings, and offscreen Qt layout /
font metrics on this host (`docs/PERFORMANCE.md`). Limits: plan-only audit
(no implementation yet); multi-socket, AMD, SMT hybrid, and fractional-scale
render checks remain to be verified during Steps 1–5.

## 2026-12-03, Claude Code (Claude Opus 5.5) — review of Gemini's CPU page plan audit (#44–#49)

Checked each finding against the code and this machine; all six verified.
Plan revised in `docs/PLAN-CPU-TAB.md` (working tree). No code changed.

- **#44 verified, addressed.** `refresh()` does return early while
  `m_refreshActive` (`aboutwindow.cpp:1545`); `m_tasks` is torn down only
  when no app is selected (`:1022`). Plan 3.1: usage and graph points come
  only from regular ticks; a page switch cancels the in-flight sample via
  `m_stop`, restarts the timer and takes an immediate sample that only
  fills delta-free values; snapshots are page-tagged with an optional
  `MemorySnapshot`. 1.3.1: timestamped points, gaps drawn as breaks.
  3.3: ring buffers from startup, filled on every regular tick on either
  page, own `/proc/stat` baseline. 1.4: sensor-only read on Total → Per
  core. 3.2: LibTaskManager model released while on the CPU page.
- **#45 verified, addressed.** `updateLayout()` (`:1278`) and
  `updateMetrics()` (`:1370`) do floor the window minimum at the layout's
  minimum, and `targetHeightForFourRows()` casts to `QVBoxLayout`. Plan
  1.1: window minimum = `W_page + W_folded` explicitly, the rail's minimum
  is always `W_folded`, size grip outside the stack, bench split. The
  user chose an **overlay** for manual unfold below the threshold
  (instead of widening the window); the earlier "page gets narrower" rule
  was impossible.
- **#46 verified, addressed.** `intel-rapl-mmio:0` is also `package-0`
  here; `intel-rapl:0:0`/`:0:1` are `core`/`uncore` subzones. Plan 1.3.2:
  package discovery, MMIO only as fallback, all-or-nothing sum, measured
  `dt`, wrap guard, baseline "—" vs "Unavailable", reset on page leave,
  pause and suspend (`CLOCK_BOOTTIME − CLOCK_MONOTONIC`).
- **#47 verified, addressed.** `cpuinfo_max_freq` is 5,500,000 kHz on
  CPUs 1 and 4, 5,400,000 on CPU 0, 4,700,000 on CPU 8: my "5.4 GHz P" was
  wrong. Plan 1.3 (Max clock per group with tooltip; Speed "Unavailable"
  with no clocks), 1.3.1 (P + E from the same deltas; dashed line from
  logical CPUs), 2 (`(package_id, core_id)` keys, topology in
  `MachineInfo`, `/proc/stat` grown into `m_readBuffer`, fds reopened only
  when a CPU returns, per-read opening for fixture roots).
- **#48 verified, addressed.** My "about 20 px, just enough" ignored the
  "%" and the opening width staying at 548 px. Plan 1.4: "%" moved to a
  row label; the user chose the **desktop's small font** for the number
  rows (SF Pro Text 8 pt here) with the opening width derived from its
  metrics; all-or-nothing row hiding; core-grouped SMT order with the
  temperature on the first online sibling; wrapping for many CPUs.
- **#49 verified, addressed.** Shortcuts also added to the window
  (Ctrl+M hides the menu bar); icon reloads; per-widget tooltip ownership;
  grey-Highlight fallback; outline colour reconciled; Favored hidden when
  absent; " · " load-average separators; 150% screenshots; test updates;
  stale text removed (the plan was rewritten as a whole).

Limits: review against code and live sysfs only; Gemini's Qt glyph
measurements were reused, not re-measured (no PyQt here; SF Pro Text
10 pt is wider than the 9 pt Noto Sans measured, so the 50 px estimate
is checked in step 2).

## 2026-12-03, Codex (GPT-6) — CPU rail step 1, working tree

- **#50 (P2, open for user review).** Compared with `6abc0a3`, expanded
  Wayland resize steps cost 1416/1425/1618 µs vertically/horizontally/
  diagonally, up from 1199/1253/1419 µs. Folded results are 1307/1311/1492
  µs. Qt repaints the navigation list and toggle as part of the window
  paint. Reproduce on P-core 2 in isolated virtual KWin with
  `taskset -c 2 build/release/ptm-resize-bench 600 5`. Machine state,
  offscreen comparison, action timings and startup/idle costs are in
  `docs/PERFORMANCE.md`. User approval is pending before commit.
- Re-tested the #45 and #49 implementation. Threshold/floor are 645/572
  offscreen and 660/580 under Breeze Wayland. Checked exact hysteresis
  boundaries, manual folding, lazy creation, focus restoration, dismissals
  without resizing, and hidden-menu shortcuts. Existing table/scrollbar and
  four-row tests pass. Tested primary/fallback rail icons on theme and style
  changes and the KIconLoader signal. Release and sanitizer suites passed
  3/3 each. The two geometry/navigation tests also passed under KWin.
- Inspected all four states with light, dark, current and Platinum settings
  at 100% and 150%. These were nested sessions. Final live desktop review
  belongs to the user.

## 2026-12-03, Claude Code (Claude Opus 5.5) — review of Codex's CPU page step 1 (working tree)

Read the full diff (`aboutwindow.{h,cpp}`, tests, bench, docs) against
`docs/PLAN-CPU-TAB.md` 1.1, 1.2, 1.6 and `docs/HANDOFF-CPU-STEP1.md`.
Built Release and ASan/UBSan with `-Wall -Wextra`: no warnings; ctest 3/3
in both, leak checking on. Looked at the light, dark and current
screenshots in `build/step1/screens/`. No stray test instances running.

The plan is followed. The #45 trap is handled correctly: the rail's
`minimumSizeHint()` is always the folded width, the window minimum is set
explicitly to `pageWidth + foldedWidth`, and the test asserts
`layout()->minimumSize().width() <= minimumWidth()` and drags to the new
minimum. Hysteresis is tested at exactly `T − 1`, `T + 16` and `T + 17`.
Manual fold, the overlay's three dismissals without resizing, lazy CPU
page creation, focus return, size grip outside the stack and Ctrl+1/2
with the menu bar hidden are all tested. Existing tests were updated to
the new opening width, not loosened. Sampling is unchanged, as the
hand-off asked.

- **#50 (P2) confirmed from Codex's numbers, not re-measured.** +172–217
  µs per Wayland resize step expanded (+14–17%), +59–112 µs folded; idle
  unchanged within one clock tick; RSS +860 KiB; launch +0.55 ms. Needs
  the user's OK or an optimization before commit.
- **#51 (P3, open). The rail paints as a white strip.** `QListWidget`
  fills its viewport with `Base`, so in Breeze light the rail is a white
  column on the grey window, running past the bottom of the table to the
  window edge, with no gap between it and the page (`body->setSpacing(0)`;
  the selected "Applications" highlight touches the banner's Tux). Fix:
  draw the list on the `Window` role (no viewport fill) and put the
  page-area spacing (8 px) between rail and page. Visual, so the user
  sees it before and after.
- **#52 (P3, open). The overlay panel has no edge.** Over the page it cuts
  the banner and table off mid-glyph with nothing marking where the panel
  ends (`dark-1-overlay.png`). A one-pixel `Mid` line (or the style's
  frame) on its right edge would make it read as a panel.
- **#53 (P3, open, from the code, not tested). Tab can leave the overlay.**
  The overlay is a transparent sibling over the page, not modal, so Tab
  from the list moves focus to the covered page widgets, which stay
  visible to the focus chain. Keep focus inside the panel while it's open
  (close the overlay on focus leaving it, or skip covered widgets).

Limits: no live-desktop look (the user's); performance not re-measured;
Platinum screenshots not opened.

## 2026-12-03, Claude Code (Claude Opus 5.5) — #50 accepted, #51–#53 fixed (working tree)

- **#50 accepted by the user, 2026-12-03,** on the condition that Codex's
  rail is as cheap as it reasonably gets. Checked with a profile
  (`perf record -e cycles:u`, `ptm-resize-bench 600 3 expanded-horizontal`,
  offscreen, P-core 2): `QListView::paintEvent` is 5.2% of a step (about
  21 µs of about 400 µs) and `QToolButton` under 1.5%. The table (20%),
  labels (16%), menu bar, header and group box dominate as before. Most of
  the Wayland increase is the window being about 112 px wider (more pixels
  to paint and hand to the compositor), which the plan chose so the
  Applications table keeps its width. A hand-painted rail would save at
  most about 15–20 µs of about 1,400 µs on Wayland. Not worth its code.
- **#51 fixed.** The list's viewport no longer fills with `Base`; the rail
  draws on the panel's window colour. An 8 px gap (`NavigationRail::Gap`,
  the page's own spacing) is part of both rail widths, so the page and
  the Applications table keep their widths. Test: viewport fill off,
  panel fill on, gap > 0, panel right edge left of the page.
- **#52 fixed.** The floating panel draws a one-pixel edge in the text
  colour at 20% (Breeze Dark's `Mid` was nearly invisible, checked in a
  crop of the dark screenshot); the list keeps one pixel clear of it.
  Test: floating panel = docked width + 1, layout right margin 1 floating
  and 0 docked.
- **#53 fixed.** While the overlay is open, `QApplication::focusChanged`
  closes it when focus moves to a widget outside the panel, leaving focus
  there. Focus moving to the window itself is ignored: a click on the
  overlay gives the window focus first, and that click closes the overlay
  through the event filter, restoring focus to the toggle (found when the
  first version broke the click dismissal test). Test: a real Tab press
  from the list closes it with focus inside the page.
- **Checks:** Release and ASan/UBSan with `-Wall -Wextra`, no warnings,
  3/3 each. Offscreen bench, two interleaved rounds against Codex's tree
  (`build/bench-before`): expanded horizontal 401.9/400.8 → 403.5/402.6
  µs, expanded vertical 379.8/378.0 → 380.8/382.9, folded horizontal
  382.8/382.9 → 383.0/382.7; fold/unfold +3–6 µs; overlay open/close
  +2–3 µs: within noise. Screenshots light and dark (expanded, folded,
  overlay) in `build/step1/screens-polish/`, via Codex's harness rebuilt
  against this tree.
- **Limits:** Wayland not re-measured (the offscreen delta is within
  noise); Platinum and 150% not re-shot; the user's live look of the
  polish is pending.

## 2026-12-03, Antigravity (Gemini 4 Neon) — audit of Claude's rail polish (#51–#53) and collapsed start (`e9be321`)

Audited Claude's changes in `e9be321` (`aboutwindow.{h,cpp}`,
`tests/aboutwindow-test.cpp`, `tools/resize-bench.cpp`, and `docs/PERFORMANCE.md`
2026-12-03 entries): #51 (window-colored rail + 8 px `NavigationRail::Gap`),
#52 (`RailPanel` 1 px floating edge), #53 (`m_overlayFocus` / `closeOverlay(bool)`),
and PLAN decision 21 (starting collapsed at minimum width, counted as a manual
fold, opening-width logic in `updateMetrics()`). No code changed.

### Verified
- **#51 and #52 hold up across Breeze Light, Breeze Dark, and Platinum at both
  100% and 150% scale.** Captured and pixel-inspected collapsed, expanded, and
  overlay renders in Breeze Light (offscreen 100%/150%), Breeze Dark (nested
  KWin 150%), and Platinum (nested KWin 100%/150% via the local Platinum style
  plugin):
  - `list->viewport()->setAutoFillBackground(false)` draws the rail cleanly on
    `QPalette::Window` (`#efefef` Breeze Light, `#202326` Breeze Dark, `#eff0f1`
    Platinum) with no white `Base` strip.
  - `NavigationRail::Gap = 8` logical px (12 physical px at 150%) cleanly
    separates the docked rail from Tux, System Information, and the table in
    both collapsed and expanded states.
  - `RailPanel`'s 1 logical px right edge (20% `WindowText`: `#bfbfbf` Breeze
    Light, `#4c4e50` Breeze Dark, `#c6c8c9` Platinum) renders cleanly at 100%
    and 150% (1 physical px in Breeze, 2 physical px in Platinum from 1.5×
    rounding of `panelW = 105`), with the 1 px right layout margin keeping the
    selection highlight and `"Applications"` text off the edge.
- **Shortcuts and menu bar while overlay is open:** verified in a standalone
  probe that `Ctrl+1`, `Ctrl+2` (both switching pages and re-selecting the
  current page, with menu bar visible or hidden) close the overlay and restore
  focus to `≡`; `Ctrl+M` hides the menu bar while `NavigationRail::moveEvent` /
  `resizeEvent` keeps the floating panel aligned with the rail; clicking the
  menu bar hits `m_overlay` and dismisses the overlay; pressing `Alt+V` moves
  focus to `QMenuBar`, closing the overlay cleanly as the View menu opens.
- **Tests and benchmark:** no existing test in `tests/aboutwindow-test.cpp` was
  loosened (`menuActions`, `resizesHorizontally`, `iconThemeChange`,
  `shareBarToggle`, `translatedShareColumnWidths`, and `navigationRail` were
  all kept at or above prior strictness). `tools/resize-bench.cpp` correctly
  widens, unfolds docked to measure `threshold`, and exercises expanded, folded,
  crossing, and transition cases on both offscreen (`580 / 580 / 653`) and
  Wayland (`588 / 588 / 667`).
- **Performance (`docs/PERFORMANCE.md`):** independently re-measured
  `build/bench-before` (Codex's step 1) vs `e9be321` in two interleaved rounds
  on P-core 2 both offscreen and in nested KWin Wayland. Claude's offscreen
  numbers hold up (polish within noise: −0.7% to +1.0% on expanded/folded
  horizontal & diagonal and crossing, +2.9% / +9.4 µs on folded vertical;
  transitions +3–6 µs; opening-state resize −4.1% to −5.8% cheaper). Nested
  Wayland (unmeasured by Claude) also holds up: −0.1% to +0.6% vs Codex's tree
  in matching states, and −5.8% to −7.2% cheaper in the new collapsed opening
  state. Making the list viewport transparent adds `QListWidget 1.00` and
  raises `QWidget::viewport` (`RailPanel`) `1.00 → 2.00` paints/step, costing
  under 10 µs/step.

### Findings
- **#54 (P3, open). Overlay stays open when keyboard focus moves to
  `AboutWindow` (`this`) or on window deactivation.** `aboutwindow.cpp:1083-1087`
  exempts `now == this` and `now == nullptr` in `m_overlayFocus`
  (`if (now && now != this && !m_rail->panel->isAncestorOf(now))`), so that a
  mouse click on `m_overlay` (`Qt::NoFocus`, which focuses its `StrongFocus`
  parent `this` before `MouseButtonPress` runs) still restores focus to `≡`
  through `eventFilter()`. Because `AboutWindow` has `Qt::StrongFocus`
  (`aboutwindow.cpp:1015`), `this` is itself in the keyboard Tab/Shift+Tab
  chain. Reproduced in a standalone offscreen probe:
  1. On the **Applications** page, opening the overlay (`list` focused) and
     pressing `Shift+Tab` twice (`list → toggle → AboutWindow`) leaves focus on
     `AboutWindow` (`this`) with the overlay still open (`open=1`).
  2. On the **CPU** page (empty placeholder with no focusable children),
     pressing `Tab` once from `list` (or `Shift+Tab` twice) moves focus onto
     `AboutWindow` (`this`) with the overlay still open (`open=1`).
  3. On window deactivation (`QEvent::WindowDeactivate` / `focusChanged(list,
     nullptr)` when switching to another app), `now == nullptr` is ignored and
     the overlay remains open while inactive. (Activating another window in the
     same process closes it because `now` is non-null.)
  `navigationRail` only tests forward `Tab` on Applications (which skips `this`
  and lands on `QTreeView`). Separate the mouse-click-on-overlay focus handoff
  from keyboard focus leaving `panel` (e.g. giving `m_overlay` click focus or
  handling `WindowDeactivate` and keyboard focus reasons) so `Tab`/`Shift+Tab`
  cannot leave the overlay open on either page.
  *(Minor note: clicking the empty `RailPanel` space to the right of `≡` also
  propagates `MouseButtonPress` to `m_overlay` and closes it; harmless, though
  worth knowing.)*
- **#55 (P3, open). Widening the window past `T` while the overlay is open
  leaves it floating indefinitely after the collapsed start.** With decision 21,
  the window launches with `m_rail->folded == true` and `m_manualFold == true`
  (`aboutwindow.cpp:892-893`). Opening the overlay right after launch does not
  clear `m_manualFold` (`toggleRail()`, `:1069-1088`), so dragging the window
  wider or maximizing it past `m_foldThreshold + 16` skips the
  `if (m_rail->folded && !m_manualFold && ...)` branch in `fitRail()`
  (`:1053-1056`). Reproduced: widening `+400 px` (to `980 px`, `dockWidth=32`)
  while the overlay is open leaves the overlay floating over the left side of a
  wide window (`open=1`). `fitRail()` (or `Resize` while `!m_overlay->isHidden()`)
  should close or dock the overlay once the window is wide enough.
- **#56 (P3, open). Font-change edge cases: `m_openingSize` height desync before
  first sample, and `NavigationRail::updateWidths()` ignores widget-only
  `setFont()`.**
  1. In `updateMetrics()` (`aboutwindow.cpp:1647-1663`), when `atOpeningSize` is
     true and a larger font raises `floor`, `m_openingSize.setWidth(floor)`
     keeps width in sync, but `layout()->activate()` can also raise the window's
     minimum height above `m_openingSize.height()`. Reproduced with a `+10 px`
     font change before the first 5-GPU sample: window grew `580×404 → 711×494`
     while `m_openingSize` stayed `711×404`, so `size() == m_openingSize` was
     false in `updateDisplay()` and 4-row vertical growth was skipped (`vpH = 34`
     vs `4 * rowH = 128`).
  2. In `NavigationRail::updateWidths()` (`aboutwindow.cpp:816-829`),
     `option.initFrom(list)` sets `option.fontMetrics` from `list` but leaves
     `option.font` at `QApplication::font()`. Desktop-wide font changes via
     `QApplication::setFont()` resize `expandedWidth` properly (`97 → 155 px`),
     but calling `window.setFont(largerFont)` (as in `resizesHorizontally`)
     leaves `panel` stuck at `97 px` even while `"Applications"` measures
     `126 px`, clipping the label. Setting `option.font = list->font()` fixes it.

### Checks run
- Clean Release build (`-Wall -Wextra -DPTM_BENCHMARKS=ON`): 0 warnings;
  `ctest --test-dir build/release`: 3/3 passed (`about-system-data` 51/51,
  `about-window` 20/20, `preview-plasma` 0.38 s outside sandbox);
  `desktop-file-validate`: clean.
- Clean ASan/UBSan build (`-Wall -Wextra`, leak checking ON): 0 warnings;
  `ctest --test-dir build/asan`: `about-system-data` 51/51 and `about-window`
  20/20 passed with 1 expected `QImage::save` suppression (3,232 bytes) and 0
  other leaks (`preview-plasma` verified outside sandbox on Release).
- Standalone probes for overlay focus/menus/shortcuts/deactivation/widening and
  font-change opening-width/rail-width edge cases.
- Visual pixel & screenshot checks at 100% and 150% in Breeze Light, Breeze
  Dark, and Platinum.
- Interleaved offscreen and nested-KWin Wayland `ptm-resize-bench 600 5`
  comparing `build/bench-before` vs `e9be321` (`docs/PERFORMANCE.md`).
- Confirmed zero leftover `platinum-task-manager`, `ptm-resize-bench`, or
  nested `kwin_wayland` test instances.
- **Limits:** synthetic `ptm-resize-bench` drags and nested KWin / offscreen
  probes rather than compositor-driven drags in the user's live Plasma session;
  idle CPU/memory not re-measured (sampling code unchanged in `e9be321`).

## 2026-12-03, Claude Code (Claude Opus 5.5) — fixes for #54–#56

Working tree on `e9be321`. Each finding verified first by a test that
failed on `e9be321` and passes after the fix.

- **#54 fixed.** `m_overlay` takes `Qt::ClickFocus`, so a click on it
  focuses the overlay instead of the window; the focus handler now closes
  the overlay for any focus outside the panel except the overlay itself,
  including the window (`this`) and `nullptr` (deactivation, which puts
  focus back on ≡ for when the window returns). Test (`navigationRail`):
  Tab on the empty CPU page, Shift+Tab past ≡ on Applications, and
  activating another window each close it; the outside-click dismissal
  still returns focus to ≡.
- **#55 fixed.** `fitRail()`: an open overlay docks (rail unfolded, manual
  fold cleared) once the window is at least `T` wide, the same rule as ≡.
  Test: fold by hand, narrow, open the overlay, widen to `T` → docked at
  the docked width; `T − 1` folds it again.
- **#56 fixed.** `updateWidths()` sets `option.font = list->font()`;
  `updateMetrics()` grows `m_openingSize` to the window's size after
  `layout()->activate()` while the window is at its opening size. Tests:
  `resizesHorizontally` (window font +30 px, the overlay's list fits
  "Applications"), `systemInformationLayout` case 4b (font +10 px before
  the first 5-GPU sample, four rows visible after it).
- **Checks:** Release `-Wall -Wextra` 0 warnings, ctest 3/3;
  ASan/UBSan (leak checking on) 0 warnings, ctest 3/3; `navigationRail`
  3 runs in a row clean.
- **Performance:** offscreen resize bench, `e9be321` vs the fix
  interleaved, within noise (`docs/PERFORMANCE.md`). The resize path gains
  one `isHidden()` check in `fitRail()`.
- **Limits:** Wayland bench not re-run; not seen on the user's desktop.

## 2026-12-03, Antigravity (Gemini 4 Neon) — review of Claude's #54–#56 fixes (`6f269d7`)

Audited `6f269d7` (`aboutwindow.cpp`, `tests/aboutwindow-test.cpp`, and
`docs/PERFORMANCE.md`). **#54–#56 verified fixed; one new P1 regression (#57).**
No code changed.

### Verified
- **#54 verified (`6f269d7`):** `m_overlay->setFocusPolicy(Qt::ClickFocus)`
  keeps `m_overlay` out of the Tab chain while absorbing outside clicks so
  `this` is no longer exempted in `m_overlayFocus`. Verified via `navigationRail`
  and standalone probe: `Tab` on the empty CPU page, `Shift+Tab` past `≡` on
  Applications, and window deactivation close the overlay; outside clicks still
  restore focus to `≡`; `Alt+V` and `Ctrl+1`/`Ctrl+2`/`Ctrl+M` continue to work
  cleanly.
- **#55 verified (`6f269d7`):** `fitRail()` docks an open overlay
  (`closeOverlay()`, `m_manualFold = false`, `m_rail->setFolded(false)`) as soon
  as `width() >= m_foldThreshold`, and narrowing to `T − 1` folds it again.
- **#56 verified (`6f269d7`):** `option.font = list->font()` in
  `NavigationRail::updateWidths()` fixes widget-only `window.setFont(+10 px)`
  (`panelW` now grows `97 → 155 px` matching `QApplication::setFont()`), and
  `m_openingSize = m_openingSize.expandedTo(size())` after `layout()->activate()`
  preserves `atOpeningSize` when a pre-sample font change grows height (covered
  by `systemInformationLayout` case 4b).
- **Performance:** Claude's offscreen numbers (`−0.4%` to `+0.1%`, within noise)
  hold up; spot-check on `6f269d7` (`taskset -c 2 build/release/ptm-resize-bench
  -platform offscreen 600 3`) measured `expanded-horizontal 375.4 µs/step` and
  `folded-horizontal 358.8 µs/step` with unchanged paint counts.

### Findings
- **#57 (P1, fixed in the working tree, 2026-12-03). Destroying `AboutWindow` while the overlay is open crashes
  with UB and `SIGSEGV` (regression in `6f269d7`).**
  - **Cause:** `~AboutWindow()` (`aboutwindow.cpp:1407-1411`) does not
    disconnect `m_overlayFocus` (destroying a `QMetaObject::Connection` handle
    does not disconnect the slot). After `~AboutWindow()` returns and destroys
    its members, `~QWidget()` runs `QWindow::close() → QWidgetPrivate::hide_sys()
    → QApplicationPrivate::setActiveWindow(nullptr)`, which emits
    `QApplication::focusChanged(list, nullptr)` while `m_overlayFocus` is still
    connected (before `~QObject()` disconnects it). Prior to `6f269d7`,
    `if (now && ...)` returned early on `now == nullptr`. Now `6f269d7`'s
    `if (now != m_overlay && !m_rail->panel->isAncestorOf(now))
    closeOverlay(!now);` invokes `closeOverlay(true)` on the already-destroyed
    `AboutWindow` (`UBSan: member access within address ... object is of type
    'QWidget'` at `aboutwindow.cpp:1095-1115`), then calls
    `disconnect(m_overlayFocus)` on the destroyed connection handle, crashing
    with `SIGSEGV` in
    `QObjectPrivate::ConnectionData::cleanOrphanedConnectionsImpl`.
  - **Repro:** Open the overlay (`toggle->click()`) on a shown `AboutWindow`
    and destroy the window (e.g. session exit / `QCoreApplication::quit()` /
    scope exit while visible): reproduces 100% in both Release (`SIGSEGV`) and
    ASan/UBSan.
  - **Fix:** `disconnect(m_overlayFocus);` in `~AboutWindow()`, and add a
    regression test in `tests/aboutwindow-test.cpp` destroying a visible
    `AboutWindow` with the overlay open.

### Checks run
- Release build (`-Wall -Wextra`, 0 warnings): `ctest --test-dir build/release`
  3/3 passed (`about-system-data` 51/51, `about-window` 20/20, `preview-plasma`
  0.42 s); `desktop-file-validate`: clean.
- ASan/UBSan build (`-Wall -Wextra`, leak checking ON, 0 warnings): `ctest
  --test-dir build/asan` 3/3 passed (`about-system-data` 51/51, `about-window`
  20/20 with 1 expected `QImage::save` suppression of 3,232 bytes and 0 other
  leaks, `preview-plasma` 0.41 s).
- Standalone Release and ASan/UBSan probes (`audit_probe`, `font_probe`,
  `crash_repro`) verifying `#54`–`#56` and reproducing `#57`.
- Offscreen `ptm-resize-bench` spot-check; confirmed zero leftover test
  processes.
- **Limits:** Wayland resize bench not re-run (only one `isHidden()` check
  added to `fitRail()`); live desktop review still pending.

## 2026-12-03, Antigravity (Gemini 4 Neon) — #57 fixed (working tree on `6f269d7`)

- **#57 fixed.** `AboutWindow::~AboutWindow()` (`aboutwindow.cpp:1411`) now
  calls `disconnect(m_overlayFocus)` before returning, so `~QWidget()`'s
  focus-clearing shutdown cannot invoke the `focusChanged` lambda on a
  destroyed `AboutWindow`.
- **Regression test:** added closing and direct scope-exit destruction while
  the overlay is open to `navigationRail` (`tests/aboutwindow-test.cpp`).
  Verified the new test crashes with UBSan + `SIGSEGV` on `6f269d7` and passes
  cleanly after the fix.
- **Checks:** Release (`-Wall -Wextra`, 0 warnings) `ctest` 3/3
  (`about-system-data` 51/51, `about-window` 20/20, `preview-plasma` 0.42 s),
  `desktop-file-validate` clean; leak-checked ASan/UBSan (`-Wall -Wextra`,
  0 warnings) `ctest` 3/3 (`about-system-data` 51/51, `about-window` 20/20
  with 1 expected `QImage::save` suppression of 3,232 bytes and 0 other leaks,
  `preview-plasma` 0.41 s) plus a clean 4 s offscreen ASan/UBSan launch.
- **Performance (`docs/PERFORMANCE.md`):** interleaved offscreen
  `ptm-resize-bench 600 5` (`6f269d7` vs working tree, P-core 2) unchanged
  within noise (`expanded-horizontal 531.1 → 530.0 µs`, `folded-horizontal
  512.9 → 512.8 µs`, identical paint counts). Destructor-only change; zero
  runtime overhead.
- **Limits:** Wayland bench not re-run (destructor-only change); live desktop
  review pending. Zero leftover test processes.


## 2026-12-03, Claude Code (Claude Opus 5.5) — #57 fix verified

Working tree on `6f269d7`. **#57 verified.** Confirmed Gemini's cause: my #54
change made the `focusChanged` handler act on `now == nullptr`, which
`~QWidget()` emits after `~AboutWindow()` has run. With the destructor's
`disconnect(m_overlayFocus)` removed, the new `navigationRail` check fails
under ASan/UBSan ("member access within address ... which does not point to
an object of type 'AboutWindow'", `aboutwindow.cpp:1095`); with it, it
passes. No other connection has this risk: the only other global sources
(`KIconLoader::iconChanged`, `:311`, `:1015`) don't emit during window
destruction, and their receivers are children. Release and ASan/UBSan
(leak checking on) 0 warnings, ctest 3/3 each. Performance: destructor only;
Gemini's interleaved bench shows no change. The installed `~/.local` build
(`6f269d7`) has the crash until it is reinstalled.

## 2026-12-03, Codex (GPT-6) — CPU layout mockup on `d837aa8`

- **#58 (P2, fixed and verified in the working tree).** Under `taskset -c 2`
  the one-CPU launch estimate was corrected to 24 by the first worker snapshot.
  A stale Wayland configure occasionally restored a 588 px window after the
  new minimum had reached 631 px (two of three stock Breeze reproductions).
  The existing deferred layout pass now repairs a client narrower than its
  published minimum. Five subsequent pinned launches settled at 631/631.
  The resize benchmark also checks its opening width before measuring.
- **#59 (P2, fixed and verified in the working tree).** At the shortest
  permitted offscreen height, the large fallback small font needed a 103 px
  per-core row. A 102 px viewport alternated between widths 797 and 811
  every two layout passes. Showing the scrollbar hid the three number rows,
  which removed the scrollbar again. The page minimum now includes one
  complete row, and wrapping uses the full viewport to decide whether to
  reserve a scrollbar. Repeating the probe at the minimum gave 811 × 103,
  all rows visible and a zero scroll range. The 404 px opening height held.
  The `columns` regression exercises successive event-loop passes.

Checked the existing #44/#47/#48/#49 cases that apply to this layout.
The graph pixel test covers explicit gaps, hybrid guides and plain mode.
Other tests cover MHz precision, decimal locales, favored marker help,
tooltip ownership transfer, SMT ordering, deferred hidden updates, the
empty production page, first-snapshot width correction, and 128/256-CPU
scrolling. Release and leak-checked ASan/UBSan run the four CTest targets.
The launcher validates. Timings, renderer costs and the 78 nested screenshots
are recorded in `docs/PERFORMANCE.md`. The user's live desktop review is pending.

## 2026-12-03, Antigravity (Gemini 4 Neon) — audit of Codex's CPU page step 2 (working tree on `cfd472b`)

Audited Codex's uncommitted step 2 working tree (`cpupage.{h,cpp}`, `aboutwindow.{h,cpp}`,
`CMakeLists.txt`, `tests/cpupage-test.cpp`, `tools/cpu-presets.h`, `tools/cpu-mockup.cpp`,
`tools/preview-plasma.sh`, `tools/resize-bench.cpp`, `docs/PERFORMANCE.md`, and screenshots
in `build/step2/screens-final/`). Audit only; no code changed.

- **#60 (P2, open) — Legend swatches bake `QPalette::Inactive` Highlight on first show and mismatch the graph; P/E bar colors diverge when inactive.**
  In `cpupage.cpp:788-796`, `CpuPage::apply()` runs during `showEvent()` before KWin sends
  `WindowActivate`, so `palette().color(QPalette::Highlight)` reads the `QPalette::Inactive`
  color group (pale baby blue in Breeze Light / Platinum, dark muted teal in Breeze Dark).
  `legendColor()` then sets `QPalette::WindowText` across all color groups and clears
  `appearanceDirty`, permanently locking the washed-out inactive colors onto `■ P-cores`
  and `■ E-cores` while `CpuGraph::colors()` (`:207`) keeps the bright `Active` colors
  computed in its constructor. Visible in `build/step2/screens-final/{current,light,dark}-1-this.png`.
  Similarly, `CpuCoresView::paintEvent()` (`:549`) reads `palette().color(QPalette::Highlight)`
  dynamically (dimming P-core bars when inactive) while `eColor` (`:387, :410`) is cached,
  so P and E bars diverge on focus loss. Fix: read `palette().color(QPalette::Active, QPalette::Highlight)`
  consistently in `CpuGraph::colors()`, `CpuCoresView`, and `CpuPage::apply()`.
- **#61 (P2, open) — `m_cpuColumns` is never updated from `MachineInfo::cpuThreads` if the window is resized before the first sample arrives.**
  In `aboutwindow.cpp:1900-1905`, `m_cpuColumns` only updates `if (atOpeningSize && ...)`.
  If the window is resized before the first worker snapshot lands (user drag, tiling WM, or
  KWin rule), `m_cpuColumns` stays permanently at the `QThread::idealThreadCount()` estimate
  (e.g. 1 under `taskset` or a restricted cpuset), leaving `minimumWidth()` and
  `m_foldThreshold` permanently wrong. Fix: always update `m_cpuColumns` and call
  `scheduleLayout(true)` when `*m_machine->cpuThreads != m_cpuColumns`, and gate only
  `m_correctOpeningWidth = atOpeningSize`.
- **#62 (P3, open) — Per-core view visual and edge-case polish (`CpuCoresView`).**
  (1) `cpupage.cpp:537-541`: the P/E vertical divider is drawn at `x`, colliding directly
  with the left stem of `"E-cores"` (visible in `current-1-this-per-core.png`,
  `current-1.5-this-per-core.png`, `dark-1-this-per-core.png`, `current-1-smt-hybrid-per-core.png`),
  and `"P-cores"` is not clipped to the P-core group width.
  (2) `cpupage.cpp:488-490`: `CpuCoresView::tip()` does not clamp or reject `col >= columns`,
  so `pos.x() >= viewport()->width()` wraps `i` into the next row.
  (3) `cpupage.cpp:552, :559-560`: when the first CPU in a row is offline, `p.setPen(muted)`
  dims the `%` / `GHz` / `°C` row labels as well.
  (4) `cpupage.cpp:52`: `ColumnMetrics::cell` measures `"31•"` rather than 3-digit IDs (`"255"`)
  for 128/256-CPU machines, and `:535-537` repeats the `"CPUs"` header on every wrapped row
  (`current-1-many-256-per-core.png`).
- **#63 (P3, open) — Minor tooltip and label formatting rough edges in `CpuPage`.**
  (1) `cpupage.cpp:511-514`: when `!d.temperature`, `CpuCoresView::tip()` still appends
  `" (package %1, core %2)"` after `"unavailable (no coretemp sensor)"`.
  (2) `cpupage.cpp:733-736`: the `Max clock` tooltip prints both `"Maximum: 5,500 MHz"` and
  `"Favored maximum: 5,500 MHz"` when favored cores are present.
  (3) `cpupage.cpp:829`: a single favored CPU formats as `"CPUs 1"` instead of `"CPU 1"`.

- **Verified:**
  - Release build (`-Wall -Wextra`, `-DPTM_BENCHMARKS=ON`, 0 warnings): `ctest` 4/4 passed
    (`about-system-data` 0.65 s, `about-window` 27.28 s, `cpu-page` 0.18 s, `preview-plasma` 0.43 s);
    `desktop-file-validate` clean.
  - Leak-checked ASan/UBSan build: `ctest` 4/4 passed (`about-system-data` 0.94 s,
    `about-window` 27.84 s, `cpu-page` 0.25 s, `preview-plasma` 0.42 s).
  - Production binary (`build/release/platinum-task-manager`) contains no mockup preset strings;
    no sampling or timer changes; `PLAN.md` Claims cleared; zero leftover test processes.
  - Offscreen performance spot-check (`taskset -c 2 build/release/ptm-resize-bench -platform offscreen 600 5 cpu`)
    confirms Codex's numbers within ~1–5%: `cpu-total-folded-horizontal` 291.6 µs/step (Codex: 287.9),
    `cpu-cores-folded-horizontal` 369.5 µs/step (362.2), `this` Total/Cores `setView` through paint
    67.3/34.7 µs and 178.6/132.0 µs (65.8/34.2 and 171.8/128.6), `many-256` Cores 530.2/315.4 µs
    (493.6/307.4), 101/101 paints in every case. Codex's reported opening-width regressions
    (+4.4% offscreen / +5.2% Wayland folded horizontal Applications resize, +2.36 ms first paint,
    +1,644/+1,015 KiB offscreen RSS/PSS) remain pending user OK before commit.
  - Visual review of `build/step2/screens-final/` across Platinum (100%/150%), Breeze Light, and
    Breeze Dark (`this`, `per-core`, `many-256`, `missing`, `long-name`, `empty`, `smt-hybrid`, `amd-32`).
- **Limits:** Wayland benchmarks and idle/startup runs were not re-executed (checked Codex's logs
  and confirmed offscreen CPU bench); live desktop review is still pending.

## 2026-12-03, Claude Code (Claude Opus 5.5) — review of CPU page step 2 and Gemini's #60–#63

Working tree on `cfd472b` (Codex's step 2). Read `cpupage.{h,cpp}`, the
`aboutwindow.cpp` changes, the mockup and test files, and the Platinum,
Breeze Light and 256-CPU screenshots. No code changed.

- **#60 confirmed.** `CpuPage::apply()` (`cpupage.cpp:795-796`) and
  `CpuGraph::colors()` (`:207`) read `Highlight` from the widget's current
  color group, and `CpuCoresView::paintEvent()` (`:549`) does too while
  `eColor` is cached. Visible in `current-1-this.png`: the legend swatches
  are paler than the graph. Reading `QPalette::Active` everywhere fixes it.
- **#61 confirmed** (`aboutwindow.cpp:1900-1905`): `m_cpuColumns` follows
  `MachineInfo::cpuThreads` only at the opening size.
- **#62 confirmed** except (2): `tip()` can't produce `col == columns` for
  a point inside the viewport (`pos.x() - origin + 1 <= extent`), so the
  missing clamp is harmless. (1) the divider touching "E-cores" is visible
  in `current-1-this-per-core.png`.
- **#63 confirmed**, all three.
- **#64 (P3, open). Wrapped per-core rows leave bars about 10 px tall.**
  `CpuCoresView::geometry()` (`:478-479`) gives each row only
  `labels + 12` px when the rows don't fit, so the bar gets about 10 px
  (`light-1-many-256-per-core.png`: 41% fills 4 px). On 128+ CPU machines
  the bars stop being readable. Suggested: a minimum bar height of about
  two text lines in the row height, accepting more scrolling; check that
  the one-row case (24 CPUs) doesn't raise the window's minimum height.
- **Costs for the user to accept** (Codex's numbers, not re-measured):
  opening width 581 → 649 px on Platinum (+68 px, the plan estimated
  about 50), 588 → 631 px on stock Breeze; folded horizontal Applications
  drag +4.4% offscreen / +5.2% Wayland (wider table); first paint
  +2.36 ms (first small-font lookup 1.92 ms); first CPU page show 0.8 →
  7.9 ms offscreen, 0.9 → 6.3 ms Wayland (once per window). The
  Applications RSS/PSS growth (+1,644/+1,015 KiB) has no measured cause
  and came from five concurrent instances; it should be re-measured in a
  single-instance run before it's accepted or explained.
- **Otherwise as the hand-off asked:** no fake data in the app binary
  (`strings` finds no preset names), no new timers or reads, the page is
  built on first show, its width is computed without building it,
  per-paint work reuses cached strings and the polygon buffer, tooltip
  ownership is tracked, hidden pages defer updates.
- **Checks:** Release `-Wall -Wextra` 0 warnings, ctest 4/4
  (`cpu-page` 0.17 s); no leftover test processes. ASan not re-run
  (Gemini ran it 4/4 on this tree). Not seen on the user's desktop.

## 2026-12-03, Antigravity (Gemini 4 Neon) — #60–#64 fixed in step 2 working tree

Working tree on `cfd472b` (uncommitted). Fixed all five open findings in
`cpupage.cpp` and `aboutwindow.cpp`, with failing-before / passing-after
regression tests in `tests/cpupage-test.cpp`:

- **#60 (P2, fixed in working tree):** `CpuGraph::colors()`, `CpuCoresView`
  (cached `pColor` and `eColor`), and `CpuPage::apply()` (`legendPMark`,
  `legendEMark`) now consistently read `palette().color(QPalette::Active, QPalette::Highlight)`.
  Verified by `activePaletteColors` (failed `#ffcccccc != #ff0088ff` before fix)
  and visually in `build/step2/screens-fixes/{current,light,dark}-this.png`.
- **#61 (P2, fixed in working tree):** `AboutWindow::updateDisplay()` now always
  updates `m_cpuColumns` and schedules the metrics pass when
  `*m_machine->cpuThreads != m_cpuColumns`, gating only `m_correctOpeningWidth`
  on `atOpeningSize`. Verified by `resizedBeforeFirstSampleUpdatesMinimum`
  (failed `580 < 811` before fix).
- **#62 (P3, fixed in working tree):** In `CpuCoresView`, the P/E divider draws
  at `x` with `"E-cores"` offset to `x + 4` and titles clipped to their group's
  right edge; `tip()` guards `col < 0 || col >= columns`; unit labels (`%`, `GHz`,
  `°C`) explicitly use `text` pen so offline CPU 0 cannot dim them; and
  `ColumnMetrics` sizes cells against the widest real CPU ID with the favored
  dot (e.g. `"255•"` for 256 CPUs), shared between `CpuPage::requiredWidth()`
  and `CpuCoresView::sync()`. Verified by `perCorePolishAndWrappedBars` and
  `build/step2/screens-fixes/{current,light,dark}-this-per-core.png`.
- **#63 (P3, fixed in working tree):** Unavailable core temperature tooltips no
  longer append `(package, core)`; `Max clock` tooltip follows `docs/PLAN-CPU-TAB.md`
  1.3 with no duplicate maximum line; single favored CPU formats as `"CPU 1"`.
  Verified by `tooltipAndLabelFormatting` (failed duplicate `5,500 MHz` count 2
  before fix).
- **#64 (P3, fixed in working tree):** Wrapped per-core rows (`rows > 1`) use a
  minimum bar height of `2 * metrics.normalHeight` (`minRowHeight = labels +
  2 * normalHeight + 2`), while single-row layouts (`rows == 1`, 24/32 CPUs)
  keep `labels + 12` so window minimum and opening height are unchanged.
  Verified by `perCorePolishAndWrappedBars`, `firstSampleCorrectsOpeningWidth`,
  and `build/step2/screens-fixes/current-many-256-per-core-wide.png`.

- **Checks:** Release (`-Wall -Wextra`, 0 warnings) `ctest` 4/4 (`about-system-data`
  0.64 s, `about-window` 27.18 s, `cpu-page` 0.24 s, `preview-plasma` 0.42 s),
  `desktop-file-validate` clean; leak-checked ASan/UBSan (`-Wall -Wextra`, 0
  warnings) `ctest` 4/4 (`about-system-data` 0.93 s, `about-window` 27.61 s,
  `cpu-page` 0.31 s, `preview-plasma` 0.40 s); 13 nested KWin captures in
  `build/step2/screens-fixes/`; zero leftover test processes.
- **Performance (`docs/PERFORMANCE.md`):**
  - Paired offscreen `ptm-resize-bench 600 5 cpu` (P-core 2) before vs after
    fixes: all drag cases within −0.1% to −1.3% (`cpu-cores-folded-horizontal`
    369.8 → 368.1 µs/step), `this cores` `setView`/paint 179.0/132.1 →
    179.5/132.6 µs, `many-128 cores` 270.0/144.4 → 226.7/101.6 µs (fewer rows
    visible per viewport with taller wrapped bars), `many-256 cores` 533.2/314.0
    → 527.6/310.2 µs.
  - Sequential single-instance 180 s offscreen RSS/PSS (`d837aa8` vs working
    tree, P-core 2, isolated D-Bus): RSS 76,872 → 78,264 KiB (+1,392 KiB), PSS
    24,371 → 25,546 KiB (+1,175 KiB: `Pss_Anon`/`Private_Dirty` +976 KiB,
    `Pss_File` +199 KiB), idle CPU 1.861% → 1.794%.
- **Limits:** Wayland resize benchmark not re-run (visual/logic fixes only;
  offscreen drag and paint verified); live desktop review pending.

## 2026-12-03, Claude Code (Claude Opus 5.5) — #60–#64 fixes verified

Working tree on `cfd472b` (Codex's step 2 plus Gemini's fixes).
**#60–#64 verified.**

- #60: every CPU color reads `QPalette::Active` `Highlight`
  (`cpupage.cpp:208, :391, :415, :831`); the legend matches the graph in
  `build/step2/screens-fixes/current-this.png`.
- #61: `updateDisplay()` takes `cpuThreads` whenever it differs; only the
  opening-width correction is gated on the opening size.
- #62: divider clear of "E-cores" (`current-this-per-core.png`); unit
  labels keep their pen; `requiredWidth()` and the view both size cells
  for the highest CPU id, so the minimum and the view agree. Side
  effect: a 256-CPU machine's minimum is about 1,150 px (3-digit ids in
  the normal font); in the 1000 px nested capture the window is
  screen-clamped below that minimum and the number rows hide as designed,
  the 1400 px capture shows them.
- #63: tooltip text as the plan says.
- #64: wrapped rows get a two-line minimum bar; the one-row case is
  unchanged (24 CPUs).
- Gemini's single-instance memory re-run (+1,392 KiB RSS, +1,175 KiB PSS
  offscreen) attributes most of it to a 295 px wider offscreen window
  (fallback fonts) and font caches; on the user's desktop the width grows
  68 px, so the real cost should be smaller. Plausible; not re-measured.
- **Checks:** Release and ASan/UBSan (leak checking on) 0 warnings,
  ctest 4/4 each; no leftover test processes.
- **Limits:** Gemini's `current` captures show Breeze and stock fonts, not
  Platinum with SF Pro Text, so the user's own look (and Wayland resize
  after the fixes) is still unchecked.

## 2026-12-03, Codex (GPT-6) — CPU page step 3, working tree

- Checked #44, #46, and #47 against the data-layer implementation. Usage
  has its own regular-tick baseline. The tests exercise per-CPU rollback
  and hotplug, 128- and 256-CPU input above 16 KiB, 50% P-thread capacity
  on an SMT hybrid, RAPL state and failure handling, and package-qualified
  core temperatures. Release and leak-checked ASan/UBSan pass 5/5
  suites. The unprivileged mode-000 RAPL test ran without a skip.
- **#65 (P2, fixed in the step 4 working tree). The Max clock view field doubles as the favored
  P-core maximum.** When CPPC ranks a CPU as favored and another P-core
  reports a higher `cpuinfo_max_freq`, `CpuPageView::maxMHz` cannot
  supply both the row maximum and its favored tooltip line. A plain CPU
  with favored cores also gets a P-core label in that tooltip.
  `MachineInfo` now supplies plain, favored P, other P, and E limits.
  Step 4 maps them independently to the group tooltip and takes the
  larger P-group maximum for the row. Fixture cases cover a favored
  maximum above, equal to and below the other P-core maximum, plus a
  non-hybrid CPU with favored cores.
- **#66 (P3, Total and Per core fixed in the working tree). Some optional data cannot be expressed in the
  mockup view.** `CpuClock` requires a clock to show the busiest CPU.
  `CpuColumn` requires integer IDs and a boolean online state, and its
  temperature tooltip has a fixed reason for missing readings. The
  data layer retains the busiest CPU ID when its clock is unavailable
  and preserves unknown topology or online state. Step 4 shows the
  busiest CPU with an unavailable clock if necessary, reports unknown
  online state in Threads, and gives the Total temperature fallback or
  unavailability reason. Step 5 still needs optional package, core,
  sibling and online state in `CpuColumn`, per-core temperature reasons,
  and a shared temperature tooltip for both SMT siblings with the
  number shown on the first online sibling.
- The real-source benchmark and `readMachineInfo()` comparison are in
  `docs/PERFORMANCE.md`. The scope was data and offscreen verification.
  The page adapter and graph history are later steps.

## 2026-12-03, Claude Code (Claude Opus 5.5) — review of CPU page step 3

Working tree on `07b348a` (Codex's data layer). Read `cpudata.{h,cpp}`,
the `systemdata.{h,cpp}` topology changes and the bench. No code changed.
No Gemini audit entry was found in the project for step 3.

- **Matches the hand-off and plan 1.3–3:** own `/proc/stat` baseline;
  invalid per-CPU deltas (rollback, missing, zero) are left out of every
  sum, so `P + E == Total`; Speed is weighted, falls back to the plain
  mean flagged, has no division by zero, ties go to the lower CPU; coretemp
  found by name and keyed by `(package, core)`, including the single
  device without `Package id`; RAPL discovery skips subzones and uses MMIO
  only when no `intel-rapl` package exists, never adds a partial sum,
  handles wrap only with a valid larger range, baselines on first sample,
  gap > 3 intervals and suspend; hotplug closes fds and needs two samples
  before a returning CPU counts. `parseProcStat()` re-parses from scratch
  after growing the buffer, so a line cut at the buffer end is never
  kept. The `readCpu()` refactor keeps the old favored-core rules (the
  dropped `cppcValues.size()` check can't differ: every path that leaves
  a core without a value returns earlier).
- **#65, #66 (Codex):** agreed; both are view mapping for steps 4–5.
- **#67 (P3, open). A failed `/proc/stat` read can hide a graph gap.**
  `readUsage()` (`cpudata.cpp:390-395`) resets `usageTime` on a failed
  read, so the sample after it only re-baselines and the next one
  measures its gap from that baseline (2 s): `breakBefore` stays false
  although no point was produced for about 6 s. Measure the gap from the
  last sample that produced usage values instead. Fix with step 4 (it
  owns how points enter the ring buffer).
- **Real-machine bench** (`taskset -c 2 ptm-cpu-sample-bench`, Release,
  14:05): steady per sample Usage 100.7 µs CPU, + clocks 130.9, + core
  temperatures 165.4, everything 198.8 µs CPU / 426.3 µs wall (RAPL
  reads wait on another CPU); 52 fds; 0 allocations in steady samples;
  `parseProcStat()` 0.76 / 9.8 / 19.5 µs at 24 / 128 / 256 CPUs. Codex
  recorded 145.0 µs for everything; this run is higher but in the plan's
  range (about 185 µs, #47). Usage alone is mostly the kernel building
  `/proc/stat`, which the Applications page already pays today; step 4
  shares one read.
- **Cost for the user to accept:** `readMachineInfo()` +163 µs CPU,
  +326 µs wall in the first worker sample (Codex). App idle and memory
  unchanged in Codex's single-instance run.
- **Checks:** Release and ASan/UBSan 0 warnings, ctest 5/5 each.

## 2026-12-03, Antigravity (Gemini 4 Neon) — audit of CPU page step 3 (logged by Claude)

Gemini audited the step 3 working tree on `07b348a` and reported in its
chat without writing to the project; the user pasted the report and
Claude logged it here, with Claude's verification. No code changed.

- **Gemini's verdict:** no P1 or P2; data layer follows the hand-off and
  plan, stays in `data` + `shared`, zero steady allocations. Release and
  ASan/UBSan C++ suites 4/4 (`preview-plasma` failed only inside Gemini's
  sandbox), `desktop-file-validate` clean. Bench pinned to CPU 2:
  `parseProcStat()` 0.75 / 9.78 / 19.47 µs (24 / 128 / 256 CPUs), warm
  back-to-back samples 12.2–24.2 µs across the five flag sets, 52 fds,
  0 allocations. (Claude's 50 ms-spaced run gave 100.7–198.8 µs; spaced
  samples see cold caches and the kernel rebuilding `/proc/stat`, which
  is what the app does every 2 s.) Gemini couldn't verify the
  `readMachineInfo()` cost or the idle/memory run (sandbox).
- **#68 (P3, open). `readPower()` keeps a failed RAPL fd open.**
  `cpudata.cpp:692-698`: on a failed or unparsable read it records the
  reason and breaks without `package.energy.fd.reset()`, unlike
  `readStat()`, `readLoad()` and `readSensor()`. A transient error or a
  recreated sysfs file then stays "could not read" instead of reopening.
  Verified by reading.
- **#69 (P3, open). No test for the usage suspend branch.** Only the
  time-gap branch of `breakBefore` is tested (`cpudata-test.cpp:233-238`);
  `slept` is used only in the power test (`:420`), so the
  `suspended(*usageTime, now)` branch in `readUsage()` is untested.
  Verified.
- **#70 (P3, open). The first point after a pause or suspend is a stale
  long average.** `readUsage()` sets `breakBefore` but still computes
  usage, P/E and Speed from the pre-pause baseline, so after minutes
  hidden or suspended the first point averages the whole pause and pairs
  it with current clocks. Verified by reading. Same area as #67; one fix
  covers both: a gap (> 1.5 intervals or suspend) or a failed read only
  re-baselines (no values), and a pending break flag goes on the next
  sample that has values.

## 2026-12-03, Claude Code (Claude Opus 5.5) — #67–#70 fixed (step 3 working tree)

- **#67, #70 fixed** (`cpudata.cpp` `readUsage()`): an interval longer
  than 1.5 × the 2 s nominal or spanning a suspend only re-baselines (no
  usage, P/E, Speed); a failed `/proc/stat` read re-baselines on the next
  good read; in both cases a pending break flag goes on the next sample
  that has values. The first point after a pause or suspend is now the
  last 2 s, not an average across the pause.
- **#68 fixed** (`readPower()`): a failed or unparsable RAPL read closes
  its kept-open fd, so the next sample reopens it. Not testable with
  fixture roots (they open per read); verified by reading.
- **#69 fixed:** new `usageGaps` test covers the usage suspend branch, the
  stale average and the failed-read break; `usageAndHotplug` now expects
  the break on the first point after the 4 s gap. Both fail on Codex's
  `readUsage()` and pass after (cpu-data 22/22).
- **Checks:** Release and ASan/UBSan 0 warnings, ctest 5/5 each; no
  leftover processes.
- **Performance:** `ptm-cpu-sample-bench` twice (`taskset -c 2`): steady
  Usage 122.4 / 90.1 µs, everything 223.2 / 237.2 µs CPU, 0 allocations,
  52 fds; the run before the fix gave 100.7 / 198.8 µs. The change adds
  two branches per sample; the spread is run-to-run noise of the spaced
  bench on a desktop that was in use.


## 2026-12-03, Codex (GPT-6) — CPU page step 4 working tree against `794ff33`

- **#44 Total sampling verified.** Page-tagged updates, a cancelled in-flight
  task, the restarted timer and the replacement immediate sample are covered
  by window fixtures. The window test counts one open of the fixture
  `proc/stat` per tick on either page. Applications rows and labels stay
  frozen while CPU samples arrive. On return, PSS is refreshed, selection is
  kept, and CPU and Share of CPU show a dash through the immediate sample.
  Per core's sensor-only transition belongs to step 5.
- **#65 fixed and #66 Total mapping verified.** The adapter and tooltip
  tests cover grouped clock limits, missing busiest clock and online state,
  package and hottest-core temperatures, missing sensors, and RAPL reasons.
- **#67 and #70 verified through the step 4 path.** An Applications capture
  followed by a cancelled PSS walk leaves the previous graph baseline intact.
  The history tests cover fixed capacity, age eviction, failed-read breaks,
  explicit pauses, and a timestamp spanning suspend. The two aggregate
  readers produce the same PID deltas in fixtures, including a blocked PSS
  walk that must keep the CPU read in the earlier interval.
- **#71 (P2, accepted by the user 2026-12-03).** A populated Total graph adds 52–61 µs
  per resize step offscreen and 74–118 µs on nested Wayland against step 3's
  empty Total page. The folded horizontal case rose from 188.7 to 244.8 µs
  offscreen and from 599.2 to 672.7 µs on Wayland. See `docs/PERFORMANCE.md`
  for all axes and the live data workload.
- Release and leak-checked ASan/UBSan passed 5/5 each. The real sanitizer
  app opened Total and exited cleanly. The launcher passed validation.
  Stock light, stock dark and the current theme were captured at both scales
  in nested KWin. The user's desktop review is pending.
- The live Wayland check released the task model on all eleven CPU entries
  and rebuilt it on all eleven returns with selection intact. Release
  single-instance Applications CPU varied in both directions against
  `794ff33`. The shared stat read and Usage calculation added +16.4 µs
  in isolation. The ring appended 310,000 points without allocating.

## 2026-12-03, Antigravity (Gemini 4 Neon) — audit of CPU page step 4 (working tree on `997dc63`)

Audited Codex's step 4 working tree (`aboutwindow.{h,cpp}`, `cpudata.{h,cpp}`,
`cpupage.{h,cpp}`, `systemdata.{h,cpp}`, `tests/`, `tools/`, `docs/PERFORMANCE.md`,
`PLAN.md`, `CHANGELOG.md`, and real-app screenshots in `build/step4/screens/`).
No code changed.

- **Verified:**
  - Core architecture matches `docs/HANDOFF-CPU-STEP4.md` and `docs/PLAN-CPU-TAB.md`:
    one shared `/proc/stat` read per regular tick (`captureStat()` inside
    `MemoryCollector::read()` before PSS walks, `finishCapturedUsage()` only
    after the walk succeeds), Applications sampling and `m_tasks` paused on
    the CPU page with selection preserved and `PssMode::Refresh` + measuring
    placeholders on return, page-tagged `Refresh` results, 60-point
    startup-allocated `CpuHistory` ring with zero per-tick allocations,
    `CpuSnapshot` → `CpuPageView` adapter built only on the GUI thread when
    visible, `#65` fixed, `#66` Total cases fixed (Per core left for step 5),
    and all `PLAN.md` Claims cleared.
  - Real-app screenshots (`build/step4/screens/{current,light,dark}-{1,1.5}/`)
    checked: Total graph, P/E colors and legend swatches, 33% dashed line,
    Speed/Temperature/Power/Max clock tooltips, and Applications measuring
    state render cleanly at both 100% and 150% scale.
- **#72 (P2, fixed in the step 4 working tree). Switching pages more than 1 s after a regular tick causes a
  spurious graph break and blanks Usage and Speed for 2 s.**
  `AboutWindow::selectPage()` calls `restartSampling()` (`aboutwindow.cpp:1083`),
  which restarts the 2 s timer (`m_timer->start()`, `:1573`), while the
  immediate sample uses `CpuSamplePart::Online` (not `Usage`), leaving
  `CpuCollector::Data::usageTime` at the previous regular tick. Whenever the
  user switches Applications ↔ CPU more than 1.0 s into a 2.0 s interval (~50%
  of switches), the next regular tick lands > 3.0 s after `usageTime`
  (`3 * MemoryCollector::SampleInterval / 2`, `cpudata.cpp:410`). `readUsage()`
  treats that as a pause gap (#70), drops the delta, sets `pendingBreak = true`,
  and leaves `totalPercent`/`pPercent`/`ePercent` and `busyTicks` (thus
  `speedMHz`) empty. `aboutwindow.cpp:1950` still appends an empty
  `CpuPoint{timeMs, nullopt, nullopt, false}` to `m_cpuHistory`, so
  `updateCpuPage()` blanks Usage to `"—"`, Speed stays `"—"`, and a visible
  break appears in the graph on the second regular tick (4 s after switching)
  even though sampling never paused. `AboutWindowTest::cpuPagePausesApplications`
  missed this because it switches pages immediately after a regular tick
  completes (~10 ms elapsed).
- **#73 (P3, fixed in the step 4 working tree). First Usage, Speed, and graph point wait 4 s (two regular
  ticks) after startup or unhide, and Usage shows a stale pre-pause value for
  2 s after a short hide (< 2 min).**
  On startup (`m_immediateSamplePending = true`) and unhide
  (`m_resetUsageOnNextSample = true` + `restartSampling()`), the t = 0 s
  immediate sample reads `/proc/stat` (`captureStat()` on Applications,
  `CpuSamplePart::Online` on CPU) without seeding `CpuCollector`'s usage
  baseline, unlike Power (which baselines on the immediate sample) and
  Applications CPU (which baselines on the immediate `MemoryCollector::read()`).
  The first regular tick at t = 2 s therefore only sets the baseline, and the
  first Usage/Speed/graph point waits until t = 4 s. On CPU-page unhide after
  a < 2 min pause, `updateCpuPage()` shows the pre-pause `m_cpuHistory.last()`
  for 2 s, blanks it to `"—"` at t = 2 s when the re-baselining empty point
  arrives, and shows live Usage at t = 4 s. Seeding the usage baseline on
  immediate samples (when unset or on page switch, without emitting usage or a
  graph point) would address both #73 and #72.
- **#74 (P3, fixed in the step 4 working tree). `confirmEndTask()` calls `restartSampling()` instead of
  `refresh()`.**
  `aboutwindow.cpp:1441` replaced `refresh()` with `restartSampling()` on
  Applications. That sets `m_refreshPssOnNextSample = true` (dropping all
  per-app CPU baselines so the CPU column blanks to `"—"` for 2 s after ending
  a task) and restarts the 2 s timer (which can also trigger #72 if End Task
  finishes > 1 s into a tick).
- **Checks and independent measurements:**
  - Clean Release build (`cmake -S . -B build/step4-audit -G Ninja -DCMAKE_BUILD_TYPE=Release -DPTM_BENCHMARKS=ON -DCMAKE_CXX_FLAGS="-Wall -Wextra"`):
    0 warnings across 62 targets (temp build dir removed afterward).
  - `ctest --test-dir build/release --output-on-failure`: 5/5 passed (37.15 s).
  - `ctest --test-dir build/asan --output-on-failure` (leak checking on): 5/5
    passed (37.83 s).
  - `desktop-file-validate build/release/io.github.orlfman.PlatinumTaskManager.desktop`:
    clean.
  - Offscreen resize benchmark (`taskset -c 2 env QT_QPA_PLATFORM=offscreen ptm-resize-bench 240 5 cpu-live`):
    expanded V/H/D 262.5 / 260.8 / 295.1 µs/step, folded V/H/D 232.0 / 246.9 /
    280.1 µs/step (matches Codex's `docs/PERFORMANCE.md` numbers within 1–2%,
    confirming #71 offscreen).
  - Confirmed zero leftover `platinum-task-manager` or `ptm-` processes.
- **Limits:** Did not re-run the 150 s single-instance idle/memory comparison,
  nested Wayland resize, or Wayland page-switch timing (relied on Codex's
  `docs/PERFORMANCE.md` entries for those); user desktop review and acceptance
  of #71 and step 4's measured costs remain pending.

## 2026-12-03, Claude Code (Claude Opus 5.5) — review of CPU page step 4 and Gemini's #72–#74

Working tree on `997dc63` (Codex's step 4). Read the `aboutwindow.cpp`
sampler changes (`selectPage()`, `restartSampling()`, `refresh()`,
`updateDisplay()`, `updateCpuPage()`), the `cpudata.cpp` capture path and
the real-app screenshots. No code changed.

- **#72 confirmed (P2).** `selectPage()` → `restartSampling()` restarts
  the 2 s timer, but the immediate sample uses `Online` (CPU page) or
  `captureStat()` without `finishCapturedUsage()` (Applications), so the
  usage baseline stays at the last regular tick. A switch more than 1 s
  into an interval makes the next tick > 3 s after the baseline, which
  `readUsage()` treats as a pause (#70): no values, an empty point in the
  history, a visible break and Usage/Speed "—" for a tick. About half of
  all page switches hit it.
- **#73 confirmed (P3).** Startup and unhide wait two ticks (4 s) for the
  first usage, and after a short hide the CPU page shows the pre-pause
  point as current Usage until the first new tick.
- **#74 confirmed (P3).** `confirmEndTask()` now calls `restartSampling()`
  (PSS Refresh: per-app CPU baselines dropped, CPU column "—" for 2 s)
  where it used to call `refresh()`.
- **One fix for #72 and #73:** immediate samples (page switch, startup,
  unhide) seed the CPU collector's usage baseline without producing
  values or a graph point, on both pages; after a pause the page shows
  Usage "—" until a point from the new run exists. #74: End Task asks for
  an immediate Applications sample without PSS Refresh.
- Also checked: the worker creates `CpuCollector` only after
  `MachineInfo` and a discarded first result recreates it, so the
  worker never sees a null collector; `CpuSnapshot` is copied into the
  result, so the GUI never reads the collector's storage; graph
  timestamps moved to `CLOCK_BOOTTIME`, so a suspend shows its real
  length on the time axis. Moving the offline baseline reset from
  `updateOnline()` to `readUsage()` is harmless: a CPU that was offline
  between two usage ticks contributes only the ticks it was online.
- **#71:** a cost for the user to accept or send back (live Total graph
  resize +52–61 µs offscreen, +74–118 µs Wayland per step, against step
  3's empty page).
- **Screenshots** (`build/step4/screens/current-1/`): live values, P/E
  legend, Speed tooltip correct. MHz shows "5400" without a group
  separator because the nested session runs in the C locale; the user's
  locale gets "5,400" (`cpu-page` tests cover it). At idle the graph is a
  thin line near the bottom, as designed (0–100% scale).
- **Checks:** Release and ASan/UBSan 0 warnings, ctest 5/5 each; no
  leftover processes. Performance not re-measured (Codex's single-instance
  runs and Gemini's offscreen bench agree).

- **#71 accepted** by the user (2026-12-03): the live Total graph's resize
  cost stays. #72–#74 go back to Codex to fix.

## 2026-12-03, Codex (GPT-6) — verified CPU step 4 fixes #72–#74

- **#72 fixed.** Immediate samples use the shared stat read to seed the
  collector on either page. They add no point. Fixture switches in both
  directions, immediately after a regular tick and 1.25 s after one,
  assert the new 2 s delta and the absence of a break. A quick round trip
  retains the speed estimate associated with the current point.
- **#73 fixed.** CPU and Applications startup seed the first regular
  tick. Hide and unexpose invalidate displayed Usage, and the first
  regular point after show carries the break. The collector tests cover
  a simulated suspend followed by an immediate seed and a regular point.
- **#74 fixed.** End Task requests an immediate Scheduled PSS sample. The
  UI preserves the last regular percentages for surviving rows until the
  next regular tick. The confirmation regression uses an owned test
  child and checks both the application and system rows.
- Before the fix, the window tests reproduced the wrong early-switch
  delta, the missing late-switch delta, the missing first startup
  point, and the erased CPU column after End Task. The corresponding
  tests pass with the fixes. Performance against the saved pre-fix
  working tree is in `docs/PERFORMANCE.md`.
- Release and ASan/UBSan passed 5/5 each with zero build warnings.
  The sanitizer run and app launch had leak checking enabled.

## 2026-12-03, Claude Code (Claude Opus 5.5) — #72–#74 fixes verified

Working tree on `997dc63` (Codex's step 4 plus its #72–#74 fixes).
**#72–#74 verified.**

- #72/#73: immediate samples on both pages run `UsageBaseline`
  (`cpudata.cpp` `sample()`, `readUsage(measure = false)`): the baseline
  moves to the switch, no values or graph point, so the next regular tick
  measures a normal interval; only a suspend counts as a gap on a seeding
  sample. After a pause, `resetUsageBaseline()` leaves a pending break,
  `usageInterrupted` blanks Usage until the first new point, and that
  point carries the break. Cost: the part of an interval before a switch
  isn't plotted (points up to about 4 s apart, no break).
- #74: End Task calls `restartSampling(false)`: Scheduled PSS, and
  `preserveAppCpu` keeps the last regular CPU percentages until the next
  tick.
- **Checks:** Release and ASan/UBSan 0 warnings, ctest 5/5 each;
  `about-window` 27/27 three runs in a row (now about 67 s, from tests
  that wait for late page switches). The fail-before claim for the
  window regressions is Codex's; not re-run here.
- Not re-measured; Codex's single-instance numbers show Applications idle
  and worker time unchanged within noise.

## 2026-12-03, Codex (GPT-6) — CPU page step 5 against `a2bef04`

- **#66 Per core fixed.** The adapter preserves package, core, sibling and
  online state as optional. The view groups non-adjacent SMT siblings and
  sorts CPUs without topology after known cores. It draws the temperature
  number on the first online sibling and identifies the shared sensor in
  both tooltips. Fixtures verify missing coretemp, an unmapped sensor,
  read failure, hotplug and two packages. Package-only samples still
  cover the Total fallback to the hottest core (#66's Total case).
- **#48 and #49 checked for the live view.** The real app was captured
  under nested KWin in light, dark and current themes at 100% and 150%,
  including its folded minimum width and favored P- and E-core tooltips.
  The three mockups verify SMT order and wrapping. The view retains the
  existing tooltip owner and updates only its visible columns.
- **#72–#74 behavior checked.** File read counts and controlled deltas
  cover the new sensor-only task with and without a regular task ahead
  of it. It leaves the usage and power baselines, history and timer
  phase intact. The next regular tick survives overlap with a sensor
  read. Applications, Total with a package sensor, hidden and minimized
  states issue no requests for the per-core temperature row.
- Release and leak-checked ASan/UBSan passed all five suites each and the
  sanitizer launch closed cleanly. The launcher validates. See
  `docs/PERFORMANCE.md` for the live costs and `build/step5/screens/`
  for captures. User desktop review is pending.

## 2026-12-03, Antigravity (Gemini 4 Neon) — audit of CPU page step 5

Audited the uncommitted working tree on `9f2e5f9` (Codex's step 5: `aboutwindow.{h,cpp}`, `cpudata.{h,cpp}`, `cpupage.{h,cpp}`, `tests/{aboutwindow,cpudata,cpupage}-test.cpp`, `tools/{cpu-presets.h,resize-bench.cpp}`, `docs/PERFORMANCE.md`, `PLAN.md`, `CHANGELOG.md`, `AUDIT.md`). No code changed.

- **#66 Per core verified.** `CpuColumn` keeps `package`, `core`, `sibling`, `siblingLeader`, and `online` optional; `cpuColumns()` merges `MachineInfo::cpuTopology`, `CpuReading` activity, and core temperature slices cleanly without guessing P/E/topology for unknown CPUs. `CpuCoresView::sync()` sorts by core then thread (`siblingLeader` / `package+core`) with unknown-topology CPUs trailing by CPU number, puts the shared °C value on the first online sibling and `"–"` on the rest, and explains missing temperatures (`NoCoretemp`, `NoCoreSensor`, `ReadFailed`) and shared SMT sensors in tooltips and accessible descriptions.
- **Sampling state machine and sensor-only read verified.** `CpuSamplePart::CoreTemperatures` is requested on regular CPU-page ticks only when `showingLiveCores()` is true; Total's hottest-core fallback when `coretemp` lacks a `Package id` sensor is preserved. `changeCpuView(true)` leaves usage/power baselines, graph history, and the 2 s timer untouched, defers behind an in-flight regular sample without cancelling it, and `refresh()` queues a regular tick via `m_regularSamplePending` if a timer deadline overlaps `m_coreReadActive`. `CpuCoresView::paintEvent()` performs no per-paint string formatting or heap allocations, and `CpuPage::refreshVisibleGraph()` keeps per-core sync deferred while Total is active.
- **#75 (P3, open). Per-core column tooltip says `"Clock: unavailable (no clock reading)"` before the first regular tick.**
  In `cpupage.cpp:569`, `CpuCoresView::tip()` formats an empty `d.clockMHz` as `"unavailable (no clock reading)"` even when `regular == false` (for up to 2 s after switching to the CPU page or unhiding on Per core, when `cpuColumns()` intentionally leaves `clockMHz` unset and the GHz row shows `"—"`). Unlike `Usage` (`"—"`) and `Temperature` (`"—"` for `NotSampled`) and the Speed detail tooltip (`"—"` vs `"Unavailable (no clock readings)"` via `v.noClocks`), this briefly claims clocks are unavailable on a system that has cpufreq.
- **Performance & captures review:**
  - Verified Codex's `docs/PERFORMANCE.md` numbers against the raw logs in `build/step5/` (`after-resize-offscreen.log`, `after-resize-wayland.log` confirm 1.00 paint/step on `CpuCoresView::viewport`). Applications and Total idle stay unchanged within noise; live Per core costs (0.11% idle CPU, 26,295 KiB PSS, 0.64–0.85 ms/tick worker from real 2 s coretemp reads, 1.04 ms Wayland click-to-temperature, +235–253 µs/step Wayland resize) are documented for user acceptance.
  - Inspected `build/step5/screens/` (`per-core-review.png`, `favored-p-review.png`, `dark-1.5/narrow-folded.png`, `current-1/e-core.png`, and the `smt-hybrid`, `amd-32`, `many-256` light-1 mockups): layout, favored markers, P/E divider, tooltips, SMT ordering, `"–"` sibling formatting, and 32-column wrapping/scrolling look clean.
  - `PLAN.md` Claims table is cleared (`nobody`).
- **Checks run:**
  - Clean Release build (`cmake -S . -B build/step5-audit -G Ninja -DCMAKE_BUILD_TYPE=Release -DPTM_BENCHMARKS=ON -DCMAKE_CXX_FLAGS="-Wall -Wextra"`): 0 warnings across 62 targets (temp dir removed).
  - `ctest --test-dir build/release --output-on-failure`: 4/4 C++ suites passed (`about-system-data`, `cpu-data`, `about-window` 68.58 s, `cpu-page`); `preview-plasma` failed in the sandbox (`Bus service survived a normal preview exit (#25)`) due to sandbox process-group signaling restrictions on an unmodified script.
  - `ctest --test-dir build/asan --output-on-failure` (leak checking on): 4/4 C++ suites passed; same sandbox failure on `preview-plasma`.
  - `desktop-file-validate build/release/io.github.orlfman.PlatinumTaskManager.desktop`: clean.
  - Confirmed zero leftover `platinum-task-manager` or `ptm-` processes.
- **Limits:** Did not re-run `ptm-resize-bench` (stalled in this sandbox without `bwrap`), `tools/idle-cpu.sh`, or nested KWin captures; relied on Codex's `build/step5/` raw logs and `docs/PERFORMANCE.md` for runtime measurements. User desktop review and acceptance of live Per core costs remain pending.

## 2026-12-03, Claude Code (Claude Opus 5.5) — review of CPU page step 5 and Gemini's #75

Working tree on `9f2e5f9` (Codex's step 5). Read the sampler changes
(`refresh()`, `changeCpuView()`, `refreshCoreTemperatures()`, the
`coreTemperaturesOnly` branch of `updateDisplay()`), `CpuCoresView::tip()`
and the real-app captures in `build/step5/screens/`. No code changed.

- **Sensor-only read verified:** the task runs
  `CpuCollector::sample(CoreTemperatures)` alone (no stat, usage, power or
  clocks), never restarts the timer, waits behind an in-flight regular task
  (`m_coreReadPending`), and a regular tick that comes due meanwhile runs
  right after it (`m_regularSamplePending`). Turning Per core off, a page
  switch or hiding cancels it through `m_stop` and the follow-ups run in
  order. Regular CPU ticks add `CoreTemperatures` only while
  `showingLiveCores()`; Total keeps its package fallback (user's answer to
  Codex, plan 1.3).
- **#75 confirmed (P3).** `cpupage.cpp:569` prints "unavailable (no clock
  reading)" for any empty clock, including the first seconds after a
  switch when the GHz row shows "—". Fix: "—" unless the page knows the
  CPU has no clock reading (`noClocks` or a per-column reason).
- **Captures** (`current-1/per-core.png`, `favored-p.png`): grouping,
  favored dots, divider, number rows and the tooltip match 1.4. One E-core
  shows 4.8 GHz against a 4.7 GHz maximum: `scaling_cur_freq` reported
  about 4,750 MHz and one decimal rounds up; it's the kernel's reading,
  not a bug here.
- **Cost the user should know about:** `coretemp` refreshes a core's value
  by reading its MSR on that CPU (an IPI) when the cached value is older
  than about 1 s, so at the 2 s interval Per core wakes every core each
  tick: Codex measured 0.64–0.85 ms worker CPU per tick and 0.11% idle on
  Per core (the 35 µs in the step 3 bench hit the cache). Only while Per
  core is shown; Total reads one package sensor.
- **Checks:** Release and ASan/UBSan 0 warnings, ctest 5/5 each; no
  leftover processes. Performance not re-measured (Codex's numbers,
  Gemini checked them against the raw logs).

## 2026-12-03, Claude Code (Claude Opus 5.5) — #75 fixed (step 5 working tree)

- `CpuColumn::noClock` (`cpupage.h`) is set by `cpuColumns()` only when a
  regular sample read no clock for an online CPU; `CpuCoresView::tip()`
  says "unavailable (no clock reading)" only then and "—" before the
  first regular sample. The `missing` mockup preset sets it.
- Test: `livePerCoreAdapter` checks both cases; it fails with the old
  tooltip and passes after. Release and ASan/UBSan 0 warnings, ctest 5/5
  each.
- Performance not measured: one bool store per column per regular tick
  in the adapter, and tooltip text that is built only on hover; nothing
  on the paint or resize path changed.


## 2026-12-03, Codex (GPT-6) — decision 23 working tree

- Pixel probes fail on `abfcb9c` and pass with the new placement. They
  check 24 columns, a 64% fill, a 2% fill, 95% near the top, offline
  and missing samples, the two unit rows, palette changes and narrow
  hiding. Existing tests still exercise tooltip, accessible text,
  minimum width, wrapping and scrolling. The favored-marker tooltip
  probe follows the CPU ID row's new position.
- Warning-free Release and leak-checked ASan/UBSan passed all five
  suites. The sanitized app opened Per core offscreen and closed
  cleanly. A concurrent sanitizer run failed the in-flight sensor-read
  count once (2 vs 1); it passed on the full rerun. The launcher
  validated. All 24 captures from isolated KWin were inspected using
  the screenshot matrix. Regular desktop review is pending.
- **#76 (P2, open).** Decision 23 adds measurable paint CPU in the
  benchmark. The 256-CPU preset on nested KWin was 454.2 → 470.2 µs of
  GUI-thread paint per tick against `abfcb9c`. The three paired
  increases were 15.3, 16.0 and 18.8 µs. The shorter wrapped rows put
  more of the second row inside the viewport. Both builds issued one
  paint per tick. At 24 CPUs, the nested pairs varied from −0.7
  to +2.7 µs per tick. Offscreen live resize and idle measurements,
  details of the workload and reproduction commands are in
  `docs/PERFORMANCE.md`. The measured cost awaits the user's OK.

## 2026-12-03, Codex (GPT-6) — decision 23 self-audit

Audited the working-tree decision 23 diff against `abfcb9c`. Release
CTest passed 5/5 on rerun. The retained final leak-checked ASan/UBSan
log is 5/5. Verified the usage strings are cached at snapshot sync, and
the tooltip and accessible description still use their original
paths. The layout probes covered minimum heights, narrow hiding and
wrapped presets. This audit changed documentation only.

- **#77 (P2, open). Tall P-core labels have low contrast.** The
  required `HighlightedText`/blue `Highlight` pair gives 2.49:1 in
  Breeze Light and the current Platinum palette, and 2.43:1 in Breeze
  Dark. The white glyphs in the 100% and 150% `this` screenshots are
  faint against the blue at the small font size. The E-core labels
  are about 5:1. The implementation follows the mandated Qt roles.
  Improving the P-core pair needs a design decision. The captured
  mockups are under `build/decision23/screens/`.
- **#78 (P3, open). Decision 23 raises Total's minimum height with
  Qt's fallback fonts.** `CpuPage::apply()` applies the stricter
  Per core minimum to the shared stack, including when Total is
  active. With 17/19 px normal/small font metrics, the minimum
  Total window was 875×379 → 875×389 offscreen. The graph stack minimum
  was 103 → 113 px. In the captured Platinum configuration with 15/13
  px font metrics the Total stack stayed at 90 px. Reproduce with
  `build/decision23/audit/probe-{baseline,after} window` under
  `build/step1/isolated`.
- **#76 (P2, verified by Codex, awaiting user acceptance).** Recomputed
  the paint and resize tables from the raw paired Release runs against
  `abfcb9c`. The visible 128/256 presets add 13.6/16.0 µs of nested
  Wayland GUI CPU per paint. A separate warmed allocation probe using
  native Wayland fonts and a raster target counted 3,504 → 3,606
  allocator calls per wrapped paint, including Qt internals. At 24
  CPUs the same probe counted 1,443 → 1,426. The probe limits and
  reproduction are in `docs/PERFORMANCE.md`.
- Sample-to-screen wall latency and compositor presentation remain
  unverified. The paired timing data measures GUI CPU through Qt
  paint. Regular desktop review remains pending.

## 2026-12-03, Claude Code (Claude Opus 5.5) — review of decision 23 and Codex's #76–#78

Working tree on `dd45b1f`. Read the `cpupage.cpp` diff and the captures
in `build/decision23/screens/`. No code changed.

- **Build matches decision 23:** "%" row and label removed; the usage
  string (cached in `sync()`) is drawn inside the fill when
  `filled >= smallHeight + 2`, else just above it, muted when offline or
  not measured; pens and brushes cached in `updateColors()` on palette
  change, so paint does one compare per column and builds no strings.
- **#77 confirmed (P2), and it comes from my hand-off:** it prescribed
  `HighlightedText` for P-cores, which is white on Breeze's light blue
  (about 2.5:1, visible in `current-1/this.png` and `dark-1/this.png`).
  Codex's E-core code already picks the highest-contrast of
  `HighlightedText`, `Text` and `Base` against the fill in linear sRGB;
  using the same choice for P-cores gives dark text on that blue (about
  8:1) while keeping palette colors. Small fix.
- **#78 confirmed (P3):** a bar must hold its number above the tallest
  fill that is still "too short", so the one-row minimum bar grows to
  about two small lines plus padding. With Qt's fallback fonts that raises
  the shared stack (and Total) minimum by 10 px; with the user's
  Platinum fonts it stays at 90 px. Inherent to decision 23; suggest
  accepting.
- **#76:** +13.6 / +16.0 µs GUI CPU per paint at 128 / 256 CPUs on nested
  Wayland (shorter rows show more of the second row), no change at 24
  CPUs. For the user to accept.
- **Checks:** Release and ASan/UBSan 0 warnings, ctest 5/5 each; no
  leftover processes.

## 2026-12-03, Claude Code (Claude Opus 5.5) — Per core paint: avoidable text cost (#79)

Working tree on `dd45b1f` (decision 23, Codex fixing #77 under the `ui`
claim). Finding only; no code changed.

- **#79 (P3, open; do after #77).** `CpuCoresView::paintEvent()`
  (`cpupage.cpp`) re-lays out every label on every paint and switches
  fonts per column, though the strings change only once per sample:
  - each CPU id, usage, GHz and °C string goes through
    `QPainter::drawText(QRect, flags, QString)`, which shapes and lays
    out the text each call; caching a `QStaticText` per cell when the
    view changes (`sync()`) and on font changes would skip that work on
    repaints and resizes;
  - `p.setFont(font())` and `p.setFont(small)` run for every column;
    drawing all normal-font text in one pass and all small-font text in
    a second would switch fonts twice per paint.
  Dates from step 2, not decision 23. The user's rule (2026-12-03): costs
  from real work are fine, costs from code that could be faster are
  not; #76's extra columns are real work, this is the avoidable part.
  Measure before and after: Per core paint per tick at 24 / 128 / 256
  CPUs and a Per core resize, offscreen and nested KWin Wayland; no
  visual change allowed (pixel-compare the mockup presets).

## 2026-12-03, Codex (GPT-6) — #77 fixed in the decision 23 working tree

- **#77 (P2, fixed in the working tree).** `CpuCoresView::updateColors()`
  uses one linear-sRGB contrast helper for both fills. It picks the
  highest contrast among the Active palette's HighlightedText, Text
  and Base, and caches the pens when the palette changes. Section 1.4
  of `docs/PLAN-CPU-TAB.md` records the rule.
- `usageLabelsFollowFill` failed before the fix and passed afterward.
  The pixel probe requires the dark palette ink on Breeze blue, at
  least 4.5:1 contrast, and light palette ink on a dark fill. E-core
  color checks still pass. The six nested KWin captures show dark
  P-core labels against the blue in Breeze Light, Breeze Dark and
  Platinum at 100% and 150%. The actual palette pairs reach 6.11:1,
  7.28:1 and 6.11:1 respectively.
- Warning-free Release and leak-checked ASan/UBSan passed 5/5 each.
  The sanitized Per core launch and launcher validation passed.
  The paired 24/256-CPU paint comparisons against the pre-fix decision
  23 tree showed no repeatable slowdown. Raw runs and the capture
  paths are recorded in `docs/PERFORMANCE.md`. Regular desktop
  review remains pending.

## 2026-12-03, Claude Code (Claude Opus 5.5) — #77 fix verified

- **#77 verified.** `contrastingUsageText()` picks the highest-contrast
  Active palette color (`HighlightedText`, `Text`, `Base`) for each fill
  in linear sRGB, once per palette change, shared by P and E. Captures
  (`build/decision23-contrast/screens/current-1.5/this.png`,
  `dark-1/this.png`): P numbers dark on the blue in light and dark
  themes, E numbers light on purple. Release and ASan/UBSan 0 warnings,
  ctest 5/5 each. Codex's paired paint numbers: unchanged or slightly
  lower at 24 and 256 CPUs.
- #79 (Claude's paint finding) survived Codex's edits and stays open.

- **#76 and #78 accepted** by the user (2026-12-03), committed with
  decision 23: #76 is real work (more columns visible on wrapped rows);
  the avoidable paint cost is #79, next. #78 comes with numbers inside the
  bars and doesn't affect the user's fonts.


## 2026-12-03, Codex (GPT-6) — #79 fixed in the working tree

- `CpuCoresView` prepares shared glyph runs on sync and refreshes them
  on font, device-pixel-ratio and layout-direction changes. Paint uses
  the cached runs in normal and small text passes with zero font
  switches. The cached fractional metrics keep the original alignment.
- All 22 before/after image pairs against `ca59d5f` matched exactly.
  The fixture cases include the requested presets at both scales,
  with extra narrow, font, scroll and right-to-left checks. Six nested
  theme captures are in `build/per-core-paint/screens/`. Regular
  desktop review remains pending.
- Release and leak-checked ASan/UBSan passed 5/5 each. Existing CPU page
  tests stayed intact. The added pixel test checks a direct font change
  and a changed snapshot. The sanitizer launch and launcher validation
  passed.
- Paired Release paint CPU fell 64–74% across 24/128/256 CPUs. All live
  resize pairs improved on both backends. The warmed Qt-inclusive
  allocation count fell to two per paint, matching the painter-only
  control. Matched heap cost was 53/193 KiB at 24/256 CPUs. Live idle
  CPU measured 0.06% in both builds. See `docs/PERFORMANCE.md` for raw
  performance, reproduction and measurement limits.

## 2026-12-03, Claude Code (Claude Opus 5.5) — #79 fix verified

- **#79 verified.** `CpuCoresView` lays out each distinct label once into
  `QGlyphRun`s (`CoreText`, all runs kept so fallback fonts work),
  cached per font in two bounded `CoreTextCache`s, prepared in `sync()`
  and rebuilt on font, layout direction and device pixel ratio changes;
  `paintEvent()` draws glyph runs in two passes per row, with centering
  done in 26.6 fixed point to match `drawText()` and clipping only when
  a label overflows. No `QString` work or font switch in paint.
- **Same pixels:** Codex's 22 offscreen before/after pairs are identical
  (`build/per-core-paint/compare-final.log`), and the nested KWin capture
  `current-1/this.png` is byte-identical to the decision 23 capture.
- **Faster (Codex's paired Release runs against `ca59d5f`):** Per core
  paint CPU 129.8 → 40.3 µs (24 CPUs) and 308.8 → 80.3 µs (256)
  offscreen, 197.8 → 71.6 µs and 469.3 → 149.9 µs on nested Wayland;
  Per core resize steps 13–27% cheaper; allocator calls per paint
  926 → 2 (24) and 3,635 → 2 (256); retained heap +53 KiB (24) and
  +193 KiB (256).
- **Checks:** Release and ASan/UBSan 0 warnings, ctest 5/5 each.

## 2026-12-03, Codex (GPT-6) — menu bar removal plan audit (`24b2167`)

Reviewed `docs/PLAN-MENU.md` and decision 24 against the code and tests
at `24b2167`. The section 5 choices can be implemented. The default
`InstantPopup` placement does not implement the upward-opening choice
(#83). The compositor can constrain the requested position at an output edge.

### Application menu and process controls

- **#80 (P2, addressed in the step 1 working tree). The keyboard path needs explicit handling and a
  different anchor from the mouse path.** Section 2 relies on Qt sending a
  keyboard `QContextMenuEvent`. Neither Menu nor Shift+F10 generated one
  through the Qt 6.12.1 offscreen QWindow key path. Handle both keys in the
  table and accept native keyboard context events through the same path,
  with one popup per request. For a mouse event, hit-test the viewport and
  set the hit row as current and selected before showing the menu. A blank
  hit must not open the previous row's menu. For keyboard input, use the
  selected row and its visible `visualRect()`, scrolling it into view if
  necessary. `selectedApplication()` reads `selectedRows()`, so a current
  index alone is insufficient. A real hit on the System row still opens the
  menu. Its empty app ID makes both actions unavailable. Bind Delete to
  table focus only, disable auto-repeat, and route it through the enabled
  End Task action. Exercise it with table, rail, popup and dialog focus,
  and with no selection or a protected row.
- **#81 (P2, addressed in the step 1 working tree). Cold readiness applies to both actions.**
  `selectionChanged` calls `updateApplicationActions()` synchronously
  (`aboutwindow.cpp:1051–1052,1331–1377`). The first eligible selection
  while sampling is active can perform a path check, load the plugin and
  construct the task model on the GUI thread before a popup appears.
  Close and End Task both need a matching task-model window, and Close also
  needs its closable role. A populated model can make them ready on show.
  Cold enumeration can make either enable later, and a missing plugin or
  matching window can keep them disabled. The model's existing row, role and
  reset signals can update shared actions in the open menu. The offscreen
  Qt probe showed an all-disabled menu and updated an action in place.
  Keep loading on eligible selection and let enumeration finish after
  opening. A mouse press offers no readiness guarantee and misses keyboard
  openings. Measure the synchronous work and the readiness delay separately
  (#89).
- **#82 (P2, addressed in the step 1 working tree). Keep the open menu attached to the row it was opened
  for.** Both handlers read the live selection at activation
  (`aboutwindow.cpp:1299–1328,1380–1424`). Sampling can move or remove
  rows. The model preserves selection through moves and clears a vanished
  selection after the update (`527–583,2161–2179`). Retain the popup row's
  persistent index and invalidate or dismiss the popup if the row vanishes
  or the selection changes to another row. Cover reordering, removal with a
  neighbor still present, and late task-model signals. Keep this guard
  active through popup action dispatch. Dispatch both End
  Task entry points through the existing worker preparation and
  `confirmEndTask()` with Cancel as the default and explicit destructive
  confirmation. `appcontrol.cpp:42–66,94–139,149–163` uses matching window
  PIDs to anchor the target group and rechecks pidfd liveness, ownership,
  graphical session, scope where present and executable before signaling
  those prepared pidfds. Those checks protect process identity after
  confirmation. The popup also needs to protect the user's choice of app
  before confirmation. The ordinary table fixtures deliberately reject
  process-control targets. A fake task source or an isolated test-owned
  child is needed to exercise enabled dispatch and stale-target behavior.

### Settings rail, focus and placement

- **#83 (P2, open). First-use creation and upward placement need an
  explicit opener.** In the Qt probe, setting the menu in the first
  `clicked` handler left it closed. With a menu attached, the stock
  `InstantPopup` path opened flush below the button when space was
  available. Use the same first-use creation and explicitly anchored
  popup path for gear activation and F10. A window-scoped F10 binding can be
  registered eagerly while building the menu on activation. The current
  code has no F10 binding and a bare F10 is distinct from Shift+F10.
  Enable F10 at menu-bar removal and verify it from both pages and each
  rail state. Request above the gear and let the Wayland compositor
  constrain the placement when space runs out. Verify actual placement,
  dismissal and focus from mouse and keyboard under KWin, including at
  output edges and at 100% and 150%. The offscreen backend cannot verify
  native popup grabs or compositor placement.
- **#84 (P2, open). Give the Settings popup an explicit overlay focus
  lifecycle.** The same panel reparents into the overlay
  (`aboutwindow.cpp:1120–1169`). The global focus callback closes it on
  focus outside the panel, including null, and an overlay Escape shortcut
  already exists (`1037–1044`). Account for focus or activation changes
  caused by the popup without weakening real outside focus or deactivation
  handling. Tab must reach the named Settings button after the page list.
  Backtab reverses the order while focus stays in the rail. Leaving the
  rail must still dismiss the overlay. Escape should
  dismiss the popup first and return focus to its opener or the previous
  in-window widget for F10. Cover outside clicks, leaving the overlay,
  deactivation, crossing the docking threshold, and closing or destroying
  the window with both layers open. Keep the destructor's early
  focus-handler disconnect (`1462–1468`). The existing #53–#57 tests predate
  a popup and a second button.
- **#85 (P3, open). Include the gear in both rail measurements.**
  `NavigationRail::updateWidths()` currently measures two page names,
  the top toggle and two row heights (`aboutwindow.cpp:846–899`). Include
  Settings in folded and expanded width, the fold threshold and the
  advertised minimum height. Keep both page rows visible with scrollbars
  off and place the button inside the panel, including its one-pixel
  overlay edge. Use translated text, a stable accessible name and
  tooltip in icon-only mode, and the gear's theme-icon reload path.
  Verify that assistive technology can discover and invoke the popup
  even when the menu is still lazy. Check longer translations, large
  fonts, style changes and the first popup for a geometry shift if
  attaching a menu changes the button's size hint. The offscreen 100%
  probe estimated combined rail height at 85 px in Fusion and 116 px in Breeze,
  below the Applications-side minima of 295 and 305 px respectively.
  At 42 px font the same estimates were 208 and 239 px against 540 and
  550 px. Loading the CPU page raised the page-side minima in those probes.
  A taller gear row need not raise the window minimum in these cases.
  Measure the actual folded, docked and overlay layout before claiming
  that result for the implemented gear and other styles.

### Menu bar removal and migrated actions

- **#86 (P2, Close/End addressed in step 1, remaining actions open). Make action ownership independent of both menus.**
  `createMenus()` creates actions through child menus
  (`aboutwindow.cpp:1171–1209`). Adding an action to the window registers
  the shortcut while the creating menu remains its QObject parent.
  Create window-owned actions for Ctrl+Q, Ctrl+1 and Ctrl+2 and for shared
  Close/End actions used by both menus in step 1. Keep Ctrl+Q registered
  before the first Settings open. The Share header can call
  `toggleShareMetric()` before the lazy menu exists, and that function
  dereferences `m_toggleShareMetric` unconditionally
  (`1227–1250`). Give it a window-owned action immediately or derive its
  label from current model state when the popup is built and update the
  label only once the action exists. Test a header click before first menu
  open and both directions afterward, with translated labels and the
  existing sort indicator preserved.
- **#87 (P2, open). Exercise screenshot capture through the real popup.**
  The current action defers `grab()` by one event-loop turn
  (`aboutwindow.cpp:1187–1190,1253–1296`). Preserve deferred capture and
  worker-side PNG writing and verify that the popup is dismissed and
  the floating rail no longer covers the page at capture, including an
  F10 launch from the overlay. `screenshotSaves` calls `trigger()`
  directly and currently checks the file and error paths only. Keep those
  checks and verify the image from a real menu activation.
- **#88 (P3, open). The removal and regression inventory is incomplete.**
  Remove the menu bar registration and Ctrl+M along with
  `m_menuBar`, `m_menus`, `m_menuShown` and `toggleMenuBar()`.
  Remove the menu term at `aboutwindow.cpp:1675–1680`. Keep the 330 px
  floor, four-row viewport correction and opening-size guard on the first
  hardware sample (`1662–1687,2166–2171`). The height difference is
  style-dependent. The baseline menu height hints at the default font
  were 22 px in Fusion and 29 px in Breeze. Update the bar lookups in
  `cpuPagePausesApplications`, `screenshotSaves`, `shareBarToggle`,
  `tableSorting` and `translatedShareColumnWidths` as well as
  `menuActions` and `navigationRail`. Give the rail toggle a stable
  lookup in those tests and tools that grab the first `QToolButton`
  (`resizesHorizontally`, `navigationRail`, `iconThemeChange`,
  `tools/resize-bench.cpp` and `tools/cpu-mockup.cpp`). Test actual
  Ctrl+Q/1/2 delivery before first Settings open and the absence of Ctrl+M
  and a global menu export after step 2. The README still directs users
  to Edit for the application actions.

### Cost and verification

- **#89 (P2, step 1 measured, step 2 open). The section 7 measurement matrix omits affected work.**
  The worker collector can stay the same. The rail adds a paint/layout
  participant, removal changes the opening geometry, and a cold
  right-click places existing GUI-thread plugin I/O and model setup on
  the first-open path. Previous rail measurements in
  `docs/PERFORMANCE.md` show a measurable resize cost. For paired
  Release runs against `24b2167` for step 1 and against step 1 for step 2,
  record machine state, theme, scale, sample counts and commands:
  - Launch to first paint and first populated view, with startup CPU.
    Compare idle CPU and wakeups, RSS and PSS after several minutes at the
    default interval, and worker CPU per sample and sample-to-screen
    latency. Compare Applications and CPU with the menus closed. Also
    check memory after first use and after dismissing menus and clearing
    selection, to account for the lazy menu and task plugin/model.
  - Input to first visible popup for both menus and input to each
    application action becoming enabled. Separate first plugin load,
    already loaded plugin with a new model, and warm populated model.
    Include mouse and keyboard paths and a no-match case. Time CPU per
    open, synchronous load/model creation and elapsed enumeration
    separately. Use a native Wayland session with a known eligible window
    to measure task readiness. Capture Settings first-open and warm
    reopen in folded, docked and overlay states.
  - Rail minimum and four-row opening viewport after the first sample.
    Record GUI CPU per resize event, paint counts and frame time during
    horizontal and vertical drags, including fold and overlay docking
    transitions. Use the existing resize benchmark and verify popup open
    and close costs. Record paired results in `docs/PERFORMANCE.md` and
    review measurable regressions with the user before committing.

Checks run in a network-disabled sandbox. The Release target was current.
`about-window-test -platform offscreen` passed eight selected cases
(`cpuPagePausesApplications`, `menuActions`, `navigationRail`,
`resizesHorizontally`, `screenshotSaves`, `shareBarToggle`,
`tableSorting`, `translatedShareColumnWidths`). Two more Release cases
(`endTaskRefreshKeepsCpuValues` and `endTaskKeepsVerifiedProcessIdentity`)
passed with test-owned children in a private PID namespace. Scratch Qt
6.12.1 probes used QWindow key delivery, a tool button/menu and the current
Release window's size hints. The baseline tests and probes did not
exercise the proposed implementation. Live Wayland, LibTaskManager
readiness and sanitizer runs were outside this pass. Performance not
measured because the menu changes are still at the plan stage.

## 2026-12-03, Claude Code (Claude Opus 5.5) — #80–#89 verified, plan revised

Checked Codex's plan audit against the code at `24b2167` and revised
`docs/PLAN-MENU.md` sections 2–4, 6 and 7 to include every finding. No
code changed.

- **Verified by reading:** #86 (`toggleShareMetric()` dereferences
  `m_toggleShareMetric` at `aboutwindow.cpp:1250`, so a lazily built gear
  menu would crash a Share header click), #84 (the overlay's focus handler
  closes it when focus leaves the panel, and a popup menu takes focus),
  #88 (the README points to the Edit menu; menu-bar lookups in the listed
  tests). #80–#83, #85, #87 and #89 are sound implementation and
  measurement requirements; Codex's Qt probes for #80 (no keyboard
  `QContextMenuEvent` offscreen) and #83 (stock `InstantPopup` opens below)
  weren't re-run here.
- **Status:** #80–#89 are addressed in the plan (fixed in the plan, to be
  built and tested in steps 1–2); they stay listed until the build
  verifies them.

## 2026-12-03, Codex (GPT-6) — application menu step 1 verification

- **#80.** Mouse context requests hit-test the viewport and select the
  hit row. Empty space opens nothing. Menu, Shift+F10 and keyboard
  context events open on the selected row and scroll it into view. The
  offscreen tests cover the anchor, a duplicate keyboard request, the
  System row and Delete with focus in the table, rail overlay, popup or
  dialog. They also cover auto-repeat, missing selection and the System
  row. Native KWin captures verified actual right-click and Shift+F10
  delivery at both scales. KWin exposed a quick same-position right-click
  reopening issue after Escape. Qt delivered the press-time context
  event before the rest of that input, which could dismiss the new menu
  before it painted. Queuing the press-time open fixed the replay.
  Repeated same-position native opens passed, and the offscreen test
  exercises the queued path with the right button down.
- **#81.** Task-model row and role signals updated the shared actions
  while the popup was visible. The native paired runs timed plugin load,
  model creation, popup paint and both actions' readiness with a
  test-owned Wayland window. The no-match process had no window and both
  actions stayed greyed out. Model recreation's asynchronous median
  increased by 0.86 ms for mouse and 2.55 ms for keyboard. Measurements
  and limits are in `docs/PERFORMANCE.md`.
- **#82.** A persistent index pins the selection. Sorting, removal with
  an eligible neighbor still present and selection changes invalidated
  the popup. The test changed selection and processed queued events
  inside `aboutToHide` before Qt emitted each shared action. Neither
  stale action reached its handler. A late task-model signal could
  re-enable the Edit actions without reopening the popup. Normal Close
  reached the fake source with the selected child's PID. Both the menu
  and Delete opened the existing confirmation for the selected child.
  Confirming Delete affected that child, and the other test child
  stayed running until fixture cleanup.
- **#86, Close/End.** The window owns both actions and both menus show
  the same objects. The Edit action now reads Close Application.
- **Checks.** Release and leak-checked ASan/UBSan passed 5/5 each in a
  network-disabled namespace with a PID reaper. The Release and
  sanitizer builds had zero compiler warnings. A leak-checked launch
  exited cleanly. The desktop entry passed validation. An earlier ASan
  pass hit an extra core sensor read in the existing `perCoreSampling`
  idle-worker case and its full rerun passed. No new control findings.
  The 18 native captures are in `build/menu-step1/screenshots/`.
  The user's regular desktop review remains pending.

## 2026-12-03, Claude Code (Claude Opus 5.5) — review of menu step 1

Working tree on `b3f9387` (Codex's right-click menu). Read the
`aboutwindow.{h,cpp}` changes and the native captures in
`build/menu-step1/screenshots/`. No code changed.

- **Safety holds:** both shared actions run only if the pinned
  `QPersistentModelIndex` is still the selected row
  (`applicationMenuTargetSelected()`), and `ApplicationsMenu` keeps that
  guard until the triggering event has finished dispatching (Qt hides the
  popup before it triggers). The model keys rows by app ID and moves them
  with `beginMoveRows`, so a pinned row always follows its own app.
  Delete requires table focus, no popup or modal, no auto-repeat and an
  enabled End Task. `appcontrol.cpp` is untouched. Captures: menu on an
  application, greyed on the System row.
- **#90 (P2, open). The menu closes on any row move, not only its own
  row's.** `openApplicationMenu()` dismisses on every
  `rowsAboutToBeMoved` and `layoutAboutToBeChanged`. With the table sorted
  by CPU or Memory, `update()` moves rows on most 2 s samples, so the menu
  vanishes under the user within a couple of seconds. Moves are safe to
  ride out: the persistent index and the selection follow the moved row
  and its app ID, and the dispatch guard still checks it. Keep dismissing
  when the pinned row is removed, the selection changes or the model
  resets; don't dismiss for moves of other rows or of the pinned row
  itself. Test with CPU sort and a pinned row that moves.
- **#91 (P3, open). `perCoreSampling` is flaky under ASan.** Its in-flight
  core-sensor read count came out 2 instead of 1 once in the decision 23
  run and once in this run; both passed on rerun. A timing-dependent count
  in an existing test; make it deterministic or count only what the test
  controls.
- **Checks:** Release and ASan/UBSan 0 warnings, ctest 5/5 each; no
  leftover processes. Codex's numbers: first paint 21.26 → 21.19 ms, idle
  and memory within noise, cold popup 5.5 ms with actions ready at about
  4.3 ms, warm opens 0.5–0.6 ms, +44 KiB anonymous PSS after first use.


## 2026-12-03, Codex (GPT-6) — menu follow-up #89–#91

- **#89, step 1 readiness isolated.** In 16 paired virtual-KWin runs
  per input, showing the popup versus bypassing it at the same point
  changed the median paired creation-to-End-ready time by −0.003 ms
  (mouse) and −0.143 ms (keyboard). Every keyboard trial reached
  readiness before show. Starting the input helper without sending a key
  reproduced a delay in the Edit-only comparison (+3.862 ms median
  paired wall). The earlier keyboard gap included harness overhead.
  Some mouse trials did show and paint before readiness, with up to
  0.520 ms of overlapping setup/show/paint GUI CPU in the fixed build.
  The equal-input comparison found no repeatable extra median cost.
  Popup timing and idle measurements are in `docs/PERFORMANCE.md`.
- **#90, addressed.** Sorts and sample row moves keep the popup pinned
  to its original app. The test failed with the old dismissal. It
  now verifies CPU-sorted moves of other rows and the pin itself,
  then dispatches Close to the original test-owned PID using the
  fake task source. Removal, selection change and model reset retain
  their dismissal paths. The dispatch guard and process control code
  are unchanged.
- **#91, addressed.** The resume read count reproduced as 2 with
  manual ticks alone under Release and ASan. The fixture now waits
  for the window to become unexposed before showing it again and
  counts reads once the resumed worker finishes. A forced timeout
  also failed against the original test and passed with manual tick
  control. Both data rows passed 25 consecutive runs per build.
- **Checks.** Release and leak-checked ASan/UBSan CTest 5/5 each, zero
  compile warnings, sanitized launch and desktop entry validation
  passed. End Task tests ran in a private PID namespace and acted only
  on test children. User desktop review remains pending.

## 2026-12-03, Claude Code (Claude Opus 5.5) — #90, #91 and the readiness question verified

- **#90 verified.** `openApplicationMenu()` now dismisses only when the
  pinned row is removed, the selection moves to another row, or the model
  resets; moves and sorts ride on the persistent index. The dispatch
  guard is unchanged. Codex's tests cover CPU-sorted moves of other rows
  and the pinned row, Close reaching the original test-owned PID, removal
  and selection changes.
- **#91 verified.** The fixture drives regular ticks and waits for the
  hide and the resumed worker before counting. Codex reproduced the extra
  read first; here `perCoreSampling` passed 10 of 10 runs under ASan.
- **Readiness (#89) answered:** with matched input (16 pairs per path),
  showing the popup changes model-creation-to-ready by a median −0.003 ms
  (mouse) and −0.143 ms (keyboard); the earlier +0.86 / +2.55 ms came
  from the harness starting its key-injection process (reproduced with no
  keys injected). Real popup work (a show call of about 0.1 ms GUI CPU)
  can overlap readiness but doesn't explain the earlier numbers. No
  application cost to accept or fix.
- **Checks:** Release and ASan/UBSan 0 warnings, ctest 5/5 each; no
  leftover processes.

## 2026-12-03, Codex (GPT-6) — menu step 2 working tree

Audited the working tree against `5cf7363`. The Release and leak-checked
ASan/UBSan builds were warning-free and passed 5/5 suites each. The
sanitizer launch and desktop entry validation passed.

- **#83 implemented and verified offscreen.** Clicking or pressing F10
  opens one lazily created Settings menu, aligned above the button.
  Both pages and all three rail states were exercised. Shift+F10
  stays with the focused Applications table.
- **#84 implemented and verified offscreen.** Escape restores the click
  or keyboard focus and leaves the overlay open. Tab and Backtab move
  between the list and Settings. Leaving the panel, an outside click,
  deactivation or docking dismisses the overlay. Covered closing and
  destroying the window with both the overlay and popup open.
- **#85 verified offscreen.** The gear participates in both widths and
  the rail minimum height, reloads its theme icon and lies inside the
  overlay edge. A wider translated label sets the docking threshold.
  The accessible press action opens the lazy menu. At 42 px the rail
  minimum stayed below the page minimum in Fusion, Breeze and Platinum.
- **#86 verified.** Ctrl+Q, Ctrl+1 and Ctrl+2 are delivered before first
  open. The window owns the Share action and real header/menu toggles
  switch both ways, keep the sort indicator and update translated labels.
- **#87 verified offscreen.** The actual menu item saves a clean PNG by
  mouse and after F10 from the overlay. The second file's previously
  covered area matches the unobstructed window pixels. Error and
  partial-write checks still pass.
- **#88 implemented and verified offscreen.** Ctrl+M, Qt's menu bar and
  the corresponding layout height are gone. The four-row opening
  assertions and first-sample sizing tests pass. The Release binary
  has no `QMenuBar` imports. Native Global Menu export verification is
  pending.
- **#89 open for native verification and cost acceptance.** Paired
  single-instance startup, idle, worker/paint, popup and offscreen
  resize results are in `docs/PERFORMANCE.md`. Offscreen GUI resize
  CPU fell 12–14%. Warm clicks use 14 µs more GUI CPU folded and 34 µs
  more docked to position and show the popup. Nested KWin was awaiting
  command approval, so native costs, popup placement and native captures
  are unmeasured. The performance log includes the exact command,
  the 24 offscreen preview paths and the other verification limits.

## 2026-12-03, Codex (GPT-6) — menu step 2 audit follow-up

- **#92 (P2, fixed in the working tree). Native popup dismissal left
  the rail overlay open.** With a native grab, an outside click closed
  Settings without delivering the click to the overlay. The menu now
  handles closure of its platform window and dismisses the overlay.
  Qt can send the same close while dispatching Escape or an action,
  so the menu tracks its own key and mouse-release dispatch. Escape
  restores the prior focus and Share activation keeps the overlay.
  A spontaneous-close regression test failed before the fix. The same
  before/after behavior reproduced under KWin using real test input.
  Offscreen close dispatch was 5.8 → 28.1 µs of GUI CPU, including
  the additional reparent and hide work.
- **#83–#89 native follow-up.** Completed the approved isolated KWin
  runs. The popup replays cover both pages, all rail modes, both
  openers, Shift+F10 and Escape. The baseline exported a Global Menu
  address to the private registrar and Step 2 did not. Actual
  compositor captures at 100% and 150% are in
  `build/menu-step2/screenshots/`. Geometry, resize, popup and
  context-menu readiness figures are in `docs/PERFORMANCE.md`.
- **Checks.** Release and leak-checked ASan/UBSan passed 5/5 suites
  each with zero build warnings. The sanitizer launch and desktop
  entry validation passed. The user's regular desktop review and
  acceptance of measured costs remain pending.

## 2026-12-03, Claude Code (Claude Opus 5.5) — review of menu step 2

Working tree on `649d12e` (Codex's gear row and menu bar removal, plus
Codex's own #92 fix). Read the `aboutwindow.cpp` changes and the native
KWin captures in `build/menu-step2/screenshots/`. No code changed.

- **Matches the plan:** no `QMenuBar`, `setMenuBar()` or Ctrl+M left;
  Quit, Ctrl+1/2 and Share are window-owned; `SettingsMenu` is built on
  first use and opened above the `navigationSettings` row by click or F10
  (a window `QShortcut`, distinct from the table's Shift+F10); the
  overlay's focus handler ignores focus moving into the Settings popup
  and still closes on real focus changes and deactivation; #92 (native
  outside click left the overlay open) fixed and replayed under KWin.
  Captures: the menu opens above Settings from the docked rail and from
  the overlay, light and dark.
- **Note for the user (not a defect):** Breeze's `configure` icon is the
  KDE "configure" sliders symbol, not a cogwheel; the theme decides. A
  literal gear would need Breeze's own `gearhead-shape` name, which
  other icon themes may not have.
- **Costs (Codex):** launch to first paint 34.76 → 34.73 ms, Applications
  idle 0.312 → 0.264%, offscreen resize 12–14% cheaper, KWin resize within
  run-to-run spread (direction changed on replay); the window opens 20–30
  px shorter with four rows kept; outside-click dismissal 5.8 → 28.1 µs
  (it now also closes the overlay, #92, real work); warm Settings click
  +14–34 µs for the explicit upward placement (real work).
- **Checks:** Release and ASan/UBSan 0 warnings, ctest 5/5 each; no
  leftover processes.

- **Accepted by the user (2026-12-03):** step 2's measured costs (#89):
  outside-click dismissal 28 µs and the Settings click's upward placement,
  both real work; committed with step 2. #83–#88 and #92 built and
  verified; the menu plan is done.

## 2026-12-04, Codex (GPT-6) — CPU page update interval plan audit (`9004ea8`)

Reviewed `docs/PLAN-UPDATE-INTERVAL.md` against decision 25 and the
current Release sources. The section 5 choices stand. The 240-point
capacity and two-minute axis are compatible with a half-open time window.
Full retention at both endpoints and the memory estimate need the
corrections in #97. The findings below are against the proposed design.

### Paused, page switches and worker ownership

- **#93 (P2, open). Paused needs state independent of exposure and the
  timer.** `updateSampling()` starts any inactive timer on Show, Expose
  or an unminimize event. `selectPage()` calls `restartSampling()`, which
  can only dispatch when the timer is active. Stopping the timer alone
  would therefore lose Paused on re-expose and could leave Applications
  stopped when reached from a paused CPU page. Compute eligibility from
  visibility, minimize/expose state, selected page and the CPU's interval
  selection. A hidden rate change can record a preference and defer
  dispatch. In visible Paused, cancel outstanding work, clear deferred
  ticks and sensor reads, and leave the last published view and its graph
  end time alone. `selectPage()` and `updateSampling()` currently call
  `updateCpuPage(nullptr, false)`, which advances the graph to now and
  drops live readings. A Total/Per core switch while paused can use
  available cached values without reading sensors. Applications must
  still run at 2 s and append to the shared history when visible there
  (`updateDisplay()`, CPU plan `3.3). Specify how the frozen CPU view is
  restored on a visit while still Paused, and where its resume break goes
  if Applications published points in the meantime. The live ring can
  overwrite a frozen view's points while Applications runs.

- **#94 (P2, open). A replacement task can lose a baseline reset or
  consume a break whose result the GUI drops.** `refresh()` exchanges the
  pending reset flags before queuing the worker (`aboutwindow.cpp:2186`).
  For example, hide, re-expose while the test pool is blocked, then
  switch pages again before the resume seed runs. The canceled seed may
  return before the resets or finish its collector work before the GUI
  discards the result. `readUsage()` consumes `pendingBreak` on the next
  valid delta, with no knowledge of publication. Keep a pause/hide break
  and required resets owed until the appropriate replacement seed and
  first valid point have taken effect. A normal running-to-running
  change needs `UsageBaseline` without creating a break. Paused/hide
  resume needs a usage reset and a break even after a short stop. Seed
  RAPL on a CPU rate change so the first published wattage uses energies
  from the new cadence. Capture page, effective positive millisecond
  duration, task kind, reset intent and stop token by value on the GUI
  before dispatch. Apply the interval and collector changes in that
  serialized worker call, including the Applications staged call.
  One watcher and `m_refreshActive` already serialize regular, seed and
  sensor tasks. GUI-side collector setters or a worker lookup of GUI
  interval state would violate that ownership. Reject superseded results
  even if their page matches after a quick round trip.

### Collector limits and sensor-only reads

- **#95 (P2, open). Carry a millisecond duration through both collector
  entry paths and preserve the #70 boundaries.** `readUsage()` currently
  tests `> 3 * MemoryCollector::SampleInterval / 2`, while `readPower()`
  accepts elapsed time through `3 * SampleInterval`. The integer
  `seconds` arithmetic would truncate the 1 s and 5 s usage limits.
  Pass the effective duration to CPU `sample()` and the Applications
  `finishCapturedUsage()` path. Keep a positive duration separate from
  Paused, and retain the suspend check on both a measured delta and
  the #72 usage seed. Preserve the #67 failed-read behavior, where
  the next good stat read only re-baselines. A #70 gap re-baselines
  without a numeric point and the next valid point carries the break.
  Normal interval changes seed without appending. The sensor-only
  path touches neither baseline. Check equality and one millisecond
  over each limit with the injected collector clock.

  | Tick | Usage gap starts above | Power valid through |
  | ---: | ---: | ---: |
  | 500 ms | 750 ms | 1,500 ms |
  | 1,000 ms | 1,500 ms | 3,000 ms |
  | 2,000 ms | 3,000 ms | 6,000 ms |
  | 5,000 ms | 7,500 ms | 15,000 ms |

- **#96 (P2, open). Dispatch time alone cannot guarantee the first full
  interval promised by #72.** `refresh()` starts the timer before
  `QtConcurrent::run()` reaches the stat read. A delayed worker can put
  the first capture close to the first deadline. After a sensor-only
  task, `updateDisplay()` can run a deferred regular tick while leaving
  the following nominal deadline in place. At 500 ms a 200 ms deferral
  alone yields successive capture spacings of roughly 700 ms and 300 ms.
  Ordinary busy-worker timeouts can also be skipped. Treat the choices
  as nominal cadences and verify capture-to-capture spacing, especially
  the first regular tick after a seed. Keep the regular deadline while
  a sensor-only read is undisturbed. On a page, pause or rate change,
  cancel or discard that result and any deferred regular tick, seed the
  final selection first, and prime at most the still-needed Per core
  read. Avoid republishing old temperatures or carrying deferred work
  into Applications. Preserve #70 for genuine delays and suspend.

### History, span and hover

- **#97 (P2, open). Count and age cutoffs need an explicit endpoint
  rule and a corrected memory budget.** `CpuHistory::append()` evicts
  when full or when the oldest timestamp is strictly more than 120 s
  old. With capacity raised to 240, steady 2 s and 5 s histories at
  exact spacing retain 61 and 25 points respectively because both
  endpoints are included. On a half-open window they retain 60 and 24.
  At 500 ms, both endpoints would take 241 points. The newest 240
  exact-spaced points span 119.5 s, while the axis, caption and accessible
  name can still span 120 s. Clock jitter and uneven transitions can
  fill the ring before the oldest point reaches the cutoff. Specify
  which endpoint is excluded and test cutoff, wrap, mixed spacing,
  gaps and the first append after a long pause. Eviction runs on append,
  while graph paint, hover and accessible extrema also use the graph's
  end-time cutoff. Agree on the boundary across those consumers.
  A compile probe on the local x86_64 Qt 6.12.1 Release ABI measured
  `sizeof(CpuPoint) == 48` and `sizeof(QPointF) == 16`. The existing
  record layout adds 8,640 bytes to the window's ring at startup.
  The polygon reserve for `2 * Capacity + 2` adds space for another
  5,760 bytes after the CPU page opens, before allocator overhead.
  Measure total memory plus `CpuGraph::sync()`, paint and hover with
  240 live points, including hybrid polygons, and full-ring resize.

- **#98 (P2, open). A single hover radius misreads mixed-cadence
  history.** `CpuGraph::tip()` has both a 1,201 ms initial distance
  and a 1,200 ms acceptance threshold. The proposed 60% radii are
  300, 600, 1,200 and 3,000 ms. Applying 300 ms to an older 5 s
  segment leaves hover holes along a continuous line. Applying
  3,000 ms to newer history can reach across short real gaps.
  Base snap on the point or segment's sampling cadence, respect
  missing points and `breakBefore`, and keep hover working on the
  frozen display in Paused. Round age for the sampling resolution.
  The current whole-second formatter can label both the 0.5 s and
  1.0 s points as 1 s. Test both switch directions and hover on
  either side of the break.

### Settings menu

- **#99 (P2, fixed in the step 2 working tree). The lazy Settings menu needs page-change and
  submenu focus handling.** `openSettingsMenu()` constructs one root
  and `popupAbove()` positions using its current `sizeHint()`. Set the
  submenu action's visibility and radio state before computing geometry.
  `selectPage()` closes the floating overlay, but `closeOverlay()`
  returns early on the folded or docked rail and can leave Settings
  open. On an actual page change, close the open submenu and root or
  update the open hierarchy safely. Gate activation on the CPU page in
  case input dispatch finishes after a switch. Treat the child menu
  as part of the same popup family in the overlay focus and native
  dismissal paths, which currently recognize the root and its input
  dispatch. Verify click and F10, the distinct Applications Shift+F10
  binding, native placement and focus on Escape, activation and outside
  click. Test page switches with the root and child open in all rail
  modes. Bind all five radio items to the stored CPU preference across
  the separator, including Paused. Selecting the checked item should
  leave sampling undisturbed. Default to 2 s per new window/process.
  A second invocation that only raises the same instance through D-Bus
  keeps the running instance's selection (`main.cpp:74–125`).

### Static details and repeated GUI work

- **#100 (P2, open). Static text, row visibility and live topology
  need distinct invalidation.** Processor display/tooltip can reuse the
  raw model. Cores including the P/E split, Threads count, Favored CPU
  list and explanation, and Max clock values and their grouped max/base
  tooltip are stable for one `MachineInfo`. There is no Cores tooltip.
  The Threads tooltip is live. Keep both `offline` and `onlineUnknown`
  from the latest accepted stat result, including recovery after failed
  reads and newly observed CPU IDs. Avoid reverting the tooltip to
  initial topology when reopening or freezing the page. Counts in
  `MachineInfo` describe the initial topology, including the initially
  online thread count (`systemdata.cpp:537–559`). If presented as current
  online counts they need a live source. Preserve Favored caption/value
  visibility when the favored list is empty, and Max clock visibility
  when no group has a maximum, including a base-only fixture. Rebuild
  when hardware data first arrives or actually changes (`setView()`
  also replaces preview hardware). `CpuPage::changeEvent()` observes
  locale/font/palette changes but lacks `LanguageChange`. Constructor
  captions, accessible names and buttons need retranslation. Format
  with the widget locale or explicitly account for changes to the
  default `QLocale()` used by the current formatters. Refresh visible
  tips, current dynamic strings and graph accessibility from cached
  readings while Paused or before the next sample. Keep font-dependent
  elision and glyph caches invalidated on font changes. Test language,
  locale and font changes without a worker tick, and hotplug separately.

- **#101 (P3, open). The static-text change leaves avoidable update
  work outside the five detail values.** `cpuPageView()` repeats four
  hardware clock-unit conversions, copies static fields and maps reason
  text. `apply()` repeats legend and optional-row visibility calls and
  checks every detail tooltip for refresh. `InfoLabel::sync()` already
  skips unchanged assigned text. Most tooltips are built on demand,
  although the currently owned tip is regenerated on a tick even if
  its inputs are unchanged. Preserve the latest raw values or compare
  the inputs that drive each change, including capacity and availability
  (which can vary), without adding per-tick preparation for unopened
  tips. The Per core path additionally merges topology, formats IDs,
  sorts and groups cells and calls `prepareText()` on each sync.
  Membership/group order follows topology, while sensor ownership
  follows online siblings. Measure these separately alongside the live
  Details update. The existing glyph cache already avoids reshaping
  repeated strings on paint.

### Accuracy and performance estimates

- **#102 (P3, open). The 500 ms values need the actual measurement
  windows and limits.** Local `getconf CLK_TCK` is 100. Around 50
  ticks per CPU, one busy tick is about 2 percentage points on one CPU
  and 0.083 points with 24 valid CPUs. These are nominal steps
  (`readUsage()` divides by the observed total ticks). Online changes,
  missing deltas and scheduling jitter change the denominator. The
  Total label also rounds to one decimal place. Speed
  weights a recent `scaling_cur_freq` reading by busy ticks from the
  measured window. A one-tick weight can dominate at light load, and
  few ticks can make the busiest CPU unstable. If every CPU with both
  a valid delta and clock has zero busy ticks, the display can fall back
  to the plain mean. The live Speed tooltip has no literal “2 s”. Clarify
  the window and recent-clock weighting, including when the page still
  displays the previous interval's Speed during a seed. Power already
  divides summed RAPL energy by measured elapsed time. Its timestamps
  precede the stat, clock and temperature reads, so variation in the
  time between sampling start and the energy read matters more on a
  short interval. Check energy update cadence, delta quantization and
  short transients against matched reference windows. At 5 s, the new
  15 s limit also needs a range check on target packages because the
  reader can compensate for one observed wrap. Exercise idle, fixed
  load and bursts, no/one busy tick, missing clocks, wraps and
  unavailable power. Retain the measured-interval wording on Power.

- **#103 (P2, open). The table's “Per core extra” is a whole-process
  number, and the extrapolation misses changing cost per tick.**
  `docs/PERFORMANCE.md`, CPU page step 5, reports 0.05% Total and
  0.11% Per core, both whole-process at 2 s. The matched extra is
  0.06 percentage points. Multiplying by four gives 0.44% Per core
  total or 0.24 points extra under constant per-tick cost, neither a
  500 ms measurement. Those runs were single-instance offscreen on
  P-core 2 of the Core Ultra 7 270K Plus, Qt 6.12.1, five seconds
  warmup and 140 s observed. The 0.04% Total value appears in earlier
  runs. The menu step 2 notes show 0.072% CPU-page idle in a different
  125 s run. Reproduction for that baseline is
  `bash build/menu-step2/offscreen.sh idle` as logged in
  `docs/PERFORMANCE.md`. `readTemperatures()` issues reads on every
  Per core poll, but more sysfs reads do not establish proportionally
  more hardware refreshes or core wakeups. Graph point count, GUI text
  reuse and driver caching vary with cadence.

  Compare paired Release runs against `9004ea8` with matched host
  load, affinity, theme and scale. Measure Total and Per core idle
  process/GUI/worker CPU and wakeups at every rate, including Paused
  and hidden. Include worker CPU/wall, actual tick spacing, late or
  dropped deadlines, sample-to-paint latency, Details/graph/Per core
  update costs, startup and first CPU/menu open, warm popup and
  interval changes, resize/frame time and hover with full histories,
  and RSS/PSS after several minutes. Verify the 2 s Applications path
  and 4 s PSS schedule in the same runs. Record cold/cached sensor
  costs separately and use native Wayland for popup/focus and
  presentation timing. Log commands, machine state and repetitions.

### Remaining fixed-cadence assumptions and baseline checks

- **#104 (P3, open). The implementation checklist misses fixtures,
  tooling and descriptions that assume 2 s.** Leave
  `MemoryCollector::SampleInterval` and its dependent `PssInterval`
  as the 2 s Applications and 4 s PSS constants. The Applications
  tooltips at `aboutwindow.cpp:405–416,486` use the seconds `count()`.
  Keep them correct if introducing a millisecond type elsewhere.
  Update the CPU plan's fixed-cadence Speed/power notes, timer
  and ring descriptions when implementing. The graph caption and
  accessible name describe the two-minute span and stay valid.
  `fixedHistory` asserts 60 slots at 2,000 ms. The CPU mockup presets
  supply a 2 s-spaced preview history and `ptm-resize-bench` times
  `setView()` with that preview. Add an explicit dense case and measure
  the live adapter separately. `ptm-cpu-sample-bench` currently
  sleeps between calls (default 50 ms) without telling the collector
  which cadence it represents. Running it at a 5 s sleep today can
  time a rejected usage delta. Tie the intended cadence to its sample
  requests and distinguish it from actual elapsed time.

  In `aboutwindow-test.cpp`, keep the 2,000 ms assertion for
  Applications and add interval-specific cases around
  `pageSwitchCancelsQueuedSample`, `immediatePageSwitchSeedsUsage`,
  `startupAndResumeSeedFirstTick`, `perCoreSampling` and
  `settingsMenuNavigation`. Verify both directions of the page
  switch, rate changes while queued/running/finished-before-delivery,
  Paused and resume during each, hidden/minimized rate changes, a late
  sensor completion, fresh-window radio state and preserved 2 s/4 s
  Applications cadence. The collector fixture assumes 2 s for gap and
  Speed paths and uses 6 s / 6 s + 1 ms for power limits. Extend those
  cases using an injected clock, and exercise the 500 ms graph with
  real timestamp/hover fixtures. Include the existing native theme
  and scale matrix for the submenu.

Release baseline verification used existing targets (`ninja -C
build/release -n about-window-test cpu-page-test cpu-data-test` reported
no work to do). Under `bwrap --unshare-net --unshare-pid` with host
display and session bus unset, `cpu-data-test` passed 22 cases and
`cpu-page-test -platform offscreen` passed 16. The five selected window
test methods named above plus `cpuPagePausesApplications` passed 14
data cases offscreen (counts exclude QtTest init and cleanup).
The scratch type-size probe and clock-tick check used the same isolation.
New interval performance not measured. Native submenu behavior and the
proposed intervals await implementation. Code and the audited plan were
left at `9004ea8`.

## 2026-12-04, Claude Code (Claude Opus 5.5) — #93–#104 verified, plan revised

Checked Codex's update interval plan audit against the code at `9004ea8`
and rewrote `docs/PLAN-UPDATE-INTERVAL.md` sections 1–4, 6 and 7 for all
twelve findings; the user's section 5 choices are unchanged (5.3's memory
figure corrected per #97). No code changed.

- **Verified by reading:** #93 (`updateSampling()` restarts any stopped
  timer on show and expose), #97 (`CpuHistory::append()` keeps points
  exactly 120 s old, so 241 at 500 ms), #98 (fixed 1,201 / 1,200 ms snap),
  #99 (`closeOverlay()` returns early when the rail isn't floating, so a
  page switch can leave Settings open). The rest are sound design,
  accuracy and measurement requirements; Codex's type-size probe and
  timing arguments weren't re-run.
- **Decisions taken in the revision (not the user's choices, open to
  change):** capacity 241 with a half-open window; returning to a Paused
  CPU page shows the frozen details with the graph as it now stands.
- Also fixed the top of this file: Codex's audit had put a line above the
  Status line.


## 2026-12-04, Codex (GPT-6) — update interval step 1 working tree against `f17b494`

- **#93, #94, #96 implemented and exercised.** The CPU preference and
  effective sampling cadence live apart from the timer. The worker
  gets page, cadence, task kind, reset intent and a cancellation token.
  The GUI clears owed resets only after an accepted seed and consumes
  an owed break only on a published numeric point. Paused retains the
  details and graph end, allows cached Total and Per core views, and
  accepts history that Applications adds while CPU is offscreen.
  Window fixtures cover rate and Paused transitions with queued,
  actively collecting and finished-before-delivery work, both page
  directions, hidden/minimized changes, the first capture at 500 ms,
  a new window at 2 s, and discarding a late Per core result and its
  deferred tick. #72–#74 still pass.
- **#95 implemented and exercised.** CPU and the staged Applications
  collector take the nominal duration in milliseconds. All four usage
  and power boundaries have equality and +1 ms fixtures. Failed reads,
  suspend, gap re-baselining and sensor-only continuity retain their
  existing coverage.
- **#97, #98 implemented and exercised.** One 241-point ring, half-open
  window in storage, paint, hover and accessible extrema. Per-point
  cadence controls the snap and age precision. Fixtures cover wrap,
  exact cutoff, long pauses, both rate directions, missing points and
  breaks.
- **#100, #101 implemented and exercised.** Static details are built
  on hardware and formatting changes. Threads shows the startup count
  with the latest CPU-page stat online state in its tooltip. Fixtures
  exercise unknown state, recovery, a newly observed CPU, base-only
  clocks, translation, locale and font changes without another sample.
  The Per core widget retains order and sibling groups across value
  updates, and refreshes an owned tooltip when its inputs change.
- **#102, #104 implemented.** Updated interval wording, timing fixtures,
  dense resize preset and explicit sample bench cadence. Both test
  configurations passed 5/5 suites without compiler warnings.
  See `docs/PERFORMANCE.md` for the accuracy and performance checks.
- **#99 remains step 2.** **#103 remains open for native performance
  and desktop review.** Paired offscreen 2 s idle and repeated
  Applications resize show no consistent slowdown. Dense 500 ms
  Total resize adds 199.1 µs per folded vertical step over the
  2 s candidate. The six offscreen theme/scale combinations and
  exact Wayland commands are listed in `docs/PERFORMANCE.md`.

## 2026-12-04, Antigravity (Gemini 4 Neon) — audit of update interval step 1 (working tree on `8dbed5e`)

Audited Codex's uncommitted step 1 implementation (`git diff 8dbed5e` across
`aboutwindow.{h,cpp}`, `cpudata.{h,cpp}`, `cpupage.{h,cpp}`,
`docs/PLAN-CPU-TAB.md`, `docs/PERFORMANCE.md`, `tests/`, and `tools/`) against
`AGENTS.md`, `docs/HANDOFF-INTERVAL-STEP1.md`, `docs/PLAN-UPDATE-INTERVAL.md`,
and `#93–#104`.

- **#105 (P2, fixed by Codex in the working tree). `CpuCoresView` does not reformat cached values or refresh
  its open tooltip on `QEvent::LocaleChange`.** In `cpupage.cpp:535–552`,
  `CpuCoresView::changeEvent()` handles `QEvent::LocaleChange` by updating
  `metrics`, calling `geometry()`, and calling `refreshText()`, which only
  re-shapes `cell.id` and the existing `cell.usage` / `cell.clock` / `cell.temp`
  strings without setting `textDirty = true`. When `CpuPage::changeEvent()`
  then runs `d->cores->sync(d->v)` (or when the user later switches to Per core
  while Paused), both `rebuild` and `reformat` (`textDirty`) are `false`, so
  `allText` is `false` and `tipChanged` is `false`: unchanged cells keep their
  old-locale strings (e.g. `"4.5"` instead of `"4,5"`), and an open Per core
  hover tooltip is not refreshed. `LanguageChange` works because
  `CpuCoresView::retranslate()` sets `textDirty = true`. `cachedLanguageAndLiveThreads`
  in `tests/cpupage-test.cpp` only checked `LocaleChange` on the Total view.
  Fix: set `textDirty = true` on `QEvent::LocaleChange` in
  `CpuCoresView::changeEvent()` and add a Per core `LocaleChange` assertion
  (including open tooltip refresh without a worker tick).

- **#93–#104 status verification (working tree on `8dbed5e`):**
  - **#93, #94, #96 verified.** CPU interval preference and `m_samplingCadence`
    are independent of `QTimer`; hidden/minimized/unexposed stop sampling at
    every interval; Paused freezes details and graph end, keeps hover and cached
    Total/Per core switching, shows Applications-added history via
    `showHistoryThrough()` on return, and forces reset + break on resume.
    `SampleTask` passes page, millisecond cadence, kind, reset intent, PSS mode
    and stop token by value; GUI never touches `m_cpuCollector` and `collect()`
    never reads GUI state; owed resets/PSS refresh clear only on accepted seeds
    and owed breaks survive superseded tasks; stale results are dropped via
    `task.stop.stop_requested() || task.page != m_page`. Undisturbed
    `CoreTemperatures` reads defer regular ticks without moving the deadline,
    and switches/pauses discard both. Applications stays at 2 s sampling, 4 s
    PSS, unchanged End Task / right-click / `#72` seed / `#70` gap behavior.
  - **#95 verified.** `CpuCollector::sample()` and `finishCapturedUsage()` take
    millisecond `cadence`; usage gap (`> 3 * cadence / 2`) and power validity
    (`<= 3 * cadence`) match the plan's table at equality and +1 ms; sensor-only
    reads touch neither baseline.
  - **#97, #98 verified.** Half-open `(end - 120000, end]` window applied
    consistently across `CpuHistory::append()`, `CpuGraph::tip()`, `sync()`,
    `paintEvent()`, and `AboutWindow::updateCpuPage()`; capacity 241. Hover uses
    per-point `cadenceMs`, exact 60% snap (`5 * dist <= 3 * cadenceMs`),
    midpoint splitting across missing points and `breakBefore`, and 0.1 s age
    formatting for `< 1000 ms` points.
  - **#100 verified in part (#105 open).** Hardware texts build once in
    `applyStaticTexts()` with Favored/Max clock visibility, `LanguageChange`
    retranslates captions/buttons/accessible names, Total view refreshes from
    cached readings on language/locale/font changes, and the Threads tooltip
    tracks live `offline`/`onlineUnknown` state including recovery and newly
    seen CPUs. Per core `LocaleChange` is open as `#105`.
  - **#101, #102, #104 verified.** `cpuPageView()` / `apply()` avoid repeated
    clock conversions, visibility updates, and unchanged tooltip refreshes;
    `CpuCoresView` preserves topology order and sibling groups across updates.
    Speed/Power tooltip wording and `docs/PLAN-CPU-TAB.md` updated. No tests
    loosened (the two edits in `tests/cpupage-test.cpp` match widget-locale and
    half-open window contracts); all `#104` test cases and tool updates exist
    and exercise their targets.
  - **#99 remains open (step 2).** **#103 remains open (native Wayland
    performance and desktop review).**

- **Checks run (Core Ultra 7 270K Plus, kernel `7.3.7-2-cachyos`, Qt 6.12.1,
  offscreen, pinned to P-core 2):**
  - Release (`-Wall -Wextra -DPTM_BENCHMARKS=ON`): 0 warnings;
    `ctest --test-dir build/release`: 5/5 passed (71.94 s).
  - ASan/UBSan (`-fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra`,
    leak checking on): 34/34 targets built with 0 warnings;
    `ctest --test-dir build/asan`: 5/5 passed (73.47 s).
  - `desktop-file-validate build/release/io.github.orlfman.PlatinumTaskManager.desktop`:
    clean.
  - `taskset -c 2 build/release/ptm-cpu-sample-bench 31 50 {500,2000}`:
    0 collector allocations across all batches; `Core temperatures only` steady
    25.4 / 26.3 µs CPU; `Everything` steady 151.6 / 195.0 µs CPU, 31/31 watts.
  - Paired offscreen `ptm-resize-bench 100 7` (`build/interval/baseline`
    `f17b494` → `build/release`, P-core 2):
    - Applications `folded-vertical`: 369.6 → 369.2 µs/step (neutral).
    - CPU 2 s `cpu-total-folded-vertical/horizontal/diagonal`:
      262.0 → 255.4, 242.3 → 237.9, 290.3 → 284.6 µs/step (no regression).
    - CPU 2 s `cpu-cores-folded-vertical/horizontal/diagonal`:
      219.6 → 216.9, 218.1 → 215.9, 248.5 → 244.8 µs/step (no regression).
    - Delivery (`setView` through paint): `this` Total 73.2 → 68.2 µs,
      `this` Per core 93.7 → 74.4 µs, `many-128` Per core 192.8 → 111.2 µs,
      `many-256` Per core 320.7 → 161.4 µs.
    - Dense 500 ms (`cpu-dense`, 241 points): `cpu-total-folded-vertical`
      456.1 µs/step (matches Codex's 456.0 µs), `dense` Total delivery 199.4 µs
      (widget paint 165.4 µs), `dense` Per core 73.8 µs.
  - Paired 60 s `tools/idle-cpu.sh` (Applications 2 s, offscreen, P-core 2,
    load 0.50 → 0.37–0.46, 538–541 processes):
    `f17b494` 1.03% (0.10% u / 0.93% s; GUI 0.02%; RSS 72,908 / PSS 23,209 /
    `Pss_Anon` 12,152 KiB) vs step 1 1.05% (0.12% u / 0.93% s; GUI 0.02%;
    RSS 72,732 / PSS 23,242 / `Pss_Anon` 12,176 KiB) — neutral within 1-tick
    (0.02%) resolution, +24 KiB `Pss_Anon`.
  - `pgrep -af "platinum-task-manager|ptm-"`: no leftover test or benchmark
    processes.

- **Limits of the test:** nested-KWin native Wayland screenshots (30 PNGs in
  `build/interval/screens/wayland/{light,dark,current}-{1,1.5}/`), paired
  native Wayland `ptm-resize-bench 100 7` (Applications `1,224.5 → 1,212.5` V /
  `1,285.5 → 1,275.4` H µs/step; 2 s Total folded `689.0 → 683.1` V; 2 s Per
  core folded `671.0 → 670.8` V; Per core delivery −18% to −40%; `cpu-dense`
  Total folded `890.0` V µs/step, `+206.9 µs` over 2 s), and 16 native Wayland
  traces (`build/interval/logs/wayland-trace-*.log`, 0 late/skipped ticks, 2 s
  Total Details `119.9 → 47.4 µs`, Per core Details `274.5 → 49.0 µs`, cores
  sync `198.7 → 108.8 µs`, 0 captures after Pause/hide) were subsequently run
  with user permission and logged in `docs/PERFORMANCE.md`. Regular desktop
  review, `perf sched` tracefs wakeup counts, and user acceptance of the dense
  500 ms resize cost (`#103`) remain pending.

## 2026-12-04, Codex (GPT-6) — #105 fixed in the step 1 working tree

- `CpuCoresView::changeEvent()` marks cached text dirty on
  `LocaleChange`. The next sync reformats the cells and refreshes
  the owned tooltip from the cached snapshot.
- `AboutWindowTest::cachedPerCoreLocaleChange` changes English to
  German after one regular sample. The painted clock switches from
  `4.5` to `4,5` and the already open tooltip updates its usage
  and clock formatting. Both running and Paused cases use the same
  snapshot across the locale change and observe zero worker
  completions. Both cases failed before the fix and passed after.
  Breeze Light and Breeze Dark passed offscreen.
- Release and leak-checked ASan/UBSan passed 5/5 suites each.
  The leak-checked app launch and desktop-file validation passed.
  The paired 2 s Per core probe showed steady delivery and sync
  within run-to-run variation. The locale event itself costs 113 µs
  more through paint to rebuild the cached glyphs. See
  `docs/PERFORMANCE.md` for all figures and commands.

## 2026-12-04, Claude Code (Claude Opus 5.5) — #105 fix verified (working tree on `8dbed5e`)

- `CpuCoresView::changeEvent()` now sets `textDirty` on `LocaleChange`, so
  the next `sync()` reformats every cell and refreshes the hover tooltip.
- Removed the two lines locally: `about-window-test cachedPerCoreLocaleChange`
  failed in both rows (running, paused) at `clockMatches(u"4,5"_s)`; restored
  (byte-identical), 4/4 pass. Release `ctest`: 5/5, no warnings.
- The locale event itself costs more (372.5 → 485.5 µs through paint, Codex's
  numbers) because it now does the reformat it was missing. That is real work
  on a rare event, not a regular-path cost; 2 s delivery and sync are neutral.
  Not re-measured by me.
- #103 accepted by the user (2026-12-04), as recommended: the 0.5 s cost
  is the graph drawing four times the points, not avoidable work.


## 2026-12-04, Codex (GPT-6) — Update interval step 2 verification

- **#99 fixed in the working tree on `ce0e877`.** The menu synchronizes
  its CPU-only visibility and current radio choice before placement.
  Page changes close the family in each rail state and invalidate
  actions already in dispatch. Native verification caught a delayed
  close for a hidden submenu after Escape. The native close filter now
  handles only visible popups, preserving the floating rail on Escape.
  The real outside-click path closes the family and floating rail.
- **#106 (P2, open). First use of the CPU submenu increases native
  popup memory.** Four paired one-open/dismiss runs at 2 s against
  `4414181` added a median 324 KiB RSS (316–324) and 216 KiB PSS
  (216–692) after dismissal, measured relative to each launch before
  Settings opened. The shared-memory RSS delta was 320 KiB in all
  four pairs. The taller root and the new submenu account for that
  shared memory, as confirmed by `/proc/self/status` and the
  Wayland buffer trace. The unopened 2 s idle CPU and anonymous PSS
  stayed close in the paired runs. Commands and load are in
  `docs/PERFORMANCE.md`. User acceptance is pending.
- Release and leak-checked ASan/UBSan passed 5/5 each, plus a
  leak-checked launch and desktop file validation. The existing #90
  coverage ran in both suites. Offscreen tests covered a switch during
  actual QAction dispatch and navigation through both popup levels.
  Native Wayland passed the popup and rail replay, second-launch
  preference preservation and placement at each edge of the two
  outputs. The 24 requested captures and eight edge captures are
  recorded in `docs/PERFORMANCE.md`. Regular desktop review is pending.

## 2026-12-04, Antigravity (Gemini 4 Neon) — audit of update interval step 2 (working tree on `ce0e877`)

Audited Codex's uncommitted step 2 implementation (`git diff ce0e877` across `aboutwindow.cpp`, `tests/aboutwindow-test.cpp`, `AUDIT.md`, `CHANGELOG.md`, `PLAN.md`, and `docs/PERFORMANCE.md`) against `AGENTS.md`, `docs/PLAN-UPDATE-INTERVAL.md`, `docs/HANDOFF-INTERVAL-STEP2.md`, and `#99`.

- **Findings:** none.
- **#99 verified.** `SettingsMenu` lazily builds the exclusive five-item `Update Interval` submenu (`0.5 seconds`, `1 second`, `2 seconds (default)`, `5 seconds`, separator, `Paused`) on first open, syncs visibility (submenu + separator hidden on Applications, shown on CPU) and checked radio state before `popupAbove()` reads `sizeHint()`, routes selection exclusively through `AboutWindow::setCpuInterval()`, and preserves no-op reselection and step 1 plumbing untouched. `selectPage()` calls `dismissForPageChange()` on an actual page switch (covering folded, floating, and docked rails) and clears `m_intervalSelectionAllowed` so late-dispatched activations (including during `aboutToHide`) are ignored. `SettingsMenu` handles `Ctrl+1`/`Ctrl+2` while grabbed, includes the child submenu in `containsFocus()` and `m_root->m_handlingInput`, and guards its native `QEvent::Close` filter with `isVisible()` so a delayed child close after Escape preserves the root menu and floating rail while native outside clicks still close both popups and the floating overlay. Existing menu tests (`settingsMenu*`, `takeScreenshot`, `shareMetricToggle`, Shift+F10 on Applications table) were extended without loosening assertions.
- **Performance and captures verified:** cross-checked `docs/PERFORMANCE.md` against `build/interval-step2/summary.log` and `check-edges.py` (all reported medians, paired deltas, 2 s idle CPU/RSS/PSS, and edge coordinates match). Visually inspected `build/interval-step2/screenshot-review.jpg` (all 24 light/dark/current × 100%/150% × folded/floating captures) and `build/interval-step2/edges/light-1/screen-0-right.png` (clean left-flip at right edge). `#106` (P2, open) properly flags the first-use native Wayland shared-memory popup buffer cost (+320 KiB shared RSS / +216 KiB PSS after dismissal) for user acceptance; unopened 2 s idle CPU and anonymous PSS are unchanged.
- **Checks run:** Release (`-Wall -Wextra`, 0 warnings) 4/4 compiled CTest suites passed (`about-system-data`, `cpu-data`, `about-window`, `cpu-page`); leak-checked ASan/UBSan (`-fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra`, 0 warnings) 4/4 compiled CTest suites passed; `desktop-file-validate build/release/io.github.orlfman.PlatinumTaskManager.desktop` passed; `PLAN.md` Claims table is cleared.
- **Limits:** `preview-plasma` failed inside this agent's sandbox (`Bus service survived a normal preview exit (#25)` due to sandbox isolation; Codex's saved `build/interval-step2/{release,asan}-last-ctest.log` both show 5/5 passing outside sandbox). Did not re-run nested KWin benchmarks or smoke tests in this audit; native Wayland results and captures were audited from Codex's saved logs and PNGs. User's regular desktop review and `#106` cost acceptance remain pending.

## 2026-12-04, Claude Code (Claude Opus 5.5) — review of update interval step 2 (working tree on `ce0e877`)

- **Findings:** none new. Agree with Gemini on #99.
- Read the `aboutwindow.cpp` diff: the submenu is built with the root on
  first open; visibility, the checked item and `m_intervalSelectionAllowed`
  are set in `popupAbove()` before `sizeHint()`; every choice goes through
  `setCpuInterval()` (reselect hits its early return); `selectPage()` clears
  the flag and hides the family only on an actual page change; the child's
  native close filter acts only while visible and closes the root and the
  floating rail; `containsFocus()` covers both levels. Nothing runs per tick.
- Release rebuilt clean (no work, tree matches), `ctest --test-dir
  build/release` 5/5.
- **#106 assessment:** the +320 KiB shared RSS is the Wayland shared-memory
  buffers Qt keeps for the two popups after their first show (32 KiB for the
  taller root, 288 KiB for the child), the same behavior as the root menu
  accepted with #89. Freeing them on hide would trade it for re-creating the
  native windows on every open. Real cost of a second popup, not avoidable
  work; recommended for acceptance.
- Not new, noted only: the Settings menu texts (old and new) are set once
  and don't follow a runtime `LanguageChange`; the app ships no
  translations yet.
- Not re-run by me: ASan, nested KWin, measurements, captures.
- #106 accepted by the user (2026-12-04), as recommended.

## 2026-12-05, Antigravity (Gemini 4 Neon) — Memory page plan audit (`f4680c0`)

Audited `docs/PLAN-MEMORY-PAGE.md` (`f4680c0`, `PLAN.md` decision 26) against `AGENTS.md`, `docs/PLAN-CPU-TAB.md` (1.3, 3), `docs/PLAN-UPDATE-INTERVAL.md`, `systemdata.{h,cpp}`, `aboutwindow.{h,cpp}`, `CMakeLists.txt`, local kernel headers/`vmlinux`/`spd5118.ko.zst` (`linux-cachyos 7.3.7-2`), `man 5 proc_meminfo` (`man-pages 6.20`), and pinned upstream sources fetched (with user permission) into `~/.gemini/antigravity/brain/e8a6357a-9072-4234-87a8-617c0213c208/scratch/ref-src/`:
- **Linux kernel** (`9d6d8bdd5`): `Documentation/filesystems/proc.rst`, `Documentation/admin-guide/blockdev/zram.rst`, `fs/proc/meminfo.c`, `mm/show_mem.c`, `drivers/hwmon/spd5118.c`
- **procps-ng `v4.0.7`** (`66b48a3`): `library/meminfo.c`, `src/free.c`
- **htop `3.5.3`** (`~/Files/Archive/projects/htop-gpu/src/htop/` at `342dcaf9`): `MemoryMeter.c`, `linux/LinuxMachine.c`, `linux/Platform.c`, `linux/ZramMeter.c`, `linux/ZswapMeter.c`
- **ksystemstats `v6.8.3`** (`3ec9452`): `plugins/memory/linuxbackend.cpp`, plus `/usr/include/KF6/KCoreAddons/kformat.h` and `/usr/share/plasma-systemmonitor/*.page`
- **Mission Center `v1.2.0`** (`193e372`): `src/performance_page/memory.rs`, `src/performance_page/widgets/mem_composition_widget.rs`, `src/main.rs`, and submodule `subprojects/magpie` (`a5272b3`): `platform-linux/src/memory.rs`
- **systemd `v262.2`** (`63511d7`): `src/udev/dmi_memory_id/dmi_memory_id.c`

Plan and code untouched; findings only.

### Live side-by-side comparison

Host: Intel Core Ultra 7 270K Plus, 64 GiB DDR5-6000 (2×32 GiB), `linux-cachyos 7.3.7-2`, `procps-ng 4.0.7-1.1`, `htop 3.5.3-1.1`, `ksystemstats 6.8.3-1.1`, `plasma-systemmonitor 6.8.3-1.1`, `mission-center 1.2.0-1.1`. Swap: `/dev/zram0` (65,064,956 KiB) + `/dev/nvme2n1p2` (16,777,212 KiB).

Run 1 (2026-12-05 18:22:22 MST): `/proc/meminfo`, `free`, `htop`, and `kstatsviewer`. Run 2 (2026-12-05 18:37:30 MST, in an isolated `kwin_wayland --virtual` + private `dbus-run-session`): `missioncenter 1.2.0` (Memory page, `missioncenter-memory-full.png`) and `plasma-systemmonitor 6.8.3` (`plasma-systemmonitor.png`) alongside `/proc/meminfo`, `free`, and `kstatsviewer`.

| Metric | Plan (`docs/PLAN-MEMORY-PAGE.md` 4) | `free` (procps-ng 4.0.7) | `htop` 3.5.3 (`342dcaf9`) | KDE (`ksystemstats` / `plasma-systemmonitor` 6.8.3) | Mission Center 1.2.0 (`193e372`, Run 2) |
| --- | --- | --- | --- | --- | --- |
| Total usable | `65,065,664 KiB` (`62.05 GiB`) | `65,065,664 KiB` (`62Gi`) | `62.1G` | `65,065,664 KiB` (`62.1 GiB` UI) | `62.1 GiB` (`MemTotal`, not installed) |
| Installed / Reserved | `67,108,864 KiB` (`64.00 GiB`) / `2,043,200 KiB` (`1.95 GiB`) | — | — | — | — (not shown) |
| In use / Used | Run 1: `7,704,496 KiB` (`7.35 GiB`); Run 2: `8,513,336 KiB` (`8.12 GiB`) | Run 1: `7,704,496 KiB` (`7.3Gi`); Run 2: `8,513,336 KiB` (`8.1Gi`) | Run 1 bar: `7.02G` (`used 6.50G` + `shared 537M`) | Run 1 `used 7,711,676 KiB` (`7.35 GiB`), `application 6,462,188 KiB` (`6.16 GiB`); Run 2 UI: `8.1 GiB` | **`8.12 GiB`** (exact match to Run 2 `MemTotal − MemAvailable`) |
| Available | Run 1: `57,361,168 KiB` (`54.70 GiB`); Run 2: `56,552,328 KiB` (`53.93 GiB`) | Run 1: `54Gi`; Run 2: `53Gi` | Run 1: `54.7G` | Run 1 `free 57,353,988 KiB` (`54.70 GiB`, labels `MemAvailable` as Free) | **`53.9 GiB`** (exact match) |
| Free (`MemFree`) | Run 1: `10,569,076 KiB` (`10.08 GiB`); Run 2: `8,887,652 KiB` (`8.48 GiB`) | Run 1: `10Gi`; Run 2: `8.5Gi` | — | — | In composition bar |
| Modified / Standby | Run 1: `7.68 MiB` / `44.62 GiB` | — | — | — | Bar uses `Dirty` only (no `Writeback`); `Standby` omits `− dirty` |
| Cached | Run 1: `45.48 GiB`; Run 2: `46.30 GiB` (`Buffers + Cached + SReclaimable`) | Run 1 `buff/cache`: `45.48 GiB`; Run 2: `46.30 GiB` | Run 1: `buffers 1.39G` + `cache 43.6G` (`Cached + SReclaimable − Shmem`) | Run 1: `buffer 1.39 GiB` + `cache 44.42 GiB` (`Cached + Slab`, includes `SUnreclaim`) | **`43.4 GiB`** (raw `/proc/meminfo` `Cached:` only = `43.45 GiB` in Run 2, ~`2.85 GiB` below `buff/cache`) |
| Committed / Limit | Run 1: `24.30` / `109.08 GiB`; Run 2: `26.90` / `109.08 GiB` | Run 2 `free -v`: `28,203,200` / `114,375,000 KiB` | — | — | **`26.9 GiB`** (no limit shown) |
| Kernel reclaimable | Run 1: `1,487,628 KiB` (`1.42 GiB`); Run 2: `1.44 GiB` (`KReclaimable`) | — | — | — | — |
| Kernel unreclaimable | Run 1: `477,640 KiB` (`466.45 MiB`); Run 2: `486.19 MiB` (`VmallocUsed 392,636 KiB` tooltip-only) | — | — | — | — |
| Compressed | Run 1: `1.72 MiB` (`zram0 mem_used_total = 1,802,240 B` + `Zswap 0`); holds `3.76 MiB`, `2.19:1` | — | `Mem compressed: 0K` (`Zswap` only); `zrm used: 811K` (`compr_data_size`, `4.74:1`) | — | **`805 KiB`** (`compr_data_size = 824,414 B`, NOT `mem_used_total = 1.72 MiB`), Savings **`2.94 MiB`** (`orig − compr`) |
| Swap | Run 1: `3.76 MiB` / `78.05 GiB`; Run 2: `3.73 MiB` / `78.05 GiB` | Run 2: `3.7Mi` / `78Gi` | Run 1: `3.76M` / `78.1G` (`− SwapCached`) | Run 2 UI: **`3.7 MiB / 78.1 GiB`** | Used **`3.73 MiB`**, Available **`78.1 GiB`** (labels `SwapTotal` as "Swap available") |
| Modules (udev) | `6000 MT/s`, `2 of 4`, `DIMM`, `DDR5` | — | — | — | **`6000 MT/s`**, **`2 of 4`**, **`DIMM`**, **`DDR5`** |
| PSI (`some`/`full` avg10) | `0.00%` / `0.00%` | — | `some 0.00%` | `0` / `0` | — |
| DIMM temp (`spd5118`) | `36.00 °C` (`hwmon9`), `34.25 °C` (`hwmon10`) | — | — | `36 °C` (`24-51`), `34.25 °C` (`24-53`) | — |

Why the tools disagree (verified from pinned upstream sources):
- **In use / Used:** `free 4.0.7` (`library/meminfo.c:727–739`), `ksystemstats 6.8.3` (`plugins/memory/linuxbackend.cpp:58`), and `Mission Center 1.2.0` (`src/performance_page/memory.rs:395–400`) all use `MemTotal − MemAvailable` (with `procps` and Mission Center falling back to `MemFree` if `MemAvailable == 0` or `MemAvailable > MemTotal` in containers). `htop 3.5.3` (`linux/LinuxMachine.c:245–248`, `linux/Platform.c:468–473`) computes `used = MemTotal − MemFree − Buffers − Cached − SReclaimable` plus `Shmem` (~`340 MiB` lower because `mm/show_mem.c:33–73` `si_mem_available()` also deducts `totalreserve_pages + 2 × wmark_low` and excludes unevictable file pages).
- **Cached:** `free` (`src/free.c:346–348`) reports `buff/cache = Buffers + Cached + SReclaimable`; `htop` subtracts `Shmem` from `cache`; `ksystemstats` (`linuxbackend.cpp:61`) adds full `Slab` (`Cached + Slab`, including `SUnreclaim` = `+353 MiB`); Mission Center (`memory.rs:444`, `magpie/.../memory.rs:161`) displays raw `/proc/meminfo` `Cached:` only (omitting `Buffers` and `SReclaimable`, ~`2.85 GiB` lower).
- **Compressed:** Both `htop 3.5.3` (`LinuxMachine.c:378`) and `Mission Center 1.2.0` (`memory.rs:482`, even though `magpie/.../memory.rs:51–55` parses field 3!) show zram's `compr_data_size` (field 2, `805 KiB`), whereas Linux `Documentation/admin-guide/blockdev/zram.rst:301–304` confirms `mem_used_total` (field 3, `1.72 MiB`) is the actual physical RAM allocated for the disk including allocator fragmentation and metadata.

### Findings

- **#107 (P2, implemented and verified through Memory step 3) — Composition bar formula can exceed `MemTotal` and hides the watermark reserve (Section 4.2).**
  - Verified in Linux `mm/show_mem.c:33–73` (`9d6d8bdd5`) and `vmlinux` (`0xffffffff81530930`): `si_mem_available()` computes `available = NR_FREE_PAGES − totalreserve_pages + (pagecache − min(pagecache/2, wmark_low)) + (KReclaimable − min(KReclaimable/2, wmark_low))`. Whenever `MemFree > MemAvailable` (after boot, `drop_caches`, or anonymous-heavy pressure when file cache and reclaimable slab are small while `totalreserve_pages` is ~462 MiB here), `In use + Free = (MemTotal − MemAvailable) + MemFree = MemTotal + (MemFree − MemAvailable) > MemTotal`. Section 4.2 only clamps `Modified` and `Standby`, never `Free`, so its claim *"the sums always equal `MemTotal`"* is false.
  - Section 4.2 also omits clamping `MemAvailable > MemTotal` (guarded in `procps-ng 4.0.7` `library/meminfo.c:734–735`, `Mission Center 1.2.0` `mem_composition_widget.rs:232–236`, and our own `systemdata.cpp:2227`) and handling missing `MemAvailable` (pre-3.14 kernels). Note: Mission Center's own `mem_composition_widget.rs:258, 288` has two bugs we must not copy (omits `Writeback`, and computes `standby = total − used − mem_free` without subtracting `dirty`, double-drawing `dirty`).
  - Even in normal states, `Free = MemFree` includes `totalreserve_pages` (already counted inside `In use = MemTotal − MemAvailable`), while `Standby = MemAvailable − MemFree − Modified` is silently reduced by `totalreserve_pages + 2 × wmark_low` (~728 MiB here).
  - **Fix in plan:** clamp `avail = min(MemAvailable, MemTotal)` (falling back to `MemFree` if `MemAvailable` is absent or `> MemTotal`), `freeBar = min(MemFree, avail)`, `room = avail − freeBar`, `modifiedBar = min(Dirty + Writeback, room)`, `standbyBar = room − modifiedBar` (guaranteeing exact sum `MemTotal` in all states), and explain the kernel watermark reserve in the `Free`/`Standby` tooltips.

- **#108 (P2, implemented and verified through Memory step 3) — Binary unit claim contradicts all three Linux reference tools, and size formatting has unspecified boundaries and cross-page drift (Section 2.7).**
  - Section 2.7 says *"binary units (GiB shown as 'GB', as Windows, KDE and free do). Decided in the audit if the reference tools disagree."* Verified in source and live captures:
    - **`free -h` (procps-ng 4.0.7)** prints **`Gi`/`Mi`/`Ki`** (`62Gi`, `8.1Gi`, `3.7Mi`; `G`/`M` only with `--si` decimal).
    - **KDE System Monitor 6.8.3** (`plasma-systemmonitor.png`, `KFormat::DefaultBinaryDialect = IECBinaryDialect`, `/usr/include/KF6/KCoreAddons/kformat.h:199–202`) prints **`GiB`/`MiB`/`KiB`** (`8.1 GiB / 62.1 GiB`, `3.7 MiB / 78.1 GiB`).
    - **Mission Center 1.2.0** (`missioncenter-memory-full.png`, `src/main.rs:310–359`, `gschema.xml:80`) defaults to binary **`GiB`/`MiB`/`KiB`** (`62.1 GiB`, `8.12 GiB`, `805 KiB`) with a base-2/base-10 toggle.
    - Only Windows 11 Task Manager and our current Applications page (`readableSize()` in `aboutwindow.cpp:85–94`) label binary units as `"GB"`/`"MB"`.
  - Section 2.7 also introduces two decimals below 10 GB while `readableSize()` uses one decimal everywhere (creating cross-page disagreement between Applications and Memory), and leaves sub-1 MB values (`Writeback = 8 KiB`, `Compressed = 0`, `Dirty`), exact-unit headings (`64 GB` vs `62.1 GB`), and unit-boundary rounding (`1023.96 MB` vs `readableSize()`'s `kibPerGiB − 51`) unspecified.
  - **Fix in plan:** bring binary label (`GiB`/`MiB` vs `"GB"`/`"MB"`) and precision consistency with Applications to the user, and specify sub-1 MB formatting and rounding boundaries explicitly.

- **#109 (P2, implemented and verified through Memory step 3) — `Compressed` (zram/zswap) has an internal mockup contradiction, reference-tool divergence, unspecified ratio/zero handling, non-swap zram discovery gap, and `readSwaps()` omits `Used` (Sections 2, 3.2, 4.1, 4.3).**
  - Physically, Linux `Documentation/admin-guide/blockdev/zram.rst:301–304` and `fs/proc/meminfo.c:92` confirm that `zram` `mem_used_total` (field 3, `1,802,240 B = 1.72 MiB` here) + `Zswap` (`zswap_total_pages()`) IS the true RAM allocated inside `In use`. By contrast, **both `htop 3.5.3` (`LinuxMachine.c:378`) and `Mission Center 1.2.0` (`memory.rs:482`) display `compr_data_size` (field 2, `805 KiB`)**, understating actual RAM cost by allocator fragmentation + metadata (2.18× here).
  - Gaps to fix in the plan:
    1. Section 2's mockup prints `(0.8 MB)` (`compr_data_size`), contradicting Sections 3.2 and 4.1 (`mem_used_total`, `1.7 MB` here). Document explicitly why we choose `mem_used_total` over `htop`/Mission Center's `compr_data_size` (and consider showing `compr_data_size` in the tooltip alongside `mem_used_total`).
    2. Section 4.1 doesn't specify whether the tooltip ratio is `orig / mem_used_total` (effective RAM ratio, `2.17:1` here) or `orig / compr_data_size` (algorithmic ratio, `4.74:1` here), nor how to format `orig == 0` with `mem_used_total > 0` (idle zram metadata), `compressed == 0` (show `(0 MB)` or omit the parenthetical? Mission Center hides below 1 MiB original), or ratios `< 1:1`.
    3. Section 3.2 says non-swap zram devices (e.g. zram `/tmp`) are *"named in the Compressed tooltip but not in Swap"*, while Section 4.1 sums swap zram only and Section 3.2 refreshes zram devices only from `/proc/swaps` — which never lists non-swap zram devices. Clarify whether `/sys/block/zram*` is scanned to find non-swap zram devices and whether the tooltip labels them as excluded from the swap-compressed sum.
    4. `SwapDevice` (`systemdata.h:89–93`) and `readSwaps()` (`systemdata.cpp:1291–1314`) currently discard column 3 (`Used`) and heap-allocate via `readFile()` + `split()`. Extend `SwapDevice` with `usedKib`, switch `readSwaps()` to kept-open/reusable-buffer parsing, and clamp `SwapTotal − min(SwapTotal, SwapFree)` (as `procps-ng 4.0.7` `meminfo.c:751` and Mission Center `memory.rs:420` do).

- **#110 (P2, implemented and verified through Memory step 3) — `Kernel unreclaimable` overlap resolved (`VmallocUsed` double-counts `KernelStack`, `Percpu` does not), plus missing-field, `Hugetlb`, and `overcommit_memory` gaps (Sections 3.1, 4.3).**
  - Verified directly from Linux `fs/proc/meminfo.c:106–133`, `Documentation/filesystems/proc.rst:1195–1261`, `linux-cachyos 7.3.7-2` `.config`, `include/linux/mmzone.h`, and `vmlinux` disassembly:
    - `CONFIG_VMAP_STACK=y` and `__vmalloc_node_range_noprof` accounts `NR_VMALLOC` (`0x24`), so **`VmallocUsed` double-counts `KernelStack`** (and can overlap modules/BPF/other `vmalloc` users; it was also hardcoded `0` on Linux 4.4–5.1). Lock `VmallocUsed` as tooltip-only (noting it overlaps `KernelStack`).
    - `pcpu_nr_pages()` / `pcpu_populate_chunk` allocates pages via `alloc_pages_node_noprof` + `__vmap_pages_range_noflush`, bypassing slab and `NR_VMALLOC` (`proc.rst:1259–1261`), so **`Percpu` does NOT double-count** `SUnreclaim`, `KernelStack`, `PageTables`, or `SecPageTables`.
  - Gaps to fix in the plan:
    1. Specify that missing optional sub-fields (`SecPageTables`, `Percpu`, `KernelStack`, `PageTables` on older kernels) contribute `0` when `SUnreclaim` is present rather than hiding the row, and state in the tooltip that the sum covers the kernel's reported unreclaimable counters (omitting raw driver `alloc_pages`, non-stack `vmalloc`, and Linux 7.x `GPUActive`/`GPUReclaim`, `88/171 MiB` here; `fs/proc/meminfo.c:167–171`).
    2. Note in the `Cached` tooltip that `Kernel reclaimable` (`SReclaimable`) is included in `Cached` (alongside `Shmem`), so users don't expect `In use + Cached + Kernel reclaimable == MemTotal`.
    3. Section 4.3 gates the huge-page note on `HugePages_Total > 0`, which misses non-default hugepage sizes (e.g. 1 GiB huge pages when default `Hugepagesize` is 2 MiB: `HugePages_Total == 0` while `Hugetlb > 0`). Use `Hugetlb` (present since Linux 4.4) with overflow-checked `HugePages_Total × Hugepagesize` fallback.
    4. Section 4.3 reads `/proc/sys/vm/overcommit_memory`, which is missing from Section 3 (Data sources) and Section 3.6 (whether read once or per tick on Memory, and behavior when mode `2` has missing/`0` `CommitLimit`).

- **#111 (P2, open) — `libudev` `MEMORY_DEVICE_*` parsing traps, fixture testability gap, and incomplete "no new dependency" claim (Sections 3.3, 4.3, 8, 9).**
  - **Parsing correctness** (verified directly in `systemd v262.2` `src/udev/dmi_memory_id/dmi_memory_id.c` `63511d7` and live `udevadm info /sys/devices/virtual/dmi/id`):
    - `dmi_memory_device_size()` (`:239–249`) emits `MEMORY_DEVICE_<n>_PRESENT=0` **only** when `code == 0` (empty slot), emits **neither `PRESENT` nor `SIZE`** when `code == 0xFFFF` (unknown size), and **never emits `PRESENT=1`** for populated slots (slots 1 and 3 here omit `PRESENT`; Mission Center `magpie/.../memory.rs:316–326` drops a slot only on `PRESENT == "0"`). Specify presence explicitly (`PRESENT != "0"` and valid device data).
    - `dmi_memory_device_speed()` (`:386–391`) only skips `0` and **does NOT filter SMBIOS `0xFFFF` (`65535`, unknown/extended speed)** — our parser must reject both `0` and `65535` (and don't copy Mission Center `magpie/.../memory.rs:264`'s bug of leaking `speed_fallback` across slots).
    - `dmi_decode()` (`:475, 488–490, 607–608`) filters Type 16 arrays by `Use == 0x03` ("System Memory") but **does not filter Type 17 devices by array handle**, so non-RAM Type 17 devices (`Flash`/`ROM`) can appear in `MEMORY_DEVICE_*` and `MEMORY_ARRAY_NUM_DEVICES`. Also note `dmi_memory_device_voltage_value()` (`:268–271`) uses `%.1g` when `mV % 100 == 0` (formatting `1000 mV` or `1200 mV` as `"1"` — seen here on `MINIMUM_VOLTAGE=1`).
    - If any populated slot lacks `SIZE` (`0xFFFF`) or firmware reports `installed < MemTotal`, summing partial `SIZE` values and computing `Reserved = installed − MemTotal` will underflow `quint64` or show bogus `Reserved`. Require valid `SIZE > 0` on **every** present slot and `installed >= MemTotal` before computing `installed`/`Reserved` (otherwise hide `Reserved` and fall back the heading to `MemTotal`).
    - Placeholder filtering must trim whitespace, match case-insensitively, and include `<BAD INDEX>` (`dmi_memory_id.c:141`), `"None"`, `"Other"`, plus common OEM strings (`"To Be Filled By O.E.M."`, `"Default string"`, `"NO DIMM"`, `"N/A"`, `"0000"`). Require `CONFIGURED_VOLTAGE > 0` (locale-formatted), discover slot indices from the property list, and define heading formatting when `TYPE` is missing or mixed.
  - **Fixture testability (`SystemPaths::root`):** `udev_device_new_from_syspath()` ignores `SystemPaths::root` and always queries host `/sys` + `/run/udev/data`. Split a pure property-map parser from the `libudev` call and gate `libudev` on `paths.root == "/"` (or inject a reader callback), otherwise Step 1's non-systemd and synthetic slot fixtures cannot run without reading this host's real 64 GiB DDR5.
  - **Dependency claim:** Runtime `ldd` confirms `libKF6CoreAddons.so.6` currently pulls `libudev.so.1` on Arch/CachyOS, so no new runtime shared library is loaded here — **but** linking `libudev` directly in `CMakeLists.txt` adds a **new direct build-time dependency** on `libudev` headers (`libudev-dev`/`systemd-devel`) + CMake lookup, isn't yet justified in `PLAN.md`, and would break builds on non-udev distros where `KF6CoreAddons` is built without `libudev` unless made optional in CMake (or loaded lazily via `QLibrary`).

- **#112 (P2, open) — `spd5118` SMBus reads cost ~2.1 ms wall / ~165 µs CPU at 2 s (threatening the Memory idle cost target) and carry SMBus contention/blocking risks (Sections 3.5, 7, 9).**
  - **Measured on this machine** (Core Ultra 7 270K Plus, P-core 2, Release `-O2` scratch probe `~/.gemini/antigravity/brain/e8a6357a-9072-4234-87a8-617c0213c208/scratch/mem_probe`, `hwmon9` + `hwmon10` on `i2c-24` `SMBus I801 0000:80:1f.4`, host quiet):
    - Cold open+read: `hwmon9` `1,023.7 µs` wall / `80.6 µs` CPU; `hwmon10` `921.3 µs` wall / `31.0 µs` CPU (**`1.95 ms` wall / `111.6 µs` CPU** for 2 DIMMs).
    - Warm back-to-back `pread` (`n=100`): 1 DIMM median `707.2 µs` wall (`20.4 µs` CPU); 2 DIMMs median **`1,428.3 µs` wall (`41.0 µs` CPU)**, max `1,925.0 µs`.
    - Spaced 100 ms (`n=10`): 2 DIMMs median **`1,792.6 µs` wall (`69.2 µs` CPU)**.
    - After 2.1 s idle (realistic 2 s poll): 2 DIMMs **`2,087.5 µs` wall / `164.7 µs` CPU**.
    - Verified in Linux `drivers/hwmon/spd5118.c:97–131, 431–443` (`9d6d8bdd5`) and local `spd5118.ko.zst`: `SPD5118_REG_TEMP` (`0x31`/`0x32`) is volatile, so every read performs an uncached `regmap_bulk_read` over SMBus (scaling linearly: ~3–4 ms on 4 DIMMs, ~6–8 ms on 8 DIMMs).
  - **Cost impact:** All non-SMBus Memory page reads combined take **`6.2 µs` CPU/wall** (`/proc/meminfo` `2.74 µs` kept-open `pread`, `zram0/mm_stat` `0.75 µs`, `/proc/pressure/memory` `1.77 µs`, `/proc/swaps` `0.96 µs`). Polling 2 `spd5118` sensors every 2 s adds ~`165 µs` CPU and ~`2.1 ms` wall — more worker CPU than all other Memory reads + `/proc/stat` combined (~`18 µs`), directly threatening Section 7's target *"Memory page idle at 2 s below the CPU page's"*.
  - **SMBus disturbance & blocking:** `i2c_i801` serializes kernel drivers with `i2c_lock_bus`, preventing kernel-driver corruption, **but** desktop boards share the SMBus with firmware/EC and userspace `/dev/i2c-*` tools (e.g. OpenRGB / DDR5 RGB controllers). Per `spd5118.c:445–467, 490–524, 653–678`: (1) Renesas/IDT SPD5118 hubs disable volatile temp registers unless `MR11` page `0` is selected, and `spd5118` caches `MR11` in `REGCACHE_MAPLE` — out-of-band `/dev/i2c-*` or firmware page writes desync the regmap cache; (2) `spd5118_suspend`/`spd5118_resume` toggle `SPD5118_TS_DISABLE` and call `regcache_sync`, which fails with `-EIO`/`-ENXIO`/`-ETIMEDOUT` if firmware blocks SMBus writes after suspend; (3) an SMBus timeout stalls `i2c_i801` for up to 200 ms per transfer inside an uninterruptible `pread()` (blocking `std::stop_token`, CPU history ticks, page switches, and `~AboutWindow()` teardown).
  - **Fix in plan:** evaluate a slower rate limit (e.g. 5–10 s; DIMM thermal mass changes slowly) and measure Memory idle with vs without `spd5118`; check `temp1_enable == 0` (skip disabled sensors); back off after consecutive SMBus errors; rate-limit using `CLOCK_BOOTTIME` (so suspend/Pause refreshes promptly); specify tooltip precision (`spd5118.c:72`: `0.25 °C` steps); document SMBus contention in Section 9.

- **#113 (P2, fixed in the Memory step 4 working tree on `bdf9a65`) — Sampling state machine, cross-page Pause/break propagation, shared `/proc/meminfo` ownership, and lazy page indexing will break interval steps 1–2 if not specified (Sections 5, 6.3, 8).**
  - **Cross-page Pause/break bug (`aboutwindow.cpp:1926, 1938, 2315`):** `updateSampling()` currently arms `m_resetUsageOnNextSample` / `m_resetPowerOnNextSample` only when `wasSampling && !visible`, and tracks resume breaks only via `m_cpuResumeBreak`. With two pausable pages (CPU and Memory), pausing Memory while visible stops sampling without arming a CPU reset/break — switching to a running CPU page then skips the `/proc/stat` reset and draws a continuous line across the pause. Symmetrically, pausing CPU stops `m_memoryHistory` and must arm a Memory break on resume. Any `wasSampling → !cadence` transition (hide OR either page Paused) must arm breaks/resets for both histories; returning to a Paused Memory page must call `showHistoryThrough()` so points appended on Applications/CPU appear.
  - **Memory history gap & seed rules missing:** specify `CLOCK_BOOTTIME` ms timestamps (matching `CpuHistory`), the gap threshold (`> 1.5 × cadence` + suspend check via `CLOCK_BOOTTIME − CLOCK_MONOTONIC`), and seed-vs-regular behavior (seed populates Memory details and composition bar immediately without appending a graph point; regular ticks append to both `m_memoryHistory` and `m_cpuHistory` at `task.cadence`).
  - **Shared kept-open `/proc/meminfo` reader:** measured kept-open `pread` of `/proc/meminfo` (`1,672 B`) is **`2.74 µs`** vs **`4.00 µs`** open+read+close (`systemdata.cpp:2007` currently reopens every tick). Adding it on the CPU page is negligible (~`0.00015%` of a core at 2 s) **if** a single worker-owned reader keeps `/proc/meminfo` open across all three pages (avoiding double reads on Applications) and parses only `MemTotal`/`MemAvailable` (lines 1–3) on Applications/CPU while doing the full 25-field parse only on Memory. On Memory, `collect()` must also sample `CpuSamplePart::Usage` / `UsageBaseline` at `task.cadence` so `m_cpuHistory` keeps filling cleanly.
  - **Hardcoded 2-page assumptions in `aboutwindow.cpp`:**
    1. `selectPage(int row)` (`:1345–1370`) assumes `m_pages->currentIndex() == row` and `if (row == 1) ... else ...`. With two lazy pages, opening Memory (`Ctrl+3`, row 2) before ever opening CPU (`Ctrl+2`, row 1) inserts `m_memoryPage` at `QStackedWidget` index `1`, breaking `setCurrentIndex(2)` — switch to `Page` enum + `setCurrentWidget()`.
    2. `SettingsMenu::keyPressEvent()` (`:856–864`) traps only `Ctrl+1`/`Ctrl+2` — add `Ctrl+3`, generalize `popupAbove()`/`m_intervalSelectionAllowed`/`setPageInterval()` for `Page::Cpu || Page::Memory`, and keep `#99`'s popup dismissal and stale-activation rejection on `CPU ↔ Memory` switches.
    3. `NavigationRail::updateWidths()` (`:1121`) hardcodes `sizeHintForRow(0) + sizeHintForRow(1)` — loop over `0..list->count()−1`.

- **#114 (P3, steps 1–4 implemented in the working tree; awaiting review) — Cost measurement matrix, layout/icon details, Step 1–4 test checklist, and Known limits gaps (Sections 2, 7, 8, 9).**
  - **Section 7 (Cost):** add measurements at all four intervals (`0.5, 1, 2, 5 s`), Paused, and hidden; dense 241-point `MemoryGraph` sync/paint/hover/resize at `0.5 s` (`#103`); cold + warm page switches (`Applications ↔ Memory`, `CPU ↔ Memory`); actual tick spacing and late/skipped deadlines at `0.5 s` when `spd5118` fires; zero steady-state worker allocations; GUI vs worker CPU and wakeups; native Wayland checks for the generalized submenu (`#99`/`#106`); Memory idle with vs without `spd5118`; and benchmark updates (`tools/resize-bench.cpp` + memory sample bench).
  - **Section 2 & 8 (Layout, icons, fixtures, tests):**
    - Left-column captions (`Kernel reclaimable` + `Kernel unreclaimable`) wrap/collide even in Section 2's ASCII mockup; verify the Memory page fits inside CPU's `W_page` (`584 px` Platinum / `548 px` floor) at 100%/150% and translated locales without raising window minimum width.
    - Checked `breeze`, `breeze-dark`, and `KDE-Modern-Classic`: `memory` exists only at `devices/64/memory.svg` (64 px color) in Breeze/Breeze Dark and `scalable/apps/memory.svg` in `KDE-Modern-Classic`, whereas `dialog-memory` exists at 16 px in Breeze/Breeze Dark (absent in `KDE-Modern-Classic`); verify crisp 16 px rail rendering in all three themes.
    - Step 1 is data-only (screenshots apply to Steps 2–4). Add missing Step 1 fixtures: `MemFree > MemAvailable`, `MemAvailable > MemTotal`, `SwapFree > SwapTotal`, missing `MemAvailable`, partial kernel-unreclaimable fields, 1 GiB `Hugetlb` with `HugePages_Total == 0`, idle/overhead `zram`, `PRESENT` absent vs `0`, `SPEED_MTS=65535`, missing `SIZE` / `installed < MemTotal`, non-RAM Type 17 `TYPE`, extra firmware placeholders (`<BAD INDEX>`, `"None"`, `"Other"`, OEM/whitespace strings), `temp1_enable == 0` / SMBus `EIO` / `jc42`, `overcommit_memory` `0`/`1`/`2`, ZFS `arcstats` present. Add Step 2/4 tests for lazy Memory opened before CPU, cross-page `Paused → running` breaks, and `Ctrl+3` / `CPU ↔ Memory` with Settings submenu open.
  - **Section 9 (Known limits):** add Linux 7.x `GPUActive`/`GPUReclaim` (counted in `In use`), `Kernel unreclaimable` scope (reported counters only; excludes `VmallocUsed` and uncounted driver `alloc_pages`), `Reserved` dependence on complete SMBIOS Type 17 `SIZE` (and NVDIMM/PMEM caveat), `spd5118`/`jc42` SMBus contention/timeout risk, and note `AGENTS.md:497` drift (host now has both `/dev/zram0` and `/dev/nvme2n1p2` swap = 78 GiB).

### Checks run

- Verified git HEAD `f4680c0` clean working tree (no code or plan modified).
- Side-by-side live comparisons of `/proc/meminfo`, `/proc/swaps`, `/sys/block/zram0/mm_stat`, `/proc/pressure/memory`, `hwmon9`/`hwmon10` `spd5118`, `free 4.0.7` (`-k -w`, `-h -w`, `-k -v`), `htop 3.5.3` (`--readonly`), `ksystemstats 6.8.3` (`kstatsviewer`), `plasma-systemmonitor 6.8.3` (isolated nested `kwin_wayland --virtual` capture `plasma-systemmonitor.png`), and `mission-center 1.2.0` (isolated nested `kwin_wayland --virtual` capture `missioncenter-memory-full.png`, using temporary `GSETTINGS_BACKEND=keyfile` so real user config was untouched).
- Read pinned upstream sources directly (`procps-ng v4.0.7` `66b48a3`, `htop 3.5.3` `342dcaf9`, `ksystemstats v6.8.3` `3ec9452`, `mission-center v1.2.0` `193e372` + `magpie` `a5272b3`, `systemd v262.2` `63511d7`, `linux` `9d6d8bdd5`), plus local `linux-cachyos 7.3.7-2` `.config`/`mmzone.h`/`vmlinux`/`spd5118.ko.zst`, `readelf -d`/`ldd` on `build/release/*`, and icon themes (`breeze`, `breeze-dark`, `KDE-Modern-Classic`).
- Release `-O2` microbenchmark pinned to P-core 2 (`taskset -c 2 ~/.gemini/antigravity/brain/e8a6357a-9072-4234-87a8-617c0213c208/scratch/mem_probe`):
  - `spd5118`: cold open+read `1,023.7` + `921.3` = `1,945.0 µs` wall (`111.6 µs` CPU); warm back-to-back `pread` (`n=100`) 1 DIMM med `707.2 µs` wall (`20.4 µs` CPU), 2 DIMMs med `1,428.3 µs` wall (`41.0 µs` CPU); 100 ms gap (`n=10`) med `1,792.6 µs` wall (`69.2 µs` CPU); after 2.1 s idle `2,087.5 µs` wall (`164.7 µs` CPU).
  - `/proc/meminfo` (`n=500`): open+read+close med `4.00 µs` CPU/wall; kept-open `pread` med `2.74 µs` CPU/wall.
  - `/sys/block/zram0/mm_stat` `pread` (`n=500`): med `0.75 µs` CPU; `/proc/pressure/memory` `pread`: med `1.77 µs`; `/proc/swaps` `pread`: med `0.96 µs`.
  - `libudev` `/sys/devices/virtual/dmi/id` (74 `MEMORY_*` properties): cold `351.7 µs` wall (`349.3 µs` CPU); warm (`n=49`) med `97.0 µs` wall (`97.1 µs` CPU).
- Confirmed zero leftover processes from the isolated preview session (`ps`).

### Limits

- `linux` sparse checkout (`9d6d8bdd5`) is mainline HEAD rather than the exact `linux-cachyos 7.3.7-2` patchset, though `si_mem_available`, `meminfo_proc_show`, `NR_VMALLOC`, `pcpu_nr_pages`, and `spd5118` were cross-verified against the host's actual installed `vmlinux`, `.config`, `mmzone.h`, and `spd5118.ko.zst`.
- Hardware-specific behaviors not present on this machine (active `zswap`, non-swap `zram`, `jc42` DDR4 sensors, `MemFree > MemAvailable` pressure, 1 GiB huge pages, multi-array/NVDIMM SMBIOS tables, non-systemd/no-udev systems, and SMBus timeouts) were audited from kernel/upstream source rather than exercised live.

## 2026-12-05, Claude Code (Claude Opus 5.5) — review of the Memory plan audit (#107–#114)

- **All eight verified.** Spot-checked on this machine: `GPUActive` and
  `GPUReclaim` are in `/proc/meminfo` (#110); populated slots carry no
  `PRESENT` line and `MINIMUM_VOLTAGE=1` shows systemd's `%.1g` (#111);
  `temp1_enable` exists on the `spd5118` devices (#112); `selectPage()`
  compares the row with the stack index and adds the CPU page lazily,
  and `NavigationRail::updateWidths()` sums rows 0 and 1 only (#113);
  `readableSize()` writes binary sizes as "GB"/"MB" (#108). The
  composition overflow (#107) follows from `si_mem_available()`
  subtracting `totalreserve_pages`, so `MemFree` can exceed it.
- **User's calls (2026-12-05):** #108 keep "GB"/"MB" app-wide, one
  decimal, shared formatter; #112 DIMM temperature every 10 s, Memory
  page only.
- **Written into `docs/PLAN-MEMORY-PAGE.md`:** #107 clamped bar (4.1,
  4.2); #108 sizes (2.7, 6.5); #109 `mem_used_total` with both figures and
  the effective ratio in the tooltip, zram scan, `/proc/swaps` Used and
  in-place parsing (3.2, 4.1); #110 unreclaimable sum, missing fields,
  `Hugetlb`, `overcommit_memory` source, Cached tooltip (3.6, 4.3); #111
  parser/reader split, optional libudev in CMake, parsing rules (3.3);
  #112 10 s, back-off, `temp1_enable`, timeout limit (3.5, 9); #113 shared
  meminfo reader, both histories on every page, break and stop rules,
  page indexing, rail heights, `Ctrl+3` and #99 on CPU ↔ Memory (3.1, 5);
  #114 measurement matrix, caption fit, icon order, fixtures, limits (2,
  7, 8, 9).
- Status of #107–#114: addressed in the plan, open until built.
- Also corrected `AGENTS.md` Machine facts: swap is zram0 (62 GB) plus
  `/dev/nvme2n1p2` (16 GB) now.

## 2026-12-05, Codex (GPT-6) — Memory step 1 verification in the working tree

| Finding | Step 1 verification | Remaining work |
| --- | --- | --- |
| #107 | Exact composition sum checked across missing and excessive MemAvailable, free above available, and dirty/writeback clamping. | Free and Standby tooltips. |
| #108 | The collector carries exact counts. | Share the app's binary-size formatter when the page displays the data. |
| #109 | Used, rooted zram discovery, swap versus non-swap devices, idle metadata, zswap and effective ratio are covered. The live payload matches htop and Mission Center. | Compressed and Swap tooltips. |
| #110 | Partial kernel counters, separate VmallocUsed, strict overcommit modes, both huge page sources and GPU counters are covered. | Display and tooltip text. |
| #111 | Initial live 2-of-2 result exposed placeholders on two empty slots. The user corrected the rule in 3.3. Empty and populated placeholder fixtures pass, real Flash/ROM and persistent-memory entries are excluded, and Mission Center and PTM both show 2 of 4 in the rerun. The pkg-config build with libudev hidden passes the Memory suite. | Display conditions. |
| #112 | Fixture clock verifies 10 s and back-off for EIO, ENXIO and ETIMEDOUT. Live sampling on two SPD hubs measured 1.924 ms wall at the median on due ticks. | Measure page switches and window close during a transfer in step 2. |
| #113 | Applications uses the shared kept-open meminfo and swaps readers. The pre-step and current readouts match on the same fixture. The full collector stays out of the Applications executable. | Wire the shared reader, page tags, histories, transitions and menu in the later steps. |
| #114 | Two warning-clean builds, 6/6 CTests per build with leak checks for ASan/UBSan, a clean sanitized launch, the side-by-side table, and paired Release timing, descriptor, and allocation results. | The page, chart and interval cost and layout matrices. |

Independent source checks used the audit's pinned local copies of procps-ng,
htop, KDE, Mission Center, systemd and Linux. The compiled collector's
paired Applications sample was faster and both long idle pairs showed
lower RSS with flat or lower anonymous PSS. File PSS differed by tens
of KiB, detailed in `docs/PERFORMANCE.md`. Checks and live benchmarks
ran with private namespaces and GUI reference tools ran in isolated
KWin. The live collector benchmark used host module, zram and DIMM data.
The Memory tests ran against fixture roots or injected readers.

## 2026-12-05, Antigravity (Gemini 4 Neon) — Memory step 1 audit (working tree on `e44d952`)

Audited Codex's Memory page step 1 implementation in the working tree (`memdata.{h,cpp}`, `memreaders_p.h`, `samplefile_p.h`, `systemdata.{h,cpp}`, `cpudata.cpp`, `CMakeLists.txt`, `tests/memdata-test.cpp`, `tools/memory-sample-bench.cpp`, `tools/sample-bench_p.h`, `tools/cpu-sample-bench.cpp`, `docs/PLAN-MEMORY-PAGE.md`, `docs/PERFORMANCE.md`, `PLAN.md`, `CHANGELOG.md`, `AUDIT.md`) against `docs/HANDOFF-MEMORY-STEP1.md`, `docs/PLAN-MEMORY-PAGE.md`, `AGENTS.md`, and `#107–#114`.

### Findings

- **#115 (P3, fixed by Codex in the working tree, verified 2026-12-05 by Antigravity (Gemini 4 Neon)): `swapRevision` increments on `Used`-only changes in `/proc/swaps`, triggering `discoverZram()` on active swap ticks.**
  - `MemoryReaders::Files::readSwaps()` (`systemdata.cpp:1961–1970`) increments `swapRevision` whenever `text != lastSwaps` (any byte change, including the `Used` column).
  - `MemoryPageCollector::State::readCompressed()` (`memdata.cpp:516–518`) calls `discoverZram()` whenever `zramRevision != files.swapRevision`.
  - When swap usage is actively changing, every tick closes all kept-open `/sys/block/zram*/mm_stat` fds (`zramFiles.clear()`), scans `/sys/block` (`QDir::entryList`), resolves canonical swap paths, allocates `QStringList`/`QList<ZramDevice>`, and reopens `mm_stat` on the next read.
  - `parseSwaps()` (`systemdata.cpp:1297–1308`) already detects `samePath`, `sameType`, and row count; incrementing `swapRevision` only when `swapsValid` or the device list's paths/types/count change would keep `Used`-only ticks zero-allocation and preserve open `mm_stat` descriptors.
- **#116 (P3, fixed by Codex in the working tree, verified 2026-12-05 by Antigravity (Gemini 4 Neon)): `pressure` and `overcommit` reads do not reset `fd` on error and retry `::open()` every tick when absent.**
  - In `MemoryPageCollector::sample()` (`memdata.cpp:581–588`), `state.pressure.read(...)` and `state.overcommit.read(...)` do not call `fd.reset()` on `<= 0` (unlike `readText()`, `readCompressed()`, and `readTemperature()`).
  - On kernels without PSI (`CONFIG_PSI=n` or `psi=0`), `/proc/pressure/memory` is permanently absent (`ENOENT`), so `::open()` is retried on every tick. Minor cost, easy to clean up.

### Verified

- **Correctness & plan coverage:** All 27 `/proc/meminfo` fields from plan 3.1 are parsed (sorted binary-search table in `parseMeminfo()` verified strictly ordered; `HugePages_Total` parsed without `kB`). Composition bar clamping (`#107`), `usableAvailable()` fallback (kept separate from Applications' reported `available`), `SwapDevice::usedKib`, zram swap vs non-swap + `zswap` + effective ratio (`#109`), kernel unreclaimable sum with missing sub-fields and separate `VmallocUsed`, `Hugetlb` vs `HugePages_Total * Hugepagesize` overflow check, `overcommit_memory` modes (`#110`), udev module parser rules including placeholder handling and exclusion of `SERIAL_NUMBER`/`ASSET_TAG` (`#111`), and DIMM sensor 10 s `CLOCK_BOOTTIME` rate limit + 3-failure back-off + `reopen()` (`#112`) all match the revised plan.
- **Fixtures:** Every fixture case listed in `docs/PLAN-MEMORY-PAGE.md` section 8 step 1 and `docs/HANDOFF-MEMORY-STEP1.md` is covered in `tests/memdata-test.cpp`.
- **Binary isolation & legal:** `nm -C build/release/platinum-task-manager` confirms full `MemoryPageCollector` symbols are not linked into the Applications executable. All seven new source/header files carry the required GPL-3.0-or-later SPDX headers. `PLAN.md` Claims are cleared and optional `libudev` is documented under `## Dependencies`.
- **Performance & measurements:** Codex recorded paired Release runs against `5535e9c` (short reader, 150 s matched Applications idle CPU/RSS/PSS, worker/paint latency, full Memory collector live + fixture, descriptors, allocations) and the 4-tool side-by-side table in `docs/PERFORMANCE.md`. Independent spot-check below matches Codex's numbers.

### Checks run

- Release build (`-Wall -Wextra`, `-DPTM_BENCHMARKS=ON`): 0 warnings; `ctest --test-dir build/release --output-on-failure` passed **6/6** (`73.24 s`).
- ASan/UBSan build (`-fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra`, leak checking on): 0 warnings; `ctest --test-dir build/asan --output-on-failure` passed **6/6** (`74.88 s`).
- Optional `libudev` disabled (`PKG_CONFIG_LIBDIR` without `libudev.pc`, `-DPKG_CONFIG_USE_CMAKE_PREFIX_PATH=FALSE`, clean Release `-Wall -Wextra`): 0 warnings; `memory-data` passed **1/1**; live `ptm-memory-sample-bench full / 1 0` reported `installed_kib=-`, `reserved_kib=-`, `speed_mts=-` and omitted `slots`/`module_type`/`form_factors`.
- Live benchmark spot-check on P-core 2 (`taskset -c 2 build/release/ptm-memory-sample-bench`):
  - `short / 2001 0`: first `27.33 µs` CPU / `28.09 µs` wall (`11` allocs); steady `n=2000` `1.72 µs` CPU / `1.91 µs` wall (`0` allocs); fds `73 → 75 → 73`.
  - `full / 21 0`: first `573.66 µs` CPU / `1,765.23 µs` wall (`1,570` allocs); steady `n=20` `4.93 µs` CPU / `5.07 µs` wall (`0` allocs); fds `73 → 80 → 73`; `slots=2/4`, `DDR5`, `DIMM`, `6000 MT/s`, `spd5118` `35.75 °C` / `34.25 °C`.
- `desktop-file-validate build/release/io.github.orlfman.PlatinumTaskManager.desktop`: clean.
- `pgrep -af "platinum-task-manager|ptm-"`: no leftover processes.

### Limits

- Did not re-run the 150 s paired nested-KWin idle/paint benchmarks or the four reference tools live; audited Codex's recorded numbers and methodology in `docs/PERFORMANCE.md` and independently spot-checked the short and full collectors on P-core 2.
- No code modified (audit only).

## 2026-12-05, Claude Code (Claude Opus 5.5) — review of Memory step 1 and Gemini's audit (working tree on `e44d952`)

- **#115 confirmed.** `MemoryReaders::Files::readSwaps()` bumps
  `swapRevision` on any byte change in `/proc/swaps`, including the Used
  column, and `readCompressed()` then runs `discoverZram()`, which drops
  and reopens every `mm_stat` descriptor and allocates. While swap use is
  moving, that happens every Memory tick, against the zero-allocation
  rule. Bump the revision only when the device list (paths, types,
  count, validity) changes.
- **#116 confirmed.** `SampleFile::read()` returns `-errno` when `open()`
  fails and the PSI and overcommit reads keep no state, so a kernel
  without PSI retries `open()` every tick; a failed `pread()` also keeps
  the descriptor. Small, but give these reads the same reset and
  give-up handling as the other kept-open files.
- **Checked live:** `ptm-memory-sample-bench full / 3 0` gives In use
  9,263,624 KiB (`free` 9,271,816 a moment later), Free 5,148,892,
  Modified 354,108, Standby 50,299,040, summing exactly to `MemTotal`
  65,065,664; 2 of 4 slots, DDR5, DIMM, 6000 MT/s, installed 64 GiB,
  reserved 2,043,200 KiB, zram RAM 1,765,376 B against 825,475 B payload,
  ratio 2.03, both `spd5118` sensors; descriptors 5 → 12 → 5.
- Release rebuilt with no work (tree matches), `ctest --test-dir
  build/release` 6/6. ASan, the no-libudev build and the 150 s idle pairs
  not re-run by me.

## 2026-12-05, Codex (GPT-6) — Memory audits #115–#116 fixed in the working tree

- **#115 fixed.** Swap validity, count, paths and types drive zram
  rediscovery. Usage, priority and size changes keep the existing
  descriptors. The fixture test checks zero allocations during a Used
  width change and one open per zram file until the device list changes.
  It exercises adding, removing and replacing devices, changing a type
  and invalidating and recovering the table.
- **#116 fixed.** The optional PSI and overcommit readers cache ENOENT
  for the life of the collector. Other read failures close the
  descriptor so the next tick can reopen it. For both files the fixture
  tests verify one open on absence and a successful reopen after a
  forced pread failure.
- The new cases failed on the saved pre-fix tree and passed on the
  current tree. The Release build was warning-clean under
  `-Wall -Wextra`. Release and leak-checked ASan/UBSan passed 6/6 each.
  The sanitized app launched and closed on isolated Wayland.
- Paired full-path Release fixture measurements are in
  `docs/PERFORMANCE.md`. With Used changing every call, median CPU
  was 17.378 → 1.807 µs and allocations were 105 → 0 per call.
  The benchmark read fixture data.

## 2026-12-05, Antigravity (Gemini 4 Neon) — verification of #115–#116 fixes (working tree on `e44d952`)

- **#115 verified:** `parseSwaps()` (`systemdata.cpp:1274–1324`) returns `std::optional<bool>` tracking device-list changes (row add/remove, decoded path change, type change), and `readSwaps()` (`systemdata.cpp:1964–1997`) only increments `swapRevision` when `swapsValid` or the device list changes, while reserving `numericHeadroom` (`3 * 21` bytes per swap device) in `lastSwaps` and `swapsOverflow` (after copying `text`) so growing `Used` widths stay zero-allocation even across the 512-byte stack threshold. `MemoryDataTest::swapTopology()` verifies 0 allocations and 1 open per `zram*/mm_stat` across `Used`/priority/size changes and rediscovery on add/remove/type/path/invalidity transitions.
- **#116 verified:** `readOptionalProcFile()` (`memdata.cpp:138–150`) closes `fd` on `n <= 0` and sets `file.blocked = (n == -ENOENT)`, caching absence for the collector's lifetime while allowing reopen after transient read errors. `MemoryDataTest::optionalProcFiles()` verifies both `ENOENT` caching (1 open across 12 samples + file creation) and `EISDIR` `pread` recovery (2 opens) for both PSI and `overcommit_memory`.
- **No new findings.** `tools/allocation-counter_p.h` carries GPL-3.0-or-later SPDX headers and guards allocator interposition against ASan; `PLAN.md` Claims are cleared; `docs/PERFORMANCE.md` records paired 12-run Release numbers (`17.378 → 1.807 µs` CPU and `105 → 0` allocs/call with `Used` changing; `2.092 → 1.427 µs` with PSI/overcommit absent).
- **Checks run:** Release and leak-checked ASan/UBSan builds clean (`ninja: no work to do`); `about-system-data`, `memory-data` (`41/41` passed, `3 ms`), and `cpu-data` passed **3/3** in both Release and ASan/UBSan.
- **Limits:** Did not re-run the GUI tests (`about-window`, `cpu-page`, `preview-plasma`, untouched by these fixes) or Codex's 12-pair `vary-swap-used.so` benchmark. No code modified.

## 2026-12-05, Claude Code (Claude Opus 5.5) — #115 and #116 fixes checked

- Read both fixes: `readSwaps()` bumps `swapRevision` only on a validity
  or device-list change and reserves room for wider numbers, so a
  Used-only change neither rediscovers zram nor allocates;
  `readOptionalProcFile()` closes the descriptor after any failed read
  and stops for good on `ENOENT`. Agree with Gemini: no new findings.
- Release rebuilt with no work (tree matches), `ctest --test-dir
  build/release` 6/6. ASan and Codex's paired benchmark not re-run by me.

## 2026-12-05, Codex (GPT-6) — Memory step 2 verification in the working tree

- **#113, step 2 implemented.** Lazy pages are selected by enum and
  widget, and both lazy creation orders pass. The rail measures all
  three rows. Memory reuses the Applications short reading and reads
  the same descriptor from CPU. The regular Memory task feeds the CPU
  plot from its captured /proc/stat. Page tags and stop tokens discard
  stale results without consuming pending resets. CPU pause, hide,
  minimize, suspend and cadence gaps have fixture coverage. CPU pause
  now breaks both plots even when the next accepted point is on
  Applications or Memory. Ctrl+3 dismisses the Settings hierarchy
  and late interval activations are ignored. Memory's own interval
  preference and submenu remain step 4.
- **#112, step 2 timing verified.** A delayed first fixture DIMM
  transfer under Wayland allowed a Memory-to-Applications selection
  in 0.223 ms. Closing during a separate 180.068 ms transfer waited
  113.858 ms, ending as the transfer returned. The second fixture
  DIMM was skipped in both cancellation runs. The live 2 s profile
  recorded no skipped regular ticks. The three live regular ticks
  with DIMM reads took 2.490 ms wall at the median.
- Release and leak-checked ASan/UBSan passed 7/7 each. Paired
  `f9b2ba2` measurements, the 16 px icon fixture and the twelve
  Wayland captures are recorded in `docs/PERFORMANCE.md`.
  The user's regular desktop review is pending.

## 2026-12-05, Antigravity (Gemini 4 Neon) — Memory page step 2 audit (working tree on `3fde337`)

- Audited Codex's Memory page step 2 working tree against
  `docs/PLAN-MEMORY-PAGE.md`, `docs/HANDOFF-MEMORY-STEP2.md`, `#108`,
  `#112`, `#113`, and `AGENTS.md`: `historyring.h`, `graphhover_p.h`,
  `memorysize_p.h`, `mempage.{h,cpp}`, `aboutwindow.{h,cpp}`,
  `cpupage.{h,cpp}`, `cpudata.{h,cpp}`, `systemdata.{h,cpp}`,
  `CMakeLists.txt`, `tests/mempage-test.cpp`,
  `tests/aboutwindow-test.cpp`, `tools/memory-preset.h`,
  `tools/memory-mockup.cpp`, `tools/resize-bench.cpp`,
  `docs/PERFORMANCE.md`, `PLAN.md`, `CHANGELOG.md`, and the twelve
  Wayland captures in `build/memory-step2/screenshots/`.
- **#117 (P3, fixed in the working tree).** At 150% fractional scaling, the top border of
  `MemoryPage::Graph` is clipped/missing (`mempage.cpp:74-78` draws
  `painter.drawRect(0, 0, width() - 1, height() - 1)` directly on the
  `y = 0` widget edge). Verified in all three 150% captures
  (`light-1.5/memory-folded.png`, `dark-1.5/memory-folded.png`,
  `current-1.5/memory-expanded.png`): the left, right, and three inner
  horizontal quarter-lines render, while the top line is absent (all
  four edges render at 100%). Note that `CpuGraph::paintEvent()`
  (`cpupage.cpp:259-261`) draws only the three inner quarter-lines
  without an outer box; either dropping the outer rect to match
  `CpuGraph` or insetting to `QRectF(0.5, 0.5, width() - 1.0,
  height() - 1.0)` avoids the 150% top-edge clip.
- **Verified:**
  - Rail row, `Ctrl+3`, icon fallback (`dialog-memory` → `memory` →
    `computer` → `SP_ComputerIcon`), and full row-height summation in
    `NavigationRail::updateWidths()`.
  - Lazy page creation in either order (Memory before CPU and CPU
    before Memory), enum + `setCurrentWidget()` page selection,
    Applications pause/release/seed on Memory, unchanged window minimum
    width, and no step 3/step 4 scope creep.
  - Shared `readableSize()` (`memorysize_p.h`) preserves Applications
    formatting and matches `#108`/2.7 rounding boundaries (`0 MB`,
    `< 0.1 MB` below 52 KiB, `1024.0` threshold at `kibPerGiB - 51`,
    whole GB for exact installed GiB, locale-formatted KiB tooltips).
  - Shared `HistoryRing`, `Hover`, `nearestHistoryPoint()`, and
    `historyPointAge()` keep `CpuGraph` behavior and numbers intact.
  - Cross-page sampling and `#113` stop/break rules: Applications
    reuses its meminfo read, CPU adds only the short parse, Memory
    captures `/proc/stat` before `MemoryPageCollector::sample(stop)`
    and commits CPU usage only in `finishCapturedUsage()`, any stop
    arms resets and breaks on both histories (including leaving a
    paused CPU page), seeds add no history point, `showHistoryThrough()`
    guards against rewinding past a newer seed, and `m_memoryReopenPending`
    resets DIMM error back-off on page reopen.
  - Settings menu handles `Ctrl+3`, closes on CPU ↔ Memory switches,
    ignores late interval choices, and keeps the submenu CPU-only.
  - SPDX GPL-3.0-or-later headers present on all 8 new files; `PLAN.md`
    Claims cleared; `desktop-file-validate` clean.
  - Performance numbers in `docs/PERFORMANCE.md` are complete and show
    no regression: Applications idle `0.10673% → 0.10583%`, CPU Total
    idle `0.06217% → 0.06259%` (+3.4 µs worker CPU/tick for short
    meminfo), Memory idle `0.04271%` (below CPU), zero worker
    allocations on all 40 regular Memory ticks, and `#112` DIMM
    cancellation switch `0.223 ms` / close within `0.1 ms` of the
    blocked transfer returning.
- **Visual note for user desktop review (non-finding):** In Breeze
  Light (`light-1/memory-folded.png`), the selected `dialog-memory`
  symbolic icon renders white on the pale blue row highlight; worth
  checking on the live desktop.
- **Checks run:**
  - Release (`-Wall -Wextra`, `-DPTM_BENCHMARKS=ON`): 0 warnings;
    6/6 unit tests passed (`about-system-data`, `memory-data`,
    `cpu-data`, `about-window`, `memory-page`, `cpu-page`).
  - ASan/UBSan (`RelWithDebInfo`, `-Wall -Wextra`, leak checking on):
    0 warnings; 6/6 unit tests passed with zero sanitizer/leak reports.
  - `desktop-file-validate build/release/io.github.orlfman.PlatinumTaskManager.desktop`:
    clean.
- **Limits:** `preview-plasma` (`Bus service survived a normal preview
  exit (#25)`) and offscreen `ptm-resize-bench` could not complete
  inside the sandbox; native Wayland timings and screenshots were
  audited from Codex's `docs/PERFORMANCE.md` and
  `build/memory-step2/screenshots/` rather than re-measured natively.
  Regular desktop review by the user is pending.

## 2026-12-05, Claude Code (Claude Opus 5.5) — Memory step 2 review (working tree on `3fde337`)

- **#118 (P2, fixed in the working tree). A page switch breaks the memory line.** Seeds add
  no memory point and don't move `m_memorySampleTime`, so the first
  regular point after a switch is measured from the last regular point
  before it. A switch restarts the timer, so that gap is the time already
  spent in the old tick plus a whole new cadence. The 1.5 × cadence rule
  in `AboutWindow::appendMemoryPoint()` (`aboutwindow.cpp:2513–2514`)
  then breaks the line. The CPU usage gap avoids this because its seed
  re-baselines `usageTime` (`cpudata.cpp:333`, "A page switch
  deliberately restarts the timer"). Reproduced with a temporary timed
  test in `about-window-test`: Applications, wait 1.7 s after a regular
  point, select CPU (2 s), then the next point had a 3,854 ms gap with
  `breakBefore` set on the memory point and not on the CPU point. The
  test file was restored afterwards. A switch to CPU at 0.5 s breaks the
  line almost every time; at 2 s, about every switch after the first
  second of a tick. `memoryCadenceAndStops` doesn't catch it, because
  every `tick()` runs `refresh()` right after the seed. Fix: let each
  page-switch seed re-baseline the memory gap time, as the usage seed
  does, while a suspend still breaks the line and stops still arm
  `m_memoryResumeBreak`. Also add a test with real spacing, or an
  injected clock, that fails today.
- **#117 agreed (P3).** `MemoryPage::Graph::paintEvent()` draws an outer
  `drawRect(0, 0, …)` that the CPU graph doesn't, and the top edge is
  faint or missing in the 150% captures. Match `CpuGraph`, which has no
  outer box, unless the user wants the box.
- **Checked and agreed with Gemini:**
  - The enum-based `selectPage()` and lazy creation in either order.
  - The rail summing every row.
  - The icon fallback.
  - The `Ctrl+3` handling in `SettingsMenu`.
  - Stops arming both breaks, and `HistoryRing` / `nearestHistoryPoint()` keeping the CPU graph's code paths.
  - The Applications path reusing its meminfo read.
  - The Memory task capturing `/proc/stat` before the possibly blocking DIMM read.
  - The removal of `&& !visible` from the stop branch in `updateSampling()`. It is intended: CPU Paused now arms the resets, per #113.
- Release built, `ctest --test-dir build/release` 7/7 (about-window
  71.7 s). ASan, the paired measurements and the Wayland captures were
  not re-run by me.
- **#119 (P3, fixed in the working tree, from Gemini's visual note). Selected rail icons
  turn white on the pale highlight.** In Breeze Light and in the
  current theme (also light), the selected row is #C2E0F5, and the
  monochrome Breeze icons (`dialog-memory`, `view-list-details`) are
  recoloured in Selected mode to the highlighted-text colour #FFFFFF.
  That is about 1.4:1 contrast. This **predates step 2**: the
  Applications row does the same in the interval step 2 capture
  (`build/interval-step2/screenshots/light-1/apps-folded.png`). The
  full-colour CPU icon is unaffected, and Breeze Dark is fine (white on
  dark blue). Fix: draw rail icons in Normal mode when the row is
  selected, for example in the rail's delegate or `initStyleOption()`,
  so monochrome icons keep the text colour. Full-colour icons don't
  change. Check Breeze Light, Breeze Dark and the current theme at
  100% and 150%.

## 2026-12-05, Codex (GPT-6) — Memory step 2 fixes #117–#119

- **#117 fixed.** Memory draws the same three quarter gridlines as CPU.
  All twelve Memory captures show a clean top edge, including both rail
  states at 150% in Breeze Light, Breeze Dark and the current theme.
- **#118 fixed.** The accepted seed re-baselines the memory gap clock and
  carries a suspend into the next valid point. A seed adds no point.
  The injected-clock regression failed on the pre-fix working tree
  for Applications → CPU at 2 s and 0.5 s, Memory → CPU, and a suspend
  across the seed. All four cases pass after the fix. The existing
  `memoryCadenceAndStops` and `memoryHistoryGapBoundaries` pass unchanged.
- **#119 fixed.** The rail requests Normal rendering for the selected
  Applications and Memory icons while retaining the native row styling.
  The new selected-pixmap test failed before and passed after. It also
  checks the CPU icon against its original pixmap. All 24 native captures
  contain the theme's text color in the selected glyphs. The pale
  highlight remains `#C2E0F5` in Breeze Light and the current theme.
- Warning-clean Release and leak-checked ASan/UBSan both passed 7/7.
  The sanitized executable launched and closed on private Wayland.
  `desktop-file-validate` passed. Paired measurements, commands and
  capture paths are in `docs/PERFORMANCE.md`. The user's regular desktop
  review is pending.

## 2026-12-05, Antigravity (Gemini 4 Neon) — #117–#119 fixes verified (working tree on `3fde337`)

- Audited Codex's fixes for `#117`, `#118`, and `#119` in `mempage.cpp`,
  `aboutwindow.cpp`, `tests/aboutwindow-test.cpp`, `docs/PERFORMANCE.md`,
  and `build/memory-audit-117-119/screenshots/`.
- **#117 verified:** `MemoryPage::Graph::paintEvent()` (`mempage.cpp:74-81`)
  removes the outer `drawRect` and draws only the three horizontal quarter
  lines, matching `CpuGraph`. Confirmed clean top edge in the 150% captures
  (`light-1.5/memory-folded.png`, `dark-1.5/memory-folded.png`).
- **#118 verified:** `collect()` (`aboutwindow.cpp:2457-2460`) always
  populates `result.memoryGraph` with `cpu->sampleTime` whenever `cpu` is
  present, and `updateDisplay()` (`aboutwindow.cpp:2630-2640`) re-baselines
  `m_memorySampleTime` on accepted seeds without adding a history point while
  carrying `sampleCrossedSuspend()` into `m_memoryResumeBreak` (preserving
  any stop-armed break and discarding stale seeds before reaching this path).
  `memoryHistoryAcrossPageSwitch` covers all four cases with an injected
  clock (`applications-to-cpu-2s`, `applications-to-cpu-500ms`,
  `memory-to-cpu`, `suspend-across-seed`).
- **#119 verified:** `RailIconEngine` (`aboutwindow.cpp:1040-1070`) maps
  `QIcon::Selected` to `QIcon::Normal` across `paint`, `actualSize`,
  `pixmap`, and `scaledPixmap` while preserving `iconName()` and `isNull()`,
  wrapping Applications (`view-list-details`) and Memory (`dialog-memory` /
  fallback) while leaving the full-colour CPU icon untouched. Confirmed
  crisp dark icons on `#C2E0F5` in Breeze Light (`light-1.5/memory-folded.png`,
  `light-1/apps-expanded.png`) and white icons on `#1B4155` in Breeze Dark
  (`dark-1.5/memory-folded.png`). `selectedRailIcons` verifies the pixmap
  mapping for all three rows.
- **Performance (`docs/PERFORMANCE.md`):** Paired Release numbers against
  the pre-fix step 2 tree show graph paint improved (`12.9 → 10.5 µs` for
  60 points, `17.5 → 15.2 µs` for 241 points), selected rail repaint moved
  at most `0.06 µs`, and 2 s idle CPU moved at most `0.00051` percentage
  points across all three pages.
- **No new findings.**
- **Checks run:**
  - Release (`build/release`): 0 build changes needed, `ctest -E '^preview-plasma$'`
    **6/6** passed (`about-window` 73.09 s, including `memoryHistoryAcrossPageSwitch`
    and `selectedRailIcons`).
  - ASan/UBSan (`build/asan`, leak checking on): `ctest -E '^preview-plasma$'`
    **6/6** passed (`about-window` 73.32 s) with zero sanitizer/leak reports.
- **Limits:** `preview-plasma` excluded in-sandbox (D-Bus restriction);
  native Wayland timings and captures audited from `docs/PERFORMANCE.md` and
  `build/memory-audit-117-119/screenshots/`. Regular desktop review by the
  user is pending.

## 2026-12-05, Claude Code (Claude Opus 5.5) — #117–#119 fixes checked

- **#118 verified by mutation.** An accepted seed sets
  `m_memorySampleTime` and carries a suspend into `m_memoryResumeBreak`
  without adding a point. Seeds are the only `immediate` results, and
  core-temperature tasks return earlier. With that one re-baseline line
  removed, `memoryHistoryAcrossPageSwitch` fails in
  `applications-to-cpu-2s`, `applications-to-cpu-500ms` and
  `memory-to-cpu`. `suspend-across-seed` still passes then, as expected:
  it tests the suspend carry, which stays. With the fix, all four pass.
- **#119 verified by mutation.** With `RailIconEngine::iconMode()`
  returning the mode unchanged, `selectedRailIcons` fails; with the fix
  it passes. The CPU icon isn't wrapped. In
  `build/memory-audit-117-119/screenshots/light-1/memory-expanded.png`
  the Memory icon and label are dark on #C2E0F5.
- **#117 verified.** `MemoryPage::Graph::paintEvent()` draws only the
  three quarter lines, as `CpuGraph` does.
- Release warning-clean, `ctest --test-dir build/release` 7/7. Agree
  with Gemini: no new findings. `aboutwindow.cpp` restored after
  the mutations (byte-compared).

## 2026-12-05, Codex (GPT-6) — Memory step 3 verification on `30600a1`

- **#107.** The bar uses the precomputed clamped amounts. Rounding the
  cumulative edges fills the bar at odd and even widths, including
  DPR 1.5. The fixtures check a missing `MemAvailable`, a clamped
  Free segment with a distinct reported `MemFree`, and hover regions
  for zero and 1 KiB segments. The Standby tip explains the reserve.
- **#108.** Details and bar share the Memory size formatter for binary
  GB and MB. Tooltips show locale-formatted exact KiB or bytes.
- **#109.** The displayed Compressed amount uses RAM charged to swap
  compression. The tooltip distinguishes zram payload and zswap pool
  RAM, lists non-swap zram and gives the effective ratio at the plan's
  threshold. Swap shows devices, used amounts and their zram ratios.
- **#110.** The unreclaimable row follows the snapshot's source
  availability. Vmalloc appears only in its tooltip. The tooltip
  tests also cover cache overlap, the reserved huge page pool, GPU
  fields, ZFS and the three overcommit modes.
- **#114, step 3.** Both columns fit at the existing minimum width.
  The pseudo-translation fixture checks a doubled kernel caption, cached
  language and locale changes while visible and hidden, and the
  open tooltip's refresh or next hover. The native window fit and
  paired bar, tick, resize, idle, switch, font and language timings
  are in `docs/PERFORMANCE.md`. Memory interval work stays in step 4.
- **#120 (P2, accepted by the user 2026-12-05). Memory details add measurable GUI cost.** Against
  `3d97b0f`, native horizontal resize at 60 points costs
  481.6 → 647.1 µs per folded step and 542.0 → 714.6 µs expanded.
  The first Applications → Memory paint costs 1.535 → 2.505 ms.
  A changed fixture tick through paint costs 34.36 → 91.88 µs GUI
  CPU. The details and bar add layout and paint work. Idle went from
  0.04245% to 0.05935% of one core with DIMMs and remains below the
  candidate CPU Total at 0.07407%. The user's acceptance is pending.
- Release and leak-checked ASan/UBSan passed 7/7 each. The calculation,
  visibility, localization and privacy fixtures passed. A sanitized
  Wayland app launch and the desktop-file check passed. The twelve
  real-data captures and four supplemental captures are in
  `build/memory-step3/screenshots/`. The user's regular desktop review
  is pending.

## 2026-12-05, Gemini (Gemini 4 Neon) — Memory page step 3 audit (working tree on `30600a1`)

- **Findings:** none. `#120` (P2, open) already tracks the measured
  Memory details GUI cost awaiting user acceptance.
- **Code and requirements checked:** `mempage.{h,cpp}`,
  `tests/mempage-test.cpp`, `tools/memory-mockup.cpp`,
  `tools/memory-preset.h`, `PLAN.md`, `CHANGELOG.md`, `AUDIT.md`, and
  `docs/PERFORMANCE.md` against `docs/PLAN-MEMORY-PAGE.md` and
  `docs/HANDOFF-MEMORY-STEP3.md`.
  - Scope clean: only `ui`, `shared`, and status/audit/perf docs
    changed; no `data` edits, no `aboutwindow.*` edits, no Memory
    update interval yet, Claims cleared, SPDX headers intact.
  - Composition bar: four segments in order summing to `MemTotal` with
    cumulative physical-pixel rounding (no gap/overflow at 100% and
    150%), minimum 8 px logical hover width, lightness-distinct palette
    colors, accessible name/description, tooltips with exact KiB,
    clamped `MemFree` note, and Standby reserve explanation; repaints
    only when pixel edges change.
  - Left and right detail columns: every plan 4 value, visibility
    rule, and tooltip verified (including Compressed RAM vs zram
    payload vs zswap pool RAM and 1 MB ratio threshold, non-swap zram,
    `GPU*`, huge pages, ZFS note, overcommit 0/1/2, `VmallocUsed`
    tooltip-only, swap devices, PSI, Speed/rated speed, per-slot
    `Slots used` with no serial/asset tag, Form factor, Reserved, DIMM
    temperature with 0.25 °C tooltip and plain-word back-off reasons).
  - Cached `LanguageChange`/`LocaleChange` (visible, hidden, frozen)
    and in-place open-tooltip refresh, static module text rebuilt only
    on module change, `"Reading…"` before first sample, and zero
    layout/paint on unchanged ticks verified.
- **Checks run:**
  - Release build (`build/release`) warning-clean (`-Wall -Wextra`,
    checked build logs) and `ctest --test-dir build/release
    --output-on-failure`: 7/7 passed.
  - `QT_SCALE_FACTOR=1.5 build/release/memory-page-test -platform
    offscreen compositionPixels cachedLanguagesAndLocale`: 4/4 passed.
  - ASan/UBSan build (`build/asan`) warning-clean and
    `ctest --test-dir build/asan --output-on-failure` (leak checking
    enabled): 7/7 passed.
  - `desktop-file-validate` on
    `build/release/io.github.orlfman.PlatinumTaskManager.desktop`:
    passed.
  - `docs/PERFORMANCE.md` numbers cross-checked against
    `build/memory-step3/summary.log` (all match).
  - Visual inspection of `build/memory-step3/screenshots/` across
    Breeze Light, Breeze Dark, and `--theme current`, folded and
    expanded, 100% and 150%, minimal preset, and the three open
    tooltips (`tip-composition.png`, `tip-slots.png`, `tip-in-use.png`):
    all four bar segments distinct, captions fit cleanly at minimum
    width and 150% scale, no clipping/overlap, no serials or asset tags.
  - `pgrep -af "platinum-task-manager|ptm-"`: no lingering processes.
- **Limits:** did not re-run the 180 s paired Wayland idle/resize/switch
  benchmarks (verified Codex's raw logs in
  `build/memory-step3/summary.log` instead). The user's regular desktop
  review and acceptance of `#120` remain pending.

## 2026-12-05, Claude Code (Claude Opus 5.5) — Memory step 3 review (working tree on `30600a1`)

- **No new findings.** I agree with Gemini. I read `mempage.cpp`'s
  `CompositionBar` and `Details` against plan 4:
  - The segment edges use cumulative rounding in device pixels. The
    hover regions clamp safely, because `minimum` is at most `width / 4`.
  - Per-field change checks keep unchanged ticks free of text work.
  - Module text is rebuilt only when the module data changes.
  - Rows hide when their source is missing.
  - The Slots tooltip never reads serials or asset tags.
- **#120: the resize part is inherent, not avoidable code.** Offscreen
  `ptm-resize-bench 120 5 memory` on P-core 2, µs per step:

  | Case | `3d97b0f` | Step 3 | CPU Total page, for comparison |
  | --- | ---: | ---: | ---: |
  | Expanded, horizontal | 135.0 | 274.4 | 269.6 |
  | Folded, horizontal | 113.3 | 249.2 | 245.6 |

  The Memory page now costs about what the CPU Total page costs, and
  that page has a similar details block. Step 2 was cheap only because
  it had no details yet.

  The one thing I suspected was the word-wrap on all 26 labels; the CPU
  page wraps one. Turning wrap off on the values saved about 9–10 µs per step,
  and turning it off everywhere saved about 23–24 µs. That is about 4–9% of
  the step. Value wrap also keeps long translated values from clipping
  under the `Ignored` width policy, so I'm not counting it as a finding.
  `mempage.cpp` was restored after these runs (byte-compared).
- **The changed-tick, first-open and idle costs** follow from live
  values that change on every tick, which then need relayout and
  repaint. Idle at 2 s is +0.017 points of one core, and Memory stays
  below CPU Total (0.0594% against 0.0741%). The font, locale and
  language costs are one-off events. #120 stays open for the user's
  acceptance.
- **Screenshots checked:** `light-1/memory-folded.png`,
  `dark-1.5/memory-folded.png` and `light-1/tip-slots.png`.
  - The columns fit at the minimum width.
  - The bar segments are distinct in both themes.
  - The Slots tooltip shows locator, size, type, speed, maker, part,
    rank and voltage, and no serial.
  - A cosmetic note for the desktop review: in Breeze Light, Free is
    the Base colour (white) with only top and bottom borders, so the
    bar's right end is open.
- Release warning-clean, `ctest --test-dir build/release` 7/7. ASan
  and the native Wayland pairs were not re-run by me.

## 2026-12-05, Gemini (Gemini 4 Neon) — Memory page step 4

Built Memory page step 4 (`docs/HANDOFF-MEMORY-STEP4.md`) in the
working tree on `bdf9a65` (`aboutwindow.h`, `aboutwindow.cpp`,
`tests/aboutwindow-test.cpp`). **No new findings.**

- **#113 status — fixed (last part completed in step 4):**
  - Generalized `CpuInterval` into `PageInterval` with independent
    `m_cpuInterval` and `m_memoryInterval` (both 2 s at launch, not
    saved; Applications fixed at 2 s / 4 s PSS).
  - Memory Paused stops sampling, cancels outstanding work, freezes the
    page's values, composition bar, tooltips and graph end (hover,
    `LanguageChange` and `LocaleChange` still work from step 3's cache
    with zero worker tasks or DIMM reads), arms CPU usage and power
    resets and breaks on both histories (`m_usageBreakPending` and
    `m_memoryResumeBreak`), preserves the pause across visits to
    Applications and CPU via `m_memoryPauseBreak`, updates the graph
    via `showHistoryThrough()` on return while still Paused, and sets
    `m_memoryReopenPending` so resuming calls `reopen()` and breaks
    both histories while `memdata.cpp` keeps the 10 s `CLOCK_BOOTTIME`
    DIMM rate limit intact.
  - `SettingsMenu` (`#99`) shows `Update Interval` on CPU and Memory
    (hidden on Applications), syncs visibility and the shown page's
    checked radio item before `sizeHint()` / `popup()`, and guards
    selection with `m_intervalPage` cleared by `dismissForPageChange()`
    so late choices after `CPU ↔ Memory` (or any other switch, with
    root or submenu open, including during `aboutToHide`) are ignored.
    Choosing the already-checked item is a no-op.
- **#114 / #112 / #118 step-4 verification:**
  - Running interval changes on Memory restart the timer and run a seed
    that adds no point, adds no break, and re-baselines the memory gap
    (`#118`); verified across all four intervals (0.5, 1, 2, 5 s) on
    both pages and under queued/running/finished worker races.
  - At 0.5 s on Memory, DIMM reads stay at most once every 10 s
    (verified with injected clock: 2 reads across 25 ticks / 12.5 s;
    verified live over 180 s: 17 DIMM reads across 360 ticks, 0 late,
    0 breaks, 500.0 ms median spacing, 501 ms max on DIMM ticks).
- **Pre-change failure proof:** running the 39 targeted step-4 cases
  against `9e1ea2b`'s `aboutwindow.cpp` failed all 24 new/updated cases
  (15 pre-existing passed) and passed all 39/39 on the step-4 tree.
- **Checks run:**
  - Release (`-Wall -Wextra`, 0 warnings) `ctest --test-dir build/release`:
    7/7 passed (85.30 s).
  - Leak-checked ASan/UBSan (`-fsanitize=address,undefined
    -fno-omit-frame-pointer -Wall -Wextra`, 0 warnings)
    `ctest --test-dir build/asan`: 7/7 passed (87.71 s).
  - Clean ASan/UBSan Wayland launch (`Ctrl+3 → Alt+F4`,
    `ASAN_OPTIONS=detect_leaks=1`): passed with 0 leaks. (Opening and
    closing native Wayland `QMenu` popups twice under ASan reported 384 B
    in 4 `libwayland-client.so.0` `wl_proxy_marshal_array_flags`
    objects inside Qt's Wayland QPA plugin, 0 in our code; not
    suppressed in `tests/lsan.supp`.)
  - `desktop-file-validate build/release/io.github.orlfman.PlatinumTaskManager.desktop`:
    passed.
  - Native Wayland smoke passed at 100% and 150% (F10, submenu, `Ctrl+2`,
    `Ctrl+3`, 0.5 s tick, Paused).
  - Paired Release measurements against `9e1ea2b` logged in
    `docs/PERFORMANCE.md`: no regressions; Memory at 2 s (`0.05103%`)
    stays below CPU Total (`0.06444%`), Memory Paused is `0.00074%`
    with 0 ticks / 0 DIMM reads / expired worker pool, steady worker
    allocations are 0, and submenu timing/SHM on Memory matches CPU
    (`#106`).
  - Visually inspected native Wayland screenshots in
    `build/memory-step4/screenshots/` across Breeze Light, Breeze Dark,
    and `--theme current`, folded and expanded, 100% and 150% (12
    captures) plus `light-1/memory-paused.png`.
- **Limits:** regular desktop review by the user is pending.

## 2026-12-06, Codex (GPT-6) — Memory page step 4 audit (working tree on bdf9a65)

### Findings

- **#121 (P2, fixed in the working tree on `bdf9a65`). Hiding and showing the same Memory page clears DIMM
  error back-off.** `aboutwindow.cpp:2006–2012` arms
  `m_memoryReopenPending` on ordinary visibility stops. The next seed
  calls `reopen()` and clears the three-failure limit
  (`aboutwindow.cpp:2463–2464`, `memdata.cpp:564–575`). The plan
  specifies recovery on reopening the page and the handoff adds
  recovery on explicit Pause/resume. A private offscreen fixture
  returned EIO three times 10 s apart, observed the fourth due tick
  skip the sensor, then hid and showed the same running Memory page.
  The read count stayed at 3 on `9e1ea2b` and rose to 4 on step 4.
  See `build/memory-step4-audit/mutations/extra-{baseline,current}.log`.
  Remove the generic visibility stop's DIMM reopen assignment. Keep
  rearming on page entry and explicit Memory Pause/resume, and add a
  back-off preservation check for hide or minimize.
- **#122 (P3, fixed in the working tree on `bdf9a65`). The new tests miss an in-flight result publishing
  after Memory is set to Paused.** `tests/aboutwindow-test.cpp:708–742`
  pauses an idle worker. At `tests/aboutwindow-test.cpp:1162–1175`, the
  page switch and replacement interval each get a chance to cancel the
  old task before the assertion. In scratch, skipping
  `m_stop.request_stop()` at `aboutwindow.cpp:2005` only when pausing
  Memory left all eight selected pause/transition cases passing.
  A separate scratch check finished a regular task with new fixture
  values, withheld GUI delivery, then chose Paused and let the watcher
  deliver with Memory still shown. The tree kept 4.0 GB. The mutant
  published 6.0 GB. See `mutations/cancel.log` and
  `mutations/extra-{current,cancel-mutant}.log` under the audit directory.
  Add a standalone cancellation check that delivers the outstanding
  result while Memory remains Paused, and assert cached values and the
  history length.
- **#123 (P3, fixed in the working tree on `bdf9a65`). The step 4 performance log omits timing on the
  live Memory interval-change path.** `docs/PERFORMANCE.md:4004–4019`
  measures a standalone Memory reader, including its allocation count. The native idle probe in
  `build/memory-step4/probe.cpp` reports pooled CPU per tick and
  capture spacing, with no integrated worker wall or sample-to-screen
  timing. The menu table at `docs/PERFORMANCE.md:4022–4056` measures
  popup opening. Its timed region ends before selecting a rate, seeding
  and painting updated Memory details. Reproduce by inspecting the
  logged idle, sample-bench and menu-timing outputs. The log also has
  CPU Total at every rate, with no paired Per core series required by
  interval plan §7. Add paired live seed/regular worker and
  sample-to-paint timings, including a due DIMM at 0.5 s, and the
  missing Per core cases. Count allocations on the integrated worker
  while the GUI retains the last snapshot. Compare running default rates against
  `9e1ea2b` and label controls for Memory intervals that baseline lacks.
- **#124 (P3, fixed in the working tree on `bdf9a65`). Some performance entries differ from the raw
  observations.** The 2 s Memory/DIMMs row at
  `docs/PERFORMANCE.md:3988` says `1995–2005 ms`. The candidate raw
  `idle/light-1-grpA-memory-candidate/candidate-memory-default.log`
  under `build/memory-step4` says `1953–2002 ms`, with DIMM ticks
  `2000.0 ms` median and `2001 ms` max. In the Paused and hidden rows
  (`:3971,3990–4000`), the test probe subtracts the start totals for
  a pooled thread that has exited by the end. For example, the
  original Paused raw log prints `−0.01005%` worker CPU and `−135`
  worker context switches alongside 0 ticks and 3 GUI switches. Those
  negative deltas cannot establish whole-window worker cost. Take both
  snapshots after expiry or retain counters for exiting threads,
  label wakeups as context-switch counts, and regenerate the table
  from the raw results. Keep the zero tick and transfer counts.

### Preferences, sampling and regression checks

- Both preferences start at 2 s in a fresh window and live only in the
  window. The tests exercised all 25 CPU/Memory combinations, including
  both Paused. Applications kept its 2 s timer and the unchanged 4 s PSS
  path (`appPssCadence`). Sampling stops for hide, minimize and loss of
  exposure through the same eligibility gate.
- Running Memory changes at all four intervals use a seed with no
  appended point or artificial break. The seed re-baselines captured
  CPU usage and memory gap time. The next regular point uses the new
  cadence. The injected clock cases preserve #118 and carry suspend
  through a seed. The native 0.5 s smoke observed the next regular
  point with the new cadence.
- While Memory was Paused, the timer stopped and the cached details,
  bar, tooltips and graph endpoint froze. Hover, language and locale
  changes used the cache. Visits to Applications and CPU advanced the
  histories. Returning Paused kept the details frozen and showed the
  latest graph. Both histories break after a sampling stop and when
  Memory resumes after a visit. CPU usage/power resets survive rejected
  seeds. Explicit Memory resume clears sensor back-off and reads on
  the first eligible sample, with the 10 s limit still in force.
  Checked cross-page switches, both Paused, hide, minimize and an
  injected suspend gap. The scratch in-flight publication check
  passed on the tree.
- Compared against `9e1ea2b`. Collector and Memory-widget sources
  match baseline. CPU rate/Paused, Per core sensor reads and #70,
  #72, #94 and #118 passed the Release and sanitizer suites. The
  test diff preserves the old fixture rows and assertions, apart
  from the intentional reversal of the old “submenu hidden on Memory”
  expectation. Gemini's saved pre-change run contains 15 passing
  old and 24 failing new/updated cases. The step 4 test changes
  are confined to `tests/aboutwindow-test.cpp`.
- All Claims rows are clear.
  `PLAN.md` and `CHANGELOG.md` have step 4 entries. No untracked files
  were present. The modified source, header and test retain both SPDX
  lines.

### Scratch mutation checks

The release scratch runner `build/memory-step4-audit/mutations/run.py`
compiled one change at a time and used a private offscreen D-Bus
session. Unmodified scratch source passed 13 selected cases plus
QtTest init and cleanup.

| Change in scratch | Result |
| --- | --- |
| Replace the published Memory snapshot on Pause with an empty one. | `memoryPausedBehavior` failed at line 738, showing an em dash instead of 4.0 GB. |
| Reset the Memory preference when leaving Memory. | `memoryPausedBehavior` failed at line 805 on an extra completed task. `memoryCrossPageAndStops` failed at line 935 on an active cadence. |
| Route an interval activation to the current page without its origin guard. | `memorySettingsMenuIntervals` failed at line 1325 (CPU became 500 ms instead of 1,000 ms). All three `memoryMenuRoundTrip` rows failed at line 515 (the late choice paused Memory). |
| Use the CPU slot for both preferences. | `memoryIntervalPreferences` failed at line 566 (Memory stayed at 2,000 ms when set to Paused). |

### Native menu, DIMM and screenshots

- At 100% and 150%, private virtual KWin checked the Settings row and
  F10, Esc at both levels, outside clicks, and Ctrl+1/2/3 with root
  and submenu open on the folded, docked and floating rail. CPU and
  Memory each showed their own radio state. Applications hid the
  submenu and separator. Visibility and checked state are set before
  placement (also checked in source and QtTests). Selecting the checked
  rate left sampling undisturbed. Late activation was rejected in both
  directions, including during `aboutToHide` in the offscreen test.
  Native logs are in `build/memory-step4{,-audit}/` under `smoke/` and
  `menu-audit/`, respectively.
- Injected 0.5 s clock: 25 ticks over 12.5 s with a read at the seed and
  another at 10 s, with none off Memory or while Paused. Gemini's live
  0.5 s run recorded 360 points, 17 due DIMM ticks, zero late ticks
  or breaks and a 501 ms maximum spacing on DIMM ticks.
- With two fixture DIMMs and a delayed first transfer on a regular
  0.5 s tick in virtual KWin, Ctrl+1 selected Applications 2.53 ms into
  a 181.05 ms transfer. In a separate run Alt+F4 reached about-to-quit
  2.61 ms into a 180.07 ms transfer and the process exited 2.59 ms after
  the transfer returned. Both paths skipped the second DIMM. Replayed
  the same two paths on the default-rate seed. Logs are under
  `build/memory-step4-audit/dimm-audit/`.
- Viewed all 12 `{light,dark,current}-{1,1.5}/memory-menu-{folded,expanded}.png`
  screenshots and `light-1/memory-paused.png` under
  `build/memory-step4/screenshots/`. In every menu image the root is above
  Settings, the submenu is adjacent, the 2 s radio mark is visible and
  neither popup is clipped. The Paused capture shows populated Memory
  details, bar and graph. Its capture log records two points and a
  stopped timer.

### Build and sanitizer checks

- Clean Release rebuild with `-Wall -Wextra` had zero warnings.
  `ctest --test-dir build/release --output-on-failure` passed 7/7
  (85.18 s). `ASAN_OPTIONS=detect_leaks=1 ctest --test-dir build/asan
  --output-on-failure` passed 7/7 (87.05 s) with the repository's
  leak suppressions. Both suites used private PID, network and D-Bus
  sessions with throwaway XDG config, and Qt GUI tests used offscreen.
  The generated desktop file passed `desktop-file-validate`.
- The plain ASan Wayland launch, Memory selection and close exited
  cleanly. A separate leak-checked replay that opened and dismissed
  both popups twice reported the same 384 B in four allocations on
  baseline CPU, candidate CPU and candidate Memory. Full stacks show
  Breeze's popup shadows going through `KWindowShadowTile` and
  `KF6WindowSystemKWaylandPlugin` to libwayland. No suppression was
  added. Logs are under `build/memory-step4-audit/asan-popup/light-1/`.

### Performance replay and raw log check

- Both Release builds ran in private Breeze Light virtual KWin at
  100%, Core Ultra 7 270K Plus, governor powersave. A concurrent
  180 s pair on P-core 7 measured Memory 2 s with DIMMs at
  **0.04197% → 0.04181%** of one core, against **0.05302%** for
  candidate CPU Total on P-core 4. GUI CPU was 0.02909% → 0.02913%,
  worker CPU 0.00840% → 0.00837%, and context switches
  11.84/s → 11.86/s. Both runs had 90 regular points and 15 DIMM
  ticks, zero late ticks and breaks, and 2,000 ms median spacing.
  Candidate range 1,997–2,003 ms. RSS/PSS were 89,024/20,887 →
  89,820/20,296 KiB (anonymous PSS 13,588 → 13,612 KiB). One-minute
  load 2.02 → 0.73. Raw logs are in
  `build/memory-step4/idle/light-1-audit-2s-*` and `light-1-audit-cpu-2s/`.
- Replayed Memory Paused and hidden for 60 s on P-core 2 after at
  least 35 s stopped, so the worker was gone at both endpoints.
  Candidate Paused used **0.00033%** of one core. Hidden baseline and
  candidate used **0.00038% and 0.00034%**. All three had zero worker
  CPU, worker context switches, regular ticks and DIMM transfers, and
  four GUI context switches. Hidden Memory is the idle control
  because the baseline offers no Memory Pause preference. One-minute
  load 0.27 → 0.97. Logs are under
  `build/memory-step4-audit/idle/light-1-settled-*/`.
- Independently recalculated Gemini's menu medians/ranges from all
  72 launches and checked the idle and sample-bench rows. Default
  Applications and CPU Total were 0.10371% → 0.10660% and
  0.06407% → 0.06444% respectively at 2 s with unchanged tick counts.
  Memory 2 s stayed below CPU Total with and without DIMM sensors.
  Standalone worker runs have zero steady allocations, including
  DIMM ticks. First popup shared RSS grew by 320 KiB over the
  root-only case on Memory, matching CPU (#106). Full native timing
  and buffer deltas match the raw menu logs. The 0.5 s DIMM/no-DIMM
  rows used different P-cores and cannot isolate DIMM CPU cost.

- Replayed Per core for 60 s with one matched-core pair at each
  interval. The 0.5 s pair was repeated after the first run increased
  process CPU by 0.00782 percentage points and worker cost by
  64.6 µs/tick (395.0 → 459.6). On repeat, process CPU fell by
  0.00109 points and worker cost fell by 11.8 µs/tick
  (455.9 → 444.1). The direction changed between runs, and the
  source routes both builds through the same Per core sample work.
  No reproducible cost increase appeared. The running pairs had
  their nominal median spacing with no late ticks or breaks. The
  Paused pair had zero worker activity and four GUI context switches
  on either side. Logs are under
  `build/memory-step4-audit/idle/light-1-percore-*/`.

| Per core interval | P-core | Process CPU `9e1ea2b` → step 4 | Regular ticks |
| --- | ---: | ---: | ---: |
| 0.5 s, repeat | 7 | 0.30041% → 0.29932% | 119 → 119 |
| 1 s | 4 | 0.15436% → 0.14885% | 60 → 59 |
| 2 s | 6 | 0.07523% → 0.07652% | 30 → 30 |
| 5 s | 1 | 0.03138% → 0.03039% | 11 → 12 |
| Paused | 2 | 0.00041% → 0.00067% | 0 → 0 |

### Limits

- The user's regular desktop review is pending. Suspend and a slow
  DIMM transfer used fixtures. The fresh measurements used the local
  Linux host. The benchmark caveats and missing measures are in
  #123–#124. The working tree source, tests and tools were preserved.
  No commit, push or install.
- Final process check `pgrep -af "platinum-task-manager|ptm-"`
  returned no matches. All audit GUI instances used private D-Bus
  and throwaway config under offscreen Qt or virtual KWin.

## 2026-12-06, Claude Code (Claude Opus 5.5) — Memory step 4 review and #121–#124 checked

- Read the step 4 source diff: `PageInterval`, `setPageInterval()`,
  `pageInterval()`, the `updateSampling()` stop branch, the seed reset
  intent, `m_memoryPauseBreak`, and the `SettingsMenu`
  `m_intervalPage` guard. The CPU path keeps its old behaviour, and the
  `CpuInterval` alias keeps the old name compiling.
- **#121 confirmed (P2).** The generic stop branch of `updateSampling()`
  now sets `m_memoryReopenPending` whenever the shown page is Memory, so
  a hide, a minimize or a loss of exposure clears the DIMM three-failure
  back-off. At `9e1ea2b` it was armed only on page entry. A sensor that
  fails then gets three more reads after every restore, and each can
  block the worker for up to about 200 ms (plan 3.5, 9). Fix as Codex
  says: drop the assignment from the generic stop. Keep it on page
  entry and in `setPageInterval()` for Memory Paused. Add a test for
  hide and for minimize.
- **#122 confirmed as a test gap only (P3, not P2).** The code is
  right: `updateDisplay()` drops any result whose task's stop token
  was requested (`aboutwindow.cpp:2585`), and Paused requests it.
  What is missing is a test that delivers an in-flight result after
  Memory is set to Paused. Add it, as Codex describes.
- **#123 partly confirmed (P3, not P2).** The handoff asked for worker
  CPU and wall per tick on Memory at each interval. Gemini gave the
  standalone reader's numbers and pooled worker CPU per tick from the
  live runs, not the integrated worker's wall time. The worker code is
  unchanged from `9e1ea2b`, and the live 0.5 s run had 0 late ticks
  with a 501 ms maximum spacing on DIMM ticks, so no hidden cost is
  likely. Codex's own Per core replay (above) covers the missing Per
  core series. Fix: add Codex's Per core table to `docs/PERFORMANCE.md`
  and one integrated worker wall-per-tick row at 0.5 s, with and
  without a due DIMM read. Sample-to-paint latency was a step 2 item,
  not a step 4 one.
- **#124 confirmed (P3).** The 2 s row says `1995–2005` ms. The raw
  `candidate-memory-default.log` gives `spacing_min_ms 1953
  spacing_max_ms 2002` and a DIMM maximum of 2001 ms. Regenerate the
  table from the raw logs, and fix the Paused and hidden worker deltas
  so they don't go negative.
- Release built warning-free; `ctest --test-dir build/release` 7/7
  (85.6 s). ASan and the native pairs were not re-run by me.

## 2026-12-06, Gemini (Gemini 4 Neon) — Memory step 4 fixes #121–#124

Fixed `#121–#124` in the uncommitted Memory step 4 working tree on
`bdf9a65` (`aboutwindow.cpp`, `tests/aboutwindow-test.cpp`,
`docs/PERFORMANCE.md`). **No new findings.**

- **#121 (P2, fixed in the working tree):** removed
  `if (m_page == Page::Memory) m_memoryReopenPending = true;` from
  `AboutWindow::updateSampling()`'s generic stop branch. Re-arming now
  occurs only on `selectPage(Page::Memory)` and explicit Memory Pause
  (`setPageInterval(Page::Memory, PageInterval::Paused)`). Added
  `memoryDimmBackoffPreservedOnVisibility` (`hide` and `minimize` rows)
  with an injected clock and three `EIO` failures 10 s apart: both rows
  failed before the fix (`Actual: 4, Expected: 3`) and pass after it,
  while leaving/returning to Memory and explicit Pause/resume still
  re-arm the sensor.
- **#122 (P3, fixed in the working tree):** added standalone
  `memoryPausedDropsInFlightResult`, which completes a regular Memory
  worker task with new fixture values (`6.0 GB` in use) while
  withholding GUI delivery, pauses Memory while shown, then lets
  `QFutureWatcher` deliver and asserts cached values (`4.0 GB`),
  composition bar, graph description and both history lengths stay
  unchanged. Passed on the working tree (142 ms) and failed on a
  scratch mutant in `build/memory-step4/mutant-122-build` that skips
  `m_stop.request_stop()` only when pausing Memory (`Actual:
  "6.0 GB (0 MB)", Expected: "4.0 GB (0 MB)"`).
- **#123 (P3, fixed in the working tree):** added Codex's matched-core
  Per core table (`0.5, 1, 2, 5 s` and settled `Paused`, referencing
  `build/memory-step4-audit/idle/light-1-percore-*/`) and paired 0.5 s
  integrated `AboutWindow::collect()` worker CPU/wall/allocation
  measurements against `9e1ea2b` on P-core 2
  (`build/memory-step4/worker-bench.log`, 2 alternating reps × 45 live
  ticks while retaining the last snapshot): ordinary ticks
  `179.4 / 178.6 → 166.2 / 201.6 µs` CPU (`181.1 / 180.3 →
  167.7 / 203.5 µs` wall, 0 allocations); due DIMM ticks
  `352.3 / 260.6 → 314.6 / 383.0 µs` CPU (`2,162.6 / 2,009.3 →
  2,146.3 / 2,335.9 µs` wall, 0 allocations).
- **#124 (P3, fixed in the working tree):** regenerated all step 4
  tables in `docs/PERFORMANCE.md` from their raw logs (Memory 2 s
  spacing `2000.0 [1953–2002] ms`, DIMM max `2001 ms`; `menu-timing`
  load `0.59 → 0.55`; binary text `+328 B`), relabeled wakeups as
  context-switch counts, and re-measured CPU Paused, Memory Paused and
  paired Hidden Memory for 60 s after a 35 s settle
  (`build/memory-step4/idle/light-1-settled-*/`): all settled rows show
  non-negative `0.00000%` worker CPU, `0` worker context switches, `4`
  GUI context switches, `0` ticks and `0` DIMM transfers (`0.00040%`
  Memory Paused; `0.00053% → 0.00048%` Hidden Memory).
- **Checks run:**
  - Release (`-Wall -Wextra`, 0 warnings) `ctest --test-dir build/release
    --output-on-failure`: 7/7 passed (85.97 s).
  - Leak-checked ASan/UBSan (`-fsanitize=address,undefined
    -fno-omit-frame-pointer -Wall -Wextra`, 0 warnings) `ctest --test-dir
    build/asan --output-on-failure`: 7/7 passed (90.33 s).
  - `desktop-file-validate`: passed.
  - `pgrep -af "platinum-task-manager|ptm-"`: clean.
- **Limits:** verification of `#121–#124` and the user's regular
  desktop review remain pending.

## 2026-12-06, Claude Code (Claude Opus 5.5) — #121–#124 fixes checked

- Codex's follow-up audit has no entry in this file. Its logs under
  `build/memory-step4-followup/` show `pre121.log` failing both
  `memoryDimmBackoffPreservedOnVisibility` rows (4 reads where 3 are
  expected) and `no122cancellation.log` failing
  `memoryPausedDropsInFlightResult` ("6.0 GB" instead of "4.0 GB").
  Release and ASan both passed 7/7 there.
- **#121 verified by mutation.** The generic stop branch in
  `updateSampling()` no longer arms `m_memoryReopenPending`. It is now
  armed only in `selectPage()` and in `setPageInterval()` for Memory
  Paused. Putting the removed line back makes both
  `memoryDimmBackoffPreservedOnVisibility` rows fail; with the fix they
  pass. `aboutwindow.cpp` was restored afterwards (byte-compared).
- **#122 verified.** `memoryPausedDropsInFlightResult` exists and fails
  on Codex's scratch mutant.
- **#123 and #124 verified in `docs/PERFORMANCE.md`.**
  - Codex's Per core table and the paired 0.5 s integrated worker rows
    are present.
  - The 2 s Memory row now reads `[1953–2002]` with a 2001 ms DIMM
    maximum, matching the raw log.
  - The settled Paused and hidden rows are non-negative.
- Release built warning-free; `ctest --test-dir build/release` 7/7
  (86.4 s). ASan was not re-run by me.

## 2026-12-06, Codex (GPT-6) — Gemini's Memory step 4 fixes #121–#124 checked (working tree on bdf9a65)

### Behaviour and regression tests

- **#121 (P2, verified).** The generic stop branch at
  `aboutwindow.cpp:2001–2012` preserves DIMM back-off on hide and
  minimize. Reopening the Memory page and explicitly pausing and
  resuming still re-arm it. Both rows of
  `memoryDimmBackoffPreservedOnVisibility` passed on the tree.
  Restoring only the removed reopen assignment in a scratch build
  made both rows fail with four reads instead of three.
- **#122 (P3, verified).** `memoryPausedDropsInFlightResult` waits for
  worker completion, holds GUI delivery, then pauses with Memory
  still shown. The frozen details, bar, graph and both histories
  stayed unchanged. Skipping the stop request only for Memory
  Pause in scratch made the test publish 6.0 GB over the frozen
  4.0 GB and fail. Both mutation logs are under
  `build/memory-step4-followup/mutations/`.

### Performance evidence

- **#123 (P3, partially addressed, open).** The Per core series and
  0.5 s collector CPU, wall and allocation counts match their raw
  logs. The description of a live worker at
  `docs/PERFORMANCE.md:4034–4041` overstates the benchmark.
  `build/memory-step4/worker-bench.cpp:52–85` calls
  `AboutWindow::collect()` synchronously from the main thread of an
  offscreen harness, with 500 ms sleeps and a retained snapshot.
  That measures the production collector body with real data and
  leaves interval selection, queued delivery and sample-to-paint
  latency unmeasured. Record those timings on a displayed Memory
  page and label the direct collector measurements accordingly.
- **#123 allocation scope.** In a 45-call replay against
  `9e1ea2b`, both builds had zero allocations across 43 ordinary
  calls and one allocation across two due-DIMM calls. In a scratch
  fixture with a retained snapshot and the same injected DIMM clock
  on both runs, two due-DIMM reads allocated zero times with stable
  temperatures and twice with changing temperatures. Qualify the
  zero counts as observations from the recorded runs. The paired
  real-data replay showed the same occasional allocation in both
  builds. Logs are under `build/memory-step4-followup/bench/`.
- **#124 (P3, mostly verified, open for the load labels).** The
  restored 2 s spacing of 1,953–2,002 ms and 2,001 ms DIMM maximum,
  the corrected context-switch counts, the menu timing medians and
  ranges from all 72 launches, and the +328-byte text delta match
  the evidence. The CPU Total Paused pair and the Memory Paused
  run started at one-minute load 0.44 and ended at 0.53.
  `docs/PERFORMANCE.md:3967` and `:4009` give 0.57 at the start.
  Use 0.44 for both Paused runs and keep 0.57 for the hidden pair.
  Independent 60 s native replays after a 35 s settle confirmed
  zero worker CPU, worker context switches, samples and DIMM
  transfers for Memory Paused and hidden, with four GUI context
  switches each. Logs are under
  `build/memory-step4/idle/light-1-followup-*/`.

### Build, isolation and limits

- Clean Release with `-Wall -Wextra` had zero warnings.
  `ctest --test-dir build/release --output-on-failure` passed
  7/7 (86.06 s). Leak-checked ASan/UBSan passed 7/7 (88.43 s).
  `desktop-file-validate` and `git diff --check` passed.
- GUI checks used private D-Bus and throwaway config, with Qt
  offscreen or virtual KWin. The final
  `pgrep -af "platinum-task-manager|ptm-"` found no matches.
  The user desktop review is pending. Tracked changes to record this
  follow-up are confined to `AUDIT.md`.

## 2026-12-06, Claude Code (Claude Opus 5.5) — #125 logged at the user's request

- **#125 (P2, open; pre-existing since step 1, found by Codex's #123
  replay). The worker writes into lists the GUI still shares, so each
  change allocates.** `MemoryPageSnapshot` holds implicitly shared Qt
  lists. The worker publishes `current` by copy, the GUI keeps the last
  copy (`MemoryPage::Details::m_snapshot`), and the next in-place write
  detaches the list. Three places do this:
  - `readDimms()` (`memdata.cpp:481`) and `reopen()` (`:569`) write
    `current.dimms[i]`. That is one allocation on every DIMM read whose
    value changed, at most every 10 s. Codex reproduced it: zero
    allocations with stable temperatures, two with changing ones.
  - The zram stats update writes `current.zram[index].stats`
    (`memdata.cpp:545`). This happens on every Memory tick while zram
    is in use and its `mm_stat` moves.
  - `readSwaps()` parses in place into the reusable list that the
    snapshot shares (`memdata.cpp:593`, `systemdata.cpp` `readSwaps()`).
    This happens whenever Used changes.

  The step 1 zero-allocation tests passed because they don't keep a
  copy of the published snapshot. The user wants this fixed, not
  accepted (2026-12-06). Fix:
  - Keep the worker's own state in storage the GUI never shares. Write
    the published lists without detaching, for example by inline
    value-type storage for the small lists, or by alternating two
    published buffers filled element by element from the worker's
    state.
  - Add allocation tests that keep a copy of every published snapshot,
    as the GUI does, while DIMM temperatures, failures and `reopen()`,
    zram stats and swap Used all change. They must fail on the current
    tree.

## 2026-12-06, Codex (GPT-6) — #125 fixed, #123 and #124 docs finished

### Snapshot ownership

- **#125 (P2, fixed in the working tree on `bdf9a65`).** DIMM,
  zram and swap counters use Qt's `QVarLengthArray` value storage
  in the collector and its snapshots. This keeps the reader and
  every retained snapshot independent even if the GUI or future
  still holds earlier samples. No buffer lifetime is tied to GUI
  delivery. The DIMM array holds 32 sensors inline. The zram
  and swap arrays hold eight entries each, with ordinary desktop
  configurations in mind. Larger arrays retain every entry and
  allocate when copied. The parser reuses its own swap storage,
  including its overflow capacity.
- Applications uses the same swap parser through
  `MemoryReaders::readApplications()`. It reproduced the same
  allocation when the previous snapshot was retained. The
  Applications fix covers that shared path, including its
  System Information swap text and tooltip. The names, types,
  sizes, Used fields, device order, and unavailable versus empty
  distinctions are preserved.
- `MemoryPageSnapshot.modules` and each module's locator, type,
  form factor, manufacturer and part number, along with
  `moduleType` and `formFactors`, are built before first publication
  and left alone afterward. DIMM hwmon names and bus addresses,
  zram device names, and swap paths and types are immutable during
  counter updates. Discovery and topology changes assign new
  strings as needed. The file buffers and discovery state belong
  to the worker alone.
- `MemorySnapshot.apps` and the row PID sets, scopes and control
  executable maps are built for each result before publication.
  App ID, name, icon and executable path strings may share
  immutable metadata. A metadata refresh replaces its cache
  entry. These containers retain their existing allocation costs
  for building the inventory and have no shared mutation across
  samples. The GUI code and step 2–4 sampling are byte-for-byte
  unchanged from the saved pre-fix tree.

### Allocation regressions

- Added six Release allocation cases that retain all published
  snapshots across changes. They cover changing DIMM temperatures,
  successive failures and back-off, reopen and rate-limited
  recovery, changing zram stats, Memory swap Used, and Applications
  swap Used. Each fails on the pre-fix implementation and passes
  with zero allocations on every measured steady in-capacity call
  after the fix. Historical values remain intact. Existing cases
  that retain no copy continue to pass.
- The paired tests used the saved working tree under
  `build/memory-audit-125/pre-src/` with just the new tests copied
  in. `pre-allocations.log` records the six failing cases and
  `fixed-allocations.log` records the six passes. The only
  existing GUI-test edit is its swap fixture's type name.

### Performance and step 4 documentation

- Seven paired changing-value Release runs measured 2 → 0 allocations
  per ordinary Memory call, 3 → 0 when the DIMM reading also changes,
  and 1 → 0 for the Applications short read. CPU/wall medians in
  µs went from 0.687/0.796 to 0.676/0.783 for ordinary Memory,
  0.721/0.830 to 0.698/0.805 with a DIMM change, and 0.449/0.560
  to 0.447/0.560 for Applications. Full benchmark range, commands
  and native idle results are in `docs/PERFORMANCE.md`.
- The tradeoff is 3,136 more inline bytes per full snapshot and
  576 per short snapshot on this build. A 501-call retained-copy
  test with 33 DIMMs, nine zram devices and nine swap entries kept
  every entry. Full copy cost on that fixture was 1.577 → 3.504 µs
  wall and 0 → 3 allocations per call. The short copy was
  0.456 → 0.556 µs wall and 0 → 1 allocation per call. The
  increase is from the independent heap buffers outside the
  inline capacities.
- **#123 (P3, fixed in the working tree).** The 0.5 s benchmark is
  now labeled as direct `AboutWindow::collect()` calls in an
  offscreen harness. Its zero-allocation observation is qualified
  for stable DIMM readings and linked to #125. The remaining scope
  for #123 is the documentation correction requested for step 4.
- **#124 (P3, fixed in the working tree).** CPU Total Paused and
  Memory Paused now use the raw starting one-minute load of 0.44.
  Hidden keeps 0.57. The sampling counters and recorded tick
  statistics still match the audit.

- Native 180 s Memory idle was 0.07254% → 0.07037% of one
  core. Applications initially moved from 0.12595% to 0.12902%.
  A lower-load repeat reversed direction (0.08549% → 0.08464%).
  The short-read wall median was unchanged. The Applications
  idle difference was within run-to-run variation.

### Checks and limits

- Warning-clean Release `-Wall -Wextra`, 7/7 CTest suites
  (86.23 s). ASan/UBSan with leak checking on, 7/7 (89.25 s).
  An isolated ASan Wayland launch, Memory selection and close
  passed. The full no-libudev build succeeded and its memory-data
  suite passed. Desktop-file validation and `git diff --check`
  passed. Allocation counting used the glibc Release interposer.
- Isolated GUI instances used private D-Bus and throwaway config
  under Qt offscreen or virtual KWin. The user's regular desktop
  review is pending. The final
  `pgrep -af "platinum-task-manager|ptm-"` returned no matches.

## 2026-12-06, Gemini (Gemini 4 Neon) — audit of Codex's #125 fix and #123–#124 doc updates

Audited Codex's uncommitted fixes on `bdf9a65` (`memdata.h`,
`memdata.cpp`, `memreaders_p.h`, `systemdata.h`, `systemdata.cpp`,
`tests/memdata-test.cpp`, `tests/mempage-test.cpp`,
`tools/memory-preset.h`, `tools/memory-sample-bench.cpp`,
`docs/PERFORMANCE.md`, `CHANGELOG.md`, `PLAN.md`, `AUDIT.md`).

### Verdict

No new findings. **#125**, **#123**, and **#124** are verified fixed in
the working tree.

### Code and test review (#125)

- Switching `SwapDevices` (`QVarLengthArray<SwapDevice, 8>`),
  `zram` (`QVarLengthArray<ZramDevice, 8>`), and `dimms`
  (`QVarLengthArray<DimmTemperature, 32>`) from implicitly shared
  `QList` to inline value storage eliminates CoW detachment when the GUI
  retains a prior `MemoryPageSnapshot` or `MemorySnapshot`, while
  overflow entries spill cleanly to the heap.
- `MemoryReaders::Files::readSwaps(std::optional<SwapDevices> &snapshot)`
  updates `result.swaps` in place instead of resetting and copying,
  preserving capacity across ticks; `parseSwaps()` leaves `device.path`
  and `device.type` untouched when only `Used` changes.
- Immutable module metadata (`modules`, `formFactors`) stays on `QList`,
  so `mempage.cpp`'s `isSharedWith()` short-circuit on `modules` remains
  valid.
- `tests/memdata-test.cpp` (`retainedDimmSnapshots` × 3 rows,
  `retainedSwapAndZramSnapshots` × 3 rows) reserves the retention vector
  up front, holds every published snapshot, asserts 0 allocations per
  steady call, and checks that earlier snapshots are not mutated.
  Cross-checked `build/memory-audit-125/pre-allocations.log` (6/6 new
  cases failing on the pre-fix tree) and `fixed-allocations.log` (6/6
  passing after the fix).

### Performance and documentation review (#123, #124, #125)

- Recalculated all 7-rep medians and ranges from
  `build/memory-audit-125/paired-collectors.log` (`full-changing`
  `0.687 → 0.676` CPU µs / `0.796 → 0.783` wall µs / `2 → 0` allocs;
  with DIMM `0.721 → 0.698` CPU µs / `0.830 → 0.805` wall µs / `3 → 0`
  allocs; `short-changing` `0.449 → 0.447` CPU µs / `0.560 → 0.560` wall
  µs / `1 → 0` allocs), `spill.log` (33 DIMMs / 9 zram / 9 swap), and
  the native idle logs under `build/memory-audit-125/idle/`; every
  number in `docs/PERFORMANCE.md` matches the raw logs.
- Verified `#123` doc relabeling of the 0.5 s `worker-bench` table as
  direct offscreen `AboutWindow::collect()` calls and the qualified
  zero-allocation note referencing `#125`.
- Verified `#124` starting 1-minute load corrections in
  `docs/PERFORMANCE.md` against `build/memory-step4/idle/light-1-settled-*`
  (`0.44 → 0.53` for CPU Total Paused and Memory Paused; `0.57 → 0.53`
  for Hidden).
- Verified `PLAN.md` Claims table is clear (`nobody` across all areas).

### Independent checks run

- `cmake --build build/release` (up to date, warning-clean) and
  `ctest --test-dir build/release --output-on-failure`: 7/7 passed
  (87.33 s).
- `cmake --build build/asan` and
  `ASAN_OPTIONS=detect_leaks=1 ctest --test-dir build/asan --output-on-failure`:
  7/7 passed (89.16 s).
- `taskset -c 2 build/release/ptm-memory-sample-bench` spot-check on
  `build/memory-audit-125/fixtures` (`n=3001`):
  - `MemoryPageSnapshot=4048`, `MemorySnapshot=680` bytes.
  - `full-changing`: steady `n=2000` `0.694 CPU µs, 0.802 wall µs, allocations=0`;
    steady with DIMM `n=1000` `0.714 CPU µs, 0.822 wall µs, allocations=0`.
  - `short-changing`: steady `n=3000` `0.442 CPU µs, 0.553 wall µs, allocations=0`.
- `desktop-file-validate build/release/io.github.orlfman.PlatinumTaskManager.desktop`
  and `git diff --check` passed.
- `pgrep -af "platinum-task-manager|ptm-"` returned no matches.

## 2026-12-06, Claude Code (Claude Opus 5.5) — #125 fix, #123 and #124 docs checked

- **#125 verified by mutation.**
  - The DIMM, zram and swap counters now live in `QVarLengthArray`
    value storage. Sizes: 32 DIMM sensors, 8 zram devices, 8 swap
    entries.
  - `readSwaps()` assigns from the worker's own list into the snapshot
    by value, so neither the Memory path nor the Applications path
    shares a buffer with the GUI. Strings stay shared but are never
    written after discovery.
  - With `dimms` changed back to a shared `QList` in `memdata.h`, all
    three `retainedDimmSnapshots` rows fail. Codex's
    `pre-allocations.log` shows the zram and swap cases failing before
    the fix too. `memdata.h` was restored afterwards (byte-compared).
  - The GUI files (`aboutwindow.*`, `mempage.*`,
    `tests/aboutwindow-test.cpp`) are byte-identical to Codex's saved
    pre-fix tree.
- Cost: 3,136 more inline bytes per full snapshot and 576 per short
  snapshot. Above the inline sizes, each copy of the list allocates
  again; that is documented. Per-call CPU is flat or slightly lower.
  I accept this as the cost of the fix.
- #123 and #124: Gemini checked the relabel and the 0.44 load against
  the raw logs; no further comment.
- Release built warning-free; `ctest --test-dir build/release` 7/7
  (86.6 s). ASan was not re-run by me.

## 2026-12-06, Claude Code (Claude Opus 5.5) — #126 from the user's desktop review

- **#126 (P2, open; since `0c0895f`, interval step 2, on CPU and Memory).
  Hovering back from the Update Interval submenu to another Settings
  item closes the whole menu.** From the user's screencast
  (`~/Videos/Screencasts/Screencast_20261206_161511.webm`, 2026-12-06):
  with the submenu open, the pointer moves back to Take Screenshot. Qt
  keeps the submenu open for its sloppy-menu delay, which is normal.
  About 0.3–0.5 s later both popups fade out with no click (at about
  7.5 s and 11.9 s in the recording). In Qt, only the submenu should
  close.
  - **Cause:** `SettingsMenu::eventFilter()` (`aboutwindow.cpp`, the
    #92 native-dismissal handler) treats any `QEvent::Close` on a
    visible submenu window, outside key and mouse-release dispatch, as
    a compositor dismissal. It then calls `closeOverlay()` and hides
    the root. Qt's own sloppy-menu close of the submenu, driven by a
    timer and not by input, arrives there too, and spontaneous (Qt 6
    routes `QWindow::close()` through the platform window), so the
    filter can't tell it from a real dismissal. On the floating rail
    it also closes the overlay.
  - **Reproduced offscreen** with a temporary probe in
    `about-window-test`: Memory page, F10, hover Update Interval until
    the submenu opens, hover the first plain root item, wait 2.4 s.
    Both popups were hidden. A trace in the filter showed one
    `submenu spontaneous=true` close. With only the `m_root->hide()`
    line disabled, the submenu closed and the root stayed open. The
    files were restored afterwards (byte-compared).
  - **Fix:** distinguish Qt's internal submenu close from a compositor
    dismissal, for example:
    - Ignore a submenu close while the root is still the active popup
      and its active action is not the submenu entry.
    - Or defer the check by one event-loop turn and act only if the
      root is being closed too.

    Verify natively in KWin whether an outside click delivers
    `popup_done` to the root as well. If it does, the propagation may
    not be needed at all. #92's outside-click dismissal, with and
    without the floating overlay, must keep working. Add an offscreen
    test for the hover-back case that fails today, and keep the #92
    test passing.

## 2026-12-06, Codex (GPT-6) — #126 fixed in the working tree on `0c4c9c3`

### Close handling

- **#126 (P2, fixed).** The Settings menu's existing dispatch guard
  now covers the root and submenu's enter, mouse-move and timer
  events. Qt 6.12's sloppy state can close the child immediately in
  `QMenuSloppyState::enter()`, after a delay in `timeout()`, or on a
  change of hover direction in `QMenu::mouseMoveEvent()`. Each path
  goes through `QMenuPrivate::hideMenu()`. The platform window
  receives that close synchronously, so scoping the guard to Qt's
  event dispatch distinguishes the cause without inferring it from
  the current action or waiting an event-loop turn.
  [Qt 6.12.1 hover and timer handlers](https://github.com/qt/qtbase/blob/v6.12.1/src/widgets/widgets/qmenu.cpp#L3487-L3565),
  [sloppy state](https://github.com/qt/qtbase/blob/v6.12.1/src/widgets/widgets/qmenu.cpp#L797-L906),
  [synchronous platform close](https://github.com/qt/qtbase/blob/v6.12.1/src/gui/kernel/qplatformwindow.cpp#L350-L353).
- Under virtual KWin, clicking the blank desktop sent
  `xdg_popup.popup_done` to both layers, child first. Clicking
  inside the main window but outside the popups sent a client
  pointer press and no `popup_done`. Qt delivered the child Close
  first there, too. The explicit child-only fallback remains,
  along with all three unmodified #92 test rows. Hover-back sent
  a spontaneous child Close without `popup_done` on the baseline.
  Traces are under `build/menu-audit-126/dismiss126/`.

### Regression tests and native replay

- The new offscreen matrix covers both pages and all three
  rail states, with a delayed hover return, immediate parent
  enter and a move off both popups. The quick case sends the
  parent enter explicitly because offscreen grabs route pointer
  moves to the child. The test checks the child closes, the
  parent keeps the hovered action, and a floating rail remains
  visible. The complete 18-row matrix passed after the fix.
- Reversing the production change in a `git archive 0c4c9c3`
  scratch tree with the final test file failed all 18 rows at the
  root visibility assertion. Logs are
  `build/menu-audit-126/red-final.log` and `green-targeted.log`.
  The targeted pass included #92, #99 and #57 teardown.
- Virtual KWin at 100% passed 36 scenarios across CPU and Memory
  with collapsed, expanded and floating rails. It checked the
  hover and leave cases, outside dismissal inside the main
  window at both popup levels and on the blank desktop with
  both layers open, F10, the Settings row, Left, Escape and
  focus return, interval and Share activation, Ctrl+1/2/3
  routing and the late-choice guard.

### Performance and checks

- Eight paired Release launches with 408 warm closes per build
  and event kind measured 158.468 → 52.439 µs GUI CPU for hover
  return. The old path also tore down the root popup and
  reparented the overlay. Outside-close medians were
  24.311 → 24.439 µs for root alone and 32.034 → 32.141 µs
  with the child open. These small differences changed
  direction across repetitions. The guard posts no deferred
  work. Commands and raw-log paths are in `docs/PERFORMANCE.md`.
- Release `-Wall -Wextra` had zero warnings and passed 7/7 CTest
  suites (91.70 s). Leak-checked ASan/UBSan passed 7/7 (94.94 s).
  An isolated ASan Wayland launch, Memory selection and exit
  passed. Desktop-file validation and `git diff --check` passed.
- All GUI runs used private D-Bus, throwaway config and Qt
  offscreen or virtual KWin. The final
  `pgrep -af "platinum-task-manager|ptm-"` returned no matches.
  The user's regular desktop review is pending.

## 2026-12-06, Gemini (Gemini 4 Neon) — audit of Codex's #126 fix

Audited Codex's uncommitted fix for **#126** in the working tree on
`0c4c9c3` (`aboutwindow.cpp`, `tests/aboutwindow-test.cpp`,
`docs/PERFORMANCE.md`, `CHANGELOG.md`, `PLAN.md`, `AUDIT.md`). No code
changed.

### Verdict

No new findings. **#126** is verified fixed in the working tree; the
user's regular desktop review remains pending.

### Code and Qt 6.12.1 verification

- `SettingsMenu::event()` (`aboutwindow.cpp:841–859`) scopes
  `QScopedValueRollback handling(m_root->m_handlingMenuEvent, true)`
  around `QMenu::event()` for `KeyPress`, `MouseButtonRelease`, `Enter`,
  `MouseMove`, and `Timer`. `SettingsMenu::eventFilter()`
  (`aboutwindow.cpp:883–893`) ignores synchronous `QEvent::Close` on
  `windowHandle()` while `m_root->m_handlingMenuEvent` is true, and
  still calls `m_window->closeOverlay()` (and `m_root->hide()` when
  `this != m_root && m_root->isVisible()`) for any `QEvent::Close` on a
  visible root or submenu outside those five events — specifically
  compositor `xdg_popup.popup_done` and client `MouseButtonPress`
  outside the popups (`QMenu::mousePressEvent()` -> `hideUpToMenuBar()`).
- Cross-checked every `hideMenu()` / `hideUpToMenuBar()` call site in
  Qt 6.12.1 (`qt6-base 6.12.1-1.1`, `build/menu-audit-126/qt/`):
  - `QMenuSloppyState::enter()` (`qmenu.cpp:797–807`, via
    `QMenu::enterEvent()` at `3526–3532`), `QMenuSloppyState::timeout()`
    (`qmenu.cpp:874–907`, via `QMenu::timerEvent()` at `3549–3567`), and
    `QMenu::mouseMoveEvent()` (`qmenu.cpp:3487–3521`, `hideMenu` at
    `3519` and `setCurrentAction` at `3503`/`3516`) all dispatch inside
    the guarded event types.
  - `QMenu::mousePressEvent()` (`qmenu.cpp:2920–2944`) is intentionally
    unguarded: outside clicks hit `hideUpToMenuBar()` (`2936`), while
    in-menu presses call `setCurrentAction(action, 20)` (`2942`), which
    with `popup != -1` defers any submenu close to
    `sloppyState.startTimerIfNotRunning()` (`qmenu.cpp:765–777`, guarded
    by `Timer`). `QMenu::leaveEvent()` (`qmenu.cpp:3537–3543`) does not
    hide `activeMenu`.
  - `QPlatformWindow::close()` (`qplatformwindow.cpp:350–353`) uses
    `QWindowSystemInterface::handleCloseEvent<SynchronousDelivery>(window())`,
    delivering `QEvent::Close` synchronously inside the rollback scope.
- No event-loop deferral was added: no stale-pointer risk, no double
  hide, and no race with `selectPage()`, `dismissForPageChange()`, or
  `#57` teardown (`~AboutWindow()`).
- Keeping the submenu-to-root propagation in `eventFilter()` is
  justified by the KWin traces (blank-desktop clicks send `popup_done`
  to child then root; in-window outside clicks send client pointer press
  with no `popup_done` and Qt closes child first) and keeps `#92`'s
  child-only fallback intact.

### Mutation, test coverage, and regression checks

- Backed up `aboutwindow.cpp`, reverted it to `0c4c9c3`, rebuilt
  `about-window-test`, and ran `settingsMenuHoverBack`: all 18 rows
  failed at `root->isVisible()`. Restored `aboutwindow.cpp` from backup,
  verified byte-identical (`cmp -s`), rebuilt, and confirmed all 18 rows
  pass.
- `git diff 0c4c9c3 -- tests/aboutwindow-test.cpp` adds only
  `settingsMenuHoverBack_data()`/`settingsMenuHoverBack()` and two
  includes (`+107` lines); zero existing test lines were modified or
  loosened (`settingsMenuPlatformDismissal` and all other `settingsMenu*`
  tests are untouched).
- `settingsMenuHoverBack` covers CPU and Memory across folded, docked,
  and floating rails for `delayed` (sloppy timeout), `quick` (parent
  `QEnterEvent` with `SH_Menu_SubMenuResetWhenReenteringParent = 1`),
  and `leave-both`, asserting submenu close, root open with hovered
  action active (`delayed`/`quick`), and floating overlay preserved.

### Performance, KWin evidence, and builds

- Recalculated all 408-event medians and ranges from
  `build/menu-audit-126/bench-{baseline,candidate}-{1..8}.log` (load
  `1.28 → 1.14`); every number matches `docs/PERFORMANCE.md`:
  - Outside, root alone: `24.311 → 24.439 µs` (`+0.128 µs`, sign flips
    across reps: 2 negative, 6 positive; consistent with `#92`'s
    `28.1 µs` offscreen baseline).
  - Outside, submenu open: `32.034 → 32.141 µs` (`+0.107 µs`, sign flips
    across reps: 3 negative, 5 positive).
  - Hover back, submenu close: `158.468 → 52.439 µs` (faster in 8/8
    reps by skipping root teardown and floating-rail reparent).
- Verified KWin evidence under
  `build/menu-audit-126/dismiss126/light-1-{baseline,verified}/`:
  10 baseline logs reproduce hover-back dismissal (`root=0 child=0
  floating=0 hovered=0`, 0 `popup_done`), and all 36 verified logs pass
  across CPU/Memory and all 3 rail states (`hover`, `leave`,
  `outside-app` with 2 `popup_done` child-first, `outside-child`,
  `outside-root`, `keys`).
- Independent checks run:
  - Release (`-Wall -Wextra`, 0 warnings): `ctest --test-dir build/release`
    passed 7/7 (91.68 s).
  - ASan/UBSan (leak checking on, 0 warnings): `ctest --test-dir build/asan`
    passed 7/7 (93.84 s).
  - `desktop-file-validate build/release/io.github.orlfman.PlatinumTaskManager.desktop`
    and `git diff --check` passed.
  - `AUDIT.md` status counts (`open P1 0, P2 2, P3 1`) and `PLAN.md`
    Claims (`ui: nobody`) verified.
- Limits: offscreen builds/tests and raw-log verification in this audit
  (no new KWin replay run by me; regular desktop review by the user is
  pending).

## 2026-12-06, Claude Code (Claude Opus 5.5) — review of the #126 fix

Reviewed Codex's fix and Gemini's audit in the working tree on
`0c4c9c3`. **#126 is fixed.** One new test gap, #127.

- **Code.** Widening the existing dispatch guard to `Enter`, `MouseMove`
  and `Timer` matches Qt 6.12.1. Every internal submenu close found in
  `qmenu.cpp` runs inside one of those five events, and
  `QPlatformWindow::close()` delivers the Close synchronously, so the
  rollback scope covers it. I also checked the click path Gemini named.
  A press on another root item, or on a separator or empty space, calls
  `setCurrentAction(action, 20)`. With `popup != -1` that only starts the
  sloppy timer (`qmenu.cpp:773–776`), so an unguarded `MouseButtonPress`
  can't trigger the old dismissal. Real outside dismissal still reaches
  the handler (`popup_done`, or the client press through
  `hideUpToMenuBar()`).
- **Mutation, per event.** Restored files were byte-compared each time.
  - Fix reverted to `0c4c9c3`: all 18 `settingsMenuHoverBack` rows fail
    at `root->isVisible()`.
  - `Enter` dropped: the 6 `quick` rows fail.
  - `Timer` dropped: the 12 `delayed` and `leave-both` rows fail.
  - `MouseMove` dropped: all 18 pass. See #127.
- **Checks.** Release rebuilt from the restored fix had zero warnings
  and passed 7/7 CTest (90.9 s). I didn't rerun ASan or the KWin
  replays. Gemini's ASan run and log recheck and Codex's 36 KWin
  scenarios stand.
- **Cost.** Hover-back close dispatch dropped from 158.5 to 52.4 µs
  because the root and overlay are no longer torn down. Outside
  dismissal is unchanged, within noise. No deferred work was added.
  Nothing needs acceptance.
- **#127 (P3, open; test gap, the code is right). The `MouseMove`
  guard added for #126 has no test.** In Qt 6.12.1,
  `QMenu::mouseMoveEvent()` closes the submenu synchronously in two
  cases:
  - The `EventDiscardsSloppyState` branch, which needs
    `SH_Menu_SubMenuUniDirection`.
  - The non-sloppy branch, where `setCurrentAction(action)` defaults to
    `popup = -1`, when the pointer moves onto a separator or empty space
    with sloppy menus off.

  The new test's `HoverStyle` forces uni-directional sloppy menus off
  and sloppy menus on, so neither case runs. Removing
  `case QEvent::MouseMove:` passes every test. A style or platform
  theme that takes either path would bring #126 back unnoticed.
  - **Fix:** add a `settingsMenuHoverBack` row, or a short sibling test,
    that closes the submenu through `mouseMoveEvent()`, for example with
    `SH_Menu_SubMenuUniDirection` on, or with sloppy menus off and a move
    onto the separator. Show it failing with only the `MouseMove` case
    removed, and passing with it.

## 2026-12-06, Codex (GPT-6) — #127 fixed in the working tree on `0c4c9c3`

- **#127 (P3, fixed).** Added twelve rows in
  `settingsMenuMouseMoveDismissesSubmenu`, covering CPU and Memory on the
  folded, docked and floating rail. Both Qt mouse-move close paths
  are exercised offscreen. Each row checks that the child closes
  during the mouse move, the root stays visible, the active action
  is correct, and a floating rail stays visible.
- For the separator path, a `QShowEvent` lets Qt reset sloppy tracking
  with the child still open. The subsequent move onto the separator
  selects no action because Qt treats separators as non-selectable.
  For the directional path, the test moves down and away from the
  child after an initial move over Update Interval. Qt discards
  the sloppy state and leaves Update Interval active because that
  branch skips action selection. The test uses Qt's real menu
  handlers and restores the application style after each row.
  The local Qt 6.12.1 source is in `build/menu-audit-126/qt/`
  (`qmenu.cpp:3080–3087,3487–3520` and `qmenu_p.h:165–238`).

### Mutation proof

The scratch source began as the working tree with the uncommitted
#126 fix. Each run removed only the indicated case label and ran
both hover test functions. Each failure was at root visibility.

| Removed guard | New mouse-move rows failing | Existing quick rows failing | Existing delayed and leave-both rows failing |
| --- | ---: | ---: | ---: |
| `MouseMove` | 12 | 0 | 0 |
| `Enter` | 0 | 6 | 0 |
| `Timer` | 0 | 0 | 12 |
| Restored source | 0 | 0 | 0 |

All 30 rows passed after restoration. The scratch and working-tree
`aboutwindow.cpp` byte-matched the original backup after each
mutation. Removing the new sibling test and two includes from the
test diff also reproduces the original test file byte-for-byte.
Logs and runner are under `build/menu-audit-127/` in
`MouseMove.log`, `Enter.log`, `Timer.log`, `restored.log`, and
`mutations.py`.

### Checks

- Warning-clean Release with `-Wall -Wextra` passed 7/7 CTest suites
  (91.05 s). Leak-checked ASan/UBSan passed 7/7 (94.83 s) and an
  isolated offscreen ASan app launch exited cleanly. Desktop-file
  validation and `git diff --check` passed.
- GUI tests used private D-Bus and throwaway config. The final
  `pgrep -af "platinum-task-manager|ptm-"` returned no matches.

## 2026-12-06, Gemini (Gemini 4 Neon) — audit of Codex's #127 fix

Audited Codex's uncommitted fix for **#127** in the working tree on
`0c4c9c3` (`tests/aboutwindow-test.cpp`, `CHANGELOG.md`, `AUDIT.md`).
No code changed.

### Verdict

No new findings. **#127** is verified fixed in the working tree.

### Test and Qt 6.12.1 verification

- Verified `aboutwindow.cpp` is byte-identical to the `#126` fix (no
  production code changed, so `#126`'s close-dispatch performance
  measurements stand unchanged).
- `git diff 0c4c9c3 -- tests/aboutwindow-test.cpp` removes or modifies
  zero existing test lines; only the new 12-row
  `settingsMenuMouseMoveDismissesSubmenu` test (plus `#126`'s 18-row
  `settingsMenuHoverBack` and includes) is added.
- Verified both synchronous `QMenu::mouseMoveEvent()` close paths in
  `settingsMenuMouseMoveDismissesSubmenu` against Qt 6.12.1
  (`build/menu-audit-126/qt/`):
  - **Directional path** (`SH_Menu_SubMenuUniDirection = 1`,
    `SH_Menu_SubMenuUniDirectionFailCount = 0`, explicit `LeftToRight`
    layout): moving down and away from the open submenu triggers
    `QMenuSloppyState::processMouseEvent()` returning
    `EventDiscardsSloppyState` (`qmenu_p.h:202–229`) and synchronous
    `d->hideMenu(d->activeMenu)` (`qmenu.cpp:3517–3519`), leaving
    `Update Interval` active.
  - **Separator path** (`SH_Menu_SubMenuUniDirection = 0`): sending
    `QShowEvent` resets sloppy tracking via `d->sloppyState.reset()`
    (`qmenu.cpp:3080–3088`) while keeping the submenu open, and moving
    onto the separator hits `(!action || action->isSeparator()) &&
    !d->sloppyState.enabled()` -> `d->setCurrentAction(action)` with
    default `popup = -1` (`qmenu.cpp:3500–3505,765–772`), closing the
    submenu synchronously and clearing `activeAction()`.
- All 12 rows cover CPU and Memory across folded, docked, and floating
  rails, assert immediate `!submenu->isVisible()` inside the `MouseMove`
  dispatch, `root->isVisible()`, expected `activeAction()`, and floating
  overlay visibility, and restore the application style via
  `qScopeGuard`.

### Mutation verification and checks

- Independently backed up `aboutwindow.cpp`, removed only
  `case QEvent::MouseMove:`, rebuilt `about-window-test`, and ran
  `settingsMenuMouseMoveDismissesSubmenu` and `settingsMenuHoverBack`:
  all 12 new rows failed at `root->isVisible()` (`20 passed, 12 failed`;
  all 18 existing hover rows passed). Restored `aboutwindow.cpp`,
  verified byte-identical (`cmp -s`), rebuilt, and confirmed all 30
  data rows pass (`32 passed, 0 failed`).
- Cross-checked Codex's `build/menu-audit-127/{MouseMove,Enter,Timer,restored}.log`
  and `mutation-summary.log`: `MouseMove` 12 failed, `Enter` 6 failed,
  `Timer` 12 failed, `restored` 0 failed — matches `AUDIT.md`.
- Independent checks run:
  - Release (`-Wall -Wextra`, 0 warnings): `ctest --test-dir build/release`
    passed 7/7 (90.77 s).
  - ASan/UBSan (leak checking on, 0 warnings): `ctest --test-dir build/asan`
    passed 7/7 (94.88 s).
  - `desktop-file-validate build/release/io.github.orlfman.PlatinumTaskManager.desktop`
    and `git diff --check` passed.
  - `AUDIT.md` status counts (`open P1 0, P2 2, P3 1`) and `PLAN.md`
    Claims (`nobody` across all areas) verified.
- Limits: offscreen builds/tests only (no production code changed;
  `#126`'s KWin replays and performance measurements stand, and the
  user's regular desktop review remains pending).

## 2026-12-06, Claude Code (Claude Opus 5.5) — review of the #127 fix

Reviewed Codex's test and Gemini's audit in the working tree on
`0c4c9c3`. **#127 is fixed.** No new findings. `aboutwindow.cpp` is
byte-identical to the #126 fix I reviewed, so #126's costs stand.

- **The test.** `settingsMenuMouseMoveDismissesSubmenu` (12 rows: CPU
  and Memory, all three rail states) reaches both synchronous closes in
  `QMenu::mouseMoveEvent()`:
  - **Directional.** A uni-directional sloppy style plus a move down
    and away from the child gives `EventDiscardsSloppyState` and
    `hideMenu()`. A style could really do this.
  - **Separator.** A synthetic `QShowEvent` on the root runs Qt's
    `sloppyState.reset()` (`qmenu.cpp:3080–3087`) with the child still
    open. A move onto the separator then takes the non-sloppy
    `setCurrentAction(action)` branch with `popup = -1`. This route is
    obscure, but it runs real Qt code, and the test comment says how
    the state is reached.

  The moves go straight to the root rather than through the child's
  grab forwarding. Either way the guard holds, because both menus share
  `m_root->m_handlingMenuEvent`.
- **Mutation.** With only `case QEvent::MouseMove:` removed, all 12 new
  rows fail at `root->isVisible()` and all 18 hover-back rows pass. The
  restored file byte-matched both my backup and the #126 fix. Codex's
  and Gemini's Enter and Timer mutations match mine from the #126
  review.
- **Checks.** Release rebuilt with zero warnings and passed 7/7 CTest
  (91.9 s). I didn't rerun ASan; Codex and Gemini both passed 7/7 with
  leak checking.

## 2026-12-07, Gemini (Gemini 4 Neon) — plan audit of `docs/PLAN-APP-CONTROL.md` (decision 27)

Audited the uncommitted Close Application and End Task plan in
`docs/PLAN-APP-CONTROL.md` and `PLAN.md` (status entry and decision 27)
against `829a9b4` (`systemdata.{h,cpp}`, `appcontrol.{h,cpp}`,
`aboutwindow.cpp`, `windowtasks.{h,cpp}`, `tests/aboutwindow-test.cpp`,
`docs/PLAN-MENU.md`, `AUDIT.md` #82, and `AGENTS.md`), plus read-only live
checks of `/sys/fs/cgroup`, `/proc`, and installed `.desktop` entries on
the user's machine. Audit only: no plan or code files edited.

### Findings

- **#128 (P1, End Task and Close built, verification pending) — Mislabelled-scope rule still signals another app's
  child helpers and falsely rejects Flatpak/Snap rows.**
  - **Evidence:** Live on this desktop,
    `app-org.chromium.Chromium-38065.scope` holds `/usr/lib/chatgpt/ChatGPT`
    (`38065`, `38298`, `38522`), `/usr/lib/chatgpt/resources/codex`
    (`38387`, `39079`), `/usr/bin/plasma-browser-integration-host` (`38282`),
    and `.../bin/node` (`39287`).
    - **With `org.chromium.Chromium.desktop` installed:** `cgroupApps()`
      (`systemdata.cpp:1444–1455`) puts all 7 PIDs into
      `groups["org.chromium.Chromium"]` with `scopes[pid]` set and never
      sends them to `unmatched`/`attributeProcesses()`. Section 3's rule
      ("a process whose executable belongs, by a unique launcher or wrapper
      directory, to a *different* desktop entry than the unit it sits in is
      never a target") checks `m_launchers`/`m_wrapperDirs`, which only
      index `/usr/lib/chatgpt` (exact directory, not subdirectories;
      `systemdata.cpp:1575–1587,2254–2255`). So Chromium's row skips the
      three `ChatGPT` PIDs **but still signals ChatGPT's `codex` (`38387`,
      `39079`), `node` (`39287`), and `plasma-browser-integration-host`
      (`38282`)**. The same happens for any foreign app in a unit whose
      `.desktop` `Exec=` is a native binary (`wrapperDirectory()` requires
      `#!`, e.g., `/opt/Antigravity/antigravity` is ELF) or lives in
      `/usr/bin` (e.g., `/usr/bin/steam`), and for a multi-app unit (e.g.,
      Konsole launching Dolphin: Dolphin's children don't match
      `org.kde.dolphin.desktop`). Also, with `chromium.desktop` installed,
      `38065` is not in `chatgpt`'s `row.pids` at all (only
      `app-chatgpt@...service`'s 13 helpers are), so neither row can end
      ChatGPT's main process — contradicting Section 3's "Split apps end
      completely."
    - **Without `org.chromium.Chromium.desktop` (today's desktop):**
      `appId()` returns `QString()` -> `unmatched` -> `attributeProcesses()`
      attributes all 7 PIDs to `chatgpt` via `38065`'s `wrapperDir` and
      parent ancestry. In `MemoryCollector::read()` (`systemdata.cpp:2249–2258`),
      `scopes[pid]` is empty and `controlExecutables` only inserts exact
      `entry->exe` or direct `entry->wrapperDir` children, leaving `codex`
      and `node` out of both `scopes` and `controlExecutables` (ChatGPT
      still does not end completely).
    - **Flatpak / Snap collision:** `systemdata.cpp:1380,1736–1737` produces
      Flatpak (`app-flatpak-<id>-*.scope`) and Snap (`snap.<name>.*.scope`)
      rows. Inside a container's mount namespace, `/proc/<pid>/exe` can match
      a host `.desktop` entry's path (e.g., Flatpak `org.mozilla.firefox`
      running `/usr/lib/firefox/firefox` when native `firefox.desktop` is
      installed), causing the mislabelled-scope rule to skip all of the
      Flatpak's own processes.
    - **Internal contradiction:** Section 3's "If the unit holds more than
      one app, the executable must also belong to this app" (lines 70–72)
      conflicts with "Launched children go with the app. A game started from
      Steam usually runs inside Steam's unit... End Task on Steam ends it
      too" (lines 105–108) whenever a launched game has its own `.desktop`
      file.
  - **Suggested fix:** Propagate foreign-app exclusion down the process tree
    within the unit (if a process belongs to a different desktop entry,
    exclude it and all its descendants in that unit). Exempt sandboxed
    container units (`app-flatpak-*`, `snap.*`, or differing `/proc/<pid>/ns/mnt`
    from `/proc/self/ns/mnt`) from host-path mislabelled-scope rejection.
    Reconcile the multi-app unit rule with the "launched children" rule, and
    log the `app-org.chromium.Chromium-<pid>.scope` attribution gap
    separately (noting that ChatGPT's main process cannot be ended from
    ChatGPT's row while `chromium.desktop` is installed until attribution is
    fixed).

- **#129 (P1, End Task and Close built, verification pending) — Session/display check skips Electron apps with
  NUL-clobbered `environ` (including ChatGPT's main process) and leaks
  across Wayland/X11 sessions.**
  - **Evidence:** Live `/proc/<pid>/environ` reads show that Electron /
    Chromium apps overwrite `environ` with NUL bytes (`uv_setup_args`), so
    neither `WAYLAND_DISPLAY` nor `DISPLAY` is present in `environ` for
    ChatGPT (`38065`, `38298`, `38522`, plus all 11 `ChatGPT` helpers in
    `app-chatgpt@...service`) or Antigravity (`37350`, `37589`, plus all 9
    helpers in `app-antigravity@...service`).
    - **False rejection on live desktop & fallback:** Section 3 (lines
      84–88) says a process with no display variable "still qualifies
      through its unit." Without `chromium.desktop`, ChatGPT's main process
      `38065` is **unscoped** (`scopes` empty, only `controlExecutables`
      populated) and has NUL-clobbered `environ`. Restricting the empty-display
      exemption to scoped processes skips `38065` (leaving ChatGPT running in
      the tray) and breaks every Electron app on non-systemd (`fallback`)
      systems.
    - **Cross-session wrong-process signal:** `aboutwindow.cpp:1793` only
      checks one variable (`WAYLAND_DISPLAY` on Wayland, `DISPLAY` on X11).
      Because `systemd --user` (`app.slice`) is shared across all sessions
      of the same UID, allowing any scoped process with an empty
      `WAYLAND_DISPLAY` on Wayland will match and signal a process in a
      separate X11 session (`DISPLAY=:1`, no `WAYLAND_DISPLAY`), and
      conversely on X11 will match a process in a separate Wayland-only
      session (`WAYLAND_DISPLAY=wayland-2`, no `DISPLAY`).
  - **Suggested fix:** Check both `WAYLAND_DISPLAY` and `DISPLAY` (plus
    `XDG_SESSION_ID` when present in both): reject any process where either
    display variable is non-empty and disagrees with the current session's
    value. Allow processes with neither display variable set (truly
    windowless or NUL-clobbered `environ`) for both scoped and
    `controlExecutables`-verified targets, and document the multi-session
    limit for NUL-clobbered unscoped processes.

- **#130 (P1, Close built, verification pending) — Close Application's window-close -> 2 s -> `SIGTERM`
  sequence has data-loss races and unspecified `m_tasks` / target
  lifetimes.**
  - **Evidence:**
    - **Premature `SIGTERM` before `WindowTasksModel` populates:** Section 7
      moves menu enablement off `WindowTasksModel` so it is not loaded on
      selection. Today (`aboutwindow.cpp:1730–1760`, `#81`),
      `WindowTasksModel` enumerates Wayland windows asynchronously. If Close
      lazily creates `m_tasks` and immediately calls `applicationWindows()`,
      `rowCount()` is `0`, so Close falls into step 3 ("App with no windows")
      and immediately sends `SIGTERM` to a windowed app with unsaved work
      without calling `requestClose()`. The same race occurs if the user
      clicks Close before async enumeration finishes.
    - **Unbounded window-close wait:** `requestClose` is asynchronous.
      Section 4 step 4 ("If a window is still open after step 1, stop") gives
      no timeout for deciding that a window stayed open. If an app shows a
      "Save changes?" prompt that the user cancels, an uncancelled `m_tasks`
      listener would stay armed and `SIGTERM` the app whenever the user
      later closes its window to the tray.
    - **2 s timer & lifecycle races:** Section 4 does not specify: (a)
      cancelling the 2 s timer if a window reappears or a new window opens
      during the wait; (b) when pidfds are prepared (preparing *after* the
      2 s wait from the live row by `app.id` risks signalling a brand-new
      instance relaunched within 2 s; preparing *before* `requestClose`
      pins the exact PIDs via pidfd, provided pidfds are released on
      cancel/timeout); (c) keeping `m_tasks` alive across selection changes,
      page switches, or window hide/minimize while a Close is pending — today
      `updateApplicationActions()` (`aboutwindow.cpp:1724–1729`) destroys
      `m_tasks` whenever `selectedApplication()` is null or sampling pauses;
      (d) cancelling a pending Close when Close is clicked again, End Task
      runs on the same app, or `AboutWindow` is destroyed.
  - **Suggested fix:** Specify a per-app Close state machine: (1) on Close,
    if `m_tasks` is not yet ready (and plugin loaded), wait asynchronously
    with a short bounded settle before deciding "no windows"; (2) prepare
    pidfds before `requestClose` (releasing them on cancel/timeout/exit) so
    PID reuse and relaunched instances cannot be signalled; (3) bound the
    post-`requestClose` window-close wait (e.g. 2–3 s) so step 4 disarms if
    any window stays open; (4) cancel the 2 s post-close timer if any
    matching window appears, if all pidfds exit, if End Task runs on that
    app, or in `~AboutWindow()`; (5) keep `m_tasks` alive only while a Close
    request is active, tearing it down once none remain.

- **#131 (P2, open) — Mislabelled-scope check has no data source in
  `prepareEndTask()` and risks adding steady idle work.**
  - **Evidence:** `prepareEndTask()` (`appcontrol.h:24–25`) only receives
    `const AppMemory &app`, which does not contain `m_launchers` or
    `m_wrapperDirs`. In `MemoryCollector::read()` (`systemdata.cpp:2136–2139`),
    `ensureProcessIndex()` only runs when `fallback || !unmatched.isEmpty()`.
    If all units match `.desktop` files (e.g., with `chromium.desktop`
    installed), the process index is never built. Moving `ensureProcessIndex()`
    or per-PID `readlink("/proc/<pid>/exe")` onto the 2 s `MemoryCollector::read()`
    path would add hundreds of `stat()`/`readlink()` syscalls per tick,
    violating Section 7 ("Nothing new runs while idle") and `AGENTS.md`
    Performance rules.
  - **Suggested fix:** Keep `MemoryCollector::read()` unchanged on the idle
    path. Build or snapshot the desktop launcher/wrapperDir index on demand
    on the worker thread inside `prepareEndTask()` (only when the user clicks
    Close or End Task).

- **#132 (P2, autostart rows and zero-target message built, verification pending) — `@autostart.service` exclusion and shared-launcher
  unscoped rows are unaddressed gaps against "every app row works."**
  - **Evidence:** `excludedUnit()` (`systemdata.cpp:1348–1351`) excludes all
    `*@autostart.service` units, rolling their PIDs into `excluded` (the
    System row). Live on this desktop,
    `app-arch\x2dupdate\x2dtray@autostart.service` (`pid=2119`) is hidden in
    System despite `/usr/share/applications/arch-update-tray.desktop`. Any
    tray app launched via XDG autostart either has no app row at all or, if
    it also has another unit, has its autostarted processes unreachable from
    its row. Separately, for unscoped rows (non-systemd fallback or unmatched
    units), `controlExecutables` (`systemdata.cpp:2234–2258`) is empty
    whenever `m_launchers[exe].size() > 1` (shared launchers such as
    `flatpak`, `snap`, `electron`, `python3`, or dual `.desktop` files) or
    when `Exec=` is a `/usr/bin` script (like `/usr/bin/steam`). Both actions
    will be enabled, End Task will show "No running processes for %1 could be
    verified", and Section 4 does not say whether Close Application gives
    feedback or fails silently when 0 targets verify.
  - **Suggested fix:** Document `@autostart.service` exclusion explicitly in
    `docs/PLAN-APP-CONTROL.md` (either as an intentional limit to keep
    autostarted desktop daemons in System, or as a separate attribution
    decision). Specify user-visible feedback when windowless Close
    Application verifies 0 processes so an enabled action never fails
    silently.

- **#133 (P2, End Task and Close tests built, verification pending) — Section 8 test plan cannot run fixture `appcontrol`
  tests or isolated transient-scope tests as written, and misses key safety
  cases.**
  - **Evidence:**
    - `appcontrol.cpp:46,57,109,162` hardcodes `/proc/%1`, `getuid()`,
      `SYS_pidfd_open`, and `SYS_pidfd_send_signal` (it does not accept a
      fixture root). Meanwhile `selectedApplication()` (`aboutwindow.cpp:1699`)
      returns `nullptr` whenever `m_paths.root != "/"`, blocking offscreen
      fixture UI tests from enabling actions or testing Delete ->
      confirmation.
    - Section 8's "test-created transient scope" (`systemd-run --user --scope`)
      talks to the user's live `systemd --user` manager over the real session
      D-Bus and is unavailable in private-D-Bus/non-systemd/sandboxed CTest
      runs.
    - Missing coverage for: (a) Chromium's row skipping ChatGPT's sub-helpers
      (`codex`, `node`) and multi-app child subtrees; (b) Electron
      NUL-clobbered `environ` and cross-session Wayland-vs-X11 rejection;
      (c) Flatpak/Snap row alongside a matching host `.desktop` file; (d)
      Close Application races (async `WindowTasksModel`, window reopening
      during 2 s wait, page switch/hide/teardown during wait); (e) planned
      updates to existing tests that assert disabled fixture rows
      (`tests/aboutwindow-test.cpp:1719,2535,2980`) and window-anchored
      exclusion of `unassociated` (`tests/aboutwindow-test.cpp:4024–4025`).
  - **Suggested fix:** Add an injectable process-probe/signal backend to
    `appcontrol` for offscreen fixture tests and a safe test seam for
    `m_paths.root != "/"` UI enablement tests. For real-signal scoped tests
    without touching `systemd --user`, spawn `QProcess` children (as
    `endTaskKeepsVerifiedProcessIdentity` at `tests/aboutwindow-test.cpp:3996`
    does) and pass the test's own cgroup path from `/proc/self/cgroup` into
    `app.scopes[childPid]` (with a synthetic non-matching scope on a sibling
    child that must remain running). Add the missing safety and Close-race
    test cases above.

- **#134 (P3, own-row End Task and Close built, verification pending) — Plan inaccuracies about today's code and own-row
  handling.**
  - **Evidence:**
    - Section 1 (`docs/PLAN-APP-CONTROL.md:18–19`) says the own row is
      excluded via `pid != getpid()` in `applicationWindows()` and
      `prepareEndTask()`, omitting `selectedApplication()`
      (`aboutwindow.cpp:1699`), which also excludes
      `app.id == u"io.github.orlfman.PlatinumTaskManager"_s` and
      `m_paths.root != u"/"_s`.
    - Section 6 should key own-row dispatch on
      `app.pids.contains(QString::number(getpid()))` (not `app.id` alone) so
      another instance in a different session isn't misidentified, and note
      that own-row `Close Application` calls `close()` (running normal `#57`
      teardown in `~AboutWindow()`), whereas own-row `End Task` calling
      `kill(getpid(), SIGKILL)` after `confirm` closes bypasses `~AboutWindow()`
      and any in-flight `QtConcurrent` tasks (e.g. `takeScreenshot()`).
    - Minor: `applicationWindows()` is at `aboutwindow.cpp:1705` (cited as
      "about `:1704`"), and Section 5 (`:141`) omits "in this session" from
      `aboutwindow.cpp:1808`.
  - **Suggested fix:** Update Section 1 to cite `selectedApplication()`
    (`aboutwindow.cpp:1699`), specify `app.pids.contains(QString::number(getpid()))`
    in Section 6, and correct the minor line/message references.

### Verified items (no finding)

- **System row & session-critical processes:** Confirmed `systemdata.cpp:2358`
  is the only row with an empty `app.id`. Live on this machine, `systemd --user`
  runs in `init.scope`, and `kwin_wayland`, `plasmashell`, `dbus-broker`,
  `kded6`, `ksmserver`, `pipewire`, and `xdg-desktop-portal` all run in
  `session.slice`, which `cgroupApps()` (`systemdata.cpp:2134`) never walks.
  Inside `app.slice`, `excludedUnit()` excludes `app-dbus*`, non-`app-` units
  (`dbus.socket`, `dconf.service`, `xdg-desktop-portal-gtk.service`) fail
  `appId()` and go to `excluded`, and `org.kde.plasmashell.desktop` has
  `NoDisplay=true`. Under fallback, no visible `.desktop` file on this
  machine targets `kwin_wayland`, `plasmashell`, `dbus-broker`, or `systemd`.
- **Tray icons not needed for identity:** Confirmed. Unit + UID + session +
  executable/pidfd proves far more than StatusNotifierItem would, and
  avoiding StatusNotifier avoids D-Bus traffic and idle wakeups.
- **`SIGTERM` to all verified processes vs. main process only:** Sending
  `SIGTERM` to every verified process (matching systemd's
  `KillMode=control-group`) is safer and more reliable than guessing a single
  main process: live on this machine, Steam's unit root (`8169`) is
  `/usr/bin/bash` (which defers `SIGTERM` while waiting on a foreground
  child), and Electron/split apps have multiple roots reparented to
  `systemd --user` (`1432`). Ordering parents before children in the signal
  loop is a cheap zero-delay refinement so browser/main processes receive
  `SIGTERM` first.
- **"Never escalate" vs. "no confusion":** Consistent with decision 27 once
  windowless Close reports 0 verified targets (#132).
- **Menu performance claim:** Moving menu enablement off `WindowTasksModel`
  genuinely eliminates plugin load, `WindowTasksModel` creation, and
  desktop-wide window-event wakeups on selection/right-click/page-switch,
  provided `m_tasks` is only created on Close Application and torn down once
  no Close is pending (#130), and the mislabelled-scope index is built on
  demand inside `prepareEndTask()` rather than in `MemoryCollector::read()`
  (#131).
- **Section 1 live facts & decision 24:** Confirmed Steam's live unit
  structure (1 bash wrapper, 2 `steam` clients, `srt-*`/`pv-adverb`, 9
  `steamwebhelper`s), Antigravity's split scope+service, ChatGPT's
  mislabelled Chromium scope + ChatGPT service, and decision 24 /
  `docs/PLAN-MENU.md` System-row greyed-out rule.

### Checks and limits

- Read-only inspection of source files, git status (`829a9b4` with
  uncommitted `PLAN.md` and `docs/PLAN-APP-CONTROL.md`), `/sys/fs/cgroup`,
  `/proc/<pid>/{exe,stat,environ}`, and installed `.desktop` files.
- No processes signalled, no D-Bus control calls, no windows closed.
  `pgrep -af "platinum-task-manager|ptm-"` returned no app/test processes.
- Limits: plan audit only — no code built or benchmarked; performance
  remains to be measured at implementation time per `AGENTS.md`.

## 2026-12-07, Claude Code (Claude Opus 5.5) — review of Gemini's app control plan audit

Checked #128–#134 against `829a9b4` and the live desktop (read-only:
`/proc`, `/sys/fs/cgroup`, desktop and autostart files, `loginctl`; no
signals, and no environment values printed). **All seven confirmed, at
Gemini's severities.** I'll revise the plan. #132's autostart part needs
the user's call first.

- **#128 confirmed.** `app-org.chromium.Chromium-38065.scope` holds
  `ChatGPT` ×3, `codex` ×2, `plasma-browser-integration-host` and a
  `node` from `~/.config/chromium/…`. No Chromium desktop entry is
  installed today, so the unit is unmatched and attributed by ancestry.
  With one installed, the plan's per-executable rule would still let
  Chromium's row signal `codex` and `node`. `wrapperDirectory()` needs a
  `#!` script in a private directory, so native launchers such as
  `/opt/Antigravity/antigravity` get no wrapper directory. Gemini's
  fix is right and also settles the contradiction with "launched
  children go with the app":
  - Inside a unit, a process whose executable uniquely belongs to
    another listed app, and its descendants in that unit, belong to that
    app, for counting as well as for targets.
  - Children with no desktop entry of their own, such as Steam games
    started through `steam://`, stay with the parent.
  - Flatpak and Snap units are exempt from host-path matching.

  This is an attribution change in the data layer, so the memory figures
  and End Task agree.
- **#129 confirmed.** Readable bytes in `/proc/<pid>/environ`:
  `ChatGPT` 38065 0 of 2,103, 38298 9 of 2,867; `antigravity` 37350 7 of
  2,095, 37589 13 of 2,185. None has a display variable. Steam (8332) and
  Firefox (2183) keep theirs. The same skip already happens today for
  non-anchor Electron helpers, since only window anchors are excused an
  empty display, so today's End Task on an Electron app ends little more
  than the window's own process. The cross-session hole is real.
  Gemini's fix works: compare both variables when present. I'd add one
  cheap guard. When preparing, read the user's graphical sessions from
  logind (`/run/systemd/users/<uid>` or `sd_uid_get_sessions`, on demand
  only). Excuse an empty display only when there is exactly one, as
  here: `loginctl` shows session 2 on `tty2` plus the manager. With
  more than one, require a positive match, and report skipped processes.
- **#130 confirmed.** `updateApplicationActions()` creates `m_tasks`
  lazily and drops it when there's no selection, and the window model
  fills asynchronously. A Close that decides "no windows" before it
  fills would send `SIGTERM` to a windowed app without asking it to close
  first, which risks data loss. The plan needs Gemini's state machine:
  - Wait for the model to settle, bounded.
  - Prepare pidfds before `requestClose`.
  - A bounded wait for the windows to close, and stop if one stays.
  - Cancel on a new window, End Task, a second Close or teardown.
  - `m_tasks` lives only while a Close is pending.
- **#131 confirmed.** `prepareEndTask()` takes only `AppMemory`, and the
  launcher index exists only when `fallback || !unmatched.isEmpty()`.
  Build what #128 needs on demand on the worker. Where the data layer
  needs it for counting, use the per-unit check only when a unit holds
  more than one executable family, measured, and nothing on the idle
  path otherwise.
- **#132 confirmed.** `excludedUnit()` sends every `@autostart.service`
  unit to System. That keeps hidden desktop parts out of the list
  (`/etc/xdg/autostart` has plasmashell, baloo, powerdevil, kaccess and
  others), but it also hides real apps started at login, such as
  `arch-update-tray` (pid 2119) today. Steam would be hidden too if set
  to start at login. **User decision:** show autostarted apps whose
  desktop entry is a normal app (shown in the app menu, not `NoDisplay`)
  as their own rows, or keep all autostart units in System. The
  zero-verified Close feedback part is a plan fix, with the same message
  End Task gives.
- **#133 confirmed.** `appcontrol.cpp` hard-codes `/proc`, `getuid()`
  and the pidfd syscalls, and `selectedApplication()` returns null for
  any fixture root. I agree with dropping the transient-scope idea: it
  would touch the user's systemd manager. Use `QProcess` children with
  the test's own cgroup, as `endTaskKeepsVerifiedProcessIdentity` does.
- **#134 confirmed.** `selectedApplication()` (`aboutwindow.cpp:1690`)
  also excludes the own app ID and non-`/` roots. Own-row detection by
  `getpid()` membership is the better key.

## 2026-12-07, Claude Code (Claude Opus 5.5) — app control plan revised for #128–#134

The user chose to show apps started at login as their own rows when
their desktop entry is visible in the app menu, and to keep hidden
desktop parts in System (decision 27.5). Where each finding went in
`docs/PLAN-APP-CONTROL.md`:

- **#128:** section 3.1.
  - Inside a unit, a process whose executable uniquely belongs to
    another listed app moves to that app's row with its descendants,
    for counting and for targets.
  - Children with no entry of their own stay with the parent.
  - Flatpak and Snap units, and other mount namespaces, are exempt.
  - The ChatGPT case resolves the same way with or without Chromium.
- **#129:** section 4.
  - Both display variables are compared.
  - A process with no display variable qualifies only when logind shows
    exactly one graphical session, looked up on demand.
  - This also fixes today's skip of Electron helpers.
- **#130:** section 5.
  - A per-app Close state machine: pidfds prepared first, a bounded
    settle of the window model, a bounded window-close wait that stops
    if a window stays, then a grace before `SIGTERM`, parents first.
  - Explicit cancel rules.
  - `m_tasks` lives while a Close is pending.
- **#131:** sections 3.1, 4 and 8.
  - Executable checks only in multi-executable units.
  - A per-PID cache keyed by start time.
  - The launcher index is rebuilt only when desktop files change.
  - Preparation lookups run on the worker.
- **#132:** sections 2.5 and 3.2 (autostart rows), and section 5 step 1
  (the zero-verified message on Close).
- **#133:** section 9.
  - Injectable process and signal sources.
  - A fixture seam in `selectedApplication()`.
  - Real signals only to `QProcess` children in the test's own cgroup,
    never through `systemd-run`.
  - Gemini's missing cases added.
  - The existing tests that change are named.
- **#134:** sections 1 and 7: corrected references, and own-row
  detection by `getpid()` membership.

The findings stay open until the steps that build them are verified.

## 2026-12-07, Codex (GPT-6) — app control step 1 in the working tree on `05b2f4e`

### Process membership and autostart

- **#128 attribution built.** A unique launcher match in a multi-executable
  unit moves the process and its descendants within that unit. Flatpak,
  Snap, and processes with a differing or unreadable mount namespace are
  exempt from the move. Moved PIDs retain their real cgroup paths. Unmatched
  units use the existing launcher and ancestry fallback. The ChatGPT fixture
  assigns all eight PIDs to ChatGPT in both configurations, including the
  one with a separate Chromium row. The separate row contains only its own
  PID. Unscoped fallback still reports control executables under the existing
  uniqueness rule.
- **#132 autostart built.** The decoded ID of an `app-<id>@autostart.service`
  must match a visible Applications desktop entry. NoDisplay, Hidden,
  desktop-environment filters, missing IDs, and `app-dbus*` keep their
  processes in System. The existing `systemdApps` assertion now expects the
  visible login app's PID and 150 KiB PSS in a sixth row. Its 60 KiB non-file
  PSS is removed from System, which drops from 3,950 to 3,890 KiB in the
  fixture. It uses a distinct PID from the intentionally duplicated
  excluded PID in that fixture.
- The terminal fixture verifies exact row membership, unchanged aggregate
  app PSS and System memory for the same process set, and CPU totals.
  The split unit uses PID CPU deltas. The cgroup baseline is discarded
  while the unit is split, then rebuilt before cgroup deltas resume.
  Work by tasks that exit between samples in a split unit stays in the
  System CPU residual. The unsplit `appCpuScopeAccounting` case still
  includes work by exited tasks through the cgroup counter.
- Scratch mutations disabled scoped reassignment and separately reset the
  identity cache each tick. Disabling reassignment failed
  `chatGptScope:chromium-installed` and `terminalScope`. The deliberately
  unchanged unmatched case already passes through ancestry. Clearing the
  cache failed `attributionCache` with two executable reads on a steady tick.

### Attribution cost and limits

- **#131 attribution cost.** The cold fixture read two executable links and
  two namespace links, including the sampler's own namespace. The steady
  tick read zero of each. One new child cost one executable read and one
  namespace read. PID reuse invalidated the affected cache entry, and a
  changed `comm` triggered revalidation at the same PID and start time.
  Same-name re-exec and namespace changes without a new PID, start time,
  or `comm` can retain a cached identity. These are limits of sampling
  with zero identity reads on an unchanged tick. Identity discovery checks
  executable links when multiple PIDs first appear in a unit. Launcher
  and namespace comparisons run when discovery finds multiple executables.
- Desktop-directory watches catch edits in place. The existing directory
  and symlink-target checks catch replacements and changes outside those
  directories. A failed watch uses the existing metadata scan.
- Paired Release fixture CPU rose by about 0.73 ms for the cold matched
  unit, 4.4–4.5 µs for steady mixed-unit ticks and 5.4–5.6 µs for
  launcher rebuild ticks. Steady indexed ticks saved 18.6–19.2 µs.
  Desktop worker means reversed direction across the pairs. Idle whole
  process CPU was 2.40% → 2.48% and 2.57% → 2.58%, with GUI CPU at
  0.02% in all four runs. The fixture costs, idle RSS/PSS, and context
  switch measurements are in `docs/PERFORMANCE.md`. Scheduler wakeups
  were not measured in the sandbox because tracepoint access was denied.
  Acceptance of the measured costs is pending.

### Live rows and verification

- Paired read-only snapshots on the KDE session showed Antigravity (9),
  ChatGPT (29), Claude (15), Dolphin (1), Firefox (26), Konsole (2),
  Steam (17), and System. Every process sampled in the Chromium-named
  scope landed in ChatGPT in both runs. The scope included ChatGPT (4),
  codex (2), node (2), plasma-browser-integration-host (1), and the active
  Codex session's helper processes. Chromium's installed-entry case is
  covered by the fixture. arch-update-tray (1) stayed in System. All 15
  system autostart entries had NoDisplay set, and zero PIDs from
  `session.slice` appeared in application rows.
- Reviewed the process identity inputs against the local htop source
  (`342dcaf99ea8`, `linux/LinuxProcessTable.c`) and installed
  libksysguard 6.8.4 headers for process start time, parent and cgroup.
  The installed Plasma System Monitor application model was queried
  read-only in a private offscreen session. The PTM row and visibility
  policy follows plan sections 3.1–3.2.
- Warning-clean Release with `-Wall -Wextra` and leak-checked ASan/UBSan
  passed all seven CTest suites. The leak-checked offscreen smoke
  launched and closed normally. The desktop probes read names and
  counts. GUI tests used a private D-Bus session and temporary config.
  The data changes introduce no process signalling. Existing tests and
  the idle helper used only processes they launched, with user approval.

## 2026-12-07, Antigravity (Gemini 4 Neon) — audit of app control step 1 in the working tree on `05b2f4e`

Audited Codex's step 1 (attribution and autostart) changes in the working tree
on `05b2f4e` against `AGENTS.md`, `docs/PLAN-APP-CONTROL.md` (sections 1, 3, 8,
9, 10), `docs/HANDOFF-APP-CONTROL-STEP1.md`, and #128/#131/#132. **No new
findings.**

### Verified

- **Move rule and safety (`systemdata.{h,cpp}`):**
  - `launcherOwner()` (`systemdata.cpp:1622–1634`) reuses the exact
    `attributeProcesses()` lookup order (exact path, file name, `#!` wrapper
    directory in private package dirs), requiring `ids.size() == 1` at each
    step, over `visibleApp()`-filtered `m_entries`.
  - Descendant propagation (`systemdata.cpp:2344–2365`) breaks immediately when
    `scopes.value(ancestor) != scope.key()` or `excluded.contains(ancestor)`,
    so parents outside the unit and reparented orphans never pull processes
    into another row.
  - No double counting: moves insert into `groups[owner]` and remove from
    `groups[scope->app]`, multi-scope PIDs clear `scopes[pid]`, and `nextCpu` /
    `sampled` deduplicate CPU and PSS across groups.
  - Moved processes retain their real cgroup path in `row.scopes`; unscoped
    fallback processes populate `row.controlExecutables` using cached
    executables.
  - Flatpak (`app-flatpak-*`), Snap (`snap.*`), and processes with a differing
    or unreadable `/proc/<pid>/ns/mnt` are exempt.
  - PID reuse and `exec()` invalidation: `m_processIdentities` checks
    `startTime` and `comm` `nameHash` and evicts stale entries at end of tick
    (`systemdata.cpp:2606–2609`).
- **Unit CPU accounting (`systemdata.cpp:2395–2457`):**
  - Split units (`scope->reassigned`) skip `cpu.stat`, leave no baseline in
    `nextScopeCpu`, and fall back to per-PID deltas keyed by `(startTime, app,
    scope)` plus newborn lifetime ticks. Returning to unsplit establishes a
    fresh `cpu.stat` baseline on the transition tick before resuming cgroup
    deltas.
- **Autostart and live desktop (read-only):**
  - `excludedUnit()` excludes only `app-dbus*`. `appId()` decodes
    `app-<id>@autostart.service` without prefix splitting and returns
    `std::nullopt` (System) when `<id>` is absent from `m_files`; `groups`
    filtering (`systemdata.cpp:2223–2234`) sends `NoDisplay`, `Hidden`, and
    wrong `OnlyShowIn`/`NotShowIn` entries to `excluded` (System).
  - Live read-only check of `/sys/fs/cgroup/.../app.slice` and desktop files:
    `app-arch\x2dupdate\x2dtray@autostart.service` (PID 2119) resolves to
    `/usr/share/applications/arch-update-tray.desktop` (`NoDisplay=true`) and
    stays in System; zero `session.slice` processes appear in app rows.
  - Live `app-org.chromium.Chromium-38065.scope` holds 13 PIDs (`ChatGPT` ×4,
    `codex` ×2, `plasma-browser-integration-host`, `node` ×2, `node_repl` ×3,
    `codex-code-mode-host`), all rooted at PID `38065`
    (`/usr/lib/chatgpt/ChatGPT`, matched via `/usr/bin/chatgpt ->
    ../lib/chatgpt/codex-launcher`). Without a Chromium entry it resolves via
    `attributeProcesses()`; with one installed, code trace and
    `chatGptScope:chromium-installed` confirm all 13 move to ChatGPT and
    Chromium holds only its own PIDs.
- **Tests and independent mutations (`tests/systemdata-test.cpp`):**
  - All handoff cases are present (`chatGptScope` unmatched &
    chromium-installed, `terminalScope` with totals/split CPU/Hidden
    unsplit/shared-launcher ambiguity, `steamService`, `sandboxedScopes`,
    `loginApplications`, `attributionCache`).
  - Only existing test edited vs `05b2f4e`: `SystemDataTest::systemdApps()`,
    updated intentionally for visible `app-autostart@autostart.service`
    becoming a 6th row (`"Z Autostart"`, PID 210, 150 KiB PSS, System non-file
    PSS `3950 -> 3890`), explained in `CHANGELOG.md` and `AUDIT.md`.
  - Mutation 1 (disabled move loop): `chatGptScope(chromium-installed)` failed
    (`apps[0].kib` 100 vs 800) and `terminalScope` failed (`rows.size()` 2 vs
    3); restored and verified byte-identical via `cmp`.
  - Mutation 2 (disabled identity cache hit): `attributionCache` failed
    (`reads.executables` 5 vs 2); restored and verified byte-identical via
    `cmp`.
- **Performance logs and scope:**
  - Every figure in `docs/PERFORMANCE.md` matches the raw logs in
    `build/app-control-step1/` (`fixture.log`, `window-*.log`, `idle-*.log`,
    `live-load.log`). Steady ticks perform 0 executable and 0 namespace reads.
    Measured costs (+0.73 ms cold index build, +4.4–4.5 µs steady mixed-unit
    fixture, +5.4–5.6 µs rebuild, −18.6–19.2 µs unchanged indexed savings,
    +80–152 KiB idle RSS, +101–131 KiB PSS) reflect real work and await user
    acceptance.
  - Scope clean: no edits to `appcontrol.*`, `aboutwindow.*`, `windowtasks.*`,
    menus, `selectedApplication()`, or Close/End Task behaviour.

### Checks and limits

- Release (`-Wall -Wextra`): 0 warnings; `ctest --test-dir build/release` 7/7
  passed (91.55 s).
- ASan/UBSan (`-Wall -Wextra`, leak checking enabled): 0 warnings;
  `ctest --test-dir build/asan` 7/7 passed (93.88 s).
- `pgrep -af "platinum-task-manager|ptm-"` confirmed no leftover processes.
- Limits: scheduler wakeups remain unmeasured in the sandbox (documented in
  `docs/PERFORMANCE.md`); user's performance acceptance and regular desktop
  review remain pending. Same-name re-exec without `comm`/PID/`startTime`
  change and single-executable mislabelled scopes are known limits of the
  zero-read steady cache and multi-executable unit rule.

## 2026-12-07, Claude Code (Claude Opus 5.5) — review of app control step 1

Reviewed Codex's step 1 and Gemini's audit in the working tree on
`05b2f4e`. The build is sound except for one gap, #135, which came from
my own plan.

- **Code.**
  - The move rule reuses the `attributeProcesses()` lookup through
    `launcherOwner()`.
  - Descendants move only within their unit.
  - A moved process carries its real scope.
  - Split units drop the unit `cpu.stat` and use per-PID deltas.
  - Autostart units resolve without prefix splitting and stay in System
    unless their entry passes `visibleApp()`.

  Codex added an inotify watch on the desktop directories. The handoff
  didn't ask for it, but it's needed. With `canSplit`, `ensureProcessIndex()`
  now runs on almost every tick, and without the watch it would `stat`
  every desktop file each time. The watch turns that into one
  non-blocking `read()`, and the old scan stays as the fallback. That's
  the 18.6–19.2 µs saving.
- **#135 (P1, open; step 1 working tree; caused by
  `docs/PLAN-APP-CONTROL.md` 3.1's cost rule, now corrected). A
  mislabelled unit holding only one executable is never checked.**
  `canSplit` needs `pids.size() > 1`, and the move loop runs only when
  the unit is `mixed` (more than one distinct executable). That
  matches the plan's "check executables only in units that hold more
  than one executable", and that rule is wrong.
  - **Reproduced** with a temporary probe in `about-system-data-test`:
    - `app-org.chromium.Chromium-200.scope` holding only
      `/fixture/chatgpt/ChatGPT` ×3, with a Chromium entry installed.
    - Result: all three PIDs in `org.chromium.Chromium`'s row.
    - The test file was restored and byte-compared.
  - **Why it matters:** this is #128's own case before ChatGPT starts
    `codex`. At launch its scope holds only ChatGPT processes. Step 2
    acts on what a row counts, so End Task on Chromium would kill
    ChatGPT.
  - Today's desktop is unaffected only because no Chromium entry is
    installed.
  - **Fix:**
    - Run the foreign-executable check in every matched, non-sandboxed
      unit, single-process and single-executable units included. The
      per-PID cache keeps steady ticks at zero reads, and the cold cost
      grows by one link read per process that isn't already read.
    - Keep the move per process with descendants, as now.
  - **Tests:**
    - A single-executable mislabelled unit, and a single-process one,
      both move to the right row.
    - A unit whose executable is claimed by its own app stays.
    - A unit whose executable no entry claims stays.
    - Mutation: restoring the `mixed`/`size() > 1` limit fails them.
    - Re-measure the cold and steady fixture costs and idle.
- **Known limit, accepted and not a finding:** a same-name `exec` at the
  same PID and start time keeps the cached executable. Step 2 reads the
  executable fresh at preparation, so its process-control check fails
  closed. Codex and Gemini both documented it.
- **Mutation and checks.** My #135 probe is above. Gemini's two
  mutations (move loop, cache) match the tests Codex added. Release
  rebuilt from the restored tree with zero warnings and passed 7/7
  CTest (91.5 s).
- **Costs:**
  - Idle CPU 2.40 → 2.48% and 2.57 → 2.58%, within noise. GUI 0.02%.
  - RSS +80–152 KiB of about 82 MiB.
  - PSS +101–131 KiB of about 21 MiB.
  - Fixture: +0.73 ms cold, +4.4–4.5 µs steady mixed-unit,
    −18.6–19.2 µs steady indexed.

  The memory is the identity cache the plan asked for, so it's real
  work. User acceptance should wait until the #135 fix is re-measured.

## 2026-12-07, Codex (GPT-6) — #135 fixed in the working tree on `05b2f4e`

Claude's probe put all three ChatGPT PIDs in Chromium when the named
scope had only ChatGPT's executable. The collector now checks every
matched, non-sandboxed unit, including a unit with one PID or one
executable. It uses the existing launcher lookup, same-unit ancestry,
mount checks, CPU accounting and PID identity cache.

Both new fixture rows assign the entire mislabelled scope to ChatGPT,
including the one-PID case. Chromium retains its own PID. A unit
running its own launcher and a unit with an unclaimed executable
retain their processes. The moved PIDs keep their original scope.
Restoring the prior size and mixed-executable limits in a scratch
checkout failed both new rows. Both passed after restoration, with
the restored source byte-compared against the pre-mutation backup and
the working-tree source. Existing test cases were preserved.

The syscall counters recorded zero executable and namespace reads
on steady ticks. One new PID claimed by its own app took one
executable read and zero namespace reads.

The live, read-only pair had the same rows and counts. Antigravity (9),
ChatGPT (29), Claude (15), Dolphin (1), Firefox (29), Konsole (2),
Steam (17), and System appeared in both. The Chromium-named scope's
ChatGPT (4), codex (2), node (2), plasma-browser-integration-host (1),
and session helpers stayed in ChatGPT. arch-update-tray (1) stayed
in System, and zero `session.slice` PIDs appeared in app rows.

Release with `-Wall -Wextra` and leak-checked ASan/UBSan both built
without warnings and passed 7/7 CTest suites. GUI instances used a
private D-Bus session and throwaway config.
The leak-checked offscreen launch closed normally. A separate trace
checked the inotify fast path. Stat calls to the 80 example desktop
files totaled 80 for both one and 20 steady singleton ticks, each
including the initial index build.

Paired Release results against the pre-fix working tree show about
0.63 ms more CPU on the first singleton tick to build the launcher
index and 5.1–5.7 µs more on cold homogeneous ticks. The singleton
steady tick held at about 15.5 µs and the mixed steady tick fell by
2.2–2.5 µs after dropping the executable-discovery pass. Applications
idle process CPU was 2.53% → 2.54% and 2.85% → 2.50% in the two orders.
The 429 worker switches in one fixed run did not recur. The reverse
pair was 51 → 47, and the follow-up was 58 → 54 with 22 → 23
involuntary switches. RSS, PSS, worker timing and commands are in
`docs/PERFORMANCE.md`. Step 1's measured costs await user acceptance.

## 2026-12-07, Antigravity (Gemini 4 Neon) — verification audit of #135 in the working tree on `05b2f4e`

Audited Codex's `#135` fix in the uncommitted step 1 working tree on `05b2f4e`
(diffed against both `05b2f4e` and the pre-`#135` step 1 baseline in
`build/app-control-135/baseline-src/`). **No new findings; #135 verified.**

### Verified

- **Code (`systemdata.cpp`, `systemdata.h` unchanged vs step 1):**
  - `appScopes` move loop (`systemdata.cpp:2281–2343`) removed both the
    `scope.pids.size() > 1` (`canSplit`) gate and the separate `mixed`
    executable-discovery pass. Every matched, visible, non-sandboxed unit —
    including single-process and single-executable units — is now checked.
  - A unit whose executable is claimed by its own app (`owner == scope->app`)
    or by no unique entry (`owner.isEmpty()`) is not added to `foreign`, skips
    `sameMount()`, and stays in its own row.
  - `needsProcessIndex` (`systemdata.cpp:2216–2217`) now covers every matched
    unit (`!scope.app.isEmpty()`), so `ensureProcessIndex()` populates
    `m_entries` and `m_launchers` once cold (removing the redundant per-entry
    `refreshDesktopEntry()` branch) and returns immediately on steady ticks
    while `m_desktopWatchesComplete` is true.
  - Confirmed unchanged vs step 1: `launcherOwner()`, same-unit-only
    descendant propagation, Flatpak (`app-flatpak-*`), Snap (`snap.*`), and
    mount-namespace exemptions, split-unit per-PID CPU accounting, autostart
    visibility filtering, and the `m_processIdentities` cache.
- **Cross-app edge cases (now that every unit is checked):**
  - **Web-app / PWA running a browser binary:** standard browser-generated PWA
    entries put the browser binary in `Exec=`, so both the browser and PWA
    entries resolve to the same `entry.exe` (and `wrapperDir`, if any);
    `m_launchers[exe].size() >= 2` makes `launcherOwner()` return empty, so
    each unit keeps its own processes (correct). A custom wrapper script whose
    `Exec=` points to a separate script that execs a uniquely owned browser
    binary moves into the browser's row — structurally identical to a
    mislabelled scope and an expected consequence of the rule.
  - **Steam game shortcut whose unit runs `steam`:** verified against the
    installed `/usr/share/applications/steam.desktop` and seven user shortcuts
    in `~/.local/share/applications/` (`Exec=steam steam://rungameid/...`).
    All resolve to the same canonical executable (`m_launchers[exe].size() > 1`),
    so `launcherOwner()` returns empty and neither moves into the other
    (correct). A shortcut using `xdg-open steam://...` when no other shortcut
    claims `steam` would move a spawned `steam` client into Steam's row, which
    is also correct.
  - **Launcher scripts:** a `#!` wrapper launching an unclaimed binary (or a
    private package binary under its own `wrapperDir`) stays in its own row
    (correct). A wrapper launching another uniquely owned app's binary moves
    that binary and its descendants to the target app's row. (`Terminal=true`
    entries such as `htop.desktop` already run a multi-executable
    `konsole` + `htop` unit and were unchanged by `#135`.)
  - **Entries sharing one executable:** verified against installed pairs such
    as `mpv.desktop` and `mpv-igpu.desktop`; `m_launchers[exe].size() >= 2`
    yields an empty `launcherOwner()`, so both stay in their own rows
    (correct).
- **Tests and independent mutation (`tests/systemdata-test.cpp`):**
  - Diff against step 1 confirms zero existing test lines were edited; diff
    against `05b2f4e` confirms only step 1's intentional `systemdApps()` update
    for the visible `@autostart.service` row. Nothing was loosened.
  - `singleExecutableScope` covers both `single-process` (1 PID) and
    `single-executable` (3 PIDs) mislabelled scopes moved to `chatgpt` with
    original scope paths preserved, own-app units (`chromium`, `terminal`) and
    an unclaimed-executable unit (`other`) staying put, cold read counts
    (`count + 4` executables, `count + 1` namespaces), steady-tick zero reads
    (`0` executables, `0` namespaces), and `1` executable / `0` namespace
    reads for a newly spawned own-app child.
  - Independent mutation restoring step 1's `size() > 1` / `mixed` limit from
    `build/app-control-135/baseline-src/systemdata.cpp` failed both new rows
    (`single-process` and `single-executable`: `Actual (first.size()): 4`,
    `Expected: 5`). Restored from backup, verified byte-identical with `cmp`,
    rebuilt, and confirmed both rows pass.
- **Performance and raw logs (`build/app-control-135/`):**
  - Every figure in `docs/PERFORMANCE.md` (fixture medians, 12-tick live
    window means computed directly from `window-*.log`, idle CPU/switches/RSS/
    PSS and repeat breakdown from `idle-*.log`) matches the raw logs exactly.
  - `desktop-stat-1.log` and `desktop-stat-20.log` both record exactly `80`
    stat calls to `applications/example-*.desktop`, confirming
    `ensureProcessIndex()` hits the inotify fast path on steady ticks.
  - Cost increases are explained as real work: `+~0.63 ms` cold singleton CPU
    to build the 82-entry launcher index on first use, `+5.1–5.7 µs` cold
    homogeneous CPU for launcher/namespace checks on 3 foreign matches, and
    `+0.19–0.37 µs` steady homogeneous CPU; mixed steady ticks improved by
    `2.2–2.5 µs` by removing the separate discovery pass.
- **Live, read-only desktop check:**
  - Ran `build/app-control-135/measure-baseline rows` vs
    `build/app-control-135/measure-candidate rows` (names and counts only; no
    environment blocks read). Both reported identical app rows: Antigravity
    (15/14, transient shell child), ChatGPT (26), Claude (15), Dolphin (1),
    Firefox (29), Konsole (2), Steam (17), and System. All 13 processes in
    ChatGPT's Chromium-named scope (`ChatGPT` ×4, `codex` ×2,
    `codex-code-mode-host` ×1, `node` ×2, `node_repl` ×3,
    `plasma-browser-integration-host` ×1) stayed in ChatGPT,
    `arch-update-tray` (1) stayed in System, and `0` `session.slice` processes
    appeared in app rows.

### Checks and limits

- Clean Release build (`-Wall -Wextra`, `--clean-first`): 0 warnings;
  `ctest --test-dir build/release` 7/7 passed (92.27 s).
- ASan/UBSan build (`-Wall -Wextra`, leak checking ON): 0 warnings;
  `ctest --test-dir build/asan` 7/7 passed (96.60 s).
- `pgrep -af "platinum-task-manager|ptm-"` confirmed no leftover processes.
- Limits: scheduler wakeups remain unmeasured in the sandbox; step 1's
  measured costs (including `#135`'s cold singleton index build) and regular
  desktop review await the user.

## 2026-12-07, Claude Code (Claude Opus 5.5) — #135 fix verified

- I reran my original probe on the fixed tree:
  `app-org.chromium.Chromium-200.scope` holding only ChatGPT ×3, with a
  Chromium entry installed. All three PIDs are now in ChatGPT's row.
  Before the fix they were in Chromium's. The test file was restored
  and byte-compared.
- Codex dropped both the `size() > 1` gate and the separate
  executable-discovery pass, so every matched, non-sandboxed unit goes
  through the same `launcherOwner()` check.
- Gemini's mutation confirms the new `singleExecutableScope` rows guard
  it. Its check of Gemini's edge cases also holds up against the user's
  real entries: PWAs, the seven Steam game shortcuts, mpv and
  mpv-igpu. Shared executables give no unique owner, so nothing moves.
- Release rebuilt with zero warnings and passed 7/7 CTest (92.5 s).
- **Costs for step 1 with #135, for the user:**
  - Applications idle CPU within noise in both orders.
  - GUI unchanged.
  - RSS +80–152 KiB of about 82 MiB.
  - PSS about +100–130 KiB.
  - About 0.6–0.9 ms on the first tick to build the launcher index.
  - Steady ticks read nothing new and are a few µs either side of the
    baseline.

  All of it is the identity cache and index the plan asked for: real
  work, not avoidable code.

## 2026-12-07, Codex (GPT-6) — app control step 2 in the working tree on `5d783a4`

The base for code and measurements is `f8a7aab`. The sole intervening
commit adds the step 2 handoff.

- **#128, End Task built.** Targets come only from the row's PID set.
  Scoped PIDs can have different executables or span several units. The
  worker revisits membership for only the selected units with the
  collector's launcher and identity cache. It checks cgroup, mount
  namespace and same-unit ancestry before the per-PID signal checks.
  A fixture warmed the cache and changed a same-unit launcher's
  executable with the same PID, start time and process name. Neither
  that launcher nor its child remained in the original target set.
  The fixture also verified zero opens of PSS, CPU sampling or unrelated
  unit files. Step 1's sampling and row attribution rules still apply.
- **#129, End Task built.** Both display variables must agree when set.
  The one-session check reads logind's runtime files once during
  preparation if needed. Missing or inconsistent state, zero sessions and
  multiple graphical sessions fail closed. UI results distinguish session
  and identity skips.
- **#133, End Task built.** Fixtures inject procfs, UID, the session count
  and pidfd operations. Fixture selections require an injected source
  rooted at the fixture's proc directory. Real SIGKILL tests use only
  test-owned children. A private PID namespace reused the original child's
  numeric PID, and the replacement stayed running.
- **#134, End Task built.** Check the current PID and reject it from any
  other row. The injected sender saw the other instance before self. End
  Task on the own row bypasses normal teardown. The own-row Close work
  remains in step 3.
- **#82 and changed expectations.** The CPU-page test first verifies
  End Task enabled on Applications, and still verifies disablement after
  leaving the page. The menu tests preserve the no-selection and System
  checks and require End Task for a selected windowless row. The popup
  keeps its pinned-row, stale-dispatch and Cancel-by-default tests.
  Its Close state still follows the model. The live-child test now
  requires the formerly unassociated row member to receive SIGKILL.
  Another display and a nonmatching scope are still excluded.

- **Performance acceptance.** The user asked to remove the original
  44 ms full-collector reread. The narrow checks measured 0.262 ms
  for Steam, 0.314 ms for Antigravity and 0.230 ms for the split
  fixture. Isolating the menus reduced the apparent 21 µs gap to
  about 8 µs. Enabling the action in the baseline reproduced that
  cost. The user accepted both costs on 2026-12-07. The paired runs
  and probe commands are in `docs/PERFORMANCE.md`.

### Verification and live preparation

- Warning-clean Release CTest passed 7/7 in 92.36 s. Leak-checked
  ASan/UBSan CTest passed 7/7 in 95.75 s, plus a clean offscreen
  launch. The desktop file passed validation. The existing dependency
  set is unchanged.
- All three requested mutations failed their intended fixture rows.
  The source was byte-compared and those rows passed after restoration.
  An actual PID reuse in a test-owned PID namespace left the replacement
  child running.
- The approved nested KWin test confirmed End Task for a windowless
  child. The child received SIGKILL and its test-owned sibling stayed
  running. GUI checks used private D-Bus and throwaway configuration.
- Live preparation sent no signals and printed counts only. Steam
  verified 17 of 17 and Antigravity 13 of 13. ChatGPT verified 31 of 32,
  with one identity skip and zero session skips. Firefox verified 31
  of 31 in the earlier read-only run and had no row in the final run.
  There was no running task-manager row in the final ordinary live
  sample. A separate probe with temporary launcher metadata verified
  one of one in its own row on this desktop. Every present requested
  row had at least one verified target.
- Idle process CPU was 1.30% to 1.30% and 1.37% to 1.25% in the two
  orders. Worker tick and delivery medians did not increase. RSS,
  PSS, context switches and the tracepoint access limit are recorded
  in `docs/PERFORMANCE.md`. Regular desktop review remains pending.
  Close Application remains the step 3 work.

## 2026-12-07, Antigravity (Gemini 4 Neon) — audit of app control step 2 in the working tree on `5d783a4`

Audited Codex's uncommitted app control step 2 build (End Task for every
Applications row except System) in the working tree on `5d783a4`
(`appcontrol.{h,cpp}`, `aboutwindow.{h,cpp}`, `systemdata.{h,cpp}`,
`tests/aboutwindow-test.cpp`, `tests/systemdata-test.cpp`, `AGENTS.md`,
`CHANGELOG.md`, `docs/PERFORMANCE.md`, `AUDIT.md`). **No new findings.**

### Verified

- **Target rules and identity (`appcontrol.{h,cpp}`, `systemdata.{h,cpp}`, `aboutwindow.cpp`):**
  - **Owner, PID 1, kernel threads:** `prepareEndTask()` rejects `pid <= 1`
    and non-canonical PID strings (`text != QString::number(pid)`), rejects
    kernel threads via `processExecutable()` (`readlink` + `stat` on `exe`),
    and enforces `stat(/proc/<pid>).st_uid == uid` in `Target::matchesIdentity()`
    at both preparation and signal time.
  - **Session checks:** `graphicalDisplays()` parses both `WAYLAND_DISPLAY`
    (resolved against `XDG_RUNTIME_DIR`) and `DISPLAY`, failing closed on
    conflicting duplicate keys. `Target::matchesSession()` rejects any
    mismatched or cross-session display (`WAYLAND_DISPLAY` on X11-only,
    `DISPLAY` on Wayland-only, or differing values). Processes with neither
    display variable pass only when `sessionCount == 1`, failing closed on
    `0`, `> 1`, or `-1`.
  - **PID reuse, executable swap, and cgroup change:** pidfds are opened
    before reading `exe` and attribution; `Target::matchesIdentity()` checks
    `ProcessHandle::alive()` (`poll` `POLLIN == 0`) both before and after
    checking UID, `processInScope()`, and `processExecutable()` (path,
    `st_dev`, and `st_ino`). `endTask()` re-checks `alive()`, scoped
    attribution, session, and identity before calling `pidfd_send_signal`.
  - **Moved-row narrow re-check (`MemoryCollector::scopedControlPids`):**
    revisits only the selected row's units under `m_collectionMutex` using
    fresh `processInScope()`, `processStatSample<true>()` (identity only),
    `processExe()` (invalidating cached `m_processIdentities` even on
    same-`comm` re-exec), `mountNamespace()`, and same-unit ancestry
    (nearest foreign launcher for matched units; highest launcher for
    unmatched units; Flatpak/Snap/foreign-mount exemptions preserved).
    Performs no PSS or CPU sampling.
  - **Races (`#82`):** `m_collectionMutex` serializes sampling and
    `scopedControlPids()`, and `m_collector` is a `std::shared_ptr` captured
    by `systemEndTaskSource()` so window teardown cannot UAF an in-flight
    worker. `endSelectedApplication()` copies `*app` and `app->name`, sets
    `m_endingTask = true`, and disables actions immediately, blocking a
    second Delete or menu trigger during preparation, confirmation, and
    signalling. Popup persistent-row tracking (`#82`) is unchanged.
- **Session lookup (`graphicalSessionCount`):**
  - Reads `/run/systemd/users/<uid>` and `/run/systemd/sessions/<id>` lazily
    on demand during preparation only (never on idle, sampling, or menu
    open). No `libsystemd` dependency was added (`CMakeLists.txt` unchanged).
    Missing files, missing/empty `SESSIONS=`, mismatched `UID=`, missing or
    unknown `TYPE=`, path-traversal session IDs, and mid-read `SESSIONS=`
    changes all return `-1` (fail closed).
  - Read-only check on this desktop (UID `1000`): `SESSIONS=3 2` (session `3`
    `TYPE=unspecified`, session `2` `TYPE=wayland`), reporting `1` graphical
    session.
- **Own row (`TaskManagerId`):**
  - Audited all three callers of `selectedApplication()`:
    `updateApplicationActions()` and `closeSelectedApplication()` still gate
    `m_tasks` and Close Application on `m_paths.root == "/"` and
    `app->id != TaskManagerId`, so dropping the own-ID exclusion enables
    nothing unintended.
  - `prepareEndTask()` skips `getpid()` for identity whenever
    `app.id != TaskManagerId` and places `getpid()` into `targets.self` on
    its own row. `endTask()` signals `targets.processes` first and
    `targets.self` last, only after `confirmEndTask()`'s `QDialog::finished`
    confirms the destructive button. The deliberate bypass of
    `~AboutWindow()` and in-flight work on self-`SIGKILL` is documented.
- **Scope:**
  - Close Application remains window-based (`m_tasks` created only for it);
    the System row keeps both items disabled (decision 24); step 1's
    `MemoryCollector::read()` attribution is unchanged.
- **Tests and independent mutations:**
  - All handoff cases are present (`SystemDataTest::scopedControlPids` with
    inotify watches; `AboutWindowTest::endTaskVerifiedRows`,
    `endTaskSessions`, `endTaskLogindState`, `endTaskRejectsStaleRow`,
    `endTaskRechecksIdentity`, `endTaskOwnRow`, `endTaskWindowlessDelete`,
    `endTaskWindowlessMenu`, real-signal `endTaskKeepsVerifiedProcessIdentity`
    with `/proc/self/cgroup` and surviving siblings, and isolated-namespace
    `endTaskPidReuse`).
  - Diffed every edited existing test line against `5d783a4`: all edits
    (`m_collector->`, CPU-page/menu/popup End Task enablement on windowless
    selected rows, and `windowless` child in
    `endTaskKeepsVerifiedProcessIdentity`) are intentional, documented, and
    not loosened. Zero tests or tools call `systemd-run` or the user's
    systemd manager.
  - Independent mutations on `appcontrol.cpp` (restored and verified
    byte-identical via `cmp -s` after each):
    1. Loosened empty-display session rule: `endTaskSessions(two-sessions)`
       failed (`Actual: 2`, `Expected: 0`).
    2. Removed own-PID row guard: `endTaskOwnRow(foreign)` failed
       (`Actual: 2`, `Expected: 1`).
    3. Removed `target.matchesIdentity()` re-check in `endTask()`:
       `endTaskRechecksIdentity(executable-swap)` failed (`Actual: 1`,
       `Expected: 0`).
    All three passed after byte-compared restoration.
- **Performance logs and live read-only dry run:**
  - Every figure in `docs/PERFORMANCE.md` matches the raw logs in
    `build/app-control-step2/` (`narrow-benchmarks.log`,
    `narrow-cost-diagnostics.log`, `split-fixture.log`,
    `idle-narrow-{a,b}-{baseline,candidate}.log`,
    `idle-trace-{baseline,candidate}.log`). Idle CPU, worker ticks, and
    RSS/PSS show no regression.
  - Verified `build/app-control-step2/probe.cpp` uses an aborting
    `sendSignal` and calls `prepareEndTask()` only. Reran `probe-candidate
    live` read-only (private D-Bus, throwaway config, names/counts only):
    ordinary run reported Steam `17/17`, Antigravity `16/17` (`1` identity
    skip — the probe's own PID in Antigravity's cgroup, confirming the
    own-PID guard live), ChatGPT `26/26`, Firefox absent, Platinum Task
    Manager absent; temporary own-row launcher probe reported Steam `17/17`,
    Antigravity `16/16`, ChatGPT `26/26`, Firefox absent, Platinum Task
    Manager `1/1`. (Firefox was not running during this audit; Codex's
    earlier `live.log` recorded `31/31`.)

### Checks and limits

- Clean Release build (`-Wall -Wextra`, `--clean-first`): 0 warnings;
  `ctest --test-dir build/release` 7/7 passed (91.99 s).
- ASan/UBSan build (`-Wall -Wextra`, leak checking ON): 0 warnings;
  `ctest --test-dir build/asan` 7/7 passed (95.71 s).
- No `libsystemd` dependency (`CMakeLists.txt` unchanged); direct
  `/run/systemd` runtime-state reader covers both systemd and non-systemd
  (fail-closed) cases.
- `pgrep -af "platinum-task-manager|ptm-"` confirmed no leftover processes.
- Limits: Firefox was absent during the live dry-run re-check; scheduler
  wakeups remain unmeasured in the sandbox (documented in
  `docs/PERFORMANCE.md`); regular desktop review and step 3 (Close
  Application) remain pending.

## 2026-12-08, Claude Code (Claude Opus 5.5) — review of app control step 2

Reviewed Codex's step 2 and Gemini's audit in the working tree on
`5d783a4`. **No new findings.**

- **Thread safety.** `m_collectionMutex` is taken only by
  `MemoryCollector::read()` and `scopedControlPids()`, both on worker
  threads. The GUI thread never takes it, so a preparation waiting
  behind a sample can't stall the window. The collector is shared
  through `std::shared_ptr`, so a preparation in flight outlives window
  teardown.
- **Own row.** `prepareEndTask()` rejects `getpid()` from every row
  except `io.github.orlfman.PlatinumTaskManager`'s, and signals it last
  there.
  - A development build run from a terminal stays in the terminal's
    row, since step 1 can't attribute an unlisted binary. End Task on
    that terminal then leaves the task manager alone.
  - That's safe, and it's stricter than the plan's "row whose `pids`
    contain `getpid()`". No change needed.
- **Session.** Both variables are compared with null-versus-empty
  handled, and the session count is read once during preparation and
  reused at signal time. Live: `/run/systemd/users/1000` has
  `SESSIONS=3 2` (the manager plus Wayland session 2), so one graphical
  session.
- **Extra mutation.** I removed only the `DISPLAY` clause from
  `Target::matchesSession()`. `endTaskSessions(x11-mismatch)` and
  `(x11-on-wayland-only)` failed. Restored and byte-compared. Gemini's
  three mutations (session, own PID, identity re-check) cover the rest.
- **Data claim.** The narrow re-check (`scopedControlPids()`) lives in
  `systemdata.*` because it needs the step 1 identity and launcher
  caches. The handoff asked Codex to ask first. The change is needed,
  limited to on-demand use, and covered by `SystemDataTest::scopedControlPids`.
- **Checks.** Release rebuilt with zero warnings and passed 7/7 CTest
  (92.0 s). No stray instances.
- **Costs** were already accepted by the user (2026-12-07). Idle is
  unchanged.

## 2026-12-08, Codex (GPT-6) — app control step 3 in the working tree on `a7227f4`

Code and performance baseline `b625e57`. The intervening commit adds
the step 3 handoff.

- **#128 and #129, Close built.** Close uses the same verified row,
  owner, executable or scope, display and pidfd checks as End Task.
  The worker checks them again before each delivery. Prepared PID
  membership is the window match. A different window app ID still
  matches the verified PID, and a matching app ID cannot add another
  PID. A readable pidfd prevents a window request to a reused PID.
- **#130, Close built.** The cold model waits for 100 ms of quiet with
  a 1 s cap. After the close requests, an app with a remaining window
  stops at 3 s. The 2 s grace starts when the windows are gone or the
  settled model finds none. New matching windows cancel the request,
  including during the worker's last identity checks. The sender
  orders parent PIDs before children and issues only SIGTERM. The
  operation is cancelled on the same row's End Task or second Close,
  and on normal window teardown. Page and selection changes, hide and
  minimize leave it pending. The first cancellation at teardown
  disarms all Close senders. Closing releases the model after the last
  pending request and stops its timers.
- **#132, zero verified Close targets built.** The title is Close
  Application and the information box uses the shared End Task
  wording and identity/session skip counts.
- **#133, Close checks built.** The fixture source verifies parent
  ordering, an executable swap and an expired pidfd with a reused
  numeric PID. The real-signal test sends SIGTERM to children of the
  test runner. A handler exits normally and receives no second
  signal. An actual other-display sibling and a sibling whose
  expected scope mismatches both stay alive.
- **#134, own-row Close built.** A self-only row uses the normal Quit
  handler immediately. As approved during implementation, a row
  containing another instance gets the same bounded window discovery.
  Only the other verified instances' windows receive close requests,
  then this instance quits immediately. This path skips the grace.
- **#82 and changed test expectations.** An eligible fixture row
  enables Close even without a window. Selection, menu open and
  Delete leave the window model absent. Tests still assert the
  no-selection, System and off-page states, and keep the pinned row,
  sorting, removal and stale menu-dispatch checks. The popup's
  window-close checks now observe the worker and settle asynchronously.

### Checks

- Release passed 7/7 CTest in 126.43 s with zero build warnings under
  `-Wall -Wextra`. ASan/UBSan passed 7/7 in 131.21 s with leak checking
  on. The sanitizer launch closed normally and the desktop file
  passed validation.
- Removing the settle fails the empty-then-fills row because the
  window did not get a close request. Removing the open-window stop
  fails because the fixture receives a signal with an open window.
  Changing Close to SIGKILL fails the windowless signal row. The
  scratch sources were restored and byte-compared, and the three
  rows passed on the unmodified build.
- Approved nested KWin passed with private D-Bus and throwaway
  configuration. The windowless helper and the helper that closed
  its window to the tray received one SIGTERM each. The save-prompt
  helper still had its window and received zero. All three finished
  with the model and Close timers gone.
- Live preparation and matching ran read-only. Steam and Firefox had
  no row in the final run. Antigravity had zero matching windows and
  nine verified targets. ChatGPT had one window, matched by target PID
  with app ID `chatgpt`, and 29 verified targets of 30. The remaining
  ChatGPT process failed identity verification. A window whose app
  ID differs from its verified PID's row is covered by the fixture.
- The paired performance log records the extra cold Close latency
  required for asynchronous window discovery and the bounds on the
  wait and grace. It also records selection, idle and preparation
  results. #128–#134 remain pending independent verification and the
  user's regular desktop review.

## 2026-12-08, Antigravity (Gemini 4 Neon) — audit of app control step 3 in the working tree on `a7227f4`

Audited Codex's step 3 Close Application implementation (`aboutwindow.{h,cpp}`, `appcontrol.{h,cpp}`, `tests/aboutwindow-test.cpp`, `CHANGELOG.md`, `PLAN.md`, `docs/PERFORMANCE.md`, and `AUDIT.md`) against `AGENTS.md`, `docs/PLAN-APP-CONTROL.md` (sections 5, 7, 8, 9), `docs/HANDOFF-APP-CONTROL-STEP3.md`, and `AUDIT.md` (`#82`, `#130` with review/revision, and step 2 entries).

### Findings

None.

### Verified

1. **State machine (`aboutwindow.cpp`, `appcontrol.cpp`):**
   - Walked every path (`Preparing` -> `Settling` -> `Windows` -> `Grace` -> `Signalling`) and every cancellation path (`closeWindowsChanged`, `cancelClose`, `cancelAllCloses`, `closeEvent`, `~AboutWindow()`).
   - `SIGTERM` is never sent before the settled window list is checked: `createCloseWindowModel()` starts a single-shot `CloseQuietMs` (100 ms) timer with a `CloseSettleCapMs` (1000 ms) deadline, matching the ten live Wayland enumeration measurements in `build/app-control-step3/live-final.log` (`construct` 0.791–0.907 ms, `last-count` 1.310–2.213 ms, 0 late PID updates) and churn cap (`cap-probe.log`: requested at 1014.8 ms after 10.9 ms model creation). If model creation fails, `cancelClose()` stops without signalling.
   - `advanceClose()` re-reads `applicationWindows(request->pids)` at both the 3 s window deadline and the 2 s grace deadline and cancels if any window is open. `closeWindowsChanged()` cancels on any new window during `Windows` (`!request->windows.contains(...)`) or any window appearing during `Grace` or `Signalling`.
   - `SignalGuard::cancel()` sets `m_cancelled` and synchronizes on `m_delivery` before returning; `cancelAllCloses()` also triggers `m_closeSignals->request_stop()` in `closeEvent()` and `~AboutWindow()`, preventing any post-cancel or post-teardown signal. Worker lambdas capture `shared_ptr<const EndTargets>` and `shared_ptr<SignalGuard>` by value (never `this` or `CloseRequest *`), and `cancelClose()` resets `targets`, stops timers, requests preparation stop, disconnects/deletes the watcher, and tears down `m_tasks` / `m_closeSettleTimer` / `m_closeSignals` when `m_closes` is empty, releasing all pidfds.
   - Only one pending `CloseRequest` per `app->id` (`m_closes` keyed by `id`; a second Close calls `cancelClose(app->id)` and restarts from `Preparing`). `endSelectedApplication()` calls `cancelClose(app->id)` and sets `m_endingTask = true`, blocking `closeSelectedApplication()` while End Task is active. `*app` is copied by value into `prepareEndTask()`, so selection changes, row removal, and new samples cannot retarget a pending Close.
   - Close only ever calls `signalTargets(*targets, SIGTERM, guard.get())`; no path sends `SIGKILL`.
2. **Window matching by target PID and live read-only check:**
   - `applicationWindows(const QSet<int> &pids)` matches solely on `pids.contains(index.data(m_taskPlugin->pid).toInt())` and `startClosingWindows()` verifies `window.isValid()`, `closable`, and `isLiveTarget(*targets, pid)` before `closeWindow()`.
   - Independent read-only live check (`QT_QPA_PLATFORM=wayland`, private D-Bus, aborting `sendSignal`) confirmed: Steam absent (`windows=0 targets=0`); Antigravity `row=17 windows=1 targets=16 identity-skips=1 session-skips=0` (`target PID match, app-id=antigravity`); ChatGPT `row=25 windows=1 targets=25 identity-skips=0 session-skips=0` (`target PID match, app-id=chatgpt`); Firefox absent (`windows=0 targets=0`). Fixture tests cover mismatched window app ID on a target PID and matching app ID on a non-target PID.
3. **Signals (`appcontrol.cpp`):**
   - For `SIGTERM`, `signalTargets()` reads `/proc/<pid>/stat` `ppid` (handling `)` in `comm` via `lastIndexOf(')')`) before sending any signal, BFS-orders parents before children within `targets.processes` (with a fallback loop for any unvisited PIDs if reparenting/cycles occur during scan), and never signals `targets.self`.
   - Every target is re-checked via `handle.alive()`, `attributedPids` (moved row), `matchesSession`, and `matchesIdentity` (UID, scope, executable dev/ino, pidfd alive) before delivery. `endTask()` delegates to `signalTargets(targets, SIGKILL)` with identical confirmation and self-kill behavior.
4. **Own row:**
   - `ownRow` requires `app->id == TaskManagerId && app->pids.contains(QString::number(getpid()))`. Self-only (`app->pids.size() == 1`) calls `quit()` (`close()`) immediately with no `m_tasks`, settle, or grace. With another instance in the row, `prepareEndTask()` collects only verified sibling PIDs into `otherTargetPids(*targets)`, runs the bounded settle, requests close on verified live sibling windows, cancels the Close (releasing `m_tasks` and pidfds), and calls `quit()`. `prepareEndTask()` still rejects `getpid()` on any other row.
5. **Lifetime and idle (`docs/PERFORMANCE.md`, `build/app-control-step3/`):**
   - Verified `m_tasks`, `m_closeSettleTimer`, and `m_closeSignals` exist only while `m_closes` is non-empty; selection and right-click menu no longer construct `m_tasks`.
   - Verified raw logs (`idle.log`, `idle-quiet.log`, `live-final.log`, `native.log`, `cap-probe.log`) match `docs/PERFORMANCE.md`: quiet idle with a row selected stayed flat at 0.90% process CPU (0.88% worker, GUI 0.04% -> 0.02%) and saved 7,964 KiB RSS (95,912 -> 87,948 KiB) and 1,300 KiB PSS (33,366 -> 32,066 KiB).
6. **Tests and independent mutations (`tests/aboutwindow-test.cpp`):**
   - Verified all handoff cases exist (`closeSequence`, `closeSettleCap`, `closeCancellation`, `closeTeardown`, `closeZeroTargets`, `closeOwnRow`, `closeRechecksIdentity`, and real-`SIGTERM` `closeSignalsTestChildren`).
   - Reviewed every edited existing test line against `a7227f4`: all edits are intentional updates from window-gated Close / selection-created `m_tasks` to step 3's rules, with tighter assertions (`QVERIFY(!window.m_tasks)`, `QVERIFY(window.m_closes.isEmpty())`, `noWindows.creations == 0`) and intact `#82` popup row-tracking and System-row disabled checks. Confirmed no `systemd-run` or real-window close in `tests/` or `tools/`.
   - Ran three independent mutations on `aboutwindow.cpp` against Release `about-window-test`, then restored and byte-compared (`cmp -s` and `sha256sum` identical):
     - `CloseQuietMs` -> `0`: `closeSequence(empty-then-fills)` failed (`tasks.closed` size 0 vs 1).
     - Bypassed open-window stop in `advanceClose()`: `closeSequence(window-stays-open)` failed (`fixture.sent.isEmpty()` returned FALSE).
     - `SIGTERM` -> `SIGKILL` in `advanceClose()`: `closeSequence(windowless)` failed (`std::pair(41003, 9)` vs `std::pair(41003, 15)`).
7. **Scope:** End Task behavior, step 1 attribution (`systemdata.*` untouched), System row greyed-out menu (decision 24), and `#82` popup row tracking are unchanged.

### Checks and limits

- Clean Release build (`cmake --build build/release --clean-first` with `-Wall -Wextra`): 90/90 targets, zero warnings; `ctest --test-dir build/release --output-on-failure`: 7/7 passed (126.49 s).
- ASan/UBSan build and `ctest --test-dir build/asan --output-on-failure` (leak checking enabled): 7/7 passed (132.07 s).
- `pgrep -af "platinum-task-manager|ptm-"` confirmed no stray app or test processes.
- Limits: no real apps were signalled or asked to close; scheduler wakeups (`sched:sched_wakeup`) remain unmeasured due to sandbox kernel permissions; step 3 measured costs and regular desktop review of `#128–#134` remain with the user.

## 2026-12-08, Claude Code (Claude Opus 5.5) — review of app control step 3

Reviewed Codex's step 3 and Gemini's audit in the working tree on
`a7227f4`. **No new findings.** With this step, decision 27 is built,
and #128–#134 are fixed and verified.

- **State machine.** I read `closeWindowsChanged()`, `advanceClose()`
  and the cancel paths against plan section 5 and #130.
  - Windows are matched only by prepared target PID.
  - A window that's new during the window stage, or any window during
    the grace or signalling, cancels the request.
  - The grace deadline also re-reads the windows, so a reappearing
    window is caught twice.
  - `SignalGuard` and `m_closeSignals` stop delivery once cancel or
    teardown begins.
- **Extra mutation.** I limited the event-driven cancel to the window
  stage only, so a window reappearing during the grace no longer
  cancelled at once. Two rows failed:
  - `closeCancellation(window-appears-in-grace)`;
  - `(two-apps-share-model)`.

  Restored and byte-compared. Gemini's three mutations (settle,
  open-window stop, `SIGKILL`) cover the rest.
- **Live.** ChatGPT's window has app ID `chatgpt` and matches by target
  PID. Codex's and Gemini's read-only runs agree. Antigravity's window
  also matches by PID.
- **Checks.** Release rebuilt with zero warnings. Codex and Gemini both
  ran 7/7 Release and leak-checked ASan/UBSan. The suite now takes about
  126 s instead of 92 s, because the Close tests run real 100 ms, 2 s
  and 3 s timers. That's test time only.
- **Costs, for the user:**
  - With a row selected, RSS is 7.8 MiB lower (95.9 → 87.9 MiB) and PSS
    about 1.3 MiB lower. Selection no longer loads Plasma's window
    model.
  - Idle CPU is flat in the quiet pair, 0.90% → 0.90%. The noisy pair
    moved by about 0.2 points in both directions with host load.
  - Selection is about 0.7–1.3 µs faster, and opening the menu on an
    unselected row about 1–2 µs faster.
  - Preparation is unchanged.

  The one new cost is latency on Close itself:
  - about 1 ms to build the window model;
  - a 100 ms quiet wait, capped at 1 s, before the windows are asked to
    close;
  - then up to 3 s for the windows and a 2 s grace before `SIGTERM`.

  Those are deliberate waits from plan section 5 and #130, not CPU
  work.

## 2026-12-08, Antigravity (Gemini 4 Neon) — Network page plan audit (`docs/PLAN-NETWORK-PAGE.md`, decision 28, working tree on `d3ca6bd`)

Audited `docs/PLAN-NETWORK-PAGE.md` and `PLAN.md` (status + decision 28) against `AGENTS.md`, the current codebase (`aboutwindow.{h,cpp}`, `historyring.h`, `graphhover_p.h`, `memorysize_p.h`, `samplefile_p.h`, `CMakeLists.txt`), pinned upstream sources (`Mission Center v1.2.0` + `magpie` `a5272b3c`, `ksystemstats v6.8.4`, `btop v1.4.8`, `iw v6.17`), Linux kernel docs/source (`Documentation/ABI/testing/sysfs-class-net`, `Documentation/networking/operstates.rst`, `net/core/net-sysfs.c`, `net/wireless/nl80211.c`, `drivers/net/ethernet/intel/igc/igc_main.c`, local `linux-api-headers 7.1`), local PCI/USB hwdb, icon themes, and sanitized read-only host probes (no SSID, IP, MAC, BSSID, or MLD address printed or recorded).

- **#136 (P1, open) — Privacy holes: `enx<MAC>`/`wlx<MAC>` fallback leaks MACs, "captured" netlink fixtures risk committing live addresses/SSIDs, and IPv6 EUI-64/lifecycle/zone-ID rules are underspecified (Sections 3, 4, 8; Decision 28).**
  - **MAC leak via interface-name fallback (`PLAN-NETWORK-PAGE.md:22, 107, 256`):** Falling back to the raw interface name when udev model data is missing directly violates Decision 28 ("The hardware (MAC) address, anywhere"). Under systemd predictable naming (`ID_NET_NAME_MAC`, default for USB Ethernet/Wi-Fi without slot/path naming), the interface name is literally `enx<12-hex-MAC>` or `wlx<12-hex-MAC>`. Also never read `ID_NET_NAME_MAC`, `ID_OUI_FROM_DATABASE` (MAC OUI-derived, present on live `eno1`/`wlan0`), or `/sys/class/net/<if>/address`.
  - **Captured netlink byte fixtures (`:157, 226`):** Section 8 asks for *"captured netlink byte fixtures"*, but raw live `NL80211_CMD_GET_INTERFACE`, `NL80211_CMD_GET_STATION`, and `NETLINK_ROUTE` packets embed real adapter MACs (`NL80211_ATTR_MAC`, `IFLA_ADDRESS`), AP BSSID/MLD addresses (`NL80211_ATTR_MLD_ADDR`), real SSIDs, and real IP addresses.
  - **IPv6 EUI-64, flags, ordering, and zone IDs (`:112, 138–147`):**
    - Section 4 writes *"`ff:fe` in the middle"* instead of the exact binary check on the 16-byte `in6_addr` (`b[11] == 0xff && b[12] == 0xfe`), inviting string-matching or wrong-offset bugs.
    - `getifaddrs()` does not expose `IFA_FLAGS` (`IFA_F_DADFAILED`, `IFA_F_TENTATIVE`, `IFA_F_DEPRECATED`, `IFA_F_TEMPORARY`) or `IFA_LOCAL` vs `IFA_ADDRESS` (on point-to-point links `IFA_ADDRESS` is the peer). Showing a `DADFAILED` or `TENTATIVE` address is wrong, and Section 4 defines no preference order when multiple addresses qualify (kernel dump order is arbitrary; e.g., deprecated or link-local can precede a preferred ULA).
    - Zone IDs (`fe80::...%eno1`) are never mentioned (`getnameinfo`/`QHostAddress` with scope ID include `%ifname`, whereas `inet_ntop` omits it).
  - **Verified clean on allowlist & network silence:** The strict IPv4 allowlist (RFC 1918 `10/8`, `172.16/12`, `192.168/16`; CGNAT `100.64/10`; link-local `169.254/16`) and IPv6 allowlist (`fe80::/10`, `fc00::/7` minus EUI-64) automatically hide `0/8`, `127/8`, `198.18/15`, TEST-NETs, multicast, broadcast, `::ffff:0:0/96`, `::1`, `::`, and public/global addresses. Nothing contacts the network if DNS APIs (`getnameinfo` without `NI_NUMERICHOST`, `QHostInfo`) are explicitly avoided.
  - **Suggested fix:** (1) Before interface-name fallback, try non-MAC sysfs/udev strings (e.g. USB `product`), and never display `enx[0-9a-fA-F]{12}` or `wlx[0-9a-fA-F]{12}` (hide the right-side model label instead). (2) Require **synthetic** C++ netlink fixture builders using RFC 5737/7042 dummy values, never live binary captures. (3) Specify binary `b[11] == 0xff && b[12] == 0xfe` for EUI-64, use `RTM_GETADDR` (preferring `IFA_LOCAL` over `IFA_ADDRESS`), skip `IFA_F_DADFAILED`/`IFA_F_TENTATIVE`, order preferred ULA (`fc00::/7`) before link-local (`fe80::/10`) and non-deprecated before deprecated, format with `inet_ntop` (no `%ifname` zone ID, matching Mission Center `ip.rs`, ksystemstats `RtNetlinkBackend.cpp:118`, btop `btop_collect.cpp:2948`, and Windows 11), forbid DNS calls, and document directly-connected public-IP-only machines in Section 10.

- **#137 (P2, open) — Cross-page sysfs `rx_bytes` + `tx_bytes` reads cost 183.4 µs pure kernel CPU per tick on `eno1` (not "a few µs"), doubling `dev_get_stats()` MMIO work and risking runtime-PM wakeups (Sections 3, 5, 7).**
  - **Evidence (measured live on this host, `eno1` Intel I226-V `igc` + `wlan0` Intel BE200 `iwlwifi`):**
    - Plan Sections 5 (`:166–168`) and 7 (`:204–205`) read `statistics/rx_bytes` and `statistics/tx_bytes` separately per adapter on every tick on every page, assuming *"Expected a few µs"*.
    - Live kept-open `pread` benchmark (`n=100–200`): `eno1/statistics/rx_bytes` = **`91.71 µs`**, `eno1/statistics/tx_bytes` = **`91.94 µs`** → **`183.68 µs` wall / `183.38 µs` thread CPU** per tick (`wlan0` = `0.31 + 0.31 µs`). In Linux `net/core/net-sysfs.c:824–843` (`netstat_show`), each sysfs counter attribute calls `dev_get_stats()` independently, and `drivers/net/ethernet/intel/igc/igc_main.c:5485–5495` (`igc_get_stats64` → `igc_update_stats`) performs synchronous PCIe MMIO register reads every time.
    - That is ~30× all non-SMBus Memory page reads combined (`6.2 µs`), more than the full CPU Total collector (~`145 µs`), and at `0.5 s` on CPU/Memory adds **`+0.037%` of one core** (over half of CPU Total's entire 2 s idle budget of `0.04–0.064%`) even when Network is never opened.
    - Reading **`/proc/net/dev`** kept open (1 `pread`) measured **`92.96 µs` wall / `92.69 µs` CPU**, and targeted **`RTM_GETLINK`** (`IFLA_STATS64`) measured **`92.94 µs` (`eno1`) + `1.49 µs` (`wlan0`) = `94.4 µs`** — cutting cost exactly in **half** by calling `dev_get_stats()` once per adapter and returning an atomic `(rx_bytes, tx_bytes)` pair.
    - Polling `dev_get_stats()` on an unplugged/down NIC whose `device/power/runtime_status == "suspended"` can wake the device (`AGENTS.md` Performance rules: *"Never wake a sleeping device to read it"*). Likewise, `/sys/class/net/<if>/speed` (`net-sysfs.c:121–156`) acquires `rtnl_lock` and invokes `ethtool_ops->get_link_ksettings()` (MDIO/USB control transfer on some NICs), so it must not be polled per tick.
  - **Suggested fix:** Replace dual sysfs `rx_bytes`/`tx_bytes` reads with a single `dev_get_stats()` call per adapter — targeted `RTM_GETLINK` (`IFLA_STATS64`, skipping virtual interfaces and avoiding per-adapter fds) or kept-open `/proc/net/dev`. Check `device/power/runtime_status` and skip counter reads for runtime-suspended/admin-down adapters (re-enabling on `RTMGRP_LINK`). Read `speed` only on open and `RTMGRP_LINK` when connected. Update Section 7's cost expectation from *"a few µs"* to the real ~`93 µs` `igc` cost, and explicitly require user acceptance of the measured cross-page cost on Applications, CPU, and Memory (especially at `0.5 s`).

- **#138 (P2, open) — `nl80211` MLO handling, `GET_STATION` dump/TDLS/AP filtering, 32-bit bitrates, MCS standard parsing, and raw netlink protocol safety rules are broken or missing (Sections 3, 4, 8).**
  - **Evidence (verified against Linux `net/wireless/nl80211.c`, `/usr/include/linux/nl80211.h`, `iw v6.17`, and live `wlan0`):**
    - **`GET_INTERFACE` MLO bug (reproduced live):** Live `iw dev wlan0 info` and `nl80211.c:4829, 4892–4919` (`nl80211_send_iface`) confirm that whenever `wdev->valid_links != 0` (any MLO association, even with 1 active link like Link 0 here), the kernel **omits** top-level `NL80211_ATTR_WIPHY_FREQ` and `NL80211_ATTR_CHANNEL_WIDTH` and nests them inside `NL80211_ATTR_MLO_LINKS` keyed by `NL80211_ATTR_MLO_LINK_ID` (`u8`). Plan Section 3 (`:114`) only mentions `MLO_LINKS` for `GET_STATION`, so Band and Channel Width would vanish on the user's own Wi-Fi 7 card.
    - **`GET_STATION` dump, kernel MLO split, and link correlation:** Plain `NL80211_CMD_GET_STATION` without `NLM_F_DUMP` fails with `-EINVAL` unless `NL80211_ATTR_MAC` is supplied. With `NLM_F_DUMP`, `nl80211.c:8975–9125` (`nl80211_dump_station`) sends only the kernel-aggregated `NL80211_ATTR_STA_INFO` (`cfg80211_sta_set_mld_sinfo`) unless `NL80211_ATTR_STA_DUMP_LINK_STATS` is requested (on newer kernels, that flag emits separate `NLM_F_MULTI` per-link messages with `NL80211_ATTR_MLO_LINKS` and no top-level `STA_INFO`; older 6.x kernels nest `MLO_LINKS` in the same message; live `wlan0` here emits only top-level `STA_INFO` for 1 active link while `GET_INTERFACE` still nests `MLO_LINKS`). Multi-link replies must correlate `GET_STATION` and `GET_INTERFACE` by `NL80211_ATTR_MLO_LINK_ID` so Band/Width match the chosen link's Signal/Bitrate, and must define "carrying traffic" concretely (per-link byte delta > 0 or lowest `NL80211_STA_INFO_INACTIVE_TIME`, then highest RX bitrate, then lowest link ID).
    - **Missing `iftype`, TDLS, and `ifindex` checks:** On AP/hotspot/mesh/IBSS interfaces (`NL80211_IFTYPE_AP`, `P2P_GO`, `MESH_POINT`, `ADHOC`), `station dump` lists connected clients rather than an upstream AP; on STA interfaces, it includes TDLS peers (`NL80211_STA_FLAG_TDLS_PEER` in `NL80211_STA_INFO_STA_FLAGS`, `iw-station.c:643`). Gate station queries on `NL80211_IFTYPE_STATION` / `P2P_CLIENT`, skip TDLS peers, and verify `NL80211_ATTR_IFINDEX` on every reply.
    - **Bitrate, standard, signal, SSID, and band traps:** Read `NL80211_RATE_INFO_BITRATE32` (`u32`, 100 kbps) before `BITRATE` (`u16` overflows > 6,553.5 Mbps; `nl80211.c:230820`, `iw-station.c:218`). Standards come from `u8` MCS attributes (`_EHT_MCS`, `_HE_MCS` + 6 GHz = Wi-Fi 6E or 6, `_VHT_MCS`, `_MCS`), not boolean flags; check both RX and TX bitrates and handle idle legacy-rate fallback (no MCS attribute) without flickering the Connection type row. Cast signal `u8` to `int8_t`, fall back `SIGNAL → SIGNAL_AVG → BEACON_SIGNAL_AVG`, reject `0 dBm`, and define exact dBm thresholds for the 4-step bar. Sanitize raw 0–32 byte `NL80211_ATTR_SSID` (non-NUL-terminated, may be non-UTF-8/hidden/control/bidi chars), and handle 60 GHz (`58320–70200 MHz`) cleanly.
    - **Minimal own netlink code vs library & licensing:** Neither `libnl` (`LGPL-2.1-only`) nor `libmnl` (`LGPL-2.1-or-later`) is currently loaded by `platinum-task-manager` (both are GPL-3.0-or-later compatible, as is `iw`'s `ISC` license). Writing our own minimal bounds-checked C++20 netlink helper fits `AGENTS.md` (*"Prefer reading the kernel interface directly"*, zero new dependency) **only if** the plan specifies the required wire-protocol invariants: mask `nla_type & NLA_TYPE_MASK` (otherwise `NLA_F_NESTED` silently breaks nested `MLO_LINKS`/`STA_INFO` parsing), validate `nla_len >= NLA_HDRLEN` and `NLA_ALIGN` bounds (zero-length infinite-loop guard), size receive buffer `>= 32 KiB` / handle `MSG_PEEK | MSG_TRUNC`, drain `NLM_F_MULTI` through `NLMSG_DONE`/`NLMSG_ERROR`, check `nlmsg_seq`/`nlmsg_pid`, handle `NLM_F_DUMP_INTR`, enforce bounded `poll()`/`SO_RCVTIMEO` timeouts, recover from `ENOBUFS` on `NETLINK_ROUTE` via full resync, and cache the resolved `"nl80211"` family ID.
  - **Suggested fix:** Specify the full `nl80211` MLO/station/rate/signal/SSID rules and the raw netlink parser invariants in Sections 3, 4, and 8, with malformed-packet and MLO unit fixtures in Step 1.

- **#139 (P2, open) — Physical-adapter filter, connected state, link speed, and default-route selection have cross-hardware bugs (Sections 2, 3, 4).**
  - **Evidence (verified against `ksystemstats v6.8.4` `RtNetlinkBackend.cpp`, `Mission Center v1.2.0` `magpie`, `btop v1.4.8`, `Documentation/networking/operstates.rst`, `net/core/net-sysfs.c`, and live `/proc/net/ipv6_route`):**
    - **Physical-adapter false positives (`:106`):** Checking only whether `/sys/class/net/<if>/device` exists accepts non-Ethernet/non-Wi-Fi devices that have hardware parents — Bluetooth PAN (`bnep0`, `DEVTYPE=bluetooth`), cellular modems (`wwan0`/`rmnet0`, `DEVTYPE=wwan`), CAN (`can0`, `type=280`), InfiniBand (`ib0`, `type=32`), IEEE 802.15.4 (`wpan0`, `type=804`), and Wi-Fi monitor VIFs (`mon0`, `type=803` `ARPHRD_IEEE80211_RADIOTAP`) — misclassifying them as `"Ethernet"`; it also accepts virtual `mac80211_hwsim` radios whose `device` symlink resolves into `/sys/devices/virtual/`. For Wi-Fi detection, `wireless/` disappears on kernels built with `CONFIG_CFG80211_WEXT=n`, so `phy80211` / `DEVTYPE=wlan` must be primary and `wireless/` only a legacy fallback. Also decide explicitly how USB tethering (`rndis_host`/`cdc_ncm`/`ipheth`) and Thunderbolt networking (`thunderbolt-net`) should be labeled (both have `ARPHRD_ETHER` + `device` symlink; `virtio-net` does too).
    - **Connected rule missing (`:109`):** Per `Documentation/networking/operstates.rst:58–85`, drivers not implementing RFC 2863 report `operstate == "unknown"` while carrying traffic (`IFF_RUNNING`), `"dormant"` has `carrier == 1` while NOT yet connected (802.1X/WPA), and `carrier_show()` (`net-sysfs.c:360`) returns `-EINVAL` when admin down. (Contrast `ksystemstats` checking only `IF_OPER_UP` vs `btop` checking `IFF_RUNNING`.)
    - **Link speed edge cases (`:110`):** Several drivers (`usbnet`, `cdc_ether`, `rndis_host`, `virtio_net`) report `0` (not `-1`) for unknown speed, and some retain a stale speed while carrier is off.
    - **Default-route parsing bugs (reproduced live):** Live `/proc/net/ipv6_route` on this host has two `::/0` routes on `lo` with `flags = 0x00200200` (`RTF_REJECT | RTF_NONEXTHOP`, no `RTF_UP`) and hex metric `ffffffff`. Also `/proc/net/route` metric is decimal while `/proc/net/ipv6_route` metric is hex `uint32_t`, policy-routed VPNs can move physical defaults out of `RT_TABLE_MAIN`, disconnected static routes can remain in the table, and Section 2 (`:38–42`) never defines a canonical switcher sort order for equal-metric ties, *"first connected"*, or *"first"* (otherwise dependent on `readdir()` hash order).
  - **Suggested fix:** (1) Require `device` symlink resolving outside `/sys/devices/virtual/`, `type == 1` (`ARPHRD_ETHER`, matching `ksystemstats` `RtNetlinkBackend.cpp:215`), empty `IFLA_INFO_KIND` (if using `RTM_GETLINK`), and exclude `DEVTYPE` `bluetooth`/`wwan`. (2) Define connected as `operstate == "up"` or (`operstate == "unknown"` and `carrier == 1` / `IFF_RUNNING`). (3) Parse `speed` signed, hiding `<= 0` or when disconnected. (4) For default routes, require `flags & RTF_UP` (`0x0001`), `!(flags & RTF_REJECT)` (`0x0200`), decimal v4 / hex v6 metric, and membership in the physical (and preferably connected) adapter set; define deterministic switcher ordering (e.g., Ethernet before Wi-Fi, then natural/lexicographic interface name).

- **#140 (P2, open) — Sampling integration, `#113`/`#118` cross-page state machine, `NETLINK_ROUTE` threading/wakeups, and hotplug history rules omit required codebase contracts (Sections 3, 5, 7, 8).**
  - **Evidence (verified against `aboutwindow.h`, `aboutwindow.cpp`, `AUDIT.md #67/#70/#99/#113/#118`):**
    - **`NETLINK_ROUTE` threading & hidden/Paused wakeups (`:179–180`):** Keeping a GUI-thread `QSocketNotifier` active *"while the window exists"* leaves GUI-to-worker handoff unspecified (`AGENTS.md` forbids filesystem/udev work on the GUI thread) and wakes the app while hidden, minimized, or Paused whenever IPv6 SLAAC Router Advertisements refresh address lifetimes (`RTM_NEWADDR` every 30–300 s) or Docker/Flatpak/VPN churn emits `RTM_NEWLINK`. Also deferring `libudev`, addresses, default route, link speed, and `nl80211` until first Network page open is needed to uphold `AGENTS.md`'s Startup rule.
    - **Current code assumptions that break with a 4th page:** `AboutWindow::setPageInterval()` (`aboutwindow.cpp:2193–2203`) uses binary `page == Page::Cpu ? m_cpuInterval : m_memoryInterval` and `if/else` pause-break flags (adding `Page::Network` without converting to `switch` mutates `m_memoryInterval`); `SettingsMenu::popupAbove()` (`:814`) checks only `Cpu || Memory`; `SettingsMenu::keyPressEvent()` (`:873–879`) and `createWindowActions()` (`:1533–1535`) only wire `Ctrl+1..3`; `updateDisplay()` (`:2831–2838`) only propagates cross-page pause breaks between CPU and Memory. Returning to a Paused Network page needs `showHistoryThrough()` and Paused adapter-switching must use cached data without triggering sysfs/`nl80211` reads.
    - **`#67`/`#70`/`#118` & capture-order gaps:** Section 4 (`:128–130`) omits the suspend check (`sampleCrossedSuspend`) and failed-read re-baseline (`#67`), and states *"the graph breaks there"* rather than placing `breakBefore = true` on the **following** valid rate point (`#70`). In `AboutWindow::collect()`, network counters must be captured **before** Applications' ~45 ms `m_collector->read()` walk (`aboutwindow.cpp:2668`) and **before** Memory's potentially blocking `spd5118` SMBus read (`:2684`) — and `/proc/stat` + network counters before `nl80211` on Network — committing worker baselines only if `!stop.stop_requested()` (matching `captureStat()`/`finishCapturedUsage()`). Specify what a Network page-switch seed displays immediately (details populated, rates `—` or last non-stale history point, no graph point added).
    - **Hotplug history lifecycle:** Key rings by `ifindex` (not `ifname`, which can be renamed or reused on replug), baseline newly added adapters without a first-tick spike, prune rings on `RTM_DELLINK`, specify selection fallback when the selected adapter is removed, and define the zero-physical-adapter empty state.
  - **Suggested fix:** Specify the GUI-drain → coalesced worker-resync handoff, disable `QSocketNotifier` while hidden/minimized/Paused (resyncing on resume) and ignore non-physical/unchanged-address events, generalize `aboutwindow.cpp` cleanly to 3 pausable pages with `m_networkPauseBreak` and `#113`/`#118` rules, specify `collect()` capture order and hotplug/empty-state rules in Section 5.

- **#141 (P2, open) — Name-shortening rule misfires on real PCI/USB hwdb names, and graph scaling, units, "since boot" totals, and counter-wrap rules are underspecified or contradictory (Sections 2, 4, 9).**
  - **Evidence (verified against `/usr/lib/udev/hwdb.d/20-{pci,usb}-vendor-model.hwdb`, `Mission Center v1.2.0` `graph_widget_utils.rs:84–95`, `memorysize_p.h`):**
    - **Overfitted name shortening (`:49–56`):** Preferring a product code from trailing parentheses/brackets fits the user's subsystem-matched Intel BE200 string `...(BE200 320MHz [Gale Peak])`, but breaks on real hwdb entries: Realtek `RTL8852BE PCIe 802.11ax Wireless Network Controller [1T1R]` (antenna config), Qualcomm Atheros `AR242x / AR542x Wireless Network Adapter (PCI-Express)` (bus type), Intel `Wi-Fi 6E(802.11ax) AX210/AX1675* 2x2 [Typhoon Peak]` / `Centrino Wireless-N 1000 [Condor Peak]` (codenames; and Intel BE200 without a subsystem match has no trailing parens/brackets), and MediaTek `MT7925 (RZ717) Wi-Fi 7 160MHz` (middle parens). Real vendor legal suffixes also include `"Semiconductor Co., Ltd."`, `"Semiconductor Corp."`, `"Corp."`, `"Inc. and subsidiaries"`, `"Inc."`, `"Co., Ltd."`, `"Technologies"`, `"Electronics Corp."`, and model strings often repeat the vendor name. Neither Mission Center (`device_name.rs`) nor ksystemstats applies this heuristic.
    - **Graph scaling & floor (`:61–64`):** Only gives 10× examples (`100 Kbps, 1 Mbps, 10 Mbps, ...`, which squashes `11 Mbps` into 11% of `100 Mbps` and `2.3 Gbps` into 23% of `10 Gbps`), leaves the floor unquantified, and doesn't specify visible 2-minute window max vs sticky max. (Compare Windows 11 `1/2.5/5 × 10^n` with `100 Kbps` floor over the visible window, and Mission Center `Pow2Base10` with max 2× headroom.)
    - **"Since boot" totals (`:131–133`):** Linux sysfs/netlink provides no reliable way to distinguish an adapter present since boot from one hot-plugged or driver-reloaded before app launch.
    - **Counter wrap contradiction & unit edge cases (`:70, 78–80, 127–130, 261`):** Section 4 breaks and re-baselines on any backwards counter (safer than `ksystemstats` unsigned underflow, `Mission Center` zero-clamp without break, and `btop` rollover misattribution), whereas Section 9 asks for *"Counters that reset or wrap"* without defining 32-bit unwrap vs reset or Total behavior. Also unspecified: `elapsed <= 0` guard, bit-rate formatting below `1 Kbps` and decimal precision, Wi-Fi single-direction or mixed-unit (`1.2 Gbps / 433 Mbps`) link-rate formatting, and `> 1 TB` totals (`memorysize_p.h` `readableSize()` only handles `MB`/`GB` and takes `KiB`, losing sub-KiB precision).
  - **Suggested fix:** Replace trailing-paren/bracket extraction with conservative corporate-suffix stripping + vendor deduplication + targeted slash-list handling (or clean elision + full tooltip) tested against a multi-vendor hwdb corpus; specify the exact visible-window graph ceiling ladder (`1/2/5` or `1/2.5/5 × 10^n`) and `100 Kbps` floor; label totals `"Sent"`/`"Received"` with an honest tooltip (*"since adapter initialized — boot, plug-in, or driver reload"*); explicitly commit to break + re-baseline on any rollback (no 32-bit unwrap on 64-bit `rtnl_link_stats64`), guard `elapsed <= 0`, and define rate/Wi-Fi/TB formatting.

- **#142 (P3, open) — Section 7 stale Wi-Fi contradiction and thin measurement matrix; missing rail icon, layout/locale/mockup checks, and Section 9 hardware cases (Sections 2, 7, 8, 9, 10).**
  - **Evidence:**
    - Section 7 (`:208`) states *"The user's Wi-Fi is down today, so the fixture numbers come first"*, contradicting Section 3 (`:88–102`, live Wi-Fi 7 MLO checked the same day) and live host state (`wlan0` connected; measured `nl80211` `GET_INTERFACE` `1.24 µs` wall / `1.07 µs` CPU, `GET_STATION` dump `61.96 µs` wall / `10.78 µs` CPU).
    - Section 7 omits `#114`-level measurements: all four intervals (`0.5, 1, 2, 5 s`) + Paused + hidden (process/GUI/worker CPU and wakeups, confirming zero hidden/Paused netlink wakeups), Ethernet vs connected Wi-Fi separately, cross-page idle impact on Applications/CPU/Memory (especially `0.5 s`), zero steady-state worker allocations, dense 241-point dual-series graph sync/paint/hover/`ptm-resize-bench`, RSS/PSS after several minutes, cold/warm page and adapter switches, and native Wayland submenu verification (`#99`/`#106`).
    - Sections 2 & 8 omit: Network rail icon name and fallback (`network-wired` exists at 16 px in `breeze`/`breeze-dark` and scalable in `KDE-Modern-Classic`, and must use `RailIconEngine` per `#119`), `W_page` (`584 px` Platinum / `548 px` floor) fit with 3+ switcher items and translated strings, `LanguageChange`/`LocaleChange`/`FontChange`/`PaletteChange` from cached readings while Paused (`#100`/`#105`), and a `ptm-network-mockup` / `ptm-resize-bench` Network preset.
    - Sections 9–10 omit: zero physical adapters, runtime-suspended NICs, Wi-Fi AP/hotspot/mesh mode, TDLS peers, Wi-Fi 6E / legacy 802.11a/b/g / idle legacy-rate fallback, `operstate == "unknown"`, Ethernet `speed == 0` / stale speed when down, `bnep0`/`wwan0`/`can0`/`ib0`/`mon0`/`mac80211_hwsim`/USB tethering/Thunderbolt/SDIO, kernels with `CONFIG_CFG80211_WEXT=n`, non-UTF-8/hidden/control-char SSIDs, `enx<MAC>`/`wlx<MAC>` fallback names, public-IP-only connections, and policy-routed VPN default-route fallback.
  - **Suggested fix:** Remove the stale Wi-Fi-down note, expand Section 7 to match `#114`'s measurement matrix, add the rail icon (`network-wired` + `RailIconEngine`) and layout/locale/bench/mockup steps to Sections 2 & 8, and add the missing cross-hardware edge cases to Sections 9–10.

### Checks run

- Verified git HEAD `d3ca6bd` with only `PLAN.md` modified and `docs/PLAN-NETWORK-PAGE.md` untracked (neither edited).
- Read pinned upstream sources: `Mission Center v1.2.0` (`src/performance_page/network.rs`, `graph_widget.rs`, `graph_widget_utils.rs`) + `magpie` `a5272b3c` (`platform-linux/src/network/*.rs`), `ksystemstats v6.8.4` (`plugins/network/*.cpp`), `btop v1.4.8` (`src/linux/btop_collect.cpp` `namespace Net`), `iw v6.17` (`station.c`, `link.c`, `interface.c`, `COPYING`), and Linux kernel (`Documentation/ABI/testing/sysfs-class-net`, `Documentation/networking/operstates.rst`, `net/core/net-sysfs.c`, `net/wireless/nl80211.c`, `drivers/net/ethernet/intel/igc/igc_main.c`, local `linux-api-headers 7.1`).
- Checked local `/usr/lib/udev/hwdb.d/20-{pci,usb}-vendor-model.hwdb`, `pacman -Qi libnl libmnl`, `ldd build/release/platinum-task-manager`, and `breeze` / `breeze-dark` / `KDE-Modern-Classic` icon sets.
- Sanitized read-only live checks on this host (`eno1` `igc` + `wlan0` `iwlwifi` both connected, `lo`): `/sys/class/net/*` attributes, filtered `udevadm info`, `/proc/net/wireless` (empty), `/proc/net/route` & `/proc/net/ipv6_route` default-route counts/flags/metrics, address kinds/counts (`eno1` & `wlan0`: 1 private IPv4 + 1 link-local IPv6 each), and redacted `iw dev` / `info` / `link` / `station dump`.
- Read-only Python microbenchmarks on this host (`n=50–200`): `eno1/statistics/rx_bytes` `91.71 µs`, `eno1/statistics/tx_bytes` `91.94 µs` (pair: `183.68 µs` wall / `183.38 µs` CPU); `wlan0` `rx+tx` `0.62 µs`; `/proc/net/dev` `92.96 µs` wall / `92.69 µs` CPU; `RTM_GETLINK` single `eno1` `92.94 µs` + `wlan0` `1.49 µs`; `eno1/speed` `1.86 µs`; `nl80211` `GET_INTERFACE` `1.24 µs` wall / `1.07 µs` CPU and `GET_STATION` dump `61.96 µs` wall / `10.78 µs` CPU.

### Limits

- Plan-only audit; no code or plan files were modified and no builds or CTest suites were run.
- Hardware/driver behaviors absent on this host (multi-link >1 active MLO link, Wi-Fi 4/5/6/6E, TDLS, AP/hotspot mode, USB Ethernet/tethering, Thunderbolt, SDIO, Bluetooth PAN, WWAN, runtime-suspended NICs, `operstate == "unknown"`, `speed == 0`, EUI-64/ULA/global/temporary IPv6, and `CONFIG_CFG80211_WEXT=n`) were audited from kernel/upstream sources and hwdb rather than exercised live.

## 2026-12-08, Claude Code (Claude Opus 5.5) — review of Gemini's Network plan audit

Checked #136–#142 against the plan, the code at `d3ca6bd` and the live
desktop. All checks were read-only. No network name, address, MAC, BSSID
or MLD address was recorded; addresses in tool output were redacted.
**All seven are confirmed, at Gemini's severities.** I'll revise the
plan. #137's cross-page cost needs the user's call first.

- **#137 reproduced.** Kept-open `pread` medians over 200 reads, thread
  CPU:
  - `eno1/statistics/rx_bytes` 91.9 µs;
  - `tx_bytes` 92.0 µs;
  - `wlan0` 0.5 µs;
  - a full `/proc/net/dev` read 93.1 µs (one `dev_get_stats()` per
    adapter);
  - `eno1/speed` 2.0 µs;
  - for scale, `/proc/stat` 10.6 µs and `/proc/meminfo` 1.3 µs.

  A first try at `/proc/net/dev` with a 64-byte read gave 0.3 µs. It
  stopped before the `eno1` line, which shows the cost is the `igc`
  driver's register reads, not the file. One read per adapter per tick
  (`RTM_GETLINK` with `IFLA_STATS64`, or `/proc/net/dev`) halves the
  plan's cost. What's left, about 93 µs per tick on this NIC, is real
  work in the driver. **User decision:**
  - keep the Network history filling on the other pages at that cost;
  - or sample network counters only on the Network page, so its graph
    starts empty on each visit.

  Skipping runtime-suspended and admin-down adapters, and reading
  `speed` only on open and on link events, are plan fixes either way.
- **#138, MLO part, reproduced.** Redacted `iw dev wlan0 info` shows
  `MLD with links: - link ID 0 …` with the channel (6,135 MHz, 320 MHz)
  nested under the link and no top-level channel. Band and width would
  vanish on the user's own card as the plan reads it. The station,
  bitrate, signal and SSID rules and the netlink parser invariants
  Gemini lists are sound. I'll write them into sections 3, 4 and 8.
- **#136 agreed.** `enx<MAC>`/`wlx<MAC>` names are systemd's MAC naming
  policy for USB adapters, so the interface-name fallback can leak a
  MAC. Fixtures must be synthetic, never captured. The `RTM_GETADDR`
  flags, ordering and no-zone-ID rules go into section 4.
- **#139 agreed:**
  - the `ARPHRD_ETHER` and non-virtual `device` rule;
  - excluding the `bluetooth` and `wwan` device types;
  - the connected rule from `operstates.rst`;
  - signed `speed` with 0 meaning unknown;
  - the `RTF_UP`/`RTF_REJECT` and metric-base rules;
  - a deterministic switcher order.
- **#140 agreed:**
  - the netlink handoff from GUI to worker;
  - no netlink wakeups while hidden, minimized or Paused;
  - deferred first-open reads;
  - the 4-page generalization of `setPageInterval()`, the submenu,
    shortcuts and pause-break propagation;
  - capture order in `collect()`;
  - `ifindex`-keyed rings with hot-plug and empty states.
- **#141 agreed.** The bracket heuristic fits the user's BE200 string
  and misfires on other vendors' hwdb names. I'll replace it with
  conservative suffix stripping, vendor dedupe and elision with a full
  tooltip, tested on a multi-vendor corpus. Also: the graph ceiling
  ladder and floor, honest "Sent"/"Received" tooltips instead of "since
  boot", break and re-baseline on any counter rollback, and the
  formatting rules.
- **#142 agreed.** The "Wi-Fi is down" note is stale (my edit missed
  it). The measurement matrix, rail icon, layout, locale, mockup and
  bench steps, and the extra hardware cases go in.

## 2026-12-08, Claude Code (Claude Opus 5.5) — Network plan revised for #136–#142

The user chose to read network counters only on the Network page
(choice 7). Leaving the page is now a stop that breaks the Network
history. Where each finding went in `docs/PLAN-NETWORK-PAGE.md`:

- **#136:** sections 3, 4 and 8.
  - No MAC-derived interface names (`enx…`/`wlx…`), and no MAC, OUI or
    hardware-address fields read or stored.
  - Synthetic netlink fixtures only.
  - `RTM_GETADDR` with `IFA_LOCAL`, flags, ordering, a binary EUI-64
    check and `inet_ntop` with no zone ID.
  - No DNS calls.
- **#137:** sections 3, 5 and 6.7.
  - One `RTM_GETLINK` per adapter per tick, only on the Network page.
  - Suspended and admin-down NICs skipped.
  - `speed` read only on open and on link events.
  - The cost stated as about 93 µs on `igc`.
- **#138:** sections 3 and 4.
  - The netlink parser invariants.
  - The `iftype`, `ifindex` and TDLS gates.
  - Station dump and multi-link correlation by link ID, and the
    link choice.
  - `BITRATE32`, generation from MCS, signal fallback and bar
    thresholds.
  - SSID sanitizing and 60 GHz.
- **#139:** sections 2, 3 and 4.
  - The physical rule (`ARPHRD_ETHER`, non-virtual `device`, no link
    kind, no Bluetooth or WWAN).
  - Wi-Fi by `phy80211` or `DEVTYPE`.
  - The connected rule from `operstates.rst`.
  - Signed `speed`.
  - `RTM_GETROUTE` filters, and a deterministic order and default.
- **#140:** section 5.
  - The change socket opens only on a shown, unpaused Network page,
    with a GUI-to-worker coalesced resync.
  - Deferred startup.
  - Capture order.
  - `ifindex`-keyed rings with hot-plug and empty states.
  - Seeds, Paused and the three-page code generalization.
- **#141:** sections 2 and 4.
  - Conservative name rules with a corpus test.
  - The 1-2-5 ladder over the visible window, with a 100 Kbps floor.
  - Honest totals tooltips.
  - Break and re-baseline on any rollback.
  - Formatting, and TB.
- **#142:** sections 2, 7, 8 and 9.
  - The stale note is gone.
  - The full measurement matrix.
  - The rail icon.
  - Width and locale.
  - Bench and mockup tools.
  - The extended hardware list.

The findings stay open until the steps that build them are verified.

## 2026-12-08, Codex (GPT-6) — Network page step 1 data-layer implementation

Working tree on `bff2a11`. The following data-layer parts of the
Network plan findings are built.

- **#136** The parser skips hardware-address attributes and clears its
  receive workspace after each datagram. Inventory only returns
  allow-listed local addresses, excludes binary EUI-64 and invalid
  lifecycle states, and never uses an interface name as the model.
  Netlink fixtures are synthetic.
- **#137** The link inventory dump requests `RTEXT_FILTER_SKIP_STATS`.
  One targeted `RTM_GETLINK` obtains both 64-bit counters after checking
  current admin and runtime power state with kept-open file descriptors.
  Ethernet measured 93.241 µs thread CPU per read.
- **#138** The parser bounds message and attribute walks, validates
  unicast reply identity, retries interrupted dumps and caps receive
  waits. Wi-Fi uses the cached family, gates station dumps by interface
  type and index, filters TDLS and matches MLO data by link ID. The
  user approved the per-link flag in one station dump when multiple
  links are present. The pinned `kernel/nl80211.c:8968–8971,9087–9121`
  explains why a plain dump cannot supply these fragments.
- **#139** Inventory implements the physical adapter test, connected
  and signed link-speed rules, natural switcher order, and connected
  physical default-route selection. Rtnetlink encodes usable routes as
  unicast with a live nexthop, without the legacy procfs `RTF_*` flags.
- **#140** The separate watcher is opened on demand and drains into
  one resync flag, including on buffer overrun. It rejects events for
  known excluded adapters, and sends newly seen Ethernet-type candidates
  to the worker to verify against sysfs. Address lifetime refreshes
  that leave the published address unchanged are ignored. Counter samples
  distinguish a new sysfs registration from a counter rollback. Page
  lifecycle, notifier and histories belong to the subsequent steps.
- **#141** Model shortening keeps full model text and strips vendor
  suffixes and repeats. The byte input to `readableSize()` preserves
  byte precision and scales through TB. Rate calculation and graph
  behavior belong to the page step.

The pinned Mission Center uses NetworkManager's percentage strength
and four quartiles (`mc/wireless.rs:102–115`,
`mc/perf_network.rs:356–369`). Installed NetworkManager 1.58.1
documents the percentage in `NM-1.0.gir:854–858`. PTM uses the plan's
four dBm ranges and covers their boundaries in fixtures.
ksystemstats and btop comparisons for address formatting and link
state are cited beside the relevant code.

Release, leak-checked ASan/UBSan and no-libudev CTest passed 8/8 each.
The NetworkDataTest reported 33 passes. The three isolated mutations
failed the expected EUI-64, nested attribute and suspended skip tests.
After restoration the source files byte-compared with the candidate.
The leak-checked offscreen launch reached the first paint and quit
through Qt. `desktop-file-validate` passed.

The live read-only benchmark reproduced one connected Ethernet and one
connected Wi-Fi adapter, with Ethernet the default. Each returned one
private IPv4 and one link-local IPv6 address. The Wi-Fi details reported
Wi-Fi 7 on 6 GHz with one link. Steady counters and Wi-Fi details each
allocated zero. Multi-link selection with several links was exercised
with synthetic replies. Mission Center 1.2.0 was compared at the source
level because it reads the hardware address during discovery
(`mc/network_wrapper.rs:77–83`). Live checks reported only kinds,
counts and timing.

## 2026-12-08, Antigravity (Gemini 4 Neon) — audit of Network page step 1 (data layer) in the working tree on `bff2a11`

Audited Codex's step 1 data-layer build (`netdata.h`, `netdata.cpp`, `netlink_p.h`, `memorysize_p.h`, `CMakeLists.txt`, `tests/netdata-test.cpp`, `tools/network-sample-bench.cpp`, `docs/PLAN-NETWORK-PAGE.md`, `docs/PERFORMANCE.md`, `CHANGELOG.md`, `PLAN.md`, and `AUDIT.md`) against `AGENTS.md`, `docs/PLAN-NETWORK-PAGE.md` (sections 3, 4, 9, 10 and `git diff da6568a`), `docs/HANDOFF-NETWORK-STEP1.md`, `AUDIT.md` `#136–#142`, and the pinned references in `build/network-refs/` (`Mission Center v1.2.0` + `magpie a5272b3c`, `ksystemstats v6.8.4`, `btop v1.4.8`, `iw v6.17`, Linux `net-sysfs.c`, `nl80211.c`, `operstates.rst`, `sysfs-class-net`, plus local `linux-api-headers`, `/lib/modules/7.3.7-2-cachyos/build/include/uapi/linux/nl80211.h`, `NM-1.0.gir`, and systemd PCI/USB hwdb).

### Findings

None.

### Verified

1. **Plan diff (`git diff da6568a -- docs/PLAN-NETWORK-PAGE.md`):**
   - Only two hunks: status updated to reflect step 1 in the working tree, and section 4 updated to request `NL80211_ATTR_STA_DUMP_LINK_STATS` (user-approved, 2026-12-08) in a single `NL80211_CMD_GET_STATION` dump when `mloLinks > 1`, leaving link-specific details unknown if only aggregate stats arrive. Justified in `AUDIT.md` and `CHANGELOG.md`, and confirmed against `build/network-refs/kernel/nl80211.c:1199,1376-1379,8872-8908,8968-8971,9087-9124` (attribute UAPI value `367` verified in the running kernel's `uapi/linux/nl80211.h`; `__nl80211_prepare_wdev_dump` uses non-strict `nlmsg_parse_deprecated`, so pre-7.3 kernels safely ignore attribute `367`).
2. **Privacy:**
   - Grep and full code review confirmed `address`, `ID_NET_NAME_MAC`, and `ID_OUI_FROM_DATABASE` are never read.
   - `IFLA_ADDRESS`, `NL80211_ATTR_MAC`, and `NL80211_ATTR_MLD_ADDR` are parsed past and never stored; `Channel::Datagram::~Datagram()` and `KernelTransport::receive()` error paths zero the receive workspace with `explicit_bzero`.
   - Interface names are never used as display-name fallbacks, and `containsHardwareName()` rejects `enx`/`wlx` + 12 hex digits and colon/hyphen MAC strings in vendor/model fields.
   - IPv4 (`10/8`, `172.16/12`, `192.168/16`, `100.64/10`, `169.254/16`) and IPv6 (`fc00::/7`, `fe80::/10` minus binary EUI-64 `octet(11) == 0xff && octet(12) == 0xfe`) allow-lists are exact; formatting uses `inet_ntop` with no zone ID; no DNS (`getnameinfo`, `getaddrinfo`, `QHostInfo`), `QNetwork*`, or non-netlink `sendto` exists (`sendto` only targets `AF_NETLINK` `nl_pid = 0`).
   - No Wi-Fi scan (`NL80211_CMD_TRIGGER_SCAN`) or set/connect/disconnect command exists.
   - Every fixture in `tests/netdata-test.cpp` is synthetic C++ using RFC 5737 (`192.0.2.0/24`, `198.51.100.0/24`, `203.0.113.0/24`), RFC 3849 (`2001:db8::/32`), and RFC 7042 (`00:00:5e:00:53:01`) documentation ranges and made-up SSIDs.
   - `tools/network-sample-bench.cpp` prints only timings, counts, adapter kinds, default bool, Wi-Fi generation, band, and link count.
3. **Correctness against plan sections 3–4 and references (`build/network-refs/`):**
   - **Physical adapters & Wi-Fi:** Requires `ARPHRD_ETHER` in both netlink and sysfs, no `IFLA_INFO_KIND` (matching `kss/RtNetlinkBackend.cpp:215-222`), canonical `device` under `sys/` and outside `sys/devices/virtual/`, and `DEVTYPE` not `bluetooth`/`wwan`. Wi-Fi prefers `DEVTYPE=wlan` or `phy80211`, with `wireless/` fallback only. Switcher order is Ethernet before Wi-Fi, then natural interface-name order, numbered only when >= 2 of a kind.
   - **Connected & speed:** Connected requires `!adminDown && carrier == 1 && (operstate == "up" || (operstate == "unknown" && (link->flags & IFF_RUNNING)))`, bridging `kss/RtNetlinkBackend.cpp:58` (`IF_OPER_UP` only) and `btop/btop_collect.cpp:2924` (`IFF_RUNNING` only) per `kernel/operstates.rst:42-85` — justified. `speed` is parsed as signed `int` (`> 0`), read only during `readInventory()` for connected, non-suspended Ethernet adapters (never on Wi-Fi and never per tick; differs from `mc/stats.rs:28-33`'s unsigned `u64` per-poll read — justified for stale/negative speeds and runtime-PM safety).
   - **Routes:** `RTM_GETROUTE` dumps IPv4 then IPv6 across all tables, filtering `rtm_dst_len == 0`, `RTN_UNICAST`, non-`RTNH_F_DEAD | RTNH_F_LINKDOWN | RTM_F_CLONED`, all-zero `RTA_DST`, and `RTA_MULTIPATH` nexthops, restricting to connected physical adapters with lowest metric then switcher order (fallback: first connected, else first). Non-blocking note: `parseDefaultRoute()` does not check `info->rtm_src_len == 0` for RFC 8028 source-specific IPv6 default routes (`default from <prefix>`), worth tightening if `netdata.cpp` is edited again.
   - **Addresses:** `RTM_GETADDR` prefers `IFA_LOCAL` over `IFA_ADDRESS`, reads 32-bit `IFA_FLAGS`, skips `IFA_F_DADFAILED | IFA_F_TENTATIVE`, scopes `IFA_F_TEMPORARY` to `AF_INET6` (avoiding IPv4 `IFA_F_SECONDARY` bit-0 collision), sorts `(deprecated, kind [IPv4 / ULA / LinkLocal], temporary, numerical bytes)`, and formats via `inet_ntop` (matching `kss/RtNetlinkBackend.cpp:103-118` and `btop/btop_collect.cpp:2937-2948`; differs from `mc/ip.rs:94-117` by avoiding NetworkManager — justified).
   - **Names:** Iteratively strips corporate suffixes, drops leading vendor repeat, keeps model strings intact (matching `mc/device_name.rs:88-143` and verified against the cited `20-{pci,usb}-vendor-model.hwdb` lines), falls back to USB `product` when udev has no model, and leaves empty when no safe name exists.
   - **Wi-Fi (`nl80211`):** Gates station dumps on `STATION`/`P2P_CLIENT`, verifies `NL80211_ATTR_IFINDEX` on every reply, skips TDLS peers and their trailing per-link fragments, correlates `GET_INTERFACE` and `GET_STATION` `NL80211_ATTR_MLO_LINKS` by `NL80211_ATTR_MLO_LINK_ID` (matching `iw/iw-station.c:658-682` and `kernel/nl80211.c:4892-4928,8872-8908,9087-9124`), ranks multi-link candidates by `(trafficIncreased, MAX - inactiveMs, rxKbps)` with lowest link ID winning ties, reads `BITRATE32` before `BITRATE` (matching `iw/iw-station.c:218-221`), derives generation from MCS attributes with same-connection legacy-rate stickiness (keyed on `ifindex`, `registration`, SSID, and non-decreasing `CONNECTED_TIME`), falls back `SIGNAL` -> `SIGNAL_AVG` -> `BEACON_SIGNAL_AVG` as `qint8` rejecting `0 dBm`, applies the plan's dBm bar thresholds (`>= -55`, `>= -67`, `>= -75`, else `1`, citing `mc/wireless.rs:102-115`, `mc/perf_network.rs:356-369`, and `NM-1.0.gir:854-858`; differs from Mission Center's NM-percentage quartiles because PTM reads `nl80211` dBm directly without NetworkManager — justified), sanitizes 0–32 byte SSIDs via stateless UTF-8 replacement and control/bidi/separator stripping, and maps 2.4 / 5 / 6 / 60 GHz (`56160–70200 MHz`).
   - **`readableSize(ByteSize)` (`memorysize_p.h`):** Scales B/KB/MB/GB/TB with exact 1023.95 promotion boundaries and preserves `quint64` KiB overload. Non-blocking note: sub-KiB values format with `.0` (`"0.0 B"`, `"321.0 B"`) per plan section 2's "one decimal" wording.
4. **Netlink parser (`netlink_p.h`, `netdata.cpp`):**
   - Verified every section 3 invariant in code and tests: `attr.nla_type & NLA_TYPE_MASK`, `length < sizeof(Header) || length > bytes.size()` and `padding > bytes.size() - length` (zero-length terminates immediately; strictly decreasing slice prevents infinite loops), 32 KiB initial buffer with `MSG_PEEK | MSG_TRUNC` growth up to `4 MiB` cap and discard on oversize, `NLM_F_MULTI` draining through `NLMSG_DONE` / `NLMSG_ERROR` / `NLMSG_OVERRUN`, `nlmsg_seq` / `nlmsg_pid` and kernel `sender == 0` checks, `NLM_F_DUMP_INTR` retry up to 3 attempts, 100 ms bounded `poll()`, cached `nl80211` family ID, and `ENOBUFS` / `EMSGSIZE` resync in `NetworkWatcher::drain()`. No out-of-bounds reads or fd leaks (`Fd` RAII with `O_CLOEXEC`/`SOCK_CLOEXEC`; non-blocking note: `AdapterFiles::directory` stays open after `openat` for 1 extra fd per physical adapter, released cleanly on destruction/refresh).
5. **Sleeping devices:**
   - `readInventory()` passes `IFLA_EXT_MASK = RTEXT_FILTER_SKIP_STATS` and skips `speed` when disconnected or `runtimeSuspended`.
   - `readCounters()` and `readWifi()` re-read kept-open `flags` and `device/power/runtime_status` fds before sending any netlink request; transport-level tests (`sleepingAndDown`, `wifiGates`) prove zero requests are sent for suspended or admin-down adapters, and `speed` is never read per tick.
6. **Licensing & scope:**
   - No new dependencies in `CMakeLists.txt`. All new files carry `SPDX-FileCopyrightText: 2026 orlfman` and `SPDX-License-Identifier: GPL-3.0-or-later`. No code adapted from GPL-2.0-only kernel files or other references.
   - Scope clean: `aboutwindow.*`, `cpupage.*`, `mempage.*`, `systemdata.*`, `cpudata.*`, `memdata.*`, `main.cpp`, and existing tests are untouched; `nm -C build/release/platinum-task-manager` confirmed zero Network symbols in the app executable (startup and idle unchanged).
7. **Tests & independent mutations (`tests/netdata-test.cpp`):**
   - Verified full handoff and plan section 9 coverage (33/33 `NetworkDataTest` passes) and zero edits to existing test files (`git diff bff2a11 -- tests/` empty).
   - Ran all three independent mutations against Release `network-data-test`, then restored and byte-compared (`cmp -s` and `sha256sum` identical):
     - Removed binary EUI-64 check (`netdata.cpp`): `eui64()` failed (3 vs 1).
     - Removed `NLA_TYPE_MASK` (`netlink_p.h`): `nestedAttributes()` failed (`receiveKbps` `nullopt` vs `54000`).
     - Removed `entry->suspended()` skip (`netdata.cpp`): `sleepingAndDown()` failed (`!output[0]` returned FALSE).
8. **Costs & live read-only checks (`docs/PERFORMANCE.md`, `build/network-step1/`):**
   - Verified every number in `docs/PERFORMANCE.md` matches the raw logs (`live.log`, `startup.log`, `idle-*.log`, `sched-trace.log`).
   - Independent live `taskset -c 2 build/release/ptm-network-sample-bench 201`: 1 connected Ethernet (default, 1 private IPv4, 1 link-local IPv6; counter `93.237 µs` CPU, `0` allocs), 1 connected Wi-Fi (1 private IPv4, 1 link-local IPv6; counter `2.085 µs` CPU, `0` allocs; Wi-Fi 7, 6 GHz, 1 link; details `12.942 µs` CPU / `54.057 µs` wall, `0` allocs; interface `1.286 µs`, station `10.600 µs`), watcher open/drain/close `1.104` / `0.217` / `0.414 µs` CPU (`0` allocs, `0` relevant batches), warm inventory `131.921 µs` CPU (`0` failures).
   - Sanitized read-only live checks of `/sys/class/net`, `/proc/net/route`, `/proc/net/ipv6_route`, `/proc/net/wireless` (2 header lines only), filtered `udevadm info` (`ID_VENDOR_FROM_DATABASE`/`ID_MODEL_FROM_DATABASE` only), and read-only `iw` confirmed the same adapter kinds, default route metrics (Ethernet 100, Wi-Fi 600; two virtual IPv6 reject routes), Wi-Fi 7 6 GHz 320 MHz EHT state, and active runtime power status without printing or recording any SSID, IP, MAC, BSSID, or MLD address.

### Checks and limits

- Clean Release build (`cmake --build build/release --clean-first` with `-Wall -Wextra -DPTM_BENCHMARKS=ON`): 99/99 targets, zero warnings; `network-data-test` 33/33 passed; `ctest --test-dir build/release --output-on-failure`: 8/8 passed (126.69 s).
- ASan/UBSan build and plain `ctest --test-dir build/asan --output-on-failure` (leak checking enabled): 8/8 passed (130.59 s).
- No-libudev build (`build/network-step1/no-udev`, `CMAKE_DISABLE_FIND_PACKAGE_PkgConfig=ON`; `readelf -d` / `nm -u` confirmed zero `libudev` `NEEDED` entries or symbols): zero warnings, `ctest`: 8/8 passed (126.33 s).
- `desktop-file-validate build/release/io.github.orlfman.PlatinumTaskManager.desktop`: clean.
- `pgrep -af "platinum-task-manager|ptm-"` confirmed no stray app or benchmark processes.
- Limits: live host has only 1 active MLO link, so >1-link MLO selection, pre-7.3 kernel fallbacks, non-Intel drivers, AP/mesh/TDLS/60 GHz, USB/Thunderbolt/SDIO/excluded devices, runtime-suspended NICs, and EUI-64/ULA/temporary/deprecated IPv6 were verified from synthetic fixtures and reference sources rather than live hardware; `sched:sched_wakeup` tracepoints remain unmeasured in the sandbox; steps 2–3 (page UI, sampling wiring, and full `#136–#142` closure) remain open.

## 2026-12-08, Claude Code (Claude Opus 5.5) — review of Network page step 1

Reviewed Codex's data layer and Gemini's audit in the working tree on
`bff2a11`. Sound. Two small findings, from notes Gemini left as
non-blocking.

- **Privacy grep.** `netdata.*`, `netlink_p.h` and the bench never name
  `address`, `ID_NET_NAME_MAC`, `ID_OUI_FROM_DATABASE`, `IFLA_ADDRESS`,
  `NL80211_ATTR_MAC` or `NL80211_ATTR_MLD_ADDR`. They also use no DNS
  or `QNetwork` API, and send no scan, set, connect or disconnect
  command. Hardware-address attributes are simply never selected. The
  bench prints kinds, counts, flags and timings only.
- **Extra mutation.** With `containsHardwareName()` forced to false,
  `NetworkDataTest::privacy()` failed. Restored and byte-compared.
  Gemini's three mutations (EUI-64, `NLA_TYPE_MASK`, suspended skip)
  cover the rest.
- **Plan change.** Codex added `NL80211_ATTR_STA_DUMP_LINK_STATS` to the
  station dump when the interface has several links. The plan entry
  records that the user approved it during the build. Without it, the
  kernel returns only aggregate figures, which can't be tied to one of
  several links. Gemini checked it against the pinned `nl80211.c`. I
  agree.
- **Checks.** Release rebuilt from the restored tree with zero warnings
  and passed 8/8 CTest (126.3 s).
- **#143 (P3, fixed in the working tree, verified 2026-12-08 by Antigravity (Gemini 4 Neon); Network step 1). Source-specific IPv6 default
  routes count as defaults.**
  - `parseDefaultRoute()` (`netdata.cpp:469`) checks `rtm_dst_len == 0`
    but not `rtm_src_len == 0`.
  - An IPv6 route like `default from 2001:db8:1::/64 via … dev X`
    (RFC 8028 source routing, used by some multihomed setups and
    routers) is treated as an unconditional default. It could choose
    the wrong default adapter.
  - It only affects which adapter the switcher opens on.
  - **Fix:** skip routes with `rtm_src_len != 0` when choosing the
    default, with a fixture.
- **#144 (P3, fixed in the working tree, verified 2026-12-08 by Antigravity (Gemini 4 Neon); Network step 1). Totals under 1 KB show a decimal
  on whole bytes,** for example "0.0 B" and "321.0 B", from
  `readableSize(ByteSize)` in `memorysize_p.h`. Bytes can't be
  fractional.
  - It shows for an adapter that was just set up.
  - **Fix:** show whole bytes below 1 KB ("0 B", "321 B"), and keep one
    decimal from KB up, with the fixture updated on purpose.
- **Cost.** All step 1 work runs only when called, and nothing is wired
  into the app yet. Startup and idle are unchanged (Gemini: no network
  symbols in the executable). Live per-call costs:
  - Ethernet counters 93.2 µs, from the driver (#137);
  - Wi-Fi counters 2.1 µs;
  - Wi-Fi details 12.9 µs;
  - warm inventory 132 µs.

  They apply on the Network page from step 2, and will be measured
  there.

## 2026-12-08, Codex (GPT-6) — Network step 1 fixes #143 and #144

- **#143** Default selection now excludes routes with a nonzero
  `rtm_src_len`. The synthetic RFC 3849 fixture pairs a source-specific
  IPv6 default (metric 1) with an unconditional IPv6 default (metric 100).
  Reverting #143 alone made the fixture select adapter 2 instead of 3.
- **#144** The byte overload of `readableSize()` formats integer bytes
  below 1 KB. Reverting #144 alone produced `0.0 B`, `321.0 B` and
  `1023.0 B`, failing all three whole-byte rows. The fixture also checks
  the 1024-byte boundary, the scaled formats and the existing KiB overload.

Both files were backed up before the independent mutation builds. Each
restored file matched its backup byte for byte, and the restored network
fixture suite passed 37/37. Mutation logs are in
`build/network-audit-143-144/`.

Release with `-Wall -Wextra`, leak-checked ASan/UBSan and no-libudev
each built without warnings and passed 8/8 CTest suites. The ASan/UBSan
offscreen smoke launch reached first paint and exited through Qt.
`desktop-file-validate` passed.

Performance measurement was unnecessary for these two changes to route
filtering and text formatting, per the user's instructions.

## 2026-12-08, Antigravity (Gemini 4 Neon) — verification audit of #143 and #144 fixes in the working tree on `bff2a11`

Audited Codex's fixes for `#143` and `#144` (`netdata.cpp`, `memorysize_p.h`, `tests/netdata-test.cpp`, `CHANGELOG.md`, and `AUDIT.md`) against `AGENTS.md` (Accuracy rules, Checks), Claude Code's `#143`/`#144` findings, and the step 1 baseline (`build/network-step1/mutation-src/` and `bff2a11`).

### Findings

None.

### Verified

1. **`#143` (`netdata.cpp:475-480`, `tests/netdata-test.cpp:587-602`):**
   - `parseDefaultRoute()` now checks `info->rtm_src_len` alongside `info->rtm_dst_len` right after family validation and before attribute parsing, applying uniformly to `AF_INET` and `AF_INET6` (including `NetworkWatcher::drain()`'s `AF_UNSPEC` route filter).
   - `RTA_MULTIPATH` nexthop walking and every other route filter (`RTN_UNICAST`, `RTNH_F_DEAD`, `RTNH_F_LINKDOWN`, `RTM_F_CLONED`, zero `RTA_DST`) are unchanged; normal unconditional default routes still win as before.
   - `NetworkDataTest::sourceSpecificIpv6Default()` uses RFC 3849 documentation prefix `2001:db8:1::/64` (`rtm_src_len = 64`, `RTA_SRC`), metric `1` on adapter `2` (`eth0`) against an unconditional IPv6 default with metric `100` on adapter `3` (`eth1`), confirming adapter `3` wins.
2. **`#144` (`memorysize_p.h:33-51`, `tests/netdata-test.cpp:1052-1079`):**
   - `readableSize(ByteSize)` now uses `locale.toString(size.bytes)` below `1024` bytes (`0 B`, `1 B`, `321 B`, `1023 B`), promoting to `1.0 KB` at `1024`.
   - `KB` through `TB` scaling and promotion boundaries (`tib - gib / 20`, `gib - mib / 20`, `mib - kib / 20`, `kib`) are unchanged.
   - The `quint64` KiB overload (`memorysize_p.h:13-29`) is byte-identical to `bff2a11`. Grepped every caller of `readableSize()` (`aboutwindow.cpp`, `mempage.cpp`, `tests/netdata-test.cpp`): all existing UI callers (`aboutwindow.cpp`, `mempage.cpp`) use the `quint64` overload and are untouched; all their test suites passed.
3. **Independent mutations (Release `network-data-test`, restored and byte-compared via `cmp -s` and `sha256sum`):**
   - Reverted `|| info->rtm_src_len` in `netdata.cpp`: `sourceSpecificIpv6Default()` failed (`std::optional(2)` vs `3`).
   - Reverted `locale.toString(size.bytes)` to `scaled(1)` in `memorysize_p.h`: `wholeByteTotals()` failed all 3 rows (`"0.0 B"`, `"321.0 B"`, `"1023.0 B"` vs `"0 B"`, `"321 B"`, `"1023 B"`).
   - Both files restored byte-identically (`sha256sum -c` OK).
4. **Tests & scope:**
   - `git diff bff2a11 -- tests/` is empty (no existing test files edited).
   - Diff against step 1 (`build/network-step1/mutation-src/`) confirmed only the two 1-line fixes (`netdata.cpp:477`, `memorysize_p.h:50`), the new `sourceSpecificIpv6Default()` and `wholeByteTotals()` tests, and the intentional `byteTotals()` update replacing `"0.0 B"`/`"321.0 B"` with the `1024` -> `"1.0 KB"` promotion boundary (explained in `CHANGELOG.md` and `AUDIT.md`; nothing loosened). Zero UI files touched.

### Checks and limits

- Release build (`-Wall -Wextra -DPTM_BENCHMARKS=ON`): zero warnings; `network-data-test` 37/37 passed; `ctest --test-dir build/release --output-on-failure`: 8/8 passed (127.09 s).
- ASan/UBSan build and plain `ctest --test-dir build/asan --output-on-failure` (leak checking enabled): zero warnings, 8/8 passed (130.26 s).
- No-libudev build (`build/network-step1/no-udev`): zero warnings, `ctest`: 8/8 passed (125.18 s).
- `desktop-file-validate build/release/io.github.orlfman.PlatinumTaskManager.desktop`: clean.
- `pgrep -af "platinum-task-manager|ptm-"` confirmed no stray app or benchmark processes.
- Limits: no performance re-measurement required for these two 1-line filter/formatting fixes; no real RFC 8028 source-specific routes exist on this host (verified via synthetic RFC 3849 fixture).

## 2026-12-08, Claude Code (Claude Opus 5.5) — #143 and #144 verified

- **#143:** `parseDefaultRoute()` now also rejects `rtm_src_len != 0`,
  one condition next to the existing destination check, for IPv4 and
  IPv6. With it removed,
  `NetworkDataTest::sourceSpecificIpv6Default()` failed.
- **#144:** `readableSize(ByteSize)` formats whole bytes below 1 KB, and
  KB to TB are unchanged. The `quint64` KiB overload is untouched. With
  the old one-decimal byte format put back,
  `wholeByteTotals(empty, whole, last-before-kb)` failed.
- Both files were restored and byte-compared after each mutation.
  Release rebuilt with zero warnings and passed 8/8 CTest. Network step 1
  is ready to commit.

## 2026-12-08, Codex (GPT-6) — Network page step 2 in the working tree

Working tree on `d6da399`, with paired performance against `de72b8a`.

- **#136** The page displays the collector's filtered addresses and safe
  model names. It hides the built-in screenshot action while Network
  is selected. All 12 captures came from `ptm-network-mockup` with
  documentation addresses and a synthetic network name.
- **#137** A fixed 2 s timer captures `/proc/stat` and one targeted
  counter request per connected, awake adapter, then `/proc/meminfo`.
  No transport calls occur on the other pages. The window tests assert
  the read order and absence of asleep or admin-down requests.
- **#138** Wi-Fi collection runs last and targets the connected adapter
  selected for the tick. The page shows matched link rate, generation,
  band, signal and the sanitized name. Missing Wi-Fi values hide their
  rows. Mission Center v1.2.0 `perf_network.rs:334–431` was checked for
  the two series, point readout and details. The local ksystemstats
  v6.8.4 and btop v1.4.8 references support the collector rules listed
  in step 1.
- **#139** The switcher uses the inventory's order, numbering,
  connection state and default. It preserves selection until removal.
  Tests exercise the default route, connected fallback and first item
  fallback.
- **#140** Network has one fixed-capacity ring per interface index.
  Hot-plug replacement drops the old history. A cancelled sample
  cannot publish a baseline or point. Hide, minimize and suspend
  trigger appropriate breaks in all sampled histories. Network page
  exit breaks only Network. The notifier coalesces route events and
  closes off-page, while hidden and while minimized. Reopening resyncs.
- **#141** The graph uses the visible 120 seconds for its 1-2-5 ceiling.
  Receive is solid and Send dashed. Counter rollback, bad timestamps,
  failed reads, long gaps and suspend re-baseline with the break on the
  next valid point. Tooltips name totals' lifetime and expose the full
  model, additional addresses, rate directions, dBm and channel width.
- **#142** The fourth rail row uses `network-wired` and the selected
  icon rendering path. The page passed at 548 px with three adapters
  and long translations, and the widget suite ran at 100% and 150%.
  An in-bounds graph frame fixed a clipped top edge at fractional
  scale, with a pixel assertion and new native captures.
  Synthetic captures cover Breeze Light, Breeze Dark and the current
  theme. The paired costs, 241-point graph results and measured rail
  cost are in `docs/PERFORMANCE.md`. Update Interval and Network Pause
  belong to step 3.

Release `-Wall -Wextra`, leak-checked ASan/UBSan and no-libudev built
without warnings and passed 10/10 CTest each. The ASan/UBSan launch
reached first paint and quit through Qt. `desktop-file-validate`
passed. Independent mutations for off-page counter reads, a lost
next-point break, and an off-page watcher failed the targeted assertions.
Each restored source byte-compared with the candidate. The restored
window and rate checks passed. Logs are in `build/network-step2/`.

A private, read-only native check found four rail rows and one
connected adapter of each kind. Ethernet was the default. Both
adapters showed the throughput, total, link, connection and address
rows, with one IPv4 and one IPv6 address each. Wi-Fi showed its three
extra rows. Only counts and row presence were recorded.

The user accepted the fourth row's measured rail paint and resize
cost on 2026-12-08. Scheduler tracepoint counts were not measured in
the sandbox. Independent review and the user's desktop review remain
pending. The changes are uncommitted.

## 2026-12-08, Antigravity (Gemini 4 Neon) — audit of Network page step 2 (the page) in the working tree on `d6da399`

Audited Codex's step 2 build (`netpage.{h,cpp}`, `aboutwindow.{h,cpp}`, `CMakeLists.txt`, `tests/netpage-test.cpp`, `tests/aboutwindow-test.cpp`, `tests/netdata-test.cpp`, `tests/network-fixture.h`, `tools/network-mockup.cpp`, `tools/network-preset.h`, `tools/resize-bench.cpp`, `docs/PERFORMANCE.md`, `CHANGELOG.md`, `PLAN.md`, and `AUDIT.md`) against `AGENTS.md`, `docs/PLAN-NETWORK-PAGE.md` (sections 2, 4, 5, 7, choice 7; zero diff vs `de72b8a`), `docs/HANDOFF-NETWORK-STEP2.md`, and `AUDIT.md` (`#67`, `#70`, `#99`, `#100`, `#105`, `#113`, `#118`, `#119`, `#126`, `#127`, `#136–#144`).

### Findings

None.

### Verified

1. **No network work off-page or at startup (`aboutwindow.cpp`, `tests/aboutwindow-test.cpp`):**
   - Verified in code and transport-level tests (`networkSamplingAndWatcher`) that startup, Applications, CPU, and Memory ticks and seeds, hide, and minimize make zero netlink requests, zero sysfs network reads, and never construct `NetworkPage`, `NetworkCollector`, or `NetworkWatcher` before Network first opens.
   - `updateNetworkWatcher()` opens the `NETLINK_ROUTE` watcher and `QSocketNotifier` only while `visibleForSampling() && m_page == Page::Network`, closes both immediately on page switch, hide, or minimize (with member destruction order destroying `m_networkNotifier` before `m_networkWatcher`), and sets `m_networkResyncPending = true` on reopen.
2. **Sampling, rates, history, and stops (`aboutwindow.cpp`, `netpage.cpp`):**
   - Capture order on Network is verified in code and via `--wrap=pread` + transport tracing (`networkSamplingAndWatcher`): `/proc/stat` and per-adapter counters (connected, non-suspended, non-admin-down only), then `/proc/meminfo`, then Wi-Fi details (only when a connected, non-suspended Wi-Fi adapter is selected), then `finishCapturedUsage()`. Cancelled tasks return before `updateDisplay()`/`updateNetworkPage()`, so no baseline or point is committed.
   - `NetworkSeries::sample()` computes `(bytes_now - bytes_before) * 8 / elapsed_s` in bits/s; every no-point case (elapsed `<= 0`, receive/send rollback, new registration, failed read `#67`, gap `> 1.5 * cadence` `#70`, suspend `#113`, seed) re-baselines and sets `m_breakPending = true` so the **next** valid point carries `breakBefore`.
   - Leaving Network calls `m_networkPage->stop(cpuHistoryTimeMs())`, keeping history and breaking the next point on return (`#118`); returning after > 2 minutes away renders an empty 100 Kbps graph; seeds onto Network show `"—"` rates with no graph point; rings are 241-point `HistoryRing`s keyed by `ifindex`, baselining new adapters without spikes, dropping removed adapters, and falling back selection by plan rules.
   - CPU and Memory intervals, Paused states, resume breaks, `#113`, `#118`, and Applications walk/PSS cadence are unchanged from `d6da399`.
3. **Page widget & window (`netpage.{h,cpp}`, `aboutwindow.{h,cpp}`, `tests/netpage-test.cpp`):**
   - Verified switcher order, numbering, and `Not connected` marking; header safe model name with full-model tooltip and empty fallback; solid Receive / dashed Send graph with visible-2-minute 1-2-5 ceiling, `100 Kbps` floor, `graphhover_p.h` hover, and in-bounds 1-device-pixel borders surviving 150% DPR (`#117` pixel check); all 11 detail rows and empty-row hiding; rate, mixed-unit Wi-Fi link rate, and `readableSize(ByteSize)` TB formatting; 4-step `SignalBars` and tooltips; `"No network adapters"` empty state; `548 px` `W_page` fit with three adapters and long translations; language, locale, font, and palette updates from cached readings (`#100`, `#105`).
   - Verified 4th rail row after Memory with `network-wired` through `RailIconEngine` (`#119`), `Ctrl+4` in the rail, with the Settings menu open, and as a window action, lazy creation in `selectPage()`, Settings Update Interval submenu visible on CPU/Memory and hidden on Applications/Network (`#99`, `#126`, `#127`), and built-in "Take Screenshot" hidden/guarded on Network for privacy.
4. **Privacy & mockup screenshots:**
   - Inspected `tools/network-preset.h`, `tools/network-mockup.cpp`, `tests/netpage-test.cpp`, `build/network-step2/live-counts.log`, and final screenshots (`build/network-step2/screenshots/{light-100-ethernet,dark-150-wifi,current-150-ethernet,current-100-wifi}.png`): all 12 captures come from `ptm-network-mockup` with RFC 5737/3849 addresses (`192.0.2.24`, `198.51.100.31`, `2001:db8:1::24`, `2001:db8:2::31`) and a made-up SSID (`Example Observatory`), crisp borders at 100% and 150% DPR, and zero live SSID/IP/MAC data in any screenshot, log, test, `docs/PERFORMANCE.md`, or `AUDIT.md`.
5. **Tests & independent mutations (`tests/aboutwindow-test.cpp`, `tests/netpage-test.cpp`, `tests/netdata-test.cpp`):**
   - Verified full handoff test coverage. Diff against `d6da399` confirmed `tests/netdata-test.cpp` only extracted shared helpers into `tests/network-fixture.h` (all 37 checks intact), and `tests/aboutwindow-test.cpp` only updated the 3-to-4 rail count, `network-wired` icon theme entry, and `Ctrl+3`/`Ctrl+4` shortcut checks (nothing loosened).
   - Ran all three independent mutations against Release tests, then restored and byte-compared (`cmp -s` and `sha256sum` identical):
     - Added `captureNetworkCounters(task)` on another page (`aboutwindow.cpp`): `networkSamplingAndWatcher()` failed (`!route && !generic && !window.m_networkWatcher`).
     - Appended a break point on the failing/suspend tick instead of the next valid point (`netpage.cpp`): `interruptedRate(failed)` and `interruptedRate(suspend)` failed (`history.size()` 3 vs 2).
     - Passed `visible` instead of `visible && m_page == Page::Network` to `updateNetworkWatcher()` (`aboutwindow.cpp`): `networkSamplingAndWatcher()` failed (`!window.m_networkWatcher && !window.m_networkNotifier`).
6. **Costs, raw logs, and live read-only check (`docs/PERFORMANCE.md`, `build/network-step2/`):**
   - Verified every number in `docs/PERFORMANCE.md` matches the raw logs (`idle-border-final.log`, `timings.log`, `attribution-direct-memory-dense.log`, `native-edge-release-network.log`, `wakeups.log`).
   - Cost assessment: Network idle at 2 s (`0.0533%` Ethernet, `0.0400%` Wi-Fi, `0.0000%` hidden) is at or below CPU Total (`0.0533%`), with other pages flat within `0.007` pp and zero watcher wakeups off-page/hidden; worker collection (`115.2–115.9 µs` Ethernet, `128.1–128.8 µs` Wi-Fi, `0` allocs) is real kernel/driver work (~93 µs `igc` + `/proc/stat`/`/proc/meminfo` + ~13 µs `nl80211`); native 241-point graph (`2.3 µs` sync, `14.9 µs` paint, `2.9 µs` hover) already eliminated the avoidable 1.5 px pen cost (`175.2 -> 14.9 µs`); cold open (`5.74 ms`) is faster than Memory (`6.02 ms`), warm reopen `1.33 ms`, adapter switch `0.34–0.38 ms`; the 4th rail row's inherent `~3 µs` rail paint / `~5–6 µs` horizontal resize cost was accepted by the user on 2026-12-08.
   - Independent read-only live private check (`private.py probe-candidate live`) confirmed 4 rail rows, 1 connected Ethernet (default, 1 IPv4 + 1 IPv6, Wi-Fi rows hidden), and 1 connected Wi-Fi (1 IPv4 + 1 IPv6, all Wi-Fi rows visible), reporting counts and row presence only.
7. **Scope:** Zero Update Interval work on Network (step 3); `netdata.*`, `netlink_p.h`, `memorysize_p.h`, `cpupage.*`, `mempage.*`, and `docs/PLAN-NETWORK-PAGE.md` untouched.

### Checks and limits

- Clean Release build (`cmake --build build/release --clean-first` with `-Wall -Wextra -DPTM_BENCHMARKS=ON`): 120/120 targets, zero warnings; `ctest --test-dir build/release --output-on-failure`: 10/10 passed (128.28 s).
- ASan/UBSan build and plain `ctest --test-dir build/asan --output-on-failure` (leak checking enabled): zero warnings, 10/10 passed (133.34 s).
- No-libudev build (`build/network-step2/no-udev`; `nm -u` confirmed zero `udev` symbols): zero warnings, `ctest`: 10/10 passed (128.43 s).
- `desktop-file-validate build/release/io.github.orlfman.PlatinumTaskManager.desktop`: clean.
- `pgrep -af "platinum-task-manager|ptm-"` confirmed no stray app or benchmark processes.
- Limits: `sched:sched_wakeup` tracepoints remain unmeasured in the sandbox; regular desktop review and step 3 (Update Interval on Network) remain open.

## 2026-12-08, Claude Code (Claude Opus 5.5) — review of Network page step 2

Reviewed Codex's page and Gemini's audit in the working tree on
`d6da399`. Sound, with one decision for the user, #145.

- **Off-page work.** The window starts the network collector and the
  change watcher only through `updateNetworkWatcher(visible && m_page ==
  Page::Network)` and the Network branch of sampling. Gemini's three
  mutations (off-page counter read, misplaced break, watcher left open)
  each fail their tests.
- **Extra mutation.** I dropped the window's Wi-Fi kind check before
  `readWifi()`, and `networkSamplingAndWatcher` still passed. That isn't
  a test gap. `NetworkCollector::readWifi()` refuses non-Wi-Fi,
  disconnected, down and suspended adapters itself, before any request,
  and step 1's `wifiGates` covers that. The window's check is a
  redundant guard. Restored and byte-compared.
- **Tests moved, not lost.** `tests/netdata-test.cpp` shrank because its
  helpers moved to `tests/network-fixture.h`, which the page tests share.
  It declares 24 test functions both before and after.
- **AUDIT tidy.** Codex had put a paragraph above the status line. I
  folded it into the status line.
- **Checks.** Release rebuilt with zero warnings and passed 10/10 CTest
  (129.3 s).
- **Costs:**
  - Network idle at 2 s: 0.053% with Ethernet shown and 0.040% with
    Wi-Fi shown, at or below the CPU page; 0% hidden.
  - Other pages flat.
  - Worker time per tick about 115 µs (Ethernet) and 128 µs (Wi-Fi),
    which is driver and kernel work (#137).
  - Graph paint 14.9 µs.
  - Cold open 5.7 ms, against Memory's 6.0 ms.

  The user already accepted the rail row cost. The rest is real work
  within the plan's targets.
- **#145 (P3, fixed in the working tree, verified 2026-12-08 by Antigravity (Gemini 4 Neon); Network step 2; user chose to restore). Take
  Screenshot is hidden on the Network page.**
  - `SettingsMenu::popupAbove()` hides the action on Network, and
    `takeScreenshot()` returns early there.
  - The plan's screenshot rule was about what agents publish (mockup
    data only). It never said to stop the user taking their own
    screenshot.
  - The page shows only private addresses by design. The network name
    is the one identifying value. The user can still take one with
    Spectacle, so hiding the action only removes a feature on one page.
  - **Options:** restore it, so the action works on every page
    (recommended); or keep it hidden and record that as a decision.

## 2026-12-08, Claude Code (Claude Opus 5.5) — #145 fixed at the user's call

The user chose to restore Take Screenshot on the Network page.
- **Code:**
  - Removed the `setVisible(page != Network)` line from
    `SettingsMenu::popupAbove()`.
  - Removed the Network early return in `takeScreenshot()`.
  - `m_screenshotAction` stays, for the test.
- **Test changed on purpose:**
  - `networkNavigation()` still requires the Update Interval submenu
    hidden on Network until step 3.
  - It now requires Take Screenshot visible there, where it had required
    it hidden.
  - With the hide put back, the new assertion failed. Restored and
    byte-compared.
- **Gap:** no test drives `takeScreenshot()` itself on any page. It
  would write to the user's Pictures folder. The visibility check covers
  the menu.
- **CHANGELOG** line updated.
- **Checks:** Release rebuilt with zero warnings and passed 10/10 CTest.

## 2026-12-08, Antigravity (Gemini 4 Neon) — verification audit of #145 fix in the working tree on `d6da399`

Audited Claude Code's `#145` fix (`aboutwindow.cpp`, `tests/aboutwindow-test.cpp`, `CHANGELOG.md`, and `AUDIT.md`) against `AGENTS.md` (Checks) and Codex's step 2 build.

### Findings

None.

### Verified

1. **Code (`aboutwindow.cpp`):**
   - Grepped `screenshot`, `Screenshot`, `grab(`, `Pictures`, and `m_screenshotAction` across `aboutwindow.{h,cpp}`, `netpage.{h,cpp}`, and `tests/aboutwindow-test.cpp`: no Network-specific screenshot block remains anywhere.
   - `SettingsMenu::popupAbove()` no longer toggles `m_screenshotAction` visibility, so the action cannot get stuck hidden after visiting Network and switching to another page.
   - `AboutWindow::takeScreenshot()` is byte-identical to `d6da399` and works the same on Applications, CPU, Memory, and Network.
2. **Test & independent mutation (`tests/aboutwindow-test.cpp:358-384`):**
   - In `networkNavigation()`, the only change from Codex's step 2 version is requiring `m_screenshotAction` visible on Network while keeping the Update Interval submenu hidden until step 3; nothing was loosened.
   - Restored `m_window->m_screenshotAction->setVisible(page != AboutWindow::Page::Network);` in `SettingsMenu::popupAbove()` and ran Release `about-window-test -platform offscreen networkNavigation`: failed at line 367 (`'window.m_screenshotAction && window.m_screenshotAction->isVisible()' returned FALSE`). Restored and byte-compared (`cmp -s` and `sha256sum` identical).
3. **Privacy:**
   - No other step 2 privacy safeguard was weakened; agent screenshots remain `ptm-network-mockup` captures with RFC 5737/3849 data and a made-up SSID, and no live network data appears in logs, tests, or docs.
4. **Testability note on `takeScreenshot()`:**
   - Leaving `takeScreenshot()` uncalled in `networkNavigation()` is acceptable for `#145`: `takeScreenshot()` has no page branch (identical to `d6da399`), and `screenshotSaves()` (`tests/aboutwindow-test.cpp:4406`) already tests end-to-end saving, overlay capture, and error handling.
   - Recommendation (optional, not a blocker): Claude Code's gap note overlooked `screenshotSaves()`, which already drives `takeScreenshot()` safely without touching the user's real Pictures folder by pointing `XDG_CONFIG_HOME` at a `QTemporaryDir` containing `user-dirs.dirs` (`XDG_PICTURES_DIR=<temp>/Custom Pictures`). Reusing that pattern on `Page::Network` with null/synthetic network factories would test `takeScreenshot()` on Network safely if ever desired.

### Checks and limits

- Release build (`-Wall -Wextra -DPTM_BENCHMARKS=ON`): zero warnings, `ctest --test-dir build/release --output-on-failure`: 10/10 passed (129.25 s).
- ASan/UBSan build and plain `ctest --test-dir build/asan --output-on-failure` (leak checking enabled): zero warnings, 10/10 passed (133.43 s).
- `desktop-file-validate build/release/io.github.orlfman.PlatinumTaskManager.desktop`: clean.
- `pgrep -af "platinum-task-manager|ptm-"` confirmed no stray app or benchmark processes.
- Limits: no live screenshot taken; desktop review and step 3 (Update Interval on Network) remain open.

## 2026-12-08, Claude Code (Claude Opus 5.5) — correction to the #145 entry

Gemini is right. My #145 entry said no test drives `takeScreenshot()`.
In fact `screenshotSaves()` (`tests/aboutwindow-test.cpp`, about
`:4406`) already does it end to end. It points `XDG_PICTURES_DIR` at a
`QTemporaryDir` through `user-dirs.dirs`, so the user's real Pictures
folder is never touched. My grep looked for the function name. The test
reaches it through the action, so the grep missed it.

`takeScreenshot()` has no page branch since the fix, so that test
covers Network as well. No further test is needed. Network step 2 is
ready to commit.


## 2026-12-08, Codex (GPT-6) — Network page step 3

Working tree on `90ab759`, paired against `660f986`.

- **#140, interval and Paused parts built.** Explicit preference
  switches keep CPU, Memory and Network independent. A running Network
  interval change re-baselines counters and captured CPU usage. Page
  entry, resume and watcher events trigger inventory reads, with the
  resync carried across a cancelled task. Network Pause stops the timer,
  closes the notifier and watcher, and discards outstanding results.
  The frozen snapshot retains its endpoint on a page return because
  Network history never appends off-page. The accepted resume seed
  propagates the shared CPU and Memory breaks and arms an independent
  break for every Network adapter.
- **#142, interval and Paused parts built.** The Settings subtree is
  synchronized before root positioning. Tests cover every pausable
  page pair, root and child dispatch, all rail states, the checked-item
  no-op, and #126/#127 hover-back. The 13 requested captures are from
  the synthetic mockup. Native timings include first and warm root and
  submenu paint for Network, CPU and Memory. At 150% in nested Wayland,
  the submenu partially overlaps its parent. The same offset is
  present on baseline CPU and Memory.
- **Checks.** Warning-clean Release, ASan/UBSan with leak checking, and
  no-libudev CTest each passed 10/10. The ASan first-paint launch
  and desktop-file validation passed. Mutations routing Network's
  preference into Memory, leaving the watcher open, and dropping the
  resume break each failed their intended assertion. Restored files
  byte-matched and the focused tests passed. The release metrics and
  reproduction commands are in `docs/PERFORMANCE.md`.
- **Limits.** Paused initiates no worker tasks and makes zero transport
  requests once an outstanding call has returned. During Pause, a
  collector method that already entered a multi-request inventory or
  Wi-Fi read can issue later local queries inside that call before
  observing cancellation. The result cannot publish. Extending
  cancellation checks into the data layer requires the user's decision.
  Scheduler tracepoints were denied. Desktop review and independent
  verification of step 3 are pending before closing #136–#142.

## 2026-12-08, Antigravity (Gemini 4 Neon) — audit of Network page step 3 (update interval on Network) in the working tree on `90ab759`

Audited Codex's step 3 build (`aboutwindow.{h,cpp}`, `netpage.{h,cpp}`, `tests/aboutwindow-test.cpp`, `tools/network-mockup.cpp`, `docs/PERFORMANCE.md`, `CHANGELOG.md`, `PLAN.md`, and `AUDIT.md`) against `AGENTS.md` (Performance rules, Checks, Legal), `docs/PLAN-NETWORK-PAGE.md` (sections 2, 5, 7, choice 7; zero diff vs `660f986`), `docs/PLAN-UPDATE-INTERVAL.md`, `docs/HANDOFF-NETWORK-STEP3.md`, and `AUDIT.md` (`#93–#99`, `#100`, `#105`, `#113`, `#118`, `#121–#127`, `#136–#145`).

### Findings

None.

### Verified

1. **No crossed state (`aboutwindow.{h,cpp}`, `netpage.{h,cpp}`):**
   - `pageInterval()` and `setPageInterval()` use explicit `switch (page)` over `Applications`, `Cpu`, `Memory`, and `Network` with separate `m_networkInterval` (2 s at launch, not saved) and `m_networkPauseBreak`; no binary CPU/Memory fallback remains, so a Network change can never touch `m_memoryInterval` or `m_cpuInterval`.
   - `updateDisplay()` propagates pause breaks via `switch (task.page)`: each page's pause break (`m_cpuResumeBreak`, `m_memoryPauseBreak`, `m_networkPauseBreak`) and frozen view belong solely to that page, while shared `#113` stops break every history. Stale/cancelled tasks carry `task.resyncNetwork` back into `m_networkResyncPending` without clearing `m_networkPauseBreak`.
   - Applications stays fixed at 2 s with 4 s PSS cadence.
2. **Network Paused:**
   - Verified in code and tests (`networkSamplingAndWatcher`, `networkIntervalPreferences`): pausing Network cancels outstanding work (`m_stop.request_stop()`), stops the timer, closes `m_networkNotifier` and `m_networkWatcher` (`updateNetworkWatcher(cadence.has_value() && m_page == Page::Network)`), does not call `m_networkPage->stop()` so values, tooltips, graph, and `m_end` stay frozen, and performs zero worker tasks or transport requests while Paused.
   - Hover, language/locale/font/palette updates (`#100`, `#105`), and adapter switching work strictly from cached readings while Paused.
   - Pausing survives visits to Applications, CPU, and Memory (returning shows frozen details with zero reads) and survives hide, minimize, and suspend while Paused.
   - Resuming reopens the watcher with a resync, re-reads inventory, and arms `m_networkPage->breakHistory()` plus shared CPU/Memory breaks so the first valid point after the resume seed carries `breakBefore = true`.
3. **Intervals on Network:**
   - Changing Network's interval while running restarts the timer and runs a seed without calling `m_networkPage->stop()` or `readInventory()` (no point, no break, counters and CPU usage re-baselined, next regular point carries the new cadence).
   - At 0.5 s, counters, `/proc/stat`, `/proc/meminfo`, and selected Wi-Fi details run per tick while inventory, link speed, routes, and addresses stay event-driven; sleeping/admin-down NICs are never requested; choice 7 holds (zero network reads off-page at every interval).
4. **Settings submenu (`#99`, `#126`, `#127`, `#145`):**
   - `SettingsMenu::popupAbove()` sets `hasInterval = page != Page::Applications` (visible on CPU, Memory, Network; hidden on Applications), checks the active page's interval before positioning, ignores late choices after switching between any two of CPU/Memory/Network with root or submenu open, makes choosing the checked item a no-op, handles `Ctrl+1..4`, Esc, outside clicks, and `#126`/`#127` hover-back across all three rail states, and keeps Take Screenshot visible on Network (`#145`).
5. **CPU and Memory unchanged:**
   - CPU/Memory intervals, Paused states, frozen views, DIMM re-arm (`#121`), `#113`, `#118`, and all existing tests behave identically to `90ab759`.
6. **Tests & independent mutations (`tests/aboutwindow-test.cpp`):**
   - Verified full handoff coverage (`networkIntervalPreferences`, `networkSettingsMenu` across all 3 rail states and all page pairs, extended `networkSamplingAndWatcher`, and `#126`/`#127` hover-back tables expanded from `{1, 2}` to `{1, 2, 3}`). Existing test diffs against `90ab759` only update step 2's "submenu hidden on Network" check on purpose and tighten existing tables; nothing was loosened.
   - Ran all three independent mutations against Release `about-window-test`, then restored and byte-compared (`cmp -s` and `sha256sum` identical):
     - Routed `Page::Network` into `m_memoryInterval` (`aboutwindow.cpp`): `networkIntervalPreferences()` failed at line 893 (`500` vs `2000`).
     - Passed `visible && m_page == Page::Network` to `updateNetworkWatcher()` (`aboutwindow.cpp`): `networkSamplingAndWatcher()` failed at line 735 (`!window.m_networkWatcher && !window.m_networkNotifier`).
     - Removed `m_networkPage->breakHistory();` (`aboutwindow.cpp`): `networkSamplingAndWatcher()` failed at line 837 (`page->series(2)->history.last().breakBefore`).
7. **Costs, raw logs, privacy, and scope (`docs/PERFORMANCE.md`, `build/network-step3/`):**
   - Verified `docs/PERFORMANCE.md` against raw logs (`trace.log`, `timings.log`, `startup.log`, `apps-worker.log`, `wakeups.log`).
   - Cost assessment: Network 2 s idle (`0.03898%` Ethernet, `0.03078%` Wi-Fi) is below CPU Total (`0.04694%`); 0.5 s (`0.2067%` / `0.1867%`), 1 s (`0.0933%` / `0.0800%`), and 5 s (`0.0133%` / `0.0200%`) scale linearly with real tick work; Paused and hidden Network round to `0.0000%` (`0.00007–0.00013%` high-res, 3 GUI switches, no live worker, zero watcher wakeups); 0.5 s spacing median `500.002` / `500.006 ms` with `0` late ticks and `0` gaps; steady worker collection `114.6–114.7 µs` Ethernet / `127.9–133.6 µs` Wi-Fi with `0` allocations (real kernel/driver work); CPU, Memory, Applications, startup, opens, resize, RSS/PSS, and native Wayland Settings submenu (`1.38 ms` first paint, `1.58–1.69 ms` warm, `0.115–0.116 ms` GUI CPU to Show) match `660f986`.
   - Privacy & screenshots: inspected `build/network-step3/screenshots/{light-100-expanded,dark-100-folded,current-150-expanded,network-paused}.png` — all 13 captures use `ptm-network-mockup` with RFC 5737/3849 addresses and made-up SSID (`Example Observatory`), zero live data in logs/tests/docs/captures. (Confirmed Codex's note that the 150% nested-Wayland submenu overlap is Qt 6.12's pre-existing `QMenu` placement on CPU and Memory too.)
   - Scope clean: `netdata.*`, `netlink_p.h`, `memorysize_p.h`, `cpupage.*`, `mempage.*`, `CMakeLists.txt`, and `docs/PLAN-NETWORK-PAGE.md` untouched.

### Checks and limits

- Clean Release build (`cmake --build build/release --clean-first` with `-Wall -Wextra -DPTM_BENCHMARKS=ON`): 120/120 targets, zero warnings; `ctest --test-dir build/release --output-on-failure`: 10/10 passed (139.77 s).
- ASan/UBSan build and plain `ctest --test-dir build/asan --output-on-failure` (leak checking enabled): zero warnings, 10/10 passed (143.41 s).
- No-libudev build (`build/network-step3/no-udev`; `nm -u` confirmed zero `udev` symbols): zero warnings, `ctest`: 10/10 passed (138.69 s).
- `desktop-file-validate build/release/io.github.orlfman.PlatinumTaskManager.desktop`: clean.
- `pgrep -af "platinum-task-manager|ptm-"` confirmed no stray app or benchmark processes.
- Limits: `sched:sched_wakeup` tracepoints remain unmeasured in the sandbox; in-flight multi-request `NetworkCollector` calls finish before observing Pause cancellation (result discarded, noted by Codex for user decision); regular desktop review and `#136–#142` closure remain open.

## 2026-12-08, Claude Code (Claude Opus 5.5) — review of Network page step 3

Reviewed Codex's step 3 and Gemini's audit in the working tree on
`90ab759`. Sound. Two P3s, and one limit for the user.

- **Code.** `pageInterval()` and `setPageInterval()` now switch over all
  four pages, with separate `m_networkInterval` and
  `m_networkPauseBreak`. The watcher follows `cadence.has_value() &&
  m_page == Network`, so it closes while Paused.
  `SettingsMenu::popupAbove()` shows the submenu wherever the page
  isn't Applications. Gemini's three mutations (Network routed into
  Memory, the watcher left open, the resume break dropped) each fail
  their tests.
- **Checks.** Release rebuilt with zero warnings and passed 10/10 CTest
  (138.8 s).
- **Costs:**
  - Network idle at 2 s: 0.039% (Ethernet) and 0.031% (Wi-Fi), below
    the CPU page's 0.047%.
  - 0.5, 1 and 5 s scale with the tick count.
  - Paused and hidden ≈ 0%, with zero watcher wakeups.
  - 0.5 s ticks on time (median 500.00 ms, none late).
  - Zero steady allocations.
  - CPU, Memory, Applications and the submenu are unchanged.

  It's all real work within the plan's targets.
- **Codex's limit, for the user.** Pausing cancels the next ticks, but a
  collector call already inside a multi-request read finishes its local
  netlink queries before it sees the cancel. Its result is thrown away.
  - That's an inventory read of about 0.13 ms or a Wi-Fi read of about
    0.013 ms, at most once per pause. It's the same as CPU and Memory,
    where an in-flight sample also finishes and is discarded.
  - Sleeping NICs are still never asked.
  - **Recommendation:** accept it as is. Threading cancellation into
    the data layer would add code to save a fraction of a millisecond
    once.
  - **Accepted by the user (2026-12-08).**
- **#146 (P3, fixed in `dfa9bee`, verified 2026-12-08 by Antigravity (Gemini 4 Neon); Network step 2/3 mockup; caused by my step 2
  handoff). The mockup showed addresses the real page would hide.**
  - `tools/network-preset.h` uses `192.0.2.24/25` and `198.51.100.31`
    (RFC 5737), and `2001:db8:1::24` and `2001:db8:2::31` (RFC 3849,
    labelled `IPv6UniqueLocal`).
  - The real filter shows only RFC 1918, CGNAT and link-local IPv4,
    and `fe80::/10` and `fc00::/7` IPv6. It would hide all five.
  - So the 13 screenshots show rows the real page never would, and the
    kinds don't match the addresses. My handoff asked for RFC 5737 and
    3849 ranges.
  - **Fix:**
    - Use made-up addresses inside the allowed ranges, for example
      `10.0.0.24` and `192.168.0.31`, and a ULA like
      `fd00:db8:1::24` or a link-local `fe80::24`. They're
      non-routable and can't belong to anyone.
    - Label each with its true kind.
    - Retake the screenshots.
    - Keep RFC 5737 and 3849 values in the filter tests, which check
      that such addresses are hidden.
- **#147 (P3, open; pre-existing since `0c0895f`).** At 150% in nested
  Wayland, the Update Interval submenu opens partly over its parent
  menu and covers the end of "Show Share of CPU"
  (`build/network-step3/screenshots/current-150-expanded.png`). Codex
  and Gemini found the same offset on CPU and Memory at baseline, and
  put it down to Qt 6.12's `QMenu` placement.
  - It might be specific to the nested session.
  - **Next:** check it on the user's real desktop at 150%. If it shows
    there, compare with a plain Qt `QMenu` submenu to decide between a
    Qt bug and our `popupAbove()`/submenu geometry.


## 2026-12-08, Codex (GPT-6) — #146 mockup addresses

Fixed in the working tree on `90ab759`. The preset now uses synthetic
private IPv4 addresses, one IPv6 ULA and one IPv6 link-local address.
Both IPv6 interface IDs pass the EUI-64 rejection rule. The new
`NetworkPageTest::mockupAddressesPassFilter` test populates the actual
mockup, sends all its addresses through `NetworkCollector::readInventory()`
using synthetic `RTM_NEWADDR` replies, and checks the address and kind
for each adapter. The existing documentation-address rejection cases
are unchanged.

Replacing `10.0.0.24` with `192.0.2.24` in a scratch preset failed the
new test at the missing-address assertion. The restored preset matched
both its pre-mutation backup and the working-tree preset with `cmp`,
and the rebuilt test passed. Logs are in
`build/network-audit-146/mutated-test.log` and
`build/network-audit-146/restored-test.log`.

All 25 captures came from `ptm-network-mockup` in private nested KWin
sessions. The complete path list is
`build/network-audit-146/screenshot-paths.txt`.

- Step 2, 12 captures under `build/network-step2/screenshots/`.
  `{light,dark,current}-{100,150}-{ethernet,wifi}.png`.
- Step 3, 13 captures under `build/network-step3/screenshots/`.
  `{light,dark,current}-{100,150}-{folded,expanded}.png` and
  `network-paused.png`.

Release with `-Wall -Wextra` built without warnings. Release,
leak-checked ASan/UBSan and no-libudev each passed 10/10 CTest suites.
The leak-checked mockup launch rendered its synthetic Wi-Fi view and
exited cleanly. Desktop-file validation passed.

Performance measurement was unnecessary for this mockup-only data
change. The user's desktop review is pending.

## 2026-12-08, Claude Code (Claude Opus 5.5) — #146 fix verified

- The preset uses `10.0.0.24`, `10.0.0.25` and `192.168.0.31` (IPv4),
  `fd00:db8:1::24` (ULA) and `fe80::24` (link-local), each labelled with
  its true kind. None is EUI-64.
- `NetworkPageTest::mockupAddressesPassFilter` runs every preset address
  through the real `readInventory()` filter. Together with Codex's RFC
  5737 mutation, that guards both families.
- **My mutation:** I swapped `fe80::24` back to `2001:db8:2::31`, and
  the test failed on that address. Restored and byte-compared.
- **Screenshots:** I checked
  `build/network-step2/screenshots/light-100-wifi.png`. It shows IPv4
  `192.168.0.31` and IPv6 `fe80::24`, the kind of rows the real page
  shows.
- **Checks:** Release rebuilt with zero warnings and passed 10/10 CTest.
- Network step 3 is ready to commit. #147 waits for the user's 150%
  check.

## 2026-12-08, Claude Code (Claude Opus 5.5) — #147 closed

The user checked Settings → Update Interval on their real KDE Plasma
desktop at 150% and 200% scaling. The submenu opens beside the Settings
menu without covering it. The overlap in
`build/network-step3/screenshots/current-150-expanded.png` is specific
to the nested KWin test session, so it isn't a bug in the app. **#147
is closed with no code change.** Future screenshot reviews should treat
submenu placement in nested sessions as unreliable.

## 2026-12-08, Antigravity (Gemini 4 Neon) — verification audit of #146 fix (`dfa9bee`, HEAD `ea98e77`)

Audited the `#146` fix in `dfa9bee` (`tools/network-preset.h`, `tests/netpage-test.cpp`, `build/network-audit-146/screenshot-paths.txt`, and retaken step 2/3 screenshots) against `AGENTS.md` (Checks) and `docs/PLAN-NETWORK-PAGE.md` section 4.

### Findings

None.

### Verified

1. **Preset addresses (`tools/network-preset.h`):**
   - `10.0.0.24`, `10.0.0.25` (`10/8`, RFC 1918) and `192.168.0.31` (`192.168/16`, RFC 1918) are non-routable private IPv4 addresses labelled `NetworkAddressKind::IPv4`.
   - `fd00:db8:1::24` (`fc00::/7`, ULA) is labelled `NetworkAddressKind::IPv6UniqueLocal` and `fe80::24` (`fe80::/10`, link-local) is labelled `NetworkAddressKind::IPv6LinkLocal`. Binary check confirmed `bytes[11:13] == 0x0000` (`!= 0xfffe`, not EUI-64) and `is_global == False` for both.
2. **Filter test & three independent mutations (`tests/netpage-test.cpp:74-103`):**
   - `NetworkPageTest::mockupAddressesPassFilter()` populates `Mockup::NetworkPreview::populate(page, false)` and feeds every adapter and every address in `preset.adapters` through `NetworkCollector::readInventory()` via synthetic `RTM_NEWADDR` replies, checking presence, exact `NetworkAddressKind`, and address count per adapter.
   - Ran three independent mutations on `tools/network-preset.h` against Release `network-page-test -platform offscreen mockupAddressesPassFilter`, then restored and byte-compared (`cmp -s` and `sha256sum` identical):
     - Replaced `10.0.0.24` with RFC 5737 `192.0.2.24`: failed at line 98 (`match != actual->addresses.end()`).
     - Replaced `fe80::24` with RFC 3849 `2001:db8:2::31`: failed at line 98 (`match != actual->addresses.end()`).
     - Mislabelled `fd00:db8:1::24` as `NetworkAddressKind::IPv6LinkLocal`: failed at line 99 (`match->kind` `1` vs `2`).
3. **Hidden-address tests (`tests/netdata-test.cpp`):**
   - `git diff 660f986 dfa9bee -- tests/netdata-test.cpp` is empty; all RFC 5737 and RFC 3849 rejection tests are unchanged and pass.
4. **Screenshots & scope:**
   - Verified `build/network-audit-146/screenshot-paths.txt` lists all 25 captures (12 step 2 + 13 step 3) and every file exists and is non-empty.
   - Inspected `build/network-step2/screenshots/{light-100-ethernet,dark-150-wifi}.png` and `build/network-step3/screenshots/{light-100-expanded,network-paused}.png`: they show only the new private addresses (`10.0.0.24`, `fd00:db8:1::24`, `192.168.0.31`, `fe80::24`) and made-up SSID (`Example Observatory`), with zero live data.
   - In `dfa9bee`, the `#146` part touches only `tools/network-preset.h`, `tests/netpage-test.cpp`, the retaken screenshots, and docs.

### Checks and limits

- Release build (`-Wall -Wextra -DPTM_BENCHMARKS=ON`): zero warnings, `ctest --test-dir build/release --output-on-failure`: 10/10 passed (138.77 s).
- ASan/UBSan build and plain `ctest --test-dir build/asan --output-on-failure` (leak checking enabled): zero warnings, 10/10 passed (143.19 s).
- `desktop-file-validate build/release/io.github.orlfman.PlatinumTaskManager.desktop`: clean.
- `pgrep -af "platinum-task-manager|ptm-"` confirmed no stray app or benchmark processes.
- Limits: mockup-only fix; no performance re-measurement required.

## 2026-12-08, Antigravity (Gemini 4 Neon) — Processes page plan audit (`docs/PLAN-PROCESSES-PAGE.md`, decision 29, working tree on `0da9c16`)

Audited `docs/PLAN-PROCESSES-PAGE.md` and `PLAN.md` (status + decision 29) against `AGENTS.md`, `docs/PLAN-APP-CONTROL.md`, `docs/PLAN-NETWORK-PAGE.md`, `AUDIT.md` (`#5`, `#6`, `#72`, `#74`, `#82`, `#113`, `#118`, `#119`, `#128–#147`), the current codebase (`aboutwindow.{h,cpp}`, `systemdata.{h,cpp}`, `appcontrol.{h,cpp}`, `memorysize_p.h`, `tests/aboutwindow-test.cpp`, `tests/cpupage-test.cpp`, `tools/resize-bench.cpp`), pinned upstream sources (`htop 3.5.3` `342dcaf9`, `Mission Center v1.2.0` + `magpie` `a5272b3c`, `libksysguard v6.8.4`, `procps-ng v4.0.7`), Linux kernel docs/source (`v6.14`: `Documentation/filesystems/proc.rst`, `fs/proc/array.c`, `fs/proc/base.c`, `fs/proc/task_mmu.c`, `kernel/fork.c`, `kernel/pid.c`, `kernel/ptrace.c`, `kernel/signal.c`, `security/commoncap.c`, `security/yama/yama_lsm.c`), icon themes (`breeze`, `breeze-dark`, `KDE-Modern-Classic`), and sanitized read-only host `/proc` checks (counts, `comm` names, cgroups, and timings only; zero command lines or environments printed or recorded).

### Findings

- **#148 (P1, action built, review pending) — Desktop-critical detection misses `session-<N>.scope` (`startplasma-wayland`), `background.slice` (`polkit-kde-authentication-agent-1`), and non-systemd desktops; Ask to Quit kills the live session with zero confirmation (Sections 5, 8; Decision 29.3).**
  - **Evidence (verified live on this Plasma 6.8.3 / systemd session):**
    - Section 5 (`docs/PLAN-PROCESSES-PAGE.md:134–148`) gives ordinary processes Ask to Quit (`SIGTERM`) with **no confirmation**, while desktop-critical processes get the strong confirmation for both Ask to Quit and End Process. Section 5 defines critical as: `session.slice`, the user's systemd manager and `(sd-pam)` (`user@<uid>.service`), and `dbus-broker`/`dbus-daemon` for the session.
    - **Missed session killer (`session-<N>.scope`):** Live on this host, `startplasma-wayland` (PID `1454`, alongside `ksecretd` PID `1453`) runs in `/user.slice/user-1000.slice/session-2.scope` — **not** in `session.slice` or `user@1000.service/init.scope`. Sending `SIGTERM` (Ask to Quit) to `startplasma-wayland` receives **zero confirmation** and immediately terminates the entire Plasma logind session and every open application. (The same gap affects `gnome-session-binary` and display-manager session leaders in `session-<N>.scope` on other systemd desktops.)
    - **Missed `background.slice` desktop daemons:** Live on this host, `polkit-kde-authentication-agent-1` (`polkit-kde-auth`, PID `1701`) runs in `user@1000.service/background.slice/plasma-polkit-agent.service` — **not** `session.slice` (alongside `plasma-powerdevil.service`, `plasma-kactivitymanagerd.service`, `plasma-gmenudbusmenuproxy.service`, `plasma-xembedsniproxy.service`, and `plasma-kaccess.service`; and `xdg-desktop-portal-gtk.service` sits in `app.slice`, contrary to `:142`'s implication that all portals are in `session.slice`). Ending the polkit agent silently breaks privilege prompts across the desktop without warning.
    - **Non-systemd / non-`session.slice` desktops left undecided (`:146–147, 208–209`):** Section 5 forbids name-only detection while Section 8 leaves non-systemd undecided (*"detect critical processes another way or not at all, and say which"*). On OpenRC/runit/s6/Void/Artix/Devuan, `startx`, or compositors outside systemd `session.slice` (Sway, Hyprland, i3, XFCE), there is no `session.slice` and no `user@<uid>.service`, so Ask to Quit on the Wayland compositor, `Xorg`/`Xwayland`, or session `dbus-daemon` kills the desktop with zero confirmation.
    - **Checked clean / edge cases:** On Plasma/systemd here, `Xwayland` sits in `session.slice/plasma-kwin_wayland.service` (covered), the SDDM/GDM greeter runs as another user/root (not listed), and zero ordinary apps sit in `session.slice` (ordinary apps run in `app.slice`, barring a rare non-systemd launch fallback from `plasmashell`/`kded6`). Inside a user+PID namespace container (Section 8 `:212`), `pid == 1` can be owned by the current user (`appcontrol.cpp:268` rejects `pid <= 1`, omitted from Section 5). Giving Ask to Quit the same strong confirmation on critical processes IS the right safety call (`SIGTERM` exits `kwin_wayland`, `startplasma-wayland`, `dbus-broker`, and `systemd --user` cleanly, destroying the session just like `SIGKILL`).
  - **Suggested fix:** (1) On systemd, mark critical: `user@<uid>.service/session.slice/*`, `user@<uid>.service/init.scope` (user manager and `(sd-pam)`), the user's graphical `session-<id>.scope` (matching logind `TYPE=wayland|x11` or `LEADER=` in `/run/systemd/sessions/<id>`), `user@<uid>.service/background.slice/plasma-polkit-agent.service` (and `plasma-*` background session daemons / polkit agents), and the session `dbus-broker`/`dbus-daemon`. (2) On non-systemd (or without `session.slice`), detect critical processes structurally via `SO_PEERCRED` peer PIDs of `$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY`, `/tmp/.X11-unix/X<n>`, and the unix `$DBUS_SESSION_BUS_ADDRESS` socket, plus the session leader (`getsid(0)` / ancestors of the windowing session leader). (3) Refuse or treat `pid <= 1` as critical, and commit to the non-systemd rule in Section 5.

- **#149 (P1, action built, review pending) — Per-process identity check fails on every locked/non-dumpable user process (`exe` returns `EACCES`), misses `execve()` when `exe` is unreadable, and has UID-mismatch signaling gaps (Sections 2, 5; Decision 29.3).**
  - **Evidence (verified against Linux `v6.14` `fs/proc/base.c`, `kernel/pid.c`, `kernel/ptrace.c`, `kernel/signal.c`, `appcontrol.cpp`, and live host):**
    - **Mandatory `exe` check breaks Decision 29.3 on all four locked processes:** Section 5 (`:127–128`) re-checks *"alive, same owner, and the same executable and start time"*, reusing `appcontrol.cpp` (`:84–93, 107–108, 273–278`), which rejects any target whose `readlink("/proc/<pid>/exe")` + `stat("/proc/<pid>/exe")` fails. Under Linux `fs/proc/base.c:708–722, 1850` (`proc_pid_readlink` → `proc_fd_access_allowed` → `ptrace_may_access(task, PTRACE_MODE_READ_FSCREDS)`), `/proc/<pid>/exe` is gated by the **exact same check** as `smaps_rollup`. Verified live on this machine: **all four locked processes (`systemd` `1434`, `(sd-pam)` `1438`, `kwin_wayland` `1553`, `polkit-kde-auth` `1701`) return `EACCES` on `readlink("/proc/<pid>/exe")`**. Requiring readable `exe` makes it impossible to Ask to Quit or End Process on KWin, polkit agent, `systemd --user`, or any non-dumpable/capability-bearing user process, contradicting Decision 29.3.
    - **`execve()` after preparation:** Neither `pidfd` nor `/proc/<pid>/stat` `starttime` changes on `execve()`. When `exe` IS readable at preparation, checking `(path, st_dev, st_ino)` catches `execve()` (including into a setuid or non-dumpable binary where `exe` becomes `EACCES`). When `exe` is already `EACCES` at preparation, simply skipping the `exe` check lets an `execve()` between preparation and confirmation go undetected. Because `/proc/<pid>/cmdline` (`fs/proc/base.c:378–391`, `get_task_cmdline`) does not check `ptrace_may_access` (verified live: readable on all 4 locked processes), re-checking `(comm, bounded cmdline)` plus continued `EACCES` closes that window.
    - **Owner UID vs signaling credentials (`kill_ok_by_cred`):** Checking only `stat("/proc/<pid>").st_uid == uid` (`appcontrol.cpp:103`) checks `cred->euid` (`fs/proc/base.c:1891`). Under `kernel/signal.c:782–792` (`kill_ok_by_cred`), `pidfd_send_signal` checks caller `uid`/`euid` against target **Real UID (`tcred->uid`) and Saved UID (`tcred->suid`)**, not `euid`. A process with `ruid=0, euid=1000, suid=0` passes `st_uid == 1000` yet fails signaling with `EPERM`; conversely, checking `/proc/<pid>/status` `Uid:` (`ruid == uid && euid == uid && suid == uid`) ensures neither a pre-existing privilege mismatch nor a post-preparation setuid `execve` can pass.
    - **Verified safe on TIDs and PID reuse:** `pidfd_open(pid, 0)` (without `PIDFD_THREAD`, `kernel/pid.c:619–621`) rejects non-leader thread IDs with `-EINVAL`, and live `pidfd` (`poll(POLLIN) == 0`) + `starttime` blocks signaling reused PIDs or newly turned zombies.
  - **Suggested fix:** Pin with `pidfd_open(pid, 0)` (never `PIDFD_THREAD`; verify `Tgid == Pid` in mocked fixtures), verify `pidfd` alive, `starttime` unchanged, and `/proc/<pid>/status` `Uid:` `ruid == euid == suid == uid` (plus `/proc/<pid>` `st_uid == uid`). When `exe` is readable at preparation, require `(path, st_dev, st_ino)` match before signaling; when `exe` returns `EACCES`/`EPERM` at preparation, fingerprint `(comm, bounded raw cmdline, exe inaccessible)` and re-verify it before signaling. Specify user-visible feedback on verification failure / `EPERM` (vs silent refresh on `ESRCH`).

- **#150 (P2, open) — Kernel access-control reasoning is factually wrong on Yama `ptrace_scope`, `hidepid`, and setuid processes; RSS can come from `stat` field 24 with zero `statm` reads (Sections 1, 2, 4, 7, 8).**
  - **Evidence (verified against Linux `v6.14` `security/yama/yama_lsm.c`, `security/commoncap.c`, `kernel/ptrace.c`, `kernel/fork.c`, `fs/proc/base.c`, `fs/proc/array.c`, `fs/proc/task_mmu.c`, `Documentation/filesystems/proc.rst`, `htop 3.5.3`, `procps-ng v4.0.7`, `libksysguard v6.8.4`, and live host):**
    - **Yama `ptrace_scope` (1, 2, AND 3) does NOT lock `smaps_rollup`:** Sections 1 (`:26`), 2 (`:38`), 7 (`:186`), and 8 (`:211`) attribute locked PSS to *"stricter Yama `ptrace_scope`"* and ask to test `ptrace_scope` 2 and 3. In `fs/proc/task_mmu.c:1314` → `fs/proc/base.c:839` → `kernel/fork.c:1574`, `smaps_rollup` checks `ptrace_may_access(task, PTRACE_MODE_READ_FSCREDS)`. In `security/yama/yama_lsm.c:360`, `yama_ptrace_access_check()` only gates `if (mode & PTRACE_MODE_ATTACH)` — `PTRACE_MODE_READ` always succeeds at `ptrace_scope` 0, 1, 2, and 3.
    - **Actual live kernel reasons for this machine's four locked processes (`fs.suid_dumpable = 2`):**
      1. `systemd` (PID `1434`): dumpable (`stat_uid = 1000`), same UID/GID, **blocked by `cap_ptrace_access_check()`** (`security/commoncap.c:176–178`) because `CapPrm = 0000000800000000` (`CAP_WAKE_ALARM`) is not a subset of our caller's `CapEff`.
      2. `(sd-pam)` (PID `1438`): `CapPrm = 0`, **blocked by `__ptrace_may_access()` dumpable check** (`kernel/ptrace.c:342`, `get_dumpable(mm) != SUID_DUMP_USER`, `stat_uid = 0`) after dropping from root under `fs.suid_dumpable = 2`.
      3. `kwin_wayland` (PID `1553`): **blocked by both dumpable (`stat_uid = 0`) and `cap_ptrace_access_check()`** (`/usr/bin/kwin_wayland` has `cap_sys_nice=ep`, `CapPrm = 0000000000800000`).
      4. `polkit-kde-auth` (PID `1701`): `CapPrm = 0`, **blocked by dumpable (`stat_uid = 0`)** (`PR_SET_DUMPABLE = 0`).
      Elsewhere, **SELinux / AppArmor** `ptrace` read policies and **setgid** binaries (`egid != caller_gid` + non-dumpable) also lock `smaps_rollup`.
    - **`hidepid` blocks `stat` and `statm` too — it does NOT yield RSS fallback:** Section 2 (`:38`) groups `hidepid` with RSS fallback. Per `fs/proc/base.c:745–792, 2029` (`has_pid_permissions`, `proc_pid_permission`) and `Documentation/filesystems/proc.rst:2323–2342`, `hidepid=1` (`HIDEPID_NO_ACCESS`) returns `-EPERM` on opening ANY file under `/proc/<pid>/` (including `stat` and `statm`) whenever `!ptrace_may_access(task, PTRACE_MODE_READ_FSCREDS)`, and `hidepid=2`/`4` omits `/proc/<pid>` from `readdir("/proc")` (`-ENOENT`). Under `hidepid=1/2/4` (without `gid=` membership), non-dumpable/capability-bearing user processes disappear from the list rather than falling back to RSS.
    - **Owner UID rule & setuid contradiction (`:30, 37`):** Filtering by `stat("/proc/<pid>").st_uid == uid` tests `cred->euid` (`fs/proc/base.c:1891`, `htop` `LinuxProcessTable.c:617`, `procps` `readproc.c:1249`; note `/proc/<pid>` keeps `euid` even for non-dumpable tasks and zombies, whereas child files under `/proc/<pid>/` become UID `0`). Under `st_uid == uid`, **setuid-root** binaries (`Uid: 1000 0 0 0`, reproduced live on `142826 fusermount3`, `st_uid = 0`) are **excluded**, contradicting Section 2 (`:37`) citing setuid programs as locked-RSS rows (only **setgid** and capability-raised user processes appear under `st_uid == uid`).
    - **Exact `smaps_rollup` error mapping (`:103–104`):** `EACCES` (`mm_access` `!ptrace_may_access`) and `EPERM` (LSM/DAC) → locked, show RSS with mark; `ESRCH` (`show_smaps_rollup` `fs/proc/task_mmu.c:1180` when `mm == NULL`, e.g. zombies or exiting processes) → hide value (never mark a zombie as locked RSS); `ENOENT` → process exited (or missing `smaps_rollup` on pre-4.14 kernels).
    - **Redundant `/proc/<pid>/statm` reads (`:97`):** Per `fs/proc/array.c:614` (`do_task_stat`) and `fs/proc/task_mmu.c:91–101` (`task_statm`), `/proc/<pid>/stat` field 24 (`rss`) is `mm ? get_mm_rss(mm) : 0` — identical to `statm` field 2 (`resident`). Multiplying `stat` field 24 by `sysconf(_SC_PAGESIZE)` avoids opening `/proc/<pid>/statm` completely, even when every process is locked.
  - **Suggested fix:** Fix the kernel explanation across Sections 1, 2, 4, 7, and 8 (dumpable, permitted capabilities, setgid, SELinux/AppArmor — not Yama `ptrace_scope`; document `hidepid=1/2/4` hiding/blocking non-ptraceable user processes); define "user's own" as `stat("/proc/<pid>").st_uid == uid` checked before opening `stat` (skipping all kthreads/other-user PIDs for non-root, plus `flags & PF_KTHREAD` (`0x00200000u`) parsed unsigned for `uid == 0`/fixtures); map `EACCES`/`EPERM` vs `ESRCH`/`ENOENT`; and read RSS from `stat` field 24 instead of `statm`.

- **#151 (P2, open) — Name resolution, caching, and status/CPU rules have real bugs: `htop` citation is wrong, locked processes lack `exe`, `argv[1]` picks flags, `(pid, startTime)` cache goes stale on `execve()`, and `stat` states/CPU edge cases are incomplete (Sections 3, 4, 7).**
  - **Evidence (verified against `htop 3.5.3` `Process.c:300–492` & `LinuxProcessTable.c:1165–1391`, `libksysguard v6.8.4` `processes_linux_p.cpp:562–575`, `Mission Center v1.2.0` / `magpie` `stat.rs:83–97`, Linux `fs/proc/array.c:126–140`, `systemdata.cpp:1508–1511, 2208`, and live host):**
    - **Wrong `htop` attribution & broken interpreter heuristic (`:77–79`):** `htop` (`Process_makeCommandStr`) renders the full merged command line; it does **not** build a short name by picking *"the first argument's base name for interpreters and wrappers"*. Taking `argv[1]` blindly for interpreters (`python3 -u -m pkg`, `bash -e script.sh`, `node --max-old-space-size=4096 app.js`, `/usr/bin/env -S python3 foo.py`, `sh -c "..."`) produces flag names (`-u`, `-e`, `-c`, `--max-old-space-size=...`) or wrapper names (`python3`). Meanwhile, kernel `#!` scripts already put the script basename in `comm` (verified live: `notification.sh`), and `readlink("/proc/<pid>/exe")` returns `EACCES` on all 4 locked processes — so `polkit-kde-authentication-agent-1` (`comm = "polkit-kde-auth"`, `exe = EACCES`, `cmdline = OK`) stays truncated unless `cmdline[0]` is inspected! Also unspecified: stripping `" (deleted)"` from upgraded executables (`htop` `LinuxProcessTable.c:1165–1175`), handling `argv[0] == "/proc/self/exe"` (Chromium/Electron zygotes, `Process.c:351–366`), space-flattened `cmdline` (Chrome/Wine), leading `-` on login shells (`-fish`), `prctl(PR_SET_NAME)` / `setproctitle` (`(sd-pam)`, `Web Content`), multicall symlinks (`busybox`/`coreutils`), and zombies (empty `cmdline`, `ENOENT` `exe` → use `comm`).
    - **Stale cache across `execve()` (`:98–99`):** Caching executable and command line *"by PID and start time like step 1's identity cache"* misstates `systemdata.cpp:2208`, which keys on **`(pid, startTime, nameHash)`**. Because `execve()` preserves PID and `startTime` while changing `comm`, omitting `comm`/`nameHash` permanently freezes a process's pre-exec name, executable, and command line.
    - **Incomplete `stat` state map & `processStatSample()` incompatibility (`:69, 96`):** Linux `fs/proc/array.c:126–140` emits `R` (Running), `S` (Sleeping), `D` (Disk sleep/wait), `T` (Stopped), `t` (Tracing stop — missed by `libksysguard`), `Z` (Zombie), `X`/`x` (Dead — disable actions like `Z`), `I` (Idle — missed by `Mission Center`), `P` (Parked), plus legacy `W`/`K` and unknown fallback. Also `systemdata.cpp:1511`'s `processStatSample()` returns `std::nullopt` for `'Z'`/`'X'`/`'x'`, so Processes cannot reuse it directly for zombies.
    - **Single-process CPU% edge cases (`:70, 105–106`):** Specify: `utime + stime` only (never `cutime + cstime`, matching all 4 references and `systemdata.cpp:1508`); `100.0 * delta / interval->total` clamped to `[0, 100]` with `ticks >= prevTicks` rollback guard; newly born process lifetime ticks (`startTime > prevBootTicks && startTime <= bootTicks`, `AGENTS.md` Accuracy rules); `"—"` on page-switch/unhide seed until the first regular tick; and preserving CPU% on an immediate post-action refresh (`#74`).
  - **Suggested fix:** Specify a deterministic Name algorithm (zombies/empty `cmdline` → `comm`; strip `" (deleted)"` from `exe`; prefer `cmdline[0]` basename when it extends `comm` or when `exe` is `EACCES`, handling `/proc/self/exe`, leading `-`, and skipping option flags `-*`/`--*` + `env` for an explicit short interpreter set while preserving explicit `PR_SET_NAME` / `setproctitle` `comm` names). Key the exe/cmdline cache by `(pid, startTime, commHash)`. Pin the full state table and CPU% rules in Sections 3–4.

- **#152 (P2, open) — Sampling architecture, shared-walk contradiction, unrealistic idle cost target, and codebase integration gaps (`SettingsMenu`, rail indices, shortcuts, `#113`/`#118`) (Sections 3, 4, 6, 7).**
  - **Evidence (verified against `aboutwindow.{h,cpp}`, `systemdata.{h,cpp}`, `docs/PERFORMANCE.md`, `tests/aboutwindow-test.cpp`, `tests/cpupage-test.cpp`, `tools/resize-bench.cpp`, and live host benchmark):**
    - **Shared-walk / attribution contradiction (`:107–113`):** Section 4 says *"reuse the Applications attribution ... Run it on its normal schedule, not a second time"* and *"The Applications walk is shared with this page where it can be, not doubled."* Today (`aboutwindow.cpp:2742`, Decision 16), Applications sampling is **paused** off the Applications page; on systemd `MemoryCollector::read()` walks only `app.slice` cgroups (not `/proc`), reads `/proc/swaps` + `cpu.stat`, and caches PSS per **app group** (`QHash<QString, CachedPss>` in `systemdata.h:244`), not per PID. Calling `MemoryCollector::read()` on Processes would double `smaps_rollup` and perform unneeded swap/`cpu.stat` work. Processes needs a lightweight **attribution-only** helper on `MemoryCollector` (cgroup `app.slice` + `m_entries` + `m_launchers`/`m_wrapperDirs` + shared `m_processIdentities`, zero `smaps_rollup`/`swaps`/`cpu.stat`) paired with its own single `/proc` walk + per-`(pid, startTime)` 4 s PSS cache (keeping `#5`/`#6`'s `open("smaps_rollup")` permission check on cached ticks and post-read `startTime` race check).
    - **Idle cost target (`:168`) is below the live kernel floor:** Section 6 targets *"at or below the Applications page's idle"*. Measured live on this host (Python read-only probe, medians over 5–10 passes):
      - Full `/proc` walk (`563` dirs, `st_uid == 1000` filter first, `stat` for `141` user PIDs, no `smaps_rollup`): **`0.91 ms` wall / `0.91 ms` CPU**.
      - Fresh `smaps_rollup` sweep: `app.slice` `app-*` (`102` PIDs) = **`93.60 ms` CPU** vs all user PIDs (`141` PIDs, `137` readable) = **`97.87 ms` CPU (`+4.6%`)**.
      Because Processes walks all user processes' `smaps_rollup` (including `session.slice` and `background.slice`), walks all of `/proc` on cached ticks, and updates a ~140-row table (vs ~10–15 rows on Applications), Processes idle will inherently be **slightly higher** than Applications idle (~+5–10%). Also specify capture order in `collect()`: `/proc/stat` (`captureStat`), `/proc/meminfo` (`readMeminfo`), and all user `/proc/<pid>/stat` MUST run **before** the ~98 ms `smaps_rollup` sweep to avoid CPU% skew and keep `m_cpuHistory` / `m_memoryHistory` synchronized.
    - **Missing codebase touchpoints that break with a 5th page inserted at index 1:**
      1. `SettingsMenu::popupAbove()` (`aboutwindow.cpp:817`): `const bool hasInterval = page != AboutWindow::Page::Applications;` — adding `Page::Processes` will **show** the Update Interval submenu on Processes unless changed to an explicit allowlist (`Cpu`, `Memory`, `Network`). Also keep `m_toggleShareMetric` (`:1596`) consistent and note `ShareDelegate` is unused on Processes.
      2. `AboutWindow::collect()` (`aboutwindow.cpp:2775`): uses an `else` catch-all for `Page::Cpu` — needs an explicit `Page::Processes` branch (or `switch`) that runs `captureStat`/`finishCapturedUsage` + `readMeminfo` (`#72`, `#113`, `#118`) and refreshes PSS on page entry/unhide while stopping all Processes reads off-page and at startup (`m_processesPage` lazy-created on first show).
      3. `AboutWindow::Page` (`aboutwindow.h:76`) & `NavigationRail` (`aboutwindow.cpp:1127, 1148–1159, 1416–1425`): `selectPage(int row)` casts `static_cast<Page>(row)` and `reloadIcons()` hardcodes `item(0..3)` — inserting `Processes` at index 1 shifts `Cpu`→2, `Memory`→3, `Network`→4.
      4. Hardcoded indices/shortcuts in tests AND benchmarks: `tests/aboutwindow-test.cpp` (25+ `selectPage(1)`, `rail->count() == 4`, `item(1..3)`, `Key_2..Key_4`), `tests/cpupage-test.cpp:82–84` (`Key_2`), and **`tools/resize-bench.cpp:235`** (`QKeySequence("Ctrl+2")` for CPU — unlisted in the plan, would benchmark Processes instead of CPU).
  - **Suggested fix:** Specify the attribution-only `MemoryCollector` entry point, per-`(pid, startTime)` PSS cache, pre-`smaps_rollup` capture order, and realistic idle cost expectation in Sections 4 and 6; enumerate every codebase/test/benchmark touchpoint (`SettingsMenu::popupAbove()`, `collect()`, `NavigationRail`, `Page` enum, `aboutwindow-test.cpp`, `cpupage-test.cpp`, `tools/resize-bench.cpp:235`) and `#113`/`#118` rules in Sections 3–4 and Step 2.

- **#153 (P2, page and action built, review pending) — Privacy & UI risks on command-line tooltips, 7-column `W_page` fit, and `#82`/keyboard/menu details (Sections 3, 5, 5a).**
  - **Evidence (verified against `docs/PLAN-PROCESSES-PAGE.md`, `aboutwindow.cpp:800–1005, 1612–1655`, `memorysize_p.h`, and Qt 6 `QMenu`):**
    - **Command-line hover tooltip exposure & sizing (needs user call):** Section 5a (`:157–161`) forbids logging, printing, fixtures, and agent screenshots of command lines/environments (also state explicitly that Processes never reads `/proc/<pid>/environ`). However, Section 3 (`:80–82`) displays the **full raw command line automatically on hover** over the Name cell. Because CLI tools, browsers, Electron apps, `curl`, `ssh`, and scripts frequently put bearer tokens, API keys, passwords, or private paths in `argv`, automatic hover tooltips create a shoulder-surfing, screen-sharing, and user-shared-screenshot risk. Additionally, unbounded `cmdline` reads (Java/Electron/build commands can exceed 32–128 KiB) waste cache memory and produce giant tooltips, and raw bytes can contain invalid UTF-8, control characters, or bidi overrides.
    - **7 columns inside `W_page` (`584 px` Platinum / `548 px` floor, `:65–74, 86–87`):** `Name | PID | Status | CPU | Memory | Threads | Application` in a ~532–568 px viewport has a combined minimum width near 540–625+ px even in English (and more in German/French/Russian or with sort indicators, `#43`), yet Section 3 specifies no column resize modes, minimum widths, elision priorities, or horizontal-scroll policy to prevent inflating the window's minimum width (`#48`, `#78`).
    - **Qt disabled-action tooltip, `#82` row pinning, focus isolation, and Memory formatting:**
      1. Qt 6 `QMenu` hides action tooltips unless `menu->setToolTipsVisible(true)` is set; without it, Section 5 (`:152–153`)'s zombie tooltip on disabled menu items never appears. Also disable Delete on zombies and dead (`'X'`/`'x'`) rows.
      2. Reuse `#82`'s `QPersistentModelIndex` / `(pid, startTime)` row-pinning guard on the Processes right-click menu (dismiss on exit, filter-out, or selection change) and block overlapping preparations/confirmations (`m_endingTask` equivalent).
      3. Scope `Ctrl+F` strictly to `Page::Processes`, scope filter `Esc` to when the filter box has focus (never stealing `Esc` from the floating rail overlay `#45`/`#53` or popups), and gate `Delete` on the table having focus (`hasFocus()`, `aboutwindow.cpp:985`) so `Delete` inside the filter box edits text instead of opening End Process.
      4. Specify the exact RSS mark (e.g. `~123.4 MB` + `AccessibleTextRole`), sub-MB formatting (`memorysize_p.h` `MemorySizeStyle::Applications` vs `< 0.1 MB` for tiny processes, `#144`), and sort ordering for mixed PSS/RSS/hidden Memory cells, empty Application cells, and PID tie-breakers.
  - **Suggested fix:** Ask the user whether full command lines should remain in hover tooltips (bounded read e.g. 4 KiB, truncated display e.g. 512 chars, sanitized of control/bidi chars) or move behind an explicit action/toggle (hover showing executable path only); explicitly ban reading `environ`; define 7-column `W_page` layout/elision/scroll rules; and specify `setToolTipsVisible(true)`, `#82` pinning, focus-scoped `Ctrl+F`/`Esc`/`Delete`, and Memory mark/sub-MB/sort rules.

- **#154 (P3, data, page and action built, review pending) — Plan inaccuracies against today's code/audit numbers, missing test cases, and thin cost/benchmark matrix (Sections 1, 4, 5, 6, 7, 8).**
  - **Evidence:**
    - **Wrong audit number (`:102`):** Cites *"decision 5, #72"* for the 4 s PSS cadence/cache/reuse rules. `#72` (`AUDIT.md:2524`) is the CPU page-switch spurious graph break; the 4 s PSS cadence/cache/reuse findings are **`#5`** and **`#6`** (`AUDIT.md:16, 295`).
    - **Copy-pasted own-row phrasing (`:150`):** *"then ends it last, as on its own Applications row"* — a Processes row is a single PID with no sibling instances in the row; specify `pid == getpid()` detection (not name, `#134`) and injected self-quit/self-kill hooks for tests (`PLAN-APP-CONTROL.md:232–233`).
    - **Live counts & icon notes (`:19–25, 50–51`):** Live counts naturally shift (checked now: 572 total, 401 kthreads, 171 user-space, 141 user's by `st_uid`, 137 PSS-readable, same 4 locked: `systemd`, `(sd-pam)`, `kwin_wayland`, `polkit-kde-auth`; `yama/ptrace_scope = 1`, `fs.suid_dumpable = 2`, `/proc` has no `hidepid`, plus 1 live setuid-root `fusermount3` excluded by `st_uid`). Verified `view-process-all` exists in `breeze` (16/22/24), `breeze-dark` (16/22/24), and `~/.local/share/icons/KDE-Modern-Classic` (scalable); name a concrete fallback icon (e.g. `system-run` / `QStyle::SP_FileDialogDetailedView`) for minimal themes.
    - **Section 6–8 gaps:** Section 6 omits cached-tick vs fresh-PSS-tick worker timings, a `ptm-resize-bench` Processes preset, cold/warm page-switch timings, zero steady allocations in model diffing, and `LanguageChange`/`LocaleChange`/`FontChange`/`PaletteChange` (`#100`/`#105`). Sections 7–8 omit fixture/UI/action cases for `execve()` with identical `(pid, startTime)`, `" (deleted)"` exe, `/proc/self/exe` and space-flattened `cmdline`, setuid-root exclusion vs setgid/cap-raised RSS fallback, `smaps_rollup` `EACCES`/`EPERM` vs `ESRCH`, `EACCES` on `/proc/<pid>/exe` during action preparation, `session-<N>.scope` / `background.slice` / non-systemd critical detection, `pid == 1` in a container, TID rejection (`Tgid != Pid`), `#82` popup pinning during live sort/filter/exit, `Ctrl+F`/`Esc`/`Delete` focus isolation, and `ptm-processes-mockup` privacy + 100%/150% multi-theme captures. Replace `ptrace_scope` 2/3 PSS-locking tests with `EACCES`/`EPERM` (non-dumpable/caps/LSM) and test `hidepid=1`/`2` accurately as unreadable/invisible `/proc/<pid>`.
  - **Suggested fix:** Fix `#72` → `#5`/`#6` and own-process phrasing, name the fallback rail icon, and expand Sections 6–8 with the missing measurements, resize-bench preset, and fixture/safety/UI cases.

### Reference notes (PSS cost and process collection)

For future reference on `#152` (idle cost) and `#150`–`#151`:
- **Mission Center `v1.2.0` / `magpie` `a5272b3c` (`platform-linux/src/processes/mem_hybrid.rs`, `mod.rs`):** Avoids `smaps_rollup` entirely; reads `RssAnon`/`RssFile`/`RssShmem`/`VmSwap` from `/proc/<pid>/status` each tick and walks `/proc/<pid>/maps` every 5 s to compute a size-weighted harmonic-mean share factor for `RssFile` (falling back to `statm` RSS when `status` fails; `/proc/<pid>/maps` is still `PTRACE_MODE_READ_FSCREDS`-gated, so locked processes fall back to share factor `1.0` = RSS). Also re-reads `cmdline`/`exe` every tick and counts threads via `readdir("/proc/<pid>/task")` — patterns to avoid in Platinum.
- **KDE System Monitor / `libksysguard v6.8.4` (`processcore/processes_linux_p.cpp`):** Shows `statm` immediately and runs a background `smaps_rollup` queue reading 5 PIDs every 100 ms on a 30 s per-process cadence to avoid 100 ms burst spikes; uses `cmdline[0]` basename when it `startsWith(comm)` to un-truncate `comm` without needing `exe`.
- **`htop 3.5.3` (`342dcaf9`, `linux/LinuxProcessTable.c`, `Process.c`):** Uses `openat()`/`fstat()` UID filtering, single-pass `stat` parsing (`PF_KTHREAD`, `num_threads`), `" (deleted)"` and `/proc/self/exe` handling, and staggers `smaps_rollup` across alternating ticks (`pid & 1`) when PSS is enabled.
- **`procps-ng v4.0.7` (`library/readproc.c`):** Filters by `fstat(pidfd).st_uid` (`euid`) before reading per-process files inside `/proc/<pid>/`.

### Checks run

- Verified git HEAD `0da9c16` with only `PLAN.md` modified and `docs/PLAN-PROCESSES-PAGE.md` untracked (neither edited).
- Read pinned upstream sources: `htop 3.5.3` (`342dcaf9`: `linux/LinuxProcessTable.c`, `Process.c`), `Mission Center v1.2.0` + `magpie` (`a5272b3c`: `platform-linux/src/processes/{mod,stat,statm,mem_hybrid}.rs`), `libksysguard v6.8.4` (`processcore/processes_linux_p.cpp`, `processcore/process.cpp`), `procps-ng v4.0.7` (`library/readproc.c`), and Linux kernel `v6.14` (`Documentation/filesystems/proc.rst`, `fs/proc/{array,base,task_mmu}.c`, `kernel/{fork,pid,ptrace,signal}.c`, `security/{commoncap,yama/yama_lsm}.c`).
- Audited codebase touchpoints (`aboutwindow.{h,cpp}`, `systemdata.{h,cpp}`, `appcontrol.{h,cpp}`, `memorysize_p.h`, `tests/aboutwindow-test.cpp`, `tests/cpupage-test.cpp`, `tools/resize-bench.cpp`, `docs/PERFORMANCE.md`) and icon sets (`breeze`, `breeze-dark`, `~/.local/share/icons/KDE-Modern-Classic`).
- Sanitized read-only live checks on this host (CachyOS, `linux-cachyos 7.3.7-2`, Plasma 6.8.3 Wayland; zero command lines or environment blocks printed or recorded): `/proc` counts, `yama/ptrace_scope` (`1`), `fs/suid_dumpable` (`2`), `/proc/mounts` (no `hidepid`), `getcap` on `/usr/bin/kwin_wayland` (`cap_sys_nice=ep`), status UID/capability/stat-owner/exe/smaps_rollup/statm checks for the four locked PIDs, cgroup slice inventory for non-`app.slice` user processes, and read-only Python `/proc` + `smaps_rollup` walk timings.
- Checked `pgrep -af "platinum-task-manager|ptm-"` (no app or benchmark processes running).

### Limits

- Plan-only audit; no code or plan files were modified and no builds or CTest suites were run.
- Non-host kernel/system configurations (`hidepid=1/2/4`, SELinux/AppArmor `ptrace` read denials, non-systemd desktops, setgid user binaries, user+PID namespace containers, pre-4.14 kernels without `smaps_rollup`, and 1,000+ live processes) were audited from Linux kernel and pinned upstream sources rather than exercised live.

## 2026-12-08, Claude Code (Claude Opus 5.5) — review of Gemini's Processes plan audit

Checked #148–#154 against the plan, the code at `0da9c16` and the live
desktop. All checks were read-only, and no command line or environment
was printed. **All seven are confirmed, at Gemini's severities.** Several
are errors in my own plan's kernel reasoning. I'll revise the plan. #153's
tooltip question needs the user first.

- **#148 reproduced.**
  - `startplasma-wayland` (1454) runs in `session-2.scope`, outside
    `user@1000.service`.
  - `polkit-kde-authentication-agent-1` (1701) runs in
    `background.slice/plasma-polkit-agent.service`.

  The plan's critical rule (only `session.slice`, the manager and the
  bus) misses both, and Ask to Quit would end them with no
  confirmation. I'll take Gemini's systemd rule (the graphical
  `session-<id>.scope` from logind, the `plasma-*` and polkit
  background services, `init.scope`) and its structural rule for
  systems without systemd (the peers of the Wayland, X11 and session-bus
  sockets, and the session leader).
- **#149 reproduced.** `readlink /proc/<pid>/exe` is denied for
  `systemd`, `kwin_wayland` and `polkit-kde-auth`, while `cmdline` is
  readable for all. So the plan's "same executable" re-check would make
  End Process impossible on exactly the locked processes the user wants
  to be able to end. Gemini's fix:
  - all three uids (real, effective, saved) equal the user's;
  - the start time;
  - the executable where readable, otherwise a fingerprint of `comm`
    and a bounded command line with the executable still unreadable;
  - `pidfd_open` without `PIDFD_THREAD`.
- **#150 agreed. My plan was wrong.**
  - Yama `ptrace_scope` gates only attach, never the read check, so it
    doesn't lock `smaps_rollup`. The real causes are non-dumpable
    processes, permitted capabilities beyond the caller's, setgid, and
    SELinux/AppArmor. Gemini's per-process causes for the four match
    their status.
  - `hidepid` hides or blocks the whole `/proc/<pid>`; it doesn't give
    an RSS fallback.
  - Owner by `st_uid` (effective uid) excludes setuid-root programs,
    which is correct for "only mine". The plan wrongly listed them as
    RSS rows.
  - RSS comes from `stat` field 24, so there's no `statm` read.
- **#151 agreed.**
  - I misattributed the name rule to htop.
  - Taking `argv[1]` for interpreters gives flags.
  - Locked processes need `cmdline[0]` (ksysguard's "starts with
    `comm`" rule is the better reference).
  - The cache must key on `(pid, start time, comm hash)` like step 1,
    or an `exec` keeps the old name.
  - The full state table and the CPU edge cases go into the plan.
- **#152 agreed.** Verified `aboutwindow.cpp:817`: `hasInterval = page
  != Applications` would show the submenu on Processes.
  - The sampling needs an attribution-only collector entry and its own
    per-process PSS cache, not `MemoryCollector::read()`.
  - Capture order matters: stat and meminfo before the PSS sweep.
  - The idle target becomes "slightly above Applications, measured and
    accepted", since it reads about 140 processes' PSS rather than
    about 100.
  - Every index, shortcut, test and bench touchpoint gets listed,
    including `tools/resize-bench.cpp:235`.
- **#153 agreed:**
  - seven columns inside `W_page` need resize, elide and minimum
    rules;
  - menu tooltips need `setToolTipsVisible(true)`;
  - #82 row pinning;
  - `Ctrl+F`, Esc and Delete scoped by focus;
  - the RSS mark and sort rules;
  - never read `environ`.

  **User decision:** whether full command lines stay in the Name hover
  tooltip (bounded, sanitized) or move behind an explicit action.
- **#154 agreed.**
  - `#72` should be `#5`/`#6`.
  - The own-row wording.
  - A fallback icon.
  - The measurement and test lists.

## 2026-12-08, Claude Code (Claude Opus 5.5) — Processes plan revised for #148–#154

The user chose to show command lines only on request: right-click →
Show Command Line opens a bounded, sanitized dialog, and the name
tooltip shows only the program's file path (choice 6). Where each
finding went in `docs/PLAN-PROCESSES-PAGE.md`:

- **#148:** section 5.
  - The systemd critical set: `init.scope`, `session.slice`, the logind
    graphical `session-<id>.scope`, the `background.slice` polkit and
    `plasma-*` services, and the session bus.
  - Structural detection without systemd: socket peers and the session
    leader.
  - `pid ≤ 1` refused.
  - The stronger confirmation for Ask to Quit too.
- **#149:** section 5.
  - `pidfd_open` without `PIDFD_THREAD`, and the start time.
  - `ruid == euid == suid`.
  - The executable where readable, otherwise a `comm` plus bounded
    command-line fingerprint.
  - Failure feedback.
- **#150:** sections 1, 2, 4 and 9.
  - The corrected causes (dumpable, capabilities, setgid, LSM; not
    Yama).
  - `hidepid` hides rather than falling back.
  - Owner by `st_uid`, with setuid-root excluded.
  - The `smaps_rollup` error map.
  - RSS from `stat` field 24.
- **#151:** section 4.
  - The deterministic name rule (`cmdline[0]` starting with `comm`,
    " (deleted)", `/proc/self/exe`, login shells, `PR_SET_NAME`; no
    `argv[1]`).
  - The `(pid, start time, comm hash)` cache.
  - The full state table and the CPU edge cases.
- **#152:** sections 4, 6 and 7.
  - The attribution-only collector entry and the per-process PSS cache.
  - Capture order.
  - A realistic idle expectation (slightly above Applications, measured
    and accepted).
  - Every index, shortcut, test and bench touchpoint, including
    `resize-bench.cpp:235` and the submenu allow-list.
- **#153:** sections 2.6, 3 and 5.
  - Command lines only on request.
  - The `W_page` column rules.
  - `setToolTipsVisible(true)`.
  - #82 pinning and one action at a time.
  - Focus-scoped `Ctrl+F`, Esc and Delete.
  - The RSS mark, small values and sort order.
  - No `environ`.
- **#154:** sections 3, 4, 6, 8 and 9.
  - `#5`/`#6` instead of `#72`.
  - The own-process wording and test hooks.
  - The `system-run` fallback icon.
  - The fuller cost list and the extra fixture cases.

The findings stay open until the steps that build them are verified.

## 2026-12-08, Claude Code (Claude Opus 5.5) — staggered PSS reads added to the Processes plan

From Gemini's #152 reference notes (htop staggers `smaps_rollup` by
`pid & 1`; KDE System Monitor reads a few processes at a time in the
background), the user chose to stagger the Processes page's PSS reads
(choice 7):
- Half the processes are read on each 2 s tick, by PID parity, so each
  stays fresh every 4 s.
- A new process gets its first read at once.
- Page entry and resume do one full sweep.
- The largest per-tick burst should roughly halve, from about 98 ms to
  about 49 ms, with the same total work.

Recorded in `docs/PLAN-PROCESSES-PAGE.md` sections 2 and 4, with its
measurements in section 6. Mission Center's estimated-sharing approach
was not adopted: it isn't real PSS, and the Accuracy rules and
consistency with the Applications page call for PSS.

## 2026-12-08, Codex (GPT-6) — Processes page step 1

### Implementation in the working tree on 76c16d9

- **#149, data layer built.** The snapshot carries PID and start time.
  The dialog reader verifies directory ownership and start time before and
  after one bounded read. Action preparation, PID descriptors, credential
  checks and signals belong to step 3.
- **#150, data layer built.** The walk checks the PID directory's
  `st_uid` before accessing its contents. It skips unsigned
  `PF_KTHREAD`, uses field 24 of `stat` for marked RSS and retains zombie
  and dead rows with hidden memory. The error map distinguishes
  `EACCES`/`EPERM`, `ESRCH` and a vanished PID. Missing rollup support on
  the running kernel is detected via the collector's own proc entries.
- **#151, data layer built.** The parser covers the state table, reads
  parent, threads and user plus system ticks, and preserves unknown
  states as letters. It guards system and process counter rollbacks,
  seeds without a rate and counts lifetime ticks for births within the
  interval. The name and executable cache checks PID, start time and
  the comm hash. The name rule preserves a comm that differs from the
  executable and does not prefix the first argument's basename.
- **#152, data layer built.** The collector captures all process stats
  before any PSS work. Full and parity sweeps keep the PSS cache by PID
  and start time, with an access open on cached ticks and a start-time
  check after a fresh read. Applications and the attribution-only entry
  share inventory, desktop and launcher resolution, the identity
  cache and the #135 move rule. The Processes capture can supply its
  verified stat fields and paths directly to attribution. The entry
  opens no PSS, swap or CPU accounting files.
- **#154, data layer built.** The fixtures cover #5/#6 cache behavior,
  locking and visibility, a legacy kernel without rollup support and
  1,000 processes. The Release benchmark records the paired data-layer
  cost. Page and action parts remain open.
- The command-line sanitization primitive for #153 is built. The
  explicit dialog, tooltip and menu behavior belong to later steps.
  The production executable links no Processes collector symbols.

htop 3.5.3 and procps-ng 4.0.7 check the PID directory's owner. htop
also splits rollup reads by PID parity. [htop 342dcaf9](https://github.com/htop-dev/htop/blob/342dcaf9/linux/LinuxProcessTable.c),
[procps-ng v4.0.7](https://gitlab.com/procps-ng/procps/-/blob/v4.0.7/library/readproc.c).

The extended `argv[0]` basename follows the prefix rule in
libksysguard. The Processes plan audit also records Mission Center
v1.2.0's estimated shared-memory accounting. This collector uses
kernel PSS. [libksysguard v6.8.4](https://invent.kde.org/plasma/libksysguard/-/blob/v6.8.4/processcore/processes_linux_p.cpp).

### Checks and limits

- Warning-clean Release, ASan/UBSan with leak checking and the no-libudev
  Release build each passed 11/11 CTest suites. The offscreen sanitizer
  launch reached first paint and exited cleanly. Desktop-file validation
  passed. ProcessDataTest passed 38 cases and SystemDataTest passed
  65 cases.
- The attribution-only results are compared against Applications in
  the existing inventory, ancestry, launcher, sandbox-scope,
  mislabelled-scope, login and cache fixtures. An inotify sentinel
  verifies zero opens of `smaps_rollup`, `swaps`, `cpu.stat`,
  `meminfo` or aggregate `stat`. The captured-input case additionally
  verifies zero extra per-PID `stat` opens.
- The three isolated mutations made the expected assertions fail.
  Mapping `ESRCH` to marked RSS failed the zombie status case.
  Removing the comm hash failed the same-PID same-start-time exec case.
  Reading every rollup failed the staggered sweep case. The restored
  source matched the working tree byte for byte and passed its suite.
- Live numbers and the limits of the measurement are in
  `docs/PERFORMANCE.md`. The data collector and benchmark perform
  read-only operations. Kernel and policy variants were exercised
  with fixtures on the current Linux host. The desktop page and its
  actions remain to be built.

## 2026-12-08, Antigravity (Gemini 4 Neon) — Processes page step 1 audit (data layer, working tree on `76c16d9`)

Audited Codex's uncommitted step 1 implementation (`procdata.{h,cpp}`, `systemdata.{h,cpp}`, `CMakeLists.txt`, `tests/procdata-test.cpp`, `tests/systemdata-test.cpp`, `tools/process-sample-bench.cpp`, `docs/PERFORMANCE.md`, `CHANGELOG.md`, `PLAN.md`, `AUDIT.md`) against `docs/PLAN-PROCESSES-PAGE.md`, `docs/HANDOFF-PROCESSES-STEP1.md`, `AGENTS.md`, and `#149`–`#154`.

### Findings

None.

### Verified

1. **Process collector (`procdata.{h,cpp}`):**
   - **Owner & kernel-thread filtering:** `fstatat(fd, name, ..., AT_SYMLINK_NOFOLLOW)` checks `S_ISDIR` and `st_uid == m_paths.uid` before opening each PID directory, re-verified via `fstat()` on the opened directory fd (`ownsDirectory`) and inode continuity on the second pass; unsigned `PF_KTHREAD` (`0x00200000`) skipped; setuid-root excluded by owner check, setgid/capability-raised included, `hidepid=1/2/4` and vanished PIDs skipped quietly.
   - **Single-pass `stat` & RSS:** Parses fields 3–24 in one pass (`state`, `parent`, unsigned `flags`, `utime + stime` with overflow guard, `threads`, `startTime`, `rssPages` clamped `>= 0` × `pageSize / 1024` with overflow guard), retains zombies/dead (`Z`, `X`, `x`), and never opens `statm`. Full state table (`R, S, D, T, t, Z, X, x, I, P`, plus raw letter for legacy/unknown) verified.
   - **CPU & PSS staggering (`#5`, `#6`, `#74`, choice 7):** Captures all process `stat` snapshots before any `smaps_rollup` work; computes total-capacity CPU% with iowait-tolerant system delta, process rollback guard, newborn lifetime ticks (`prevBootTicks < startTime <= bootTicks`), `Seed` (`std::nullopt`), `Keep` (preserving last rates without advancing baselines), and cancelled-sample baseline protection. Full and `Even`/`Odd` (`pid & 1`) sweeps share a per-`(pid, startTime)` PSS cache, read new processes immediately on first appearance, re-open `smaps_rollup` on cached ticks to verify access without triggering a page-table walk, and re-verify `startTime`/`nameHash`/owner via the original directory fd after reads (`#6`). Error map correctly distinguishes `EACCES`/`EPERM` (marked RSS), `ESRCH` (hidden `NoAddressSpace`, never locked), and `ENOENT` (vanished vs legacy kernel lacking `self/smaps_rollup`).
   - **Names, cache, and dialog command-line reader (`#151`, `#153`, choice 6):** Cache keyed by `(pid, startTime, nameHash)` (plus `terminal`) refreshes on `execve()` and does zero `exe`/`cmdline` reads on steady ticks. `readName()` strips `" (deleted)"`, uses `cmdline[0]` basename when it extends `comm` (including locked processes with `exe = EACCES`), handles `/proc/self/exe`, `/proc/thread-self/exe`, leading `-`, space-flattened `cmdline`, spaces in known paths, `#!` scripts, `PR_SET_NAME`, and zombies. `readCommandLine()` verifies directory owner and `startTime` before and after a single 4 KiB read, replaces invalid UTF-8 (`U+FFFD`), strips `Other_Control` and bidi control characters (`U+061C`, `U+200E–200F`, `U+202A–202E`, `U+2066–206F`), elides at 512 code points without splitting UTF-16 surrogate pairs, and returns an uncached value.
2. **Attribution-only entry (`systemdata.{h,cpp}`, `tests/systemdata-test.cpp`):**
   - `MemoryCollector::readProcessOwners()` shares `readAppInventory()`, `resolveAppAttribution()`, and `pruneProcessIdentities()` with `MemoryCollector::read()` (including `#135` move rule and desktop/identity caches), accepts pre-captured `OwnerProcess` stat/exe data from `ProcessCollector` (matching `normalizedProcessExe()` `" (deleted)"` stripping), and opens zero `smaps_rollup`, `swaps`, `cpu.stat`, `meminfo`, or aggregate `stat` files (verified by inotify sentinel in `attributionOnlyReads`).
   - `tests/systemdata-test.cpp` keeps all existing assertions intact and cross-checks `readProcessOwners()` against `read()` across existing attribution fixtures.
3. **Privacy, licensing, scope, and startup/idle neutrality:**
   - Zero `environ` references in `procdata.{h,cpp}` and `tools/process-sample-bench.cpp`; bench and raw logs print counts and timings only; all 4 new files carry `SPDX-FileCopyrightText: 2026 orlfman` and `SPDX-License-Identifier: GPL-3.0-or-later`.
   - `nm -C build/release/platinum-task-manager` confirmed zero `ProcessCollector` / `processStatusLabel` symbols linked into the production executable; Claims are clear and no UI files were touched.
4. **Independent mutations (on `procdata.cpp`, restored and byte-compared via `cmp -s` and `sha256sum`):**
   - Treating `ESRCH` as locked RSS failed `ProcessDataTest::states(zombie)` (`procdata-test.cpp:310`) and `rollupReadErrorsAndOldKernel` (`:358`).
   - Dropping `comm` hash (`cache.nameHash != stat.nameHash`) from `refreshName` failed `ProcessDataTest::execNameCache` (`:554`).
   - Reading every PID on a half tick (`fresh = true`) failed `ProcessDataTest::staggering` (`:419`).
5. **Performance logs & live read-only bench spot-check:**
   - Cross-checked `docs/PERFORMANCE.md` against `build/processes-step1/quiet-candidate-1.log`, `quiet-base-1.log`, and `idle-crossover.jsonl`: all reported medians, read counts, and crossover rows match the raw logs.
   - Independent live read-only `taskset -c 1 build/release/ptm-process-sample-bench 5` reproduced Codex's measurements (`134` processes: `130` PSS, `4` RSS, `0` hidden, `97` attributed; `steady_full` `98.3 ms` CPU / `101.4 ms` wall, `steady_half_0` `31.1 / 31.8 ms`, `steady_half_1` `71.7 / 73.9 ms`, `steady_attribution` `1.20 / 1.21 ms`; `0` steady `exe`/`cmdline` reads; `3` steady allocations/tick in `ProcessCollector::sample()`).

### Checks and limits

- Release build (`-Wall -Wextra -DPTM_BENCHMARKS=ON`, including forced recompile of touched sources): 0 warnings; `ctest --test-dir build/release --output-on-failure`: 11/11 passed (139.76 s; `ProcessDataTest` 38/38).
- ASan/UBSan build and plain `ctest --test-dir build/asan --output-on-failure` (leak checking enabled): 0 warnings; 11/11 passed (143.46 s).
- No-libudev data suites (`ctest --test-dir build/processes-step1/no-udev -R "^(about-system-data|memory-data|process-data|network-data|cpu-data)$"`): 5/5 passed (0.82 s).
- `desktop-file-validate build/release/io.github.orlfman.PlatinumTaskManager.desktop`: clean.
- `pgrep -af "platinum-task-manager|ptm-"` confirmed no stray app or benchmark processes.
- Limits: did not re-run the 21-launch startup or 30 s Applications idle crossover harness (verified against raw logs in `build/processes-step1/` and confirmed zero `ProcessCollector` symbols linked into `platinum-task-manager`); page and action parts of `#148`–`#154` remain open for steps 2 and 3.

## 2026-12-08, Claude Code (Claude Opus 5.5) — review of Processes page step 1

Reviewed Codex's data layer and Gemini's audit in the working tree on
`76c16d9`. Sound. Two P3s, both about cost.

- **Extra mutation.** I removed both `st_uid` checks (the walk's
  `fstatat` filter and `ownsDirectory()`).
  `ProcessDataTest::ownerAndVisibility` failed. Restored and
  byte-compared. Gemini's three mutations (`ESRCH` as locked, no comm
  hash, every PID on a half tick) cover the rest.
- **Existing tests were changed, not loosened.** The three edited lines
  in `tests/systemdata-test.cpp` now also cross-check
  `readProcessOwners()` against `read()`. Applications' results and
  idle are unchanged:
  - startup 39.73 → 39.33 ms;
  - idle within the crossover's noise;
  - Applications steady attribution 1.61 ms at the base, against 1.20
    ms for the new attribution-only entry.
- **Checks.** Release rebuilt with zero warnings and passed 11/11 CTest
  (139.1 s).
- **#155 (P3, fixed in the working tree; Processes step 1). The PID-parity halves were badly
  uneven on this machine.**
  - Half 0 takes 31.3 ms and half 1 71.3 ms CPU. A full sweep takes
    98.5 ms.
  - The largest staggered tick is 77–79 ms wall against a full sweep's
    104–108 ms. That's only a 26–27% cut, not the roughly 50% the
    user chose staggering for.
  - Parity is htop's simple split, but `smaps_rollup` cost follows
    each process's page tables. Two or three big processes (browsers,
    Electron apps) landing on odd PIDs decides the outcome.
  - **Fix:** balance the halves by expected cost.
    - At the start of each 4 s cycle, sort the processes by their last
      measured rollup time, or by RSS as a proxy when unmeasured.
    - Assign them greedily to the lighter half. Each process is still
      read exactly once per cycle.
    - New processes are still read on first sight.
    - Expect the larger half near 50 ms here.
    - Fixture: a set where parity splits badly must balance within a
      bound.
    - Measure the halves live.
- **#156 (P3, open; affects the Processes step 2 design; pre-existing on
  Applications). Attribution allocates about 10,000 times per call.**
  - `readProcessOwners()` makes 10,990 allocations per tick standalone,
    and 10,319 alongside a half sweep. The cost comes from the existing
    Qt cgroup and desktop inventory code that Applications'
    `read()` already runs every 2 s.
  - It's fast (1.2 ms), but the Processes page shouldn't pay it on every
    tick when its Application column only changes when processes come
    or go.
  - **Fix for step 2:** run attribution on page entry and only when the
    set of `(pid, start time)` changes (or a cgroup or desktop-file
    change is detected). Otherwise reuse the last ownership map.
  - **Later and separately:** cutting the inventory's allocations would
    help Applications too, but that's its own measured change.
- **Small notes, not findings:**
  - `ProcessCollector::sample()` makes 3 steady allocations per tick.
    That's acceptable under the plan's "where practical".
  - The command-line reader verifies owner and start time around its
    one bounded read and returns uncached text, as choice 6 asks.

## 2026-12-08, Codex (GPT-6) — #155 fixed in the working tree

- Each PSS cycle assigns known processes heaviest first to the
  lighter half. The last timed rollup supplies the weight and
  current RSS estimates unmeasured work. The full sweep restarts
  the cycle. A new process is read once on arrival and joins the
  assignment at the next cycle.
- The six-process fixture requires a spread of at most 4 ms and
  one read per process in each cycle. It balances 102 and 106 ms.
  Restoring PID parity in a separate source copy failed the assertion
  at 172 ms spread. The restored source matched its backup byte
  for byte, then all 41 ProcessDataTest cases passed.
- Median half-to-half wall spread went from
  42.8 / 43.3 ms to 0.7 / 0.9 ms.
  The largest balanced half ticks were 58.2 / 56.9 ms
  versus 107.4 / 106.4 ms for the corresponding
  full-sweep maxima. The paired CPU, wall and allocator results are
  in `docs/PERFORMANCE.md`.
- Warning-clean Release, leak-checked ASan/UBSan and no-libudev
  passed 11/11 CTest suites each. The sanitizer first-paint launch
  and desktop-file validation passed.

## 2026-12-08, Antigravity (Gemini 4 Neon) — verification audit of #155 fix (working tree on `76c16d9`)

Audited Codex's `#155` cost-balanced PSS staggering fix (`procdata.{h,cpp}`, `tests/procdata-test.cpp`, `docs/PERFORMANCE.md`, `CHANGELOG.md`, `PLAN.md`, `AUDIT.md`, and `build/pss-155/` raw logs).

### Findings

None.

### Verified

1. **Cost-balanced cycle assignment (`procdata.{h,cpp}`):**
   - `ProcessCollector::assignSweepHalves()` scales unmeasured processes by `nsPerPage = measuredNanoseconds / measuredPages` (falling back to `1` until timings exist), sorts heaviest-first with deterministic PID tie-breaking, and greedily places each process into the lighter half (`Even` or `Odd`).
   - Reuses `m_sweepWeights` (reserved on `Full`/`Even`, cleared on `Even`), preserving 3 steady allocations per tick.
   - `rollupClock` seeds once on the first fresh read and takes one completion timestamp per fresh read; `m_nextHalf` advances only after a complete uncancelled sample, `Full` restarts the cycle to `Even`, out-of-order `Odd` returns `std::nullopt` with zero reads, and newly arriving processes still get an immediate PSS read (`!cache.memoryAttempted`) before joining the balanced cycle.
2. **Tests & independent mutation (`tests/procdata-test.cpp`):**
   - Zero existing assertions loosened; `ProcessDataTest` grows from 38 to 41 cases (`balancesCostAndReadsOncePerCycle`, `balancesUnmeasuredByRss`, `cycleMembershipAndFullRestart`).
   - Independent mutation restoring PID parity (`(process.pid & 1) == uint(sweep == Sweep::Odd)`) in `procdata.cpp` failed `ProcessDataTest::balancesCostAndReadsOncePerCycle` at `172000000 ns spread` (`procdata-test.cpp:482`); restored `procdata.cpp` byte-identically (`cmp -s` and `sha256sum` `2ad490af9acd349e9fb679790e56d094b8c19498941d9a8a92e9cb98ec88ba69`), and all 41 cases passed.
3. **Performance logs & live read-only bench spot-check:**
   - Raw logs in `build/pss-155/{parity,balanced}-{1,2}.log` match every table value in `docs/PERFORMANCE.md` (median spread `42.8 / 43.3 ms` → `0.7 / 0.9 ms`, largest balanced half `58.2 / 56.9 ms` vs full `107.4 / 106.4 ms`, `63` allocations over 21 ticks = `3/tick` unchanged).
   - Independent live read-only `taskset -c 1 build/release/ptm-process-sample-bench 5` reproduced the balance: `135` processes (`131` PSS, `4` RSS, `0` hidden, `98` attributed); `steady_full` `101.6 ms` CPU / `105.0 ms` wall; `steady_half_0` `52.1 / 54.5 ms` (`327` reads); `steady_half_1` `54.1 / 55.4 ms` (`328` reads) — **`0.87 ms` wall spread** (`0.02 ms` with attribution: `55.61` vs `55.63 ms`), `3` steady allocations/tick, `0` steady `exe`/`cmdline` reads.

### Checks and limits

- Clean recompile of touched sources (`-Wall -Wextra`) in Release and ASan/UBSan: 0 warnings.
- Data test suites (`about-system-data`, `memory-data`, `process-data`, `network-data`, `cpu-data`): 5/5 passed in Release (`0.80 s`, `ProcessDataTest` 41/41), leak-checked ASan/UBSan (`1.48 s`), and no-libudev (`0.82 s`).
- `nm -C build/release/platinum-task-manager`: zero `ProcessCollector`/`processStatusLabel` symbols; `desktop-file-validate`: clean; `pgrep -af "platinum-task-manager|ptm-"`: clean.
- Limits: UI/window suites were not re-run for this `#155` follow-up because `platinum-task-manager` links zero `ProcessCollector` symbols and all 11/11 Release and ASan/UBSan suites passed on this working tree immediately prior (`#156` remains open for step 2).

## 2026-12-08, Claude Code (Claude Opus 5.5) — #155 fix verified

- **Live, read-only** (`taskset -c 1 build/release/ptm-process-sample-bench
  5`, 121 processes, 117 PSS, 4 marked RSS):
  - steady full sweep 89.8 ms CPU (92.2 ms wall);
  - half 0 47.5 ms (49.0 ms wall);
  - half 1 45.8 ms (47.6 ms wall).

  Each half is about 53% of a full sweep, so the largest burst is about
  47% smaller, near the user's 50% goal. Codex's parity runs had
  measured a 26–27% cut.
- **Steady ticks:**
  - zero executable and command-line reads;
  - 3 collector allocations per tick (15 over 5 ticks), unchanged.

  The attribution-only path still allocates heavily (51,805 over 5
  ticks). That's #156, which the step 2 handoff will handle by running
  attribution only when the process set changes.
- Gemini's parity mutation fails the new balance test at a 172 ms
  spread.
- **Checks:** Release rebuilt with zero warnings and passed 11/11 CTest.
  Processes step 1 is ready to commit.

## 2026-12-08, Codex (GPT-6) — Processes page step 2 on 01dc5b7

- **#151, page part built.** The model shows the collector's names,
  statuses, thread counts and CPU deltas. The seed shows unavailable
  CPU through the first regular tick. Name tooltips show the executable
  path or the unavailable label.
- **#152, page part built.** The rail, menu and shortcut changes move
  CPU, Memory and Network to indexes 2–4. A captured tick reads aggregate
  CPU, meminfo, process stats and then PSS. The private fixture counts
  zero Process reads on the four other pages and exercises entry, hide,
  minimize, reopen and a simulated suspend. CPU and Memory histories
  grow with Processes visible. Settings keeps the Share control on
  Applications, the Update Interval control on CPU, Memory and Network,
  and Take Screenshot on all five pages.
- **#153, page part built.** The tests cover all seven sort columns,
  PID tie-breaking, missing values last, filtering without collection,
  cached reformatting, memory accessibility and tooltips, row diffs and
  selection across PID reuse. The columns, including the active sort
  indicator, fit at 548 px in German and Russian at both checked scales.
  The filter and popup Esc paths and the filter's Delete edit are
  exercised. Process controls belong to step 3.
- **#154, page part built.** Added the synthetic Processes preset for
  `ptm-resize-bench` and `ptm-processes-mockup`. Paired timings against
  `9c3e7f2` cover GUI model and paint, sorting, filtering, first paint,
  page switches, worker cost, idle and synthetic resize. Live Release
  counted 137 rows, all Sleeping, with 133 PSS, 4 marked RSS and 0 hidden.
- **#156, built in the working tree.** Full ownership runs on entry, at
  a change to the set of PID/start-time identities, or when a desktop
  file or cgroup event invalidates the map. Steady ticks reuse the map.
  Cgroup watches cover slice structure and population events. A move
  between two occupied cgroups can be silent and will be picked up by
  the next invalidation or entry. The scoped `systemdata.*` changes use
  existing desktop-file detection and metadata and accept captured
  mount-namespace links for foreign launcher checks. The original
  systemdata sentinel and tests are unchanged. The new cold fixture
  verifies the correct foreign ownership and zero additional opens or
  process link reads while resolving the capture.
- **#157 (P2, open). First-paint GUI CPU increased by roughly 0.27 ms.**
  The final 21 launch pairs on P-core 4 had a within-pair median of
  +0.266 ms (95% paired bootstrap interval +0.125 to +0.522 ms).
  The first run showed +0.228 ms. The wall result was +0.339 ms with
  an interval spanning zero. Startup adds one visible rail item, its
  icon and a window shortcut. The collector and page model are lazy.
  Applications idle changed +0.040 and −0.038 percentage points in
  the core crossover. The user's acceptance of startup and Processes
  idle cost is pending. Reproduce the first paint with
  `build/processes-step2/private.sh python3 build/processes-step2/measure.py startup`.
- The three Release mutations failed the counted off-page read,
  counted steady ownership read and keyboard routing checks. Each
  restored file byte-compared, and the restored fixtures passed.
- Checks passed 13/13 in Release, leak-checked ASan/UBSan and a build
  without libudev. Builds used `-Wall -Wextra` with zero warnings.
  The leak-checked Processes launch, desktop-file validation and
  `git diff --check` passed. The final instance check found no
  matching app or benchmark processes.

The captures below are synthetic and were obtained from
`ptm-processes-mockup` with approved private virtual KWin runs.
The current-theme run reads the current KDE defaults through the
throwaway configuration's search path.

| Theme | Scale | Folded | Expanded |
| --- | ---: | --- | --- |
| Breeze Light | 100% | `build/processes-step2/screenshots/light-1-folded.png` | `build/processes-step2/screenshots/light-1-expanded.png` |
| Breeze Light | 150% | `build/processes-step2/screenshots/light-1.5-folded.png` | `build/processes-step2/screenshots/light-1.5-expanded.png` |
| Breeze Dark | 100% | `build/processes-step2/screenshots/dark-1-folded.png` | `build/processes-step2/screenshots/dark-1-expanded.png` |
| Breeze Dark | 150% | `build/processes-step2/screenshots/dark-1.5-folded.png` | `build/processes-step2/screenshots/dark-1.5-expanded.png` |
| Current theme | 100% | `build/processes-step2/screenshots/current-1-folded.png` | `build/processes-step2/screenshots/current-1-expanded.png` |
| Current theme | 150% | `build/processes-step2/screenshots/current-1.5-folded.png` | `build/processes-step2/screenshots/current-1.5-expanded.png` |

## 2026-12-08, Antigravity (Gemini 4 Neon) — Processes page step 2 audit on `01dc5b7`

Audited Codex's Processes page step 2 working tree on `01dc5b7` against `AGENTS.md`, `docs/PLAN-PROCESSES-PAGE.md` (zero diff against `9c3e7f2`), `docs/HANDOFF-PROCESSES-STEP2.md`, `AUDIT.md` (`#43`, `#45`, `#48`, `#53`, `#78`, `#100`, `#105`, `#113`, `#118`, `#119`, `#145`, `#148`–`#157`), `CHANGELOG.md`, and `docs/PERFORMANCE.md`.

### Findings

- **None.** No new findings (`#157` logged by Codex for `+0.266 ms` paired first-paint GUI CPU, Processes idle cost acceptance, regular desktop review, and step 3 action work remain open).

### What was verified

1. **Page shift (`Page::Processes` at index 1):** Grepped every `selectPage(`, `item(`, `count()`, `setCurrentRow`, `Key_1`–`Key_5`, `Ctrl+1`–`Ctrl+5`, `static_cast<Page>`, and `Page::` across source, tests, and tools. Confirmed `Page` order (`Applications, Processes, Cpu, Memory, Network`), `Ctrl+1`–`Ctrl+5` in window actions, rail, and `SettingsMenu::keyPressEvent()`, `reloadIcons()` (`item(0)`–`item(4)` with `view-process-all` → `system-run` → `SP_FileDialogDetailedView` through `RailIconEngine`), accessible names, `tools/resize-bench.cpp` (`Ctrl+3` for CPU), `tools/cpu-presets.h` (`Ctrl+3`), and `tools/memory-preset.h` (`Ctrl+4`).
2. **Settings submenu:** Confirmed `SettingsMenu::popupAbove()` uses an explicit allow-list (`Cpu`, `Memory`, `Network`) for Update Interval (hidden on Applications and Processes), keeps Share of RAM/CPU Applications-only, and leaves Take Screenshot visible on all five pages (`#145`). CPU, Memory, and Network interval and pause behaviour are unchanged.
3. **Sampling:** Confirmed lazy `m_processCollector` / `m_processPage` creation and zero off-page/startup reads (counted in `AboutWindowTest::processSampling`). Confirmed fixed 2 s cadence, full sweep + CPU seed on entry, resume, and suspend, alternating cost-balanced halves thereafter, capture order (`/proc/stat` → `/proc/meminfo` → process walk → PSS sweep), baseline commit only when not stopped, CPU and Memory histories continuing to fill, and unchanged Applications PSS cadence and Network off-page rules.
4. **`#156` and `systemdata.*` changes:** Confirmed `ProcessCollector::Ownership` runs `readProcessOwners()` on entry and only when the `(pid, startTime)` set, desktop files, or watched `app.slice` cgroups change; steady ticks do zero ownership reads and zero `ns/mnt` reads. Confirmed `systemdata.{h,cpp}` changes are minimal and as approved: `MemoryCollector::read()` and `tests/systemdata-test.cpp` are untouched, `refreshProcessDesktopFiles()` reuses `desktopFilesChanged()`/`refreshDesktopFiles()` with no new caches or timers, `readProcessOwners()` returns existing app names/icons and accepts captured `ns/mnt` with zero extra per-process opens (`capturedAttributionReadsNoProcessFiles`), and the attribution sentinel remains zero.
5. **Processes page (`procpage.{h,cpp}`) against plan section 3:** Verified 7 sortable columns (default Name ascending, PID tie-breaker ascending in both directions, mixed PSS/RSS sorted by value with hidden last, empty Application cells last), case-insensitive name / exact PID filter with no re-reads and `"No matching processes"` empty state, `Ctrl+F` scoped to Processes (`Qt::WindowShortcut` on hidden `QStackedWidget` page), Esc clearing only focused filter without stealing from floating rail or popups (`#45`, `#53`), Delete editing filter text and doing nothing on the table, Memory text (`MB`/`GB`, `< 0.1 MB`, `≈` RSS with `"approximately ..."` accessible text and shared-memory tooltip, `—` with all 5 `ProcessMemoryReason` tooltips), CPU `—` after seed, path-only HTML-escaped name tooltip (`"Unavailable"` when empty), `(pid, startTime)` selection preservation across updates/sorting/filtering/PID reuse, in-place diffed model updates without resets, 548 px German and Russian layout fitting with sort indicator without raising minimum width (`#43`, `#48`, `#78`), `LanguageChange`/`LocaleChange`/`FontChange`/`StyleChange`/`PaletteChange` reformatting (`#100`, `#105`), and 150% DPR (`process-page-150`).
6. **Privacy and mockup:** Verified zero `cmdline`/`readCommandLine`/`environ` references in step 2 UI/tools/`procpage-test`, synthetic-only `ptm-processes-mockup` and `tools/processes-preset.h`, counts-only live report (`build/processes-step2/live-counts.log`), and inspected `build/processes-step2/screenshots/light-1-expanded.png` and `dark-1.5-folded.png` (12/12 mockup captures present, made-up names only).
7. **Tests and independent mutations:** Diffed every edited line in `tests/aboutwindow-test.cpp`, `tests/cpupage-test.cpp`, and `tests/procdata-test.cpp` against `01dc5b7`: all changes are intentional index/shortcut updates (plus moving `selectPage(Cpu)` below `m_toggleShareMetric` in `settingsMenuPlatformDismissal` because Share is now Applications-only) with zero loosened assertions. Independently verified three mutations in Release, then restored and byte-compared (`aboutwindow.cpp` and `procdata.cpp` byte-identical):
   - Off-page process read on CPU → `AboutWindowTest::processSampling` failed (`trace.walks`: 8 vs 0).
   - Forced ownership read every tick → `ProcessDataTest::ownershipInvalidation` (`ownershipReads`: 2 vs 1) and `AboutWindowTest::processSampling` (`ownershipReads`: 2 vs 1) both failed.
   - `Ctrl+2` on CPU / `Ctrl+3` on Processes → `AboutWindowTest::processShortcutsAndFocus` failed (`m_page`: 2 vs 1).
8. **Costs (`docs/PERFORMANCE.md` vs `build/processes-step2/` raw logs):** Cross-checked `idle.jsonl`, `idle-crossover.jsonl`, `worker-base-2.log`, `worker-candidate-2.log`, `resize-processes-final2.log`, `resize-apps.log`, `resize-base.log`, `startup-final.jsonl`, and `switch-final.jsonl`; all reported medians and counts match the raw logs. Assessment:
   - Processes idle (`+0.146`–`+0.163 pp` / `+7.0`–`7.6%` over Applications, RSS `+256`–`576 KiB`, GUI `+0.009`–`0.019 pp`): real work (PSS over all ~140 owned processes and 7-column table updates; within plan section 6's expected +5–10%).
   - Worker half-sweep (`42.43`/`41.81 ms` median, `44.70 ms` max, `0.63 ms` spread, 3 allocs/tick, 0 exe/cmdline reads) vs full sweep (`82.64 ms` median, `84.90 ms` max) and ownership refresh (`+0.95`–`1.45 ms`, ~10,223 allocs only on invalidation): real work; `#156` eliminates avoidable steady-tick attribution.
   - GUI diff/paint/sort/filter (140 rows: `2.7 µs`/0 alloc unchanged, `17.3 µs`/11 alloc changed, `145.2 µs` paint, `10.7 µs` sort, `16.6 µs` filter; 1,000 rows: `17.7 µs`/0 alloc unchanged, `98.1 µs`/13 alloc changed, `774.5 µs` paint, `68.8 µs` sort, `86.8 µs` filter): real work.
   - Page switches (`87.30`/`84.71 ms` Processes live includes required full PSS sweep; `3.93 ms` synthetic cold open, `1.07`/`1.13 ms` warm; CPU/Memory/Network unchanged) and resize (`335.8`–`412.2 µs` expanded, `265.4`–`377.9 µs` folded; Applications `819.6`→`821.3 µs`, min width `883 px` unchanged): real work.
   - First-paint startup (`#157`, `+0.266 ms` paired GUI CPU): real work from the 5th visible rail row, themed icon, and `Ctrl+2` shortcut; collector and page remain lazy; awaits user acceptance.

### Checks and limits

- Clean `-Wall -Wextra` Release recompile of touched sources (`aboutwindow.cpp`, `procdata.cpp`, `procpage.cpp`, `systemdata.cpp`, `tests/procpage-test.cpp`): 0 warnings.
- `ctest --test-dir build/release`: 13/13 passed (`140.77 s`).
- `ctest --test-dir build/asan` (with leak checking on): 13/13 passed (`146.88 s`).
- `ctest --test-dir build/processes-step2/no-udev`: 13/13 passed (`140.94 s`).
- SPDX headers verified on all 5 new files; `desktop-file-validate` clean; `pgrep -af "platinum-task-manager|ptm-"` clean.
- Limits: offscreen CTest runs and log/screenshot review in this audit; regular desktop visual review and user acceptance of `#157` and Processes idle cost remain pending.

## 2026-12-08, Claude Code (Claude Opus 5.5) — review of Processes page step 2

Reviewed Codex's page and Gemini's audit in the working tree on
`01dc5b7`. Sound. One P3, and two costs for the user.

- **Extra mutation.** I put back the old submenu rule (`hasInterval =
  page != Applications`), which would show Update Interval on
  Processes. `AboutWindowTest::processShortcutsAndFocus` failed.
  Restored and byte-compared. Gemini's three mutations (off-page read,
  ownership every tick, `Ctrl+2` on CPU) cover the rest.
- **Checks.** Release rebuilt with zero warnings and passed 13/13 CTest
  (140.6 s).
- **The `systemdata.*` change** stayed within what the user approved.
  `read()` and `tests/systemdata-test.cpp` are untouched, and
  attribution with captured data opens no extra per-process files.
  Codex notes one limit: a process moving between two already occupied
  cgroups isn't noticed until the next invalidation. New scopes are
  noticed, through the slice-structure watch, and that covers the
  common launch case. Accepted as a limit, not a finding.
- **Costs, for the user.** All are real work:
  - Processes idle is 7.0–7.6% above Applications idle (+0.15 points,
    RSS +0.25–0.56 MiB), inside the plan's expected +5–10%. That's PSS
    for about 140 processes and a seven-column table.
  - A half-sweep tick takes about 42 ms against 83 ms for a full sweep.
    Ownership refreshes only when the process set changes.
  - **#157:** first paint takes +0.27 ms more GUI CPU (95% interval
    +0.13 to +0.52 ms), from the fifth rail row, its icon and the
    `Ctrl+2` action. The page itself is lazy.

  Codex filed #157 as P2, but it's a measured cost, not a defect. It
  closes when the user accepts it.
- **#158 (P3, fixed in the working tree; Processes step 2). The Applications and Processes
  rail icons look the same in Breeze.**
  - Applications uses `view-list-details` and Processes uses
    `view-process-all`. Both draw as a list with lines
    (`build/processes-step2/screenshots/light-1-folded.png`).
  - With the rail folded, only icons show, so the two rows can't be told
    apart.
  - **Fix:** pick a clearly different Breeze icon for Processes (or for
    Applications), with a fallback. Show the folded rail at 100% and
    150% in Breeze Light, Breeze Dark and `--theme current`, and let the
    user pick if more than one fits.

## 2026-12-08, Claude Code (Claude Opus 5.5) — Processes step 2 costs, closer look and acceptance

The user asked for a closer look before accepting. From Codex's
`docs/PERFORMANCE.md` section and raw logs:
- **The table:**
  - Processes adds 0.009–0.019 points of GUI CPU;
  - a 140-row update diffs in 17 µs and paints in about 145 µs;
  - a steady tick makes zero model allocations.
- **The worker:**
  - nearly all of the +0.146 and +0.163 points is `smaps_rollup` for
    all of the user's processes (about 143), against the app processes
    only on Applications;
  - a cached half tick takes about 42 ms, which is kernel page-table
    walking;
  - the `/proc` walk adds about 1.3 ms per tick;
  - none of this is avoidable code. The lever is the PSS refresh
    interval.
- **#157:** +0.27 ms GUI CPU out of about 32.6 ms to first paint
  (0.8%), from creating the fifth rail row, its icon and the `Ctrl+2`
  action.
  - The one avoidable part is tiny: `QIcon::fromTheme(u"view-process-all",
    QIcon::fromTheme(u"system-run"))` builds the fallback icon eagerly.

**User decisions:**
- **Keep the 4 s PSS refresh** on Processes, and accept its idle cost:
  about 7% above Applications, within the plan's +5–10%.
- **Accept #157** as the row's real cost. #157 is closed.
- Make the fallback icon lazy as part of **#158**. The user assigned
  #158 to Gemini.

## 2026-12-08, Antigravity (Gemini 4 Neon) — #158 fixed in the working tree on `01dc5b7`

- **#158 fixed (working tree).** In Breeze, `view-process-all.svg` is a symlink to `view-list-details.svg`, making Applications and Processes visually identical when the rail is folded. Three Breeze-native options (at 16 px/22 px in Breeze and Breeze Dark, keeping `RailIconEngine` per `#119`) were captured folded in Breeze Light, Breeze Dark, and `--theme current` at 100% and 150% from `ptm-processes-mockup`:
  - Option A (`view-list-details` / `view-process-system`): `build/issue-158/screenshots/option-a-view-process-system/{light,dark,current}-{1,1.5}-folded.png`
  - Option B (`view-list-details` / `run-build`): `build/issue-158/screenshots/option-b-run-build/{light,dark,current}-{1,1.5}-folded.png`
  - Option C (`view-list-icons` / `view-list-details`): `build/issue-158/screenshots/option-c-apps-view-list-icons/{light,dark,current}-{1,1.5}-folded.png`
- **User choice:** **Option C** — Applications uses `view-list-icons` (lazy fallback `applications-other`, then `QStyle::SP_DesktopIcon`) and Processes uses `view-list-details` (lazy fallback `system-run`, then `QStyle::SP_FileDialogDetailedView`), both wrapped in `RailIconEngine`.
- **Lazy fallbacks:** Refactored `NavigationRail::reloadIcons()` (`aboutwindow.cpp:1151-1171`) to resolve every rail icon lazily (`application-menu` → `sidebar-collapse`, `view-list-icons` → `applications-other` → `SP_DesktopIcon`, `view-list-details` → `system-run` → `SP_FileDialogDetailedView`, `cpu` → `computer`, `dialog-memory` → `memory` → `computer` → `SP_ComputerIcon`, `network-wired` → `network-workgroup` → `SP_DriveNetIcon`, `configure` → `settings-configure`), eliminating all eager `QIcon::fromTheme(primary, QIcon::fromTheme(fallback))` calls.
- **Tests and mutations:** Added `AboutWindowTest::railProcessAndAppIcons` (verifying distinct names and rendered pixmaps in `breeze` and `breeze-dark` at `rail->iconSize()`, distinct pixmaps across all 5 rail rows, fallback chains for Applications and Processes, and zero eager fallback theme opens via `inotify` plus zero eager `QIcon::fromTheme` cache insertions via `QIcon::cacheKey()` after evicting Qt's icon cache, with a positive missing-primary control), and updated `selectedRailIcons` and `iconThemeChange` to match the new primary/fallback names without loosening assertions. Two Release mutations were verified and restored byte-identical (`aboutwindow.cpp` sha256 `0cb0788c...`):
  - Setting Processes to Applications' icon (`view-list-icons`) failed `railProcessAndAppIcons` (`'apps.name() != procs.name()' returned FALSE`).
  - Restoring eager fallback on Processes (`QIcon::fromTheme(u"view-list-details"_s, QIcon::fromTheme(u"system-run"_s))`) failed `railProcessAndAppIcons` (`'icon.cacheKey() > watermark' returned FALSE. (system-run was looked up eagerly)`).
- **Startup cost (`docs/PERFORMANCE.md`, raw `build/issue-158/startup.jsonl`):** Paired 21 alternating launches on P-core 4 against the pre-#158 working tree (`build/issue-158/probe-base` vs `probe-candidate`): first-paint GUI CPU `33.08 → 32.90 ms`, within-pair median **`−0.185 ms`** (95% bootstrap CI `−0.457` to `+0.162 ms`); wall `34.98 → 34.62 ms`, within-pair median **`−0.023 ms`** (95% CI `−0.612` to `+0.128 ms`).
- **Final mockup captures (Option C, 12 PNGs):** `build/issue-158/screenshots/final/{light,dark,current}-{1,1.5}-{folded,expanded}.png`.
- **Checks:** Clean `-Wall -Wextra` Release build (0 warnings), `ctest --test-dir build/release` 13/13 passed (`139.56 s`), `ctest --test-dir build/asan` (leak checking on) 13/13 passed (`144.85 s`), `pgrep -af "platinum-task-manager|ptm-"` clean. Claims cleared. Regular desktop review remains pending.

## 2026-12-08, Codex (GPT-6) — Audit of #158 on `01dc5b7`

Audited the uncommitted Processes step 2 working tree on `main`. Read the
Checks, #119, the step 2 implementation, Claude Code's #158 review and
cost acceptance, and Gemini's audit and changelog.

- **#159 (P2, open). Folded rail rows can be blank with Breeze widget
  style and a minimal icon theme.** In `aboutwindow.cpp:1160–1171`, the
  final `standardIcon()` is assumed to supply an image. With the
  offscreen Qt 6.12.1 Breeze style and a fixture icon theme supplying
  neither primary nor named fallback, `SP_DesktopIcon` and
  `SP_FileDialogDetailedView` are both null. Applications and Processes
  then have neither a glyph nor a visible label in the folded rail.
  The same fixture exposed null `SP_ComputerIcon` and
  `SP_DriveNetIcon` results for Memory and Network. Fusion supplied
  rendered images for all four style fallbacks. The pre-#158 snapshot
  already lacked a guaranteed drawable last resort for these rows.
  Installed Breeze and Breeze Dark icon themes supply the requested
  primaries. Reproduce with
  `env -u QT_QPA_PLATFORMTHEME build/processes-step2/private.sh build/release/about-window-test -platform offscreen -style Breeze railProcessAndAppIcons`.
  It exits 1 at the non-null assertion (`tests/aboutwindow-test.cpp:1608`).
  The separate fixture probe and both style results are under
  `build/issue-158/codex-audit.218DRM/` (`minimal-style.py`,
  `minimal-Breeze.log`, `minimal-Fusion.log`).
- **Pairing and selected state.** The recorded choice is Option C.
  Applications uses `view-list-icons → applications-other → SP_DesktopIcon`
  and Processes uses
  `view-list-details → system-run → SP_FileDialogDetailedView`.
  Both themes contain the primaries at the 16 px rail size and at 22 px,
  `applications-other` at 22 px and larger, and `system-run` at 16 and
  22 px. Applications, Processes, Memory and Network retain
  `RailIconEngine` and its Selected-to-Normal rendering from #119.
  The full-colour CPU icon retains the documented #119 exception and
  uses the style's Selected rendering. `selectedRailIcons` passed.
- **Lazy lookup and other rows.** Compared `reloadIcons()` against
  `build/processes-step2/mutation-src/aboutwindow.cpp`. Every chain
  stops at the first non-null themed icon and reaches the style fallback
  only after exhausting its theme names. CPU, Memory, Network, toggle
  and Settings keep their original names and priority. Fixture runs
  exercised Applications and Processes' named fallbacks,
  `network-wired → network-workgroup → SP_DriveNetIcon`, and
  `dialog-memory → memory → computer → SP_ComputerIcon`, including both
  Memory theme fallbacks. The standard fallback result depends on the
  active widget style as recorded in #159.
- **Tests and mutations.** Diffed every edited existing assertion and
  fixture line against the saved step 2 `tests/aboutwindow-test.cpp`.
  `selectedRailIcons` updates the two fixture names and preserves its
  mode and image comparisons. `iconThemeChange` supplies the new names
  and also checks Processes in both themes. In a separate scratch
  source copy, restoring `view-list-details` / `view-process-all`
  failed the rendered-pixmap comparison at line 1573. An eager
  `system-run` lookup failed the cache-key check at line 1661. An
  eager `standardIcon()` call failed the inotify check at line 1654
  with a 16-byte open event. The restored source and test byte-compared
  against the working tree. All three targeted tests passed after restore.
- **Captures and scope.** Viewed the folded Option C captures in Breeze
  Light, Breeze Dark and the current theme at 100% and 150%. The grid
  and list are distinct in all six, and each matches the corresponding
  final folded PNG pixel for pixel. The capture recipe targets
  `ptm-processes-mockup`, whose temporary system root and nine hard-coded
  Processes rows match the windows in the PNGs. The #158 source diff
  is confined to `reloadIcons()` and the icon tests. The remaining
  #158 artifacts are the captures, startup evidence and documentation.
- **Startup.** Recomputed all 21 alternating P-core 4 launch pairs
  from `build/issue-158/startup.jsonl` and bootstrapped the paired
  medians with 100,000 resamples. GUI CPU was `33.08 → 32.90 ms` with
  a paired median of `−0.185 ms` (95% CI `−0.457 to +0.162 ms`).
  Wall time was `34.98 → 34.62 ms` with a paired median of
  `−0.023 ms` (95% CI `−0.612 to +0.128 ms`). Both intervals span
  zero. The new ordering skips avoidable theme lookups when primaries
  resolve. Resolving and drawing the selected primary icons is the
  required work. The timing comparison combines both changes.
- **Checks.** Clean Release rebuild with `-Wall -Wextra` produced
  zero warnings. Release passed 13/13 (139.56 s). ASan/UBSan with
  `detect_leaks=1` and the repository suppressions passed 13/13
  (144.34 s). GUI checks used private D-Bus and disposable config.
  Desktop-file validation and `git diff --check` passed. The final
  `pgrep -f` match check, with command-line output disabled and the
  check's ancestors excluded, returned zero. Regular desktop review
  remains pending.

## 2026-12-08, Claude Code (Claude Opus 5.5) — review of the #158 fix and #159

- **#158 verified.**
  - The user chose Option C: Applications `view-list-icons`, Processes
    `view-list-details`, both through `RailIconEngine`.
  - Every rail fallback is now lazy.
  - Gemini's and Codex's mutations (look-alike icons, an eager theme
    fallback, an eager `standardIcon()`) each fail
    `railProcessAndAppIcons`.
  - First paint GUI CPU is 33.08 → 32.90 ms, a paired median of −0.19
    ms with the interval spanning zero, so no cost.
- **#159 reproduced.** I ran Codex's command
  (`env -u QT_QPA_PLATFORMTHEME build/processes-step2/private.sh
  build/release/about-window-test -platform offscreen -style Breeze
  railProcessAndAppIcons`). It fails at `tests/aboutwindow-test.cpp:1608`
  (`'!icon.isNull()'`). Under Fusion the same fallbacks draw.
  - **Reclassified P3:**
    - it needs an icon theme lacking every name in a chain together
      with a widget style that supplies no standard icon;
    - the user's Breeze icon themes have every primary;
    - Memory and Network already had it before #158 (pre-existing).

    The effect is real when it happens: a blank, unlabelled row in the
    folded rail.
  - **Fix:** a guaranteed drawable last resort for every rail row. For
    example, small monochrome icons of the project's own, built into
    the binary as Qt resources and drawn through `RailIconEngine`, used
    only when the theme and style give nothing. Keep the chains lazy.
    `railProcessAndAppIcons` must pass under `-style Breeze` and Fusion
    with a minimal theme. Measure startup.
- **Checks.** Release rebuilt with zero warnings and passed 13/13 CTest.

## 2026-12-09, Codex (GPT-6) — Processes page step 3 on c67e406

- **#148, action built.** The prepared target is classified from the
  user manager, session slice, graphical logind scope, Plasma
  background service or session bus. The fallback uses local socket
  peer credentials and windowing ancestry. `app.slice` takes
  precedence. Both actions show the strong desktop warning for a
  critical target, with Cancel as default and the destructive button
  named for the action. An initially ordinary target is classified
  again before delivery, so a move into a critical group requires a
  fresh confirmation.
- **#149, action built.** Preparation pins a thread-group pidfd and
  opens the target's proc directory. The checks cover PID greater than
  1, liveness, `Pid`/`Tgid`, directory ownership, real/effective/saved
  uid, start time and the executable identity. Locked targets compare
  `comm` and an in-memory SHA-256 of up to 4 KiB of the command line.
  A vanished target refreshes silently. Other verification and send
  failures have brief messages. Own-process quit uses normal window
  teardown, and own-process End uses the verified pidfd after confirmation.
- **#153, action built.** Right-click, Shift+F10 and Menu open a row-pinned
  popup. Table Delete confirms End while filter Delete edits text.
  Sorting and updates preserve the pin. Selection change, filtering,
  exit, PID reuse and page hide invalidate it. A pending action blocks
  a second preparation. Terminal rows explain their disabled actions.
  The command-line access probe reads no command bytes. The dialog reads
  fresh on request, sanitizes and elides to 512 characters, and clears
  the selectable text when it closes.
- **#154, action built.** The tests cover the identity and critical cases,
  action feedback, pinning, keys, command-line reads, own-process callbacks
  and the post-action CPU-preserving refresh. Test-created `QProcess`
  children verified handled SIGTERM, SIGKILL, the locked executable path
  after `PR_SET_DUMPABLE=0`, a running sibling, and PID reuse in an
  isolated PID namespace. The three Release mutations failed the saved
  UID, polkit and changed command fingerprint assertions. Each scratch
  source was restored and byte-compared. The restored assertions passed.
- **Approved virtual KWin.** Delivered native right-click events and
  exercised both actions against test-owned children on the private
  Wayland and D-Bus session. The first run with synthetic Qt input
  could not obtain a Wayland popup grab serial. The replay with
  compositor pointer input verified the grab. See
  `build/processes-step3/native-test.log`.
- **Live read-only.** Manager 2, session slice 17, graphical session
  scope 2, Plasma background services 7, session bus 2, windowing
  fallback 0. All 102 inspected `app.slice` processes were ordinary.
  The live probe had both pidfd and signal callbacks cleared and reported
  counts only.
- **Limits.** Without either systemd/logind records or discoverable peers
  and ancestry there is no critical classification. The ordinary action
  rules apply. A pidfd prevents numerical PID reuse at delivery. Linux
  procfs checks cannot make an exec check atomic with the signal. A
  locked executable with an identical bounded fingerprint is
  indistinguishable by this rule. Scheduler wakeups were not measured
  because tracefs access was denied.
- **Performance.** Paired Release results against `c67e406` are in
  `docs/PERFORMANCE.md`. Median wall time was 1.918 ms to the menu,
  1.541 ms to ordinary End confirmation and 1.110 ms to the command-line
  dialog. Idle CPU differences reversed after swapping cores. The
  accepted startup and sampling work from step 2 is outside this audit.
  #159 was reproduced in a forced-Breeze test setup and remains open.
  The full suites use their usual default style and CTest's scale settings.

**Build checks.** Release `-Wall -Wextra` emitted zero warnings.
Release (143.67 s), leak-checked ASan/UBSan (146.18 s), and the build
without libudev (142.70 s) each passed 13/13 CTest suites. The
desktop-file validator and leak-checked Processes launch passed.
The final `pgrep -af "platinum-task-manager|ptm-"` had zero matches.
The matching test logs are
`build/processes-step3/verified-ctest-{0,1,2}.log`.

The 24 PNGs were rendered by `ptm-processes-mockup` with made-up
processes and command lines. The files below are relative to
`build/processes-step3/screenshots/`.

| Theme and scale | Menu | End Process | Strong warning | Command line |
| --- | --- | --- | --- | --- |
| Breeze Light 100% | `light-1-menu.png` | `light-1-end.png` | `light-1-critical.png` | `light-1-command.png` |
| Breeze Light 150% | `light-1.5-menu.png` | `light-1.5-end.png` | `light-1.5-critical.png` | `light-1.5-command.png` |
| Breeze Dark 100% | `dark-1-menu.png` | `dark-1-end.png` | `dark-1-critical.png` | `dark-1-command.png` |
| Breeze Dark 150% | `dark-1.5-menu.png` | `dark-1.5-end.png` | `dark-1.5-critical.png` | `dark-1.5-command.png` |
| Current 100% | `current-1-menu.png` | `current-1-end.png` | `current-1-critical.png` | `current-1-command.png` |
| Current 150% | `current-1.5-menu.png` | `current-1.5-end.png` | `current-1.5-critical.png` | `current-1.5-command.png` |

The user's regular desktop review and independent verification of
#148–#156 remain pending.

## 2026-12-09, Antigravity (Gemini 4 Neon) — Processes page step 3 audit (working tree on `c67e406`)

Audited Codex's uncommitted Processes page step 3 changes (`appcontrol.{h,cpp}`, `procdata.{h,cpp}`, `procpage.{h,cpp}`, `aboutwindow.{h,cpp}`, `CMakeLists.txt`, `tools/processes-mockup.cpp`, `tests/procpage-test.cpp`, `tests/aboutwindow-test.cpp`, `docs/PLAN-PROCESSES-PAGE.md`, `docs/PERFORMANCE.md`, `CHANGELOG.md`, `PLAN.md`, `AUDIT.md`) against `AGENTS.md`, `docs/PLAN-PROCESSES-PAGE.md`, `docs/HANDOFF-PROCESSES-STEP3.md`, and `AUDIT.md` (`#82`, `#128–#135`, `#148–#159`). Audit only; no code files were changed.

### Findings

None. (Non-blocking polish nit only: `ProcessPage::confirmAction()` (`procpage.cpp:773`) chains `.arg(m_action->name).arg(m_action->identity.pid)`, which would substitute a literal `%1` inside an unusual process name; two-argument `.arg(m_action->name, QString::number(m_action->identity.pid))` avoids double substitution.)

### Verified

1. **Identity (`#149`) and signal seams (`appcontrol.cpp:74–90, 233–278, 496–586, 683–697`, `procdata.cpp:90–154, 723–743`, `procpage.cpp:476–883`):**
   - Verified both preparation (`prepareProcess()`) and pre-signal delivery (`actOnProcess()`) enforce: `pid > 1 && pid <= INT_MAX`, `pidfd_open(pid, 0)` without `PIDFD_THREAD`, `ProcessHandle::liveness()` (`poll(POLLIN)` with `EINTR` retry, `POLLIN | POLLHUP` → `ESRCH`), pinned `/proc/<pid>` directory fd (`O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC`), `fstat(dir).st_uid == uid`, `/proc/<pid>/status` `Tgid == pid && Pid == pid` and 4-field `Uid:` with `ruid == euid == suid == uid` (checked both before and after the executable fingerprint), `/proc/<pid>/stat` `startTime` match and `!terminalProcess(state)`.
   - Verified executable identity: when `readlinkat(dir, "exe")` succeeds, `(path, st_dev, st_ino)` via `fstatat(dir, "exe", ..., 0)` must match; when `exe` returns `EACCES`/`EPERM`, `processFingerprint()` records `(comm, SHA-256(cmdline <= 4 KiB))` via `processCommandFingerprint()` with `exe` required to remain unreadable, and `verify()` re-reads `stat` on the same directory fd afterwards so an `exec` cannot mix old `comm` with new `cmdline`. Any switch between readable and locked fails verification.
   - **Locked-process fingerprint evaluation:** Holding only the 32-byte in-memory SHA-256 digest (not raw command-line bytes) is strong for privacy and catches same-`comm` `exec` whenever the first 4 KiB of `cmdline` differ. If a locked process mutates its `cmdline` in place (`setproctitle`) between preparation and confirmation, `verify()` fails closed (`Unverified`, never slipping through); ordinary readable-`exe` processes are unaffected by `setproctitle`. Plan Section 9 honestly documents the remaining kernel limits (non-atomic procfs-vs-signal `exec` window, and a same-`comm` `exec` with identical first 4 KiB of command line), which is the right design trade-off.
   - Verified error handling (`ESRCH`/terminal → quiet `actionRefreshRequested()`, other verification failures and `EPERM` → warning `QMessageBox` `processActionError`) and reuse of `EndTaskSource` and `SignalGuard::deliver()` so fixture tests cannot reach real signals.
   - Verified `#82` pinning and single-flight gating: `m_action` pins by `(pid, startTime)` and `wasTerminal`; `validateActionTarget()` / `cancelAction()` dismiss menu/dialog and cancel `SignalGuard` on exit, PID reuse, filter-out, selection change, terminal-state transition, page hide, and `~ProcessPage()`; sorting and normal row updates preserve the pin; overlapping preparations/confirmations are blocked.

2. **Desktop-critical detection (`#148`) (`appcontrol.cpp:115–231, 431–494, 553, 571–574`):**
   - Verified every systemd category against the plan and `#148`: `app.slice` returns `DesktopCritical::None` first (ordinary apps are never critical), `user@<uid>.service/init.scope` → `Manager`, `session.slice/*` → `SessionSlice`, `background.slice/plasma-*.service` (including `plasma-polkit-agent.service`) → `BackgroundService`, `dbus.service` / `dbus-broker.service` (directly under `user@<uid>.service` or `session.slice`) and session-bus `SO_PEERCRED` → `SessionBus`, and logind `session-<id>.scope` verified via `UID=` and `TYPE=wayland|x11` → `SessionScope` (`tty` and other-UID scopes excluded). Ordinary targets are re-classified in `actOnProcess()` so a move into a critical group while a dialog is open is rejected.
   - Verified non-systemd / no-`session.slice` fallback (`fallback = cgroupRoot.isEmpty() || !exists(.../session.slice)`): `SO_PEERCRED` on `$DBUS_SESSION_BUS_ADDRESS` (`unix:path=`/`abstract=`), `$WAYLAND_DISPLAY`, and local X11 `/tmp/.X11-unix/X<n>` (abstract then filesystem), plus `getsid(0)` (when a window server peer exists) and `/proc/<server>/stat` parent/session ancestry walk stopping at session leader, PID 1, or UID boundary. When no source is detectable, returns `None` and applies ordinary action rules (documented in `docs/PLAN-PROCESSES-PAGE.md` section 9 and `AUDIT.md`).
   - Confirmed zero process-name matching anywhere in `desktopCritical()` or its helpers.
   - **Independent read-only live host check** (counts and categories only; zero names, command lines, or signals): `session.slice` present, session-bus peer non-zero; `Manager: 2` (`systemd --user`, `(sd-pam)`), `SessionSlice: 17` (includes KWin, `plasmashell`), `SessionScope: 2` (includes `startplasma-wayland`), `BackgroundService: 7` (includes `plasma-polkit-agent.service`), `SessionBus: 2`, `Windowing: 0`, `None (app.slice): 80`, `None (other): 0`.

3. **Confirmations, Show Command Line, and other rules (`procpage.cpp`, `procdata.cpp`, `aboutwindow.cpp`):**
   - Ordinary Ask to Quit sends `SIGTERM` with no confirmation; End Process confirms with process name and PID; critical Ask to Quit and End Process use the strong session-loss warning naming the action on the destructive button; Cancel is default everywhere; `Qt::PlainText`; no bypass path exists.
   - Show Command Line: `openMenu()` probes `ProcessCollector::commandLineAvailable()` on a worker (opens `cmdline` without reading bytes); dialog reads fresh via `ProcessCollector::readCommandLine()` (4 KiB cap, UTF-8 replacement, control/bidi stripped, NUL → space, 512-char elision, selectable read-only `QPlainTextEdit`), clears text on `finished`, `WA_DeleteOnClose`, never cached/logged/tooltipped, disabled with tooltip when unreadable or terminal. Confirmed zero `environ` reads in Processes code, tools, or tests.
   - Own process (`pid == getpid()`): Ask to Quit dispatches `m_quit()` (`AboutWindow::quit()`), End Process confirms then signals via `source.sendSignal` (injectable).
   - Zombies/dead (`Z`, `X`, `x`): Ask to Quit, End Process, Show Command Line, and Delete disabled with tooltips; `menu->setToolTipsVisible(true)`.
   - Post-action refresh uses `SampleKind::ProcessKeep` → `ProcessCollector::sample({}, Sweep::Cached, CpuUpdate::Keep, ...)` without resetting CPU rates, advancing `m_nextHalf`, or adding graph points.
   - Focus-scoped Delete (`ProcessView::keyPressEvent` checks `hasFocus()`, filter edits text), Shift+F10, and Menu key verified.

4. **Scope, plan diff, privacy, and licensing:**
   - Applications page (`Close Application`, `End Task`) and CPU, Memory, Network pages unchanged (`signalTargets()` refactor to `SignalGuard::deliver()` preserves exact behavior).
   - `git diff c67e406 -- docs/PLAN-PROCESSES-PAGE.md` verified justified (status pointer update + Section 9 undetectable non-systemd fallback and pidfd/fingerprint race limits).
   - Privacy clean: zero real process names or command lines in diffs, logs, tests, docs, or screenshots. All 24 PNGs in `build/processes-step3/screenshots/` come from `ptm-processes-mockup` with made-up data (spot-checked 6 captures across Breeze Light 100%, Breeze Dark 150%, and Current 150%).
   - SPDX headers verified on all touched source files.

5. **Tests and independent mutations:**
   - Verified `git diff c67e406 -- tests/aboutwindow-test.cpp` and `tests/procpage-test.cpp`: zero existing test assertions loosened; zero `systemd-run`, `systemctl`, or `org.freedesktop.systemd1` references.
   - Verified all handoff test cases exist and pass (`process-page-test -v1`: 50 passed, 0 failed, 1 skipped `nativeProcessActions` requiring isolated KWin — Codex's approved virtual KWin log in `build/processes-step3/native-test.log` passed 3/3), including real-signal `QProcess` children (`SIGTERM` handler, `SIGKILL`, `PR_SET_DUMPABLE=0` non-dumpable child through the fingerprint path, surviving sibling) and `recycledPidNamespace` (ran and passed in an isolated user+PID namespace).
   - Independent Release mutations in `appcontrol.cpp` (backed up to scratch, restored and verified byte-identical with `cmp -s` and `sha256` `d59376a5a63aa96bf116d9a271d5782ee7e4567756fddab0dab90ffcb24e70e0`):
     1. Drop saved-uid check (`ids[2] == user`): `processIdentity(saved-uid)` failed (`Actual: 0`, `Expected: 2`).
     2. Drop `background.slice` branch in `desktopCritical()`: `criticalCategories(polkit)` failed (`Actual: 0`, `Expected: 4`).
     3. Remove locked-executable fingerprint check in `processFingerprint()`: `processIdentity(locked-command)` failed (`Actual: 0`, `Expected: 2`).
     Restored binary passed all targeted rows (`6 passed, 0 failed`).

6. **Performance verification:**
   - Independently recomputed medians, cold times, and p95 from `build/processes-step3/timing-{base,candidate}-final.tsv` and checked `build/processes-step3/idle.jsonl`: every figure matches `docs/PERFORMANCE.md` (menu open `1.918 ms` wall / `1.900 ms` GUI CPU, Delete-to-confirmation `1.541 ms` / `1.509 ms`, Show Command Line `1.110 ms` / `1.093 ms`, reader `2.60 µs`, warm preparation `5.84` / `6.31` / `5.76 µs`, cold locked `416.88–437.52 µs`, swapped-core idle `+0.0037` / `−0.0073` pp).
   - Cost assessment: all interactive and preparation costs are real on-demand work (Qt widget/popup construction and painting, ~6 µs verification, one-time SHA-256 backend initialization on first locked target); Processes idle adds zero new work.

7. **Builds and suites run:**
   - Clean Release (`-Wall -Wextra`): 0 compiler warnings, `desktop-file-validate` clean, `ctest --test-dir build/release --output-on-failure` **13/13 passed** (`142.28 s`).
   - Leak-checked ASan/UBSan (`-Wall -Wextra -fsanitize=address,undefined -fno-omit-frame-pointer`): `ctest --test-dir build/asan --output-on-failure` **13/13 passed** (`147.72 s`).
   - No-libudev Release (`-Wall -Wextra`): `ctest --test-dir build/processes-step3/no-udev --output-on-failure` **13/13 passed** (`143.84 s`).
   - `pgrep -af "platinum-task-manager|ptm-"` confirmed zero stray processes.

### Limits

- Offscreen CTest and read-only live checks only in this audit; did not re-run nested/virtual KWin (relied on Codex's `build/processes-step3/native-test.log`) or measure `sched:sched_wakeup` (tracefs unavailable in sandbox). Regular desktop review by the user and closing `#148–#156` remain pending.

## 2026-12-09, Claude Code (Claude Opus 5.5) — review of Processes page step 3, and closing #136–#142 and #148–#156

Reviewed Codex's actions and Gemini's audit in the working tree on
`c67e406`. Sound, with one small P3.

- **Extra mutation.** I removed the `Tgid` half of the thread check in
  `appcontrol.cpp:273`. `ProcessPageTest::processIdentity(thread)`
  failed. Restored and byte-compared. Gemini's three mutations (saved
  uid, `background.slice`, the locked fingerprint) cover the rest.
- **Live critical counts** (Codex's and Gemini's read-only runs agree):
  manager 2, session slice 17, graphical session scope 2, Plasma
  background services 7, session bus 2. Every `app.slice` process is
  ordinary. That covers #148's misses: `startplasma-wayland` and the
  polkit agent.
- **Limits written into plan section 9:**
  - an `exec` after the last procfs check can't be made atomic with the
    signal;
  - a locked same-`comm` `exec` with an identical first 4 KiB of
    command line looks the same;
  - no classification when neither systemd records nor socket peers are
    available.

  These are the kernel's limits, recorded rather than hidden. Accepted.
- **Costs:** all on-demand.
  - Menu 1.9 ms, Delete to confirmation 1.5 ms, command-line dialog
    1.1 ms.
  - Warm preparation about 6 µs, cold locked preparation about 0.42 ms
    (the first SHA-256 initialisation).
  - Processes idle unchanged.
- **AUDIT tidy.** Gemini's paragraph above the status line is folded
  into it.
- **Checks.** Release rebuilt with zero warnings and passed 13/13 CTest
  (143.0 s).
- **#160 (P3, fixed in the working tree, see below).**
  `ProcessPage::confirmAction()` (`procpage.cpp:773`) builds the text
  with `question.arg(m_action->name).arg(m_action->identity.pid)`.
  - Chained `.arg()` substitutes again into the first result. A process
    name containing `%1`, which any process can set with `prctl` or a
    file name, would show the PID in its place.
  - A process can choose its own name, so it could make its
    confirmation misleading.
  - **Fix:** `question.arg(m_action->name, QString::number(pid))`, plus
    any other chained `.arg()` that takes a process-controlled string,
    with a test using a name containing `%1` and `%2`. Found as a nit
    by Gemini.
- **Closing findings.** With the Network page (steps 1–3) and the
  Processes page (steps 1–3) built, audited by Gemini and verified by
  mutation here, these are closed:
  - **#136–#142** (Network plan);
  - **#148–#154** and **#156** (Processes plan).

  #155, #157 and #158 were already closed. **#159** (P3, blank rail
  icon on a minimal theme with the Breeze style) stays open.
  The user's regular desktop review of both pages remains.

## 2026-12-09, Codex (GPT-6) — #160 placeholder substitution

**Changed sites**

- `procpage.cpp:773`, `ProcessPage::confirmAction()`. Both questions
  substitute the process name and decimal PID in a single call.
- `aboutwindow.cpp:495`, `ApplicationMemoryModel::data()`. The measured
  CPU tooltip substitutes the desktop-entry name, displayed CPU
  percentage and decimal sampling interval in a single call.

**Checked sites kept as written**

- `procpage.cpp`: `ProcessModel::format()` and `update()` copy the process
  and app names directly. `formatPath()` uses the path directly or HTML
  escapes it and concatenates the wrapper. `showCommandLine()` uses
  `setPlainText()`. The CPU and memory calls in the model each interpolate
  a single generated value.
- `aboutwindow.cpp`, `ApplicationMemoryModel::data()`: the display and
  application-name tooltip pass through the name. The unmeasured-CPU
  and partial-measurement tooltips use one substitution each.
- `aboutwindow.cpp`, `showNoVerifiedTargets()` and `confirmEndTask()`:
  each interpolates the app name once. The skipped-count line in
  `showNoVerifiedTargets()`, and the result and skipped-count lines in
  `confirmEndTask()`, are separate format strings with numeric counts only.
- `aboutwindow.cpp`, `formatProcessorCounts()`: chained inputs are CPU
  counts and translated count labels. `formatProcessorTooltip()` appends
  the processor model directly. Its CPPC chain uses generated CPU IDs,
  numeric performance values and a translated core-group label.
- `aboutwindow.cpp`, `formatGpuTooltip()`: GPU names are appended
  directly. Vendor, address, device and driver each have one
  substitution. The PCI ID and revision chains use hexadecimal numeric
  data. `populateHardware()` copies the processor and GPU names for
  display. Its accessible names use one call each.
- `aboutwindow.cpp`, `takeScreenshot()`: the saved path uses one
  substitution, and the directory and error use one call together.
  `swapDescription()` and the swap breakdown in `updateDisplay()` each
  use one call per format. The kernel release and Plasma version in
  `updateDisplay()` also use one call per format.
- `appcontrol.cpp`, `desktopCritical()`: the two substitutions build
  paths from a numeric PID or UID. Executable paths and scope strings
  are passed to filesystem checks and comparisons.
- `procdata.cpp`, `readName()` and ownership attribution: command
  names and executable paths are parsed, decoded and assigned.
  Desktop-entry names are copied to rows. `readCommandLine()`
  sanitizes text without template substitution.
- `systemdata.cpp`, desktop-entry loading and scope attribution:
  names are read or assigned directly. The unit-recognition pattern
  substitutes a constant UUID expression once. The remaining
  `.arg()` calls build numeric procfs or cgroup paths and GPU text.
  The only chain constructs a PCI ID from two hexadecimal numbers.
  The driver in the GPU fallback description uses a multi-argument call.
- `netdata.cpp` and `netpage.cpp`: Wi-Fi names are sanitized, stored
  and passed through `applyWifi()` and `showWifi()`. `showAdapter()`
  passes model text and addresses directly. `rebuildSwitcher()`
  formats its translated kind label, numeric suffix and connection
  status using fresh templates and one call per template. Its wireless
  link and rate formats use generated numeric data.
- `mempage.cpp`: swap device paths, zram and sensor names, module
  locators and module type use one substitution call per template.
  `cpupage.cpp` uses generated metrics, translated labels and CPU
  identifiers. `windowtasks.cpp` and `main.cpp` have no chained
  substitutions. Mockup templates format fixture values once.

**Regression and mutation**

- `ProcessPageTest::processConfirmationPreservesPlaceholders` asserts
  the complete text for critical Ask to Quit and ordinary End Process
  with a made-up name containing `%1`, `%2` and `%%`. The PID appears
  once. Both dialogs are cancelled using fixture actions.
- `AboutWindowTest::cpuColumnDisplayAndSteadyState` now also asserts
  the complete tooltip for a synthetic desktop-entry name containing
  the same sequences. Existing assertions remain in place.
- Restoring each former chain independently in scratch Release sources
  failed both Processes rows and the Applications tooltip assertion.
  The former process format put `22` in the name and left `%2` after
  PID. The former tooltip put `2` in the name and left `%3` before
  seconds. Each source was restored and byte-compared with its backup
  and the working-tree file. All three restored assertions passed.
  Logs are in `build/issue-160/`.

**Checks.** Release with `-Wall -Wextra` built with zero warnings.
Release (142.57 s), leak-checked ASan/UBSan (148.50 s) and no-libudev
(142.60 s) each passed 13/13 CTest suites. The isolated leak-checked
launch and desktop-file validation passed. The final
`pgrep -af "platinum-task-manager|ptm-"` returned zero matches.
The user's regular desktop review remains pending.

No performance measurement was required for this string-formatting fix.

## 2026-12-09, Antigravity (Gemini 4 Neon) — #160 placeholder-substitution fix audit (working tree on `c67e406`)

Audited Codex's `#160` fix (`procpage.cpp`, `aboutwindow.cpp`, `tests/procpage-test.cpp`, `tests/aboutwindow-test.cpp`, `CHANGELOG.md`, `PLAN.md`, `AUDIT.md`) against `AGENTS.md` (Checks) and `AUDIT.md` (`#160`). Audit only; no code files were changed.

### Findings

None.

### Verified

1. **The fix (`procpage.cpp:773`, `aboutwindow.cpp:495`):**
   - `ProcessPage::confirmAction()` (`procpage.cpp:773`) now formats `question.arg(m_action->name, QString::number(m_action->identity.pid))` in a single multi-argument call for both Ask to Quit and End Process (ordinary Ask to Quit has no confirmation dialog), with wording unchanged and `Qt::PlainText` set.
   - `ApplicationMemoryModel::data()` (`aboutwindow.cpp:495`) now formats the measured CPU tooltip with `.arg(app.name, entry.cpuText, QString::number(MemoryCollector::SampleInterval.count()))` in a single call, wrapped in `textTooltip(...)` (`toHtmlEscaped()`).

2. **Whole-tree completeness & HTML/rich-text audit:**
   - Audited all 192 `.arg(` lines across every `.cpp`/`.h` in the repository root and `tools/`, all multi-`.arg(` statements across lines, and every `.arg(` call whose receiver is a variable (confirming zero `.arg()` calls applied to strings produced by an earlier `.arg()`).
   - Every remaining chained `.arg()` in the tree (`aboutwindow.cpp:179–183`, `223–227`, `258–259`, `2052`, `2105`, `2108–2109`, `systemdata.cpp:1066–1067`) takes only numeric/hex values, generated CPU ID lists, or static translated labels — zero externally controlled strings (process names/paths, desktop-entry names/icons, Wi-Fi SSIDs, adapter/model names, command lines, file names). Matches Codex's checked-site inventory.
   - Audited all `QMessageBox`, `setToolTip`, `ToolTipRole`, and label display paths for HTML/rich-text interpretation: `Qt::PlainText` is set on all `QMessageBox` dialogs carrying external strings (`procpage.cpp:770`, `aboutwindow.cpp:1724, 2048, 2089`) and on all text labels (`aboutwindow.cpp:132`, `cpupage.cpp:98, 1098, 1158`, `mempage.cpp:486, 929`, `netpage.cpp:157`), `QPlainTextEdit::setPlainText` is used for Show Command Line (`procpage.cpp:820`), and all tooltips carrying external strings escape HTML (`textTooltip`/`formatLinesTooltip` in `aboutwindow.cpp`, `Qt::mightBeRichText` + `toHtmlEscaped()` in `procpage.cpp:312–313`, `plainTooltip` in `netpage.cpp:90–95`, `tipText` in `mempage.cpp:55–63`).

3. **Tests and independent mutations:**
   - `ProcessPageTest::processConfirmationPreservesPlaceholders` covers both `critical-ask-to-quit` and `end-process` with `"Example %1 %2 %%"`, asserting exact full confirmation strings.
   - `AboutWindowTest::cpuColumnDisplayAndSteadyState` covers `"Editor %1 %2 %%"`, asserting the exact full tooltip string while keeping every pre-existing assertion intact (zero loosened test assertions).
   - Independent Release mutations (backed up to scratch, restored and verified byte-identical with `cmp -s` and `sha256`):
     1. Restoring `question.arg(m_action->name).arg(m_action->identity.pid)` in `procpage.cpp` (`sha256 e6f5d02872d5aafece0e331bd8cba4b476aff5da9c2479c7c63d38b3f85c869d`) failed both rows of `processConfirmationPreservesPlaceholders` (`"Ask Example 22 %2 %% (PID %2) to quit?"` and `"End Example 22 %2 %% (PID %2)?"`).
     2. Restoring `.arg(app.name, entry.cpuText).arg(MemoryCollector::SampleInterval.count())` in `aboutwindow.cpp` (`sha256 baa1c36d9ac236316ab1c128a8b4cb950def81718dad5c869e7ce7f88bd6c05a`) failed `cpuColumnDisplayAndSteadyState` (`"Editor 2 %2 %%: 12.5% of total CPU over the last %3 seconds."`).
     Both restored binaries passed all targeted assertions.

4. **Scope, builds, and suites:**
   - Scope clean: only the two formatting calls, their tests, and docs (`AUDIT.md`, `CHANGELOG.md`, `PLAN.md`) changed for `#160`; no wording or behaviour changes otherwise. No performance re-measurement required.
   - Clean Release (`-Wall -Wextra`): 0 compiler warnings, `desktop-file-validate` clean, `ctest --test-dir build/release --output-on-failure` **13/13 passed** (`141.45 s`).
   - Leak-checked ASan/UBSan (`build/asan`): `ctest --test-dir build/asan --output-on-failure` **13/13 passed** (`147.74 s`).
   - No-libudev Release (`build/processes-step3/no-udev`): `ctest --test-dir build/processes-step3/no-udev --output-on-failure` **13/13 passed** (`143.67 s`).
   - `pgrep` confirmed zero running `platinum-task-manager` or `ptm-*` processes.

### Limits

- Offscreen CTest only; user regular desktop review of the Processes and Network pages remains pending.

## 2026-12-09, Claude Code (Claude Opus 5.5) — #160 fix verified

- **Both sites now use one multi-argument `arg()`:**
  - `procpage.cpp:773`, the Processes confirmation;
  - `aboutwindow.cpp:495`, the Applications CPU tooltip, where a
    desktop entry's own name was also at risk.
- Codex's and Gemini's mutations restoring each chain fail the new
  tests, with the PID or interval substituted into the name.
- Gemini's whole-tree pass (192 `.arg()` lines) agrees with Codex's
  inventory: every remaining chain takes numbers, hex values or
  translated labels only. External text is shown as plain text or
  escaped in dialogs and tooltips.
- Release rebuilt with zero warnings and passed 13/13 CTest.
- **Processes step 3 is ready to commit.** #159 stays open.

## 2026-12-09, Claude Code (Claude Opus 5.5) — #159 closed as a non-issue

The user classified #159 as a non-issue. A rail row can draw blank only
when the installed icon themes lack every name in its chain and the
widget style supplies no standard icon. That's the general freedesktop
icon-theme limit most Linux apps share: the user has seen the same
blanks in GNOME's file manager with only a high-contrast icon pack
installed. It never triggers on a normal Plasma desktop with Breeze
icons. **No change. #159 is closed.** The built-in fallback icons stay
an option if that ever changes.

## 2026-12-09, Antigravity (Gemini 4 Neon) — screenshot decoration plan audit (`docs/PLAN-SCREENSHOT-DECORATION.md`, working tree on `a11bf00`)

Audited `docs/PLAN-SCREENSHOT-DECORATION.md` plus the status entry and decision 30 in `PLAN.md` (working tree on `a11bf00`) against `AGENTS.md` (Performance rules, Startup rule, Reference projects & licensing, Checks, Legal), `aboutwindow.{h,cpp}` (`takeScreenshot()` at `:1712`, `openSettingsMenu()` at `:1614`, `~AboutWindow()` at `:2125`), `main.cpp`, `windowtasks.{h,cpp}`, `tests/aboutwindow-test.cpp` (`screenshotSaves()` at `:5261`), `io.github.orlfman.PlatinumTaskManager.desktop.in`, `CMakeLists.txt`, `AUDIT.md` (`#145`), KWin `v6.8.4` (`0fc378024a1bc85c6105a347cba626e2e9051bb6`, installed `kwin 6.8.4-1.1`), and Spectacle `v6.8.4` (`1a3305b78c6cf490a0daa19ffc48036dee7585c4`, installed `spectacle 1:6.8.4-1.1`). Audit only; no plan or code files were modified.

### Reference & live read-only verification summary

- **Live read-only checks (no Capture method called):**
  - `org.kde.KWin.ScreenShot2` is owned on the user's session bus (`NameHasOwner == true`), `/org/kde/KWin/ScreenShot2` introspects `org.kde.KWin.ScreenShot2` with `Version = 5` (also reachable via `org.kde.KWin`), and `org.kde.KWin /KWin` exposes `getWindowInfo(s) -> a{sv}`.
  - `~/.local/share/applications/io.github.orlfman.PlatinumTaskManager.desktop` has `Exec=/home/pieman/.local/bin/platinum-task-manager`.
  - `desktop-file-validate /usr/share/applications/org.kde.spectacle.desktop` (which carries `X-KDE-DBUS-Restricted-Interfaces=org.kde.KWin.ScreenShot2` on line 214) exited `0` with zero warnings/errors.
- **KWin `v6.8.4` ScreenShot2 contract (`src/plugins/screenshot/org.kde.KWin.ScreenShot2.xml`, `screenshotdbusinterface2.{h,cpp}`, `screenshot.{h,cpp}`):**
  - **Service / path / interface:** `org.kde.KWin.ScreenShot2` / `/org/kde/KWin/ScreenShot2` / `org.kde.KWin.ScreenShot2` (`screenshotdbusinterface2.cpp:143–145, 214–215`), `Version = 5` (`:224–227`).
  - **`CaptureActiveWindow(a{sv} options, h pipe) -> a{sv} results`** (`:242–262`, XML `:108–114`):
    - Options (`screenShotFlagsFromOptions`, `:104–129`): `include-decoration` (`bool`, default `false`), `include-shadow` (`bool`, default **`true`**; only rendered when `include-decoration` is also `true`, `screenshot.cpp:232–235`), `include-cursor` (`bool`, default `false`), `native-resolution` (`bool`, default `false` — ignored by `takeScreenShot(Window *, ...)` in 6.8.4, which always renders at `window->targetScale()`, `screenshot.cpp:204, 211`). (`hide-caller-windows`, added in v5 `351049150`, applies only to screen/area/workspace captures.)
    - Reply keys (`ScreenShotSinkPipe2::flush`, `:194–201`; `takeScreenShot(Window *)`, `:460–462`): `type` (`s`, `"raw"`), `format` (`u`, `QImage::Format` integer — `QImage::Format_RGBA8888_Premultiplied` = `18` for window captures in 6.8.4, `screenshot.cpp:248`), `width` (`u`), `height` (`u`), `stride` (`u`, `image.bytesPerLine()`), `scale` (`d`, `window->targetScale()`), and `windowId` (`s`, `window->internalId().toString()`, available since v4).
    - Pipe write (`:33–102, 187–206`): KWin dups `pipe` with `F_DUPFD_CLOEXEC`, sends the D-Bus reply **first** (`:201`), then writes `m_image.sizeInBytes()` (`height * stride`) asynchronously on `QThreadPool::globalInstance()` using non-blocking unbuffered `QFile` (`4788c6c17`) with a `60000 ms` `poll(POLLOUT)` timeout (`:70`), closing the write fd on exit.
    - Error names (`:147–158`): `org.kde.KWin.ScreenShot2.Error.{Cancelled,InvalidWindow,NoActiveWindow,InvalidArea,InvalidScreen,FileDescriptor}`. `Error.Cancelled` is also returned when `takeScreenShot(Window *)` returns `std::nullopt` (e.g., `window->excludeFromCapture()`, EGL/texture failure, `screenshot.cpp:194–215`). Permission-denied (`org.kde.KWin.ScreenShot2.Error.NoAuthorized`, note spelling) was removed in KWin commit `0ea31ae72` (`2026-06-18`).
    - Rate limits / prompts: **none** for `CaptureActiveWindow` or `CaptureWindow` (only `CaptureInteractive` shows a selection prompt, `:374–410`).
  - **`CaptureWindow(s handle, a{sv} options, h pipe)` (`:264–285`):** resolves `workspace()->findWindow(QUuid(handle))` (`workspace.cpp:2176–2180`), which matches `Window::internalId()` (`window.cpp:59`) — **not** `KWaylandExtras::exportToplevel()` (`xdg_foreign_v2`) and **not** Qt's `QWidget::winId()`. On Wayland, learning our own `Window::internalId()` beforehand requires `org_kde_plasma_window_management` (e.g., `PW::LibTaskManager`'s `WindowTasksModel`), which adds plugin load cost and is blocked for sandboxed clients (`wayland_server.cpp:133, 160–162`).
- **Licensing (`AGENTS.md` Reference projects & Legal):** Every inspected KWin `v6.8.4` file is `GPL-2.0-or-later` (`screenshot*.{h,cpp}`, `main.cpp`, `dbusinterface.cpp`, `wayland_server.cpp`) or `LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL` (`org.kde.KWin.ScreenShot2.xml`, `executable_path_proc.cpp`), and every inspected Spectacle `v6.8.4` file (`ImagePlatformKWin.{h,cpp}`, `ScreenShotEffect.{h,cpp}`) is `LGPL-2.0-or-later`. Zero `GPL-2.0-only` code found; all compatible with this project's `GPL-3.0-or-later`.

### Findings

- **#161 (P1, built in the working tree on `4f8743e`). Window-identity verification cannot guarantee choice 5 privacy (opaque `windowId`, impossible/unsafe size fallback, and focus/dialog races).**
  - **Evidence:** `docs/PLAN-SCREENSHOT-DECORATION.md:53–64` checks that our window is active before the call, then says: *"Use the window identity in the reply if version 5 provides one. Otherwise check that the captured size matches our window's frame size plus decoration and shadow, within a tolerance derived from the reply."*
    1. **Opaque `windowId`:** KWin v4/v5 returns `results["windowId"] = window->internalId().toString()` (`kwin/src/plugins/screenshot/screenshotdbusinterface2.cpp:461`), a KWin-internal `QUuid::createUuid()` (`kwin/src/window.cpp:59`). On Wayland, a client does not know its own `Window::internalId()` (`QWidget::winId()` is an unrelated local Qt integer), so receiving `windowId` proves nothing without querying KWin for that UUID's owner.
    2. **Impossible and unsafe size fallback:** On Wayland, KWin draws decorations and shadows server-side; Qt's `QWidget::frameGeometry()` equals client `geometry()` and never knows titlebar/border/shadow dimensions. The ScreenShot2 reply (`screenshotdbusinterface2.cpp:194–200, 460–462`) contains only `type`, `format`, `width`, `height`, `stride`, `scale`, and `windowId` — zero decoration/shadow extents from which to derive a tolerance. Moreover, shadow/border sizes vary widely across themes and window states (0 px when maximized vs 40–100+ px floating); any permissive tolerance can accept **another app's window** of similar size, violating choice 5.
    3. **Focus and same-process dialog races:** Checking `isActiveWindow()` before calling `CaptureActiveWindow` is TOCTOU across separate Wayland and D-Bus sockets (Alt+Tab, focus-follows-mouse, notifications, or another app raising itself can change KWin's `workspace()->activeWindow()` before the D-Bus call arrives). In addition, `takeScreenshot()` (`aboutwindow.cpp:1712`) has **no single-flight guard**: a second trigger or any open transient child dialog (`QMessageBox`, Processes' `Show Command Line`, or an End Task confirmation) can be KWin's active window with the **same PID and `desktopFile`** as `AboutWindow`.
  - **Suggested fix:**
    1. Gate `takeScreenshot()` as single-flight (ignore/disable overlapping requests while a capture/save is in flight) and capture `const QImage fallback = grab().toImage()` up front before starting the async KWin call (ensuring fallback captures the state at trigger time, not seconds later).
    2. Because KWin sends the D-Bus reply *before* streaming pixels (`screenshotdbusinterface2.cpp:201–205`), verify `results["windowId"]` **before allocating a `QImage` or reading a single byte from the pipe** by calling `org.kde.KWin /KWin org.kde.KWin.getWindowInfo(windowId)` (`kwin/src/dbusinterface.cpp:118–154, 180–188`) on the worker with a bounded timeout. Require all of:
       - `pid` present and equal to `getpid()` (kernel-authenticated `wl_client_get_credentials` PID on Wayland, `waylandwindow.cpp:37`, `clientconnection.cpp:94`, and `XCB_RES_CLIENT_ID_MASK_LOCAL_CLIENT_PID` on X11, `x11window.cpp:2956`, added to `getWindowInfo` in KWin `010866c15` on `2026-05-22`);
       - `desktopFile == "io.github.orlfman.PlatinumTaskManager"`;
       - `hasTransientParent` present and `false` (added in `805a0d0b8`, rejects our own dialogs/popups);
       - `type == 0` (`NET::Normal`, rejects menus/tooltips/dialogs);
       - `caption == expectedWindowTitle`;
       - captured pixel `width`/`height` are at least our client pixel dimensions (within 1–2 px fractional rounding) and below a sane upper bound.
    3. **Fail closed:** drop the size-tolerance fallback entirely. If `windowId` is empty, `getWindowInfo` fails/times out/returns `{}` (window closed), or `pid`/`hasTransientParent` are absent (older Plasma < 6.7) or disagree, close the pipe read fd immediately without reading any pixels of another window into our process and fall back to the pre-captured `grab()` image. (Document `CaptureWindow(ownUuid)` as a considered alternative rejected for initial calls because fetching `Window::internalId()` beforehand requires loading `WindowTasksModel` / `org_kde_plasma_window_management`.)

- **#162 (P1, built in the working tree on `4f8743e`). Pipe-read hang, fd/destruction lifetime leaks, and unvalidated raw-image metadata (including Spectacle's client traps).**
  - **Evidence:** `docs/PLAN-SCREENSHOT-DECORATION.md:37–40, 65–74` says to read the pipe on a worker with a bounded wait and fall back on timeout, bad format, or short read, citing Spectacle as the client example.
    1. **Blocking pipe-read hang:** KWin's `ScreenShotWriter2::run()` (`screenshotdbusinterface2.cpp:69–96`) uses a `60000 ms` `poll(POLLOUT)` timeout, while Spectacle's `readImage()` (`spectacle/src/Platforms/ImagePlatformKWin.cpp:224–225, 233–235`) uses blocking `QDataStream::readRawData()` with **no timeout** and **no short-read check**. Copying Spectacle would hang a `QThreadPool` worker thread (and stall process exit) if the server stalls after replying, or silently save uninitialized memory on a short read.
    2. **Pipe fd and window-destruction lifecycle:** Without `pipe2(fds, O_CLOEXEC)` and strict RAII ownership of both ends: (a) forgetting to close `fds[1]` immediately after queuing `asyncCall()` prevents EOF and hangs `read()`; (b) early returns on D-Bus error, timeout, `type != "raw"`, or identity rejection leak `fds[0]`; (c) destroying `AboutWindow` (`~AboutWindow()`, `aboutwindow.cpp:2125–2137`) while a `QDBusPendingCallWatcher` or worker pipe-read is in flight can stall shutdown for the full timeout or dereference a destroyed `this` if not cancelled via `std::stop_source` and guarded with `QPointer`.
    3. **Missing raw-metadata validation:** Spectacle (`ImagePlatformKWin.cpp:127–162`) ignores `stride`, allows any `QImage::Format` enum value (including indexed/planar/CMYK formats), does not cap `width`/`height` against OOM or integer overflow in `stride * height`, and does not check `QImage::isNull()`. The plan also omits `type != "raw"`, `pipe2()` failure, zero/overflowing dimensions, `stride` mismatch/padding (`stride < minRowBytes` or `stride > image.bytesPerLine()`), invalid/mismatched `scale` (`<= 0`, `NaN`/`Inf`, or mismatching our window's DPR), and `Error.Cancelled`.
  - **Suggested fix:**
    - Create the pipe with `pipe2(fds, O_CLOEXEC)`, pass `QDBusUnixFileDescriptor(fds[1])`, close `fds[1]` immediately via RAII, and hold `fds[0]` in an RAII fd wrapper moved into the worker (never leaked on any branch).
    - Enforce bounded timeouts on every step: `asyncCall(msg, 3000)` for `CaptureActiveWindow`, bounded timeout (~1000 ms) for `getWindowInfo`, and an `O_NONBLOCK` + `poll(POLLIN)` loop with a **total wall-clock deadline** (e.g., 2000–3000 ms) sliced into short intervals (~50–100 ms) checking a `std::stop_token` cancelled in `~AboutWindow()`.
    - Validate `type == "raw"`, `width`/`height` in `(0, maxDim]` with overflow-safe `uint64_t` total byte cap (e.g., `<= 256 MiB`), explicit `QImage::Format` allowlist (`Format_RGBA8888_Premultiplied`, `Format_RGBA8888`, `Format_RGBX8888`, `Format_ARGB32_Premultiplied`, `Format_ARGB32`, `Format_RGB32`), `stride >= minRowBytes` (reading row-by-row if `stride > image.bytesPerLine()`, or rejecting unexpected padding), finite positive `scale` consistent with the window's DPR, non-null `QImage`, and exact byte count read (`bytesRead == expectedBytes`). Explicitly clear/release any rejected `QImage` buffer and never log peer metadata or write rejected pixels.

- **#163 (P1, built in the working tree on `4f8743e`). Existing `screenshotSaves()` test and CTest harness would invoke the real KWin service unless isolated, and Section 4 omits key test cases.**
  - **Evidence:** `CMakeLists.txt:107` runs `about-window-test -platform offscreen` inheriting the caller's `DBUS_SESSION_BUS_ADDRESS` and `XDG_CURRENT_DESKTOP`. `AboutWindowTest::screenshotSaves()` (`tests/aboutwindow-test.cpp:5261–5376`) activates the offscreen window (`isActiveWindow() == true`) and triggers `Take Screenshot` four times. Without gating KWin ScreenShot2 off on `offscreen` (unless an explicit test seam/private bus is injected) and isolating `DBUS_SESSION_BUS_ADDRESS`, running `ctest` in a KDE session would call the real `org.kde.KWin.ScreenShot2` and capture the user's live desktop window — violating `PLAN-SCREENSHOT-DECORATION.md:97` (*"Never call the real KWin service from tests"*) and choice 5.
  - Also missing from Section 4 (`PLAN-SCREENSHOT-DECORATION.md:79–98`):
    - The fake service on the private session bus must mock **both** `org.kde.KWin.ScreenShot2` and `org.kde.KWin /KWin getWindowInfo` (tearing down its private `dbus-daemon` via RAII). Note that a private bus tests client fallback on `Error.NoAuthorized` / `AccessDenied`, not KWin's own desktop-file lookup.
    - Missing coverage for: non-KDE desktop (`XDG_CURRENT_DESKTOP` non-KDE / unset -> zero D-Bus calls); zero D-Bus calls at startup/idle before Take Screenshot; exact KWin error names (`org.kde.KWin.ScreenShot2.Error.NoAuthorized`, `NoActiveWindow`, `Cancelled`, `FileDescriptor`, `ServiceUnknown`); **both** D-Bus reply timeout (`NoReply`) and stalled-pipe timeout; malformed `type`/`width`/`height`/`stride`/`scale`/format; full `getWindowInfo` rejection matrix (different PID, same-PID `hasTransientParent == true` dialog, non-normal `type`, wrong `desktopFile`/`caption`, empty reply / missing `pid` fail-closed) asserting **zero** decoy pixels saved and immediate pipe close; single-flight re-entrancy; mid-flight window destruction under leak-checked ASan/UBSan; `/proc/self/fd` leak check across success/failure/rejection; and keeping `#145` (every page, including Network) and `screenshotSaves()` disk-error warning paths intact.
  - **Suggested fix:** Add a clean injectable D-Bus/platform seam (or private bus connection override) for tests, default KWin capture off when `QGuiApplication::platformName() == "offscreen"` unless the test seam is explicitly set, clear/isolate `DBUS_SESSION_BUS_ADDRESS` in `screenshotSaves()`, and expand Section 4 to include the full test and mutation matrix above (plus keeping `tests/aboutwindow-test.cpp`'s `--wrap=read` trace inert during screenshots).

- **#164 (P2, built in the working tree on `4f8743e`). Permission premise is outdated for Plasma 6.8.4: KWin dropped `X-KDE-DBUS-Restricted-Interfaces` in commit `0ea31ae72`.**
  - **Evidence:** `docs/PLAN-SCREENSHOT-DECORATION.md:41–52, 115` and `PLAN.md:5–10, 1278–1284` state that KWin only serves apps whose desktop file lists `X-KDE-DBUS-Restricted-Interfaces=org.kde.KWin.ScreenShot2`, and that runs from `build/` without the installed desktop file are refused and fall back.
    - In installed KWin `v6.8.4` (`0fc378024a`), commit `0ea31ae72` (`plugins/screenshot: Drop X-KDE-DBUS-Restricted-Interfaces`, committed `2026-06-18`) and commit `ecf22979f` (`utils: Drop serviceutils.h`) **removed all permission checks** from `ScreenShotDBusInterface2` (`screenshotdbusinterface2.cpp:242–285`; only an unused declaration `checkPermissions` remains in `screenshotdbusinterface2.h:62`). Therefore, on Plasma 6.8.4, `build/` runs without an installed desktop file are **not** refused by KWin and will succeed!
    - On **Plasma ≤ 6.7** (still common on other distros), KWin *did* enforce `X-KDE-DBUS-Restricted-Interfaces` via `servicePid()` -> `executablePathFromPid()` (`QFileInfo("/proc/<pid>/exe").symLinkTarget()`, `src/utils/executable_path_proc.cpp:13`) -> `KApplicationTrader::query()` comparing `QFileInfo(QProcess::splitCommand(service->exec()).first()).canonicalFilePath() == executablePath` -> `servicesFound.first()->property<QStringList>("X-KDE-DBUS-Restricted-Interfaces")` (`src/utils/serviceutils.h` prior to `ecf22979f`), returning `org.kde.KWin.ScreenShot2.Error.NoAuthorized` on mismatch.
    - Because `CMakeLists.txt:52` sets `EXEC` to the absolute path `${CMAKE_INSTALL_FULL_BINDIR}/platinum-task-manager`, both the user install (`Exec=/home/pieman/.local/bin/platinum-task-manager`) and a `/usr` install (`Exec=/usr/bin/platinum-task-manager`) **qualify** on Plasma ≤ 6.7 (packagers must not strip `Exec=` to a bare binary name, which fails `QFileInfo().canonicalFilePath()`, and duplicate `.desktop` entries can shadow the key because KWin checks only `servicesFound.first()`).
    - **Capability/security impact:** On Plasma 6.8+, the key is a no-op in KWin. On Plasma ≤ 6.7, it authorizes the binary for the entire `org.kde.KWin.ScreenShot2` interface (`CaptureWorkspace`, `CaptureScreen`, `CaptureArea`, `CaptureWindow`, `CaptureActiveWindow`, `CaptureInteractive`), not just `CaptureActiveWindow` (it grants no `X-KDE-Wayland-Interfaces`), though as `0ea31ae72` explains it was never a real security boundary for unsandboxed processes (Flatpak/sandboxes still block the bus name via the D-Bus proxy).
  - **Suggested fix:** Keep `X-KDE-DBUS-Restricted-Interfaces=org.kde.KWin.ScreenShot2` in `io.github.orlfman.PlatinumTaskManager.desktop.in` for Plasma ≤ 6.7 compatibility (passes `desktop-file-validate`), but update Sections 3 and 7 of `docs/PLAN-SCREENSHOT-DECORATION.md` and `PLAN.md` to state accurately that Plasma 6.8+ no longer enforces it (so `build/` runs work on Plasma 6.8+, while Plasma ≤ 6.7 and sandboxes require authorization / fall back on `Error.NoAuthorized` or `AccessDenied`) and note the full-path `Exec=` requirement for Plasma ≤ 6.7 packagers.

- **#165 (P2, built in the working tree on `4f8743e`). Wayland/D-Bus socket ordering race at `QTimer::singleShot(0)` can capture the floating overlay rail still painted over the window.**
  - **Evidence:** `aboutwindow.cpp:1619–1622` triggers screenshot capture with:
    ```cpp
    closeOverlay();
    QTimer::singleShot(0, this, &AboutWindow::takeScreenshot);
    ```
    `docs/PLAN-SCREENSHOT-DECORATION.md:55–56` assumes *"with the Settings menu and the floating rail already closed (they close before capture today)"* is sufficient. Today `grab()` paints Qt's widget hierarchy synchronously in-process, so `singleShot(0)` sees the closed overlay. With KWin `CaptureActiveWindow`, KWin renders `window->windowItem()`'s **last committed Wayland buffer** (`screenshot.cpp:231`). Because the floating rail (`m_overlay`) is a child widget drawn into the main window's surface buffer, and Wayland (`wl_surface.commit`) and D-Bus (`CaptureActiveWindow`) travel over separate unsynchronized sockets, firing `CaptureActiveWindow` on `singleShot(0)` can reach KWin before Qt repaints, commits the clean frame, and KWin latches it — capturing the floating rail still covering the page (or racing with `SettingsMenu` popup dismissal).
  - **Suggested fix:** When the floating rail or Settings menu was open (or whenever using KWin capture), trigger a repaint after `closeOverlay()` and wait for the post-close frame commit/sync (e.g., `QWindow::requestUpdate()` / post-paint swap + Wayland display sync, or a bounded frame wait) before dispatching `CaptureActiveWindow`, while still checking `isActiveWindow()` right before the call.

- **#166 (P2, built in the working tree on `4f8743e`). Missing `Qt6::DBus` CMake linkage on test/benchmark targets, GUI-thread D-Bus traps, and incomplete Section 5 performance measurement matrix.**
  - **Evidence:**
    1. `CMakeLists.txt` links `Qt6::DBus` only into `platinum-task-manager` (`:40`), **not** into `about-window-test` (`:103`), `cpu-page-test` (`:126`), or the five `PTM_BENCHMARKS` targets compiling `aboutwindow.cpp` (`:149–168`). Adding QtDBus calls to `aboutwindow.cpp` (or a shared helper compiled into those targets) without updating `CMakeLists.txt` breaks tests and benchmarks.
    2. `docs/PLAN-SCREENSHOT-DECORATION.md` cites Spectacle as the client example, but Spectacle uses blocking GUI-thread D-Bus calls (`QDBusInterface` synchronous `Introspect` in `ScreenShotEffect.cpp:37`, synchronous `Properties.Get("Version")` in `ImagePlatformKWin.cpp:380`). The plan does not explicitly forbid synchronous D-Bus calls or `QDBusInterface` on the GUI thread.
    3. Section 5 (`PLAN-SCREENSHOT-DECORATION.md:100–104`) omits the concrete `AGENTS.md` Performance rules matrix: paired Release before/after startup (first paint / launch CPU + zero startup D-Bus calls to `ScreenShot2`), idle CPU % & RSS/PSS (zero timers/watchers), and screenshot trigger-to-saved wall time, GUI-thread CPU time, and peak/post-save RSS (dropping the unused `QImage` immediately so two 4K-scaled buffers are not held past save).
  - **Suggested fix:** Extract the KWin screenshot helper into a dedicated unit (e.g., `screenshot.{h,cpp}`, updating `AGENTS.md` Layout and `CMakeLists.txt` linkage for all targets compiling `aboutwindow.cpp` — or keeping `aboutwindow.cpp` linked with `Qt6::DBus` across all 8 targets). Explicitly require `QDBusMessage::createMethodCall` + `asyncCall` (no `QDBusInterface`, no `isServiceRegistered`/`Version` pre-flight probes on the GUI thread, `getWindowInfo` + pipe read off the GUI thread), and spell out the full paired Release measurement matrix in Section 5.

- **#167 (P3, built in the working tree on `4f8743e`). Minor plan inaccuracies against today's code, KWin 6.8.4 behavior, and Known Limits.**
  - **Evidence:**
    1. `PLAN-SCREENSHOT-DECORATION.md:39–40` refers to *"the existing screenshot worker"*, whereas `aboutwindow.cpp:1718–1755` has no persistent worker — it runs a one-shot `QtConcurrent::run()` lambda on `QThreadPool::globalInstance()`.
    2. `PLAN-SCREENSHOT-DECORATION.md:34–35` credits `native-resolution: true` for 150% full-resolution pixels, whereas KWin 6.8.4's `takeScreenShot(Window *, ...)` (`screenshot.cpp:204`) ignores `ScreenShotNativeResolution` and always renders at `window->targetScale()`. (Passing `native-resolution: true` is still harmless and good for older Plasma compatibility.)
    3. `PLAN-SCREENSHOT-DECORATION.md:65–74` says every failure falls back silently with the same saved-file message, without clarifying that **disk-save failures** (unavailable/blocked `Pictures` folder, `RLIMIT_FSIZE` partial write — tested in `screenshotSaves()`) still show the existing warning dialog; only KWin-capture/verification failures fall back silently to `grab()`.
    4. Section 7 (`Known limits`) should honestly note that because `CaptureActiveWindow` renders inside KWin before replying, a mid-flight focus switch still causes KWin itself to briefly render the newly focused window before our `getWindowInfo` check rejects it and closes the pipe unread (never entering our app's memory or disk).
  - **Suggested fix:** Correct those four wording points in `docs/PLAN-SCREENSHOT-DECORATION.md` during plan revision.

### Checks & limits

- Verified `git status` (only uncommitted `PLAN.md` and `docs/PLAN-SCREENSHOT-DECORATION.md` on `a11bf00`; zero code/plan edits made), read KWin `v6.8.4` (`0fc378024a`) and Spectacle `v6.8.4` (`1a3305b78c`) sources and KWin commit history (`0ea31ae72`, `ecf22979f`, `010866c15`, `805a0d0b8`, `4788c6c17`, `351049150`), ran read-only D-Bus introspection (`org.kde.KWin.ScreenShot2` `Version = 5`, `/KWin` `getWindowInfo`), verified `~/.local/share/applications/io.github.orlfman.PlatinumTaskManager.desktop` and `desktop-file-validate`, and confirmed zero running `platinum-task-manager` / `ptm-*` processes.
- **Limits:** Plan audit only — no code built or run, no performance measurements taken, and no `Capture*` method was called on the user's live KWin service.

## 2026-12-09, Claude Code (Claude Opus 5.5) — review of Gemini's screenshot plan audit

Checked #161–#167 against the plan, the code at `a11bf00` and the
installed KWin 6.8.4, read-only. No `Capture*` call was made. **All
seven are confirmed, at Gemini's severities.** No user decision is
needed, so the plan is revised directly.

- **#164 verified in the binaries.**
  - **Searched for** in `screenshot.so` and `libkwin.so.6.8.4`, as both
    ASCII and UTF-16 (Qt's string literals):
    - `Error.NoAuthorized`: absent;
    - `X-KDE-DBUS-Restricted-Interfaces`: absent;
    - `Error.NoActiveWindow`: present, in the plugin;
    - `include-decoration` and `include-shadow`: present.
  - So Plasma 6.8 no longer checks the caller.
  - The key stays for Plasma 6.7 and earlier, which enforced it by
    matching `/proc/<pid>/exe` against an absolute `Exec=`. The CMake
    install writes an absolute path, so both user and `/usr` installs
    qualify.
- **#161 confirmed.**
  - `getWindowInfo(s)` is on `org.kde.KWin /KWin`. `libkwin` contains
    `hasTransientParent` and `desktopFile`.
  - The reply's `windowId` is KWin's internal UUID, which a Wayland
    client can't know in advance.
  - A size check can't work: Qt doesn't know the server-side decoration
    and shadow sizes.
  - Gemini's fix is right:
    - verify `windowId` through `getWindowInfo` before reading any
      pixels (KWin replies before streaming);
    - require our PID, desktop file, no transient parent, normal type
      and our caption;
    - otherwise close the pipe unread and fall back;
    - one capture at a time;
    - take the fallback `grab()` at trigger time.
- **#162 confirmed:**
  - Spectacle's blocking `readRawData()` has no timeout and no
    short-read check, so it's not a model to copy;
  - RAII `pipe2(O_CLOEXEC)` ends;
  - bounded waits on every step, with a stop token for teardown;
  - full validation of the raw metadata (type, size and overflow cap,
    a format allow-list, stride, scale, exact byte count).
- **#163 confirmed.** `screenshotSaves()` runs under CTest with the
  user's session bus. A KDE-capable build would call the real KWin and
  capture a live window. The tests need an injected seam, and KWin
  capture off under `offscreen` unless the seam is set, plus the full
  test matrix.
- **#165 confirmed.** KWin captures the last committed buffer. A
  floating rail closed on the same event-loop turn can still be in it,
  so wait for the post-close frame before the call.
- **#166 confirmed:**
  - `Qt6::DBus` must reach every target compiling the new code; the
    plan recommends a separate unit;
  - no synchronous or `QDBusInterface` calls on the GUI thread;
  - the full measurement matrix.
- **#167 agreed:**
  - there's no persistent worker today;
  - `native-resolution` is ignored for window captures on 6.8.4;
  - disk-save failures keep their warning;
  - a mid-flight focus change means KWin briefly renders the other
    window before the check rejects it, but none of it reaches this
    process.


## 2026-12-09, Codex (GPT-6) — decision 30 in the working tree on `4f8743e`

- **#161.** Both well-known KWin names must resolve to one unique
  connection. The capture and `getWindowInfo` calls target that same
  peer. The worker matches the normal window's PID, desktop ID,
  transient flag, type and caption before reading the pipe. It rejects
  implausible sizes at the reported scale. The identity matrix supplied
  decoy bytes before the reply, observed zero reads, and observed the
  reader close across each rejection.
- **#162.** The sender's descriptor is released after queuing; the
  pending Qt D-Bus call can retain its arguments. The worker caps bytes,
  checks declared types, scale, dimensions, format and stride, and
  checks EOF after the exact expected length. Destruction closes the
  pipe during a pending capture reply, an identity query and a stalled
  stream. The tests give those pending phases six-second timeouts and
  require pipe closure within 500 ms. Per-pipe inspection of
  `/proc/self/fd` verifies both ends are released.
- **#163 and #145.** All CTest GUI runs use a private bus with service
  activation directories omitted and a throwaway config. The fake
  ScreenShot2 and KWin interfaces exercise the raw capture protocol
  and identity errors, including success at 150% scale, single flight,
  rejection, no KDE, no service and deadlines. The original
  `screenshotSaves()` is byte-identical to the baseline. Its two
  warning cases pass, and a separate assertion saves from all five
  pages. The nested PID-reuse test inherits the private bus and runs
  its existing process-action case with the screenshot fixture disabled.
- **#164.** The generated desktop file retains its absolute executable
  path and has the compatibility key for Plasma 6.7 and earlier.
- **#165 and #167.** The user approved a correction to the plan and
  handoff. The menu and floating rail close synchronously before the
  fallback `grab()`, which must show the uncovered page. Wayland fences
  the raster repaint with a bounded display sync. The X11 path gives
  the compositor 32 ms after the repaint. The active-window check is
  repeated at capture dispatch. Saved-file and disk-error messages
  are preserved.
- **#166.** Qt D-Bus linkage reaches all eight app, test and benchmark
  targets. D-Bus requests are asynchronous. The identity query and
  pipe reads run on a worker. Paired Release timings and startup/idle
  traffic counts are in `docs/PERFORMANCE.md`.
- **Mutations.** Omitting identity failed the other-PID row, reading
  one byte early failed the zero-read assertion, and removing the
  deadline failed the stalled-pipe row at its test timeout. The copies
  were restored, byte-compared with the working source and the
  original targeted rows passed.
- **Checks.** Warning-clean Release, leak-checked ASan/UBSan and
  no-libudev passed 13/13 CTest suites each. The leak-checked offscreen
  launch, separate 150% success and padded-row checks, and generated
  desktop-file validation passed.

All capture tests used a fake KWin on a private session bus. The
measurement probe runs offscreen, with an independent fake KWin
process for the screenshot trials. The capture code was written
against the pinned interfaces above. The user's installed Plasma
review of the frame and decoration is pending. No new audit findings.

## 2026-12-09, Antigravity (Gemini 4 Neon) — screenshot decoration build audit (decision 30, working tree on `4f8743e`)

Audited Codex's screenshot-decoration build (decision 30, uncommitted working tree on `4f8743e`) against `AGENTS.md` (Performance rules, Startup rule, Reference projects & licensing, Layout, Checks, Legal), `docs/PLAN-SCREENSHOT-DECORATION.md`, `docs/HANDOFF-SCREENSHOT.md` (`git diff 4f8743e -- docs/` contains only the user-approved synchronous close-and-grab trigger-order correction, status line update, and `docs/PERFORMANCE.md` measurements), `AUDIT.md` (`#145`, `#161–#167`, Claude Code's review, Codex's entry), `CHANGELOG.md`, `PLAN.md`, `screenshot.{h,cpp}`, `aboutwindow.{h,cpp}`, `CMakeLists.txt`, `io.github.orlfman.PlatinumTaskManager.desktop.in`, `tests/private-gui-session.sh`, `tests/screenshot-fixture.h`, and `tests/aboutwindow-test.cpp`. Audit only; no production or test code was changed (temporary mutation checks were restored and byte-compared).

### What was verified and how

1. **Privacy and window identity (`#161`):**
   - Traced the full reply-to-save path (`aboutwindow.cpp:1710–1765`, `screenshot.cpp:68–392`). `Capture::request()` resolves both `org.kde.KWin.ScreenShot2` and `org.kde.KWin` via asynchronous `GetNameOwner` (250 ms timeout) and requires both to resolve to the same unique D-Bus connection name (`:1.x`) before dispatching `CaptureActiveWindow` and `getWindowInfo` to that exact unique peer. Read-only live `gdbus call ... GetNameOwner` confirmed both names share unique owner `:1.10` on this Plasma 6.8.4 desktop.
   - Confirmed zero pipe bytes are read before `verifyWindow()` passes every check: `Capture::requestCapture()` validates `imageInfo()` + `windowId` type (`QString`) first, then moves `m_reader` into a `QtConcurrent::run` worker that calls `verifyWindow()` before `readImage()`. `verifyWindow()` rejects null UUIDs, D-Bus errors/timeouts, empty replies, missing fields (older Plasma), or type mismatches via strict `QMetaType::id()` checks (no implicit `QVariant` coercion): `pid` (`Int == getpid()`), `desktopFile` (`QString == "io.github.orlfman.PlatinumTaskManager"`), `hasTransientParent` (`Bool == false`), `type` (`Int == 0`, `NET::Normal`), and `caption` (`QString == m_window.windowTitle()`, matching `main.cpp:88` / `aboutwindow.cpp:1263`).
   - Confirmed fail-closed on every error, timeout, bad metadata, or identity failure: `auto reader = std::move(fd)` closes the read end unread, `QImage` is never allocated before `verifyWindow()` returns `true`, rejected buffers in `readImage()` are freed on return, and zero `qDebug`/`qWarning`/stderr logging of peer metadata exists anywhere in `screenshot.cpp`.
   - Confirmed single-flight gating: `m_screenshotInFlight` rejects overlapping `takeScreenshot()` calls until `saveScreenshot()`'s `QFutureWatcher` finishes; every branch in `Capture` and `Screenshot::capture()` terminates and resets `m_screenshotInFlight = false`.

2. **Never touching the real KWin (`#163`):**
   - `Screenshot::capture()` disables KWin capture whenever `platformName()` is not `"xcb"` or `"wayland*"` unless `testSource != nullptr`.
   - `CMakeLists.txt` wraps all 7 GUI CTest suites (`about-window`, `memory-page`, `process-page`, `process-page-150`, `network-page`, `network-page-150`, `cpu-page`) in `tests/private-gui-session.sh`, which runs `dbus-run-session` against an explicit `bus.conf` with no service activation directories, throwaway `XDG_CONFIG_HOME`/`XDG_CACHE_HOME`/`XDG_RUNTIME_DIR`, and fake `WAYLAND_DISPLAY=ptm-private-tests`.
   - `AboutWindowTest::initTestCase()` enforces `QVERIFY2(ScreenshotFixture::privateBus(), ...)`; proved by running `build/release/about-window-test -platform offscreen decoratedScreenshot:success` directly without the wrapper, which immediately failed at `aboutwindow-test.cpp:390` before running any test.
   - **Live read-only proof during CTest:** ran `dbus-monitor --session --profile` filtered on `org.kde.KWin.ScreenShot2` and `org.kde.KWin.getWindowInfo` on the user's real session bus throughout the entire 13/13 `ctest --test-dir build/release` run (147.42 s) and observed **`USER_BUS_SCREENSHOT_CALLS=0`** (`0` method calls).

3. **Safe reading and lifetime (`#162`):**
   - Verified `pipe2(ends, O_CLOEXEC)`, `O_NONBLOCK` on the read end, and RAII `Fd` on both ends. Disassembled `QDBusConnection::asyncCall`, `QDBusConnectionPrivate::sendWithReplyAsync`, and `QDBusUnixFileDescriptor::takeFileDescriptor` in `/usr/lib/libQt6DBus.so.6` to confirm `QDBusMessagePrivate::toDBusMessage()` serializes and dups the fd synchronously inside `asyncCall()` before returning, so `const Fd queuedWriter(passed.takeFileDescriptor())` safely closes our write-end copy immediately without racing the D-Bus thread.
   - Confirmed bounded waits on every step: `FrameTimeoutMs` (250 ms) / 32 ms X11, `GetNameOwner` (250 ms), `CaptureActiveWindow` (3000 ms), `getWindowInfo` (1000 ms), and `readImage()` (`readTimeoutMs` = 3000 ms shared wall-clock deadline across pixels, padding, and trailing EOF check, sliced into `ReadSlice = 25 ms` `poll()` calls checking `std::stop_token`).
   - Confirmed clean teardown: `~AboutWindow()` resets `m_screenshotCapture` first; `~Capture()` calls `m_stop.request_stop()`, destroys `m_frameCallback`, and destroys child `QObject`s (cancelling pending timers, `QDBusPendingCallWatcher`, and `QFutureWatcher`). Worker lambdas capture all inputs by value (zero dangling pointers/references); in `verifyWindow()`, `std::stop_callback` is declared after `QEventLoop` and therefore destroyed first (blocking if a stop callback is in flight).
   - Confirmed pre-allocation validation: `type == "raw"`, 6 allowed 32-bpp `QImage::Format` values, `0 < w, h <= 16384`, `stride >= 4 * w`, overflow-safe `quint64(stride) * h <= 256 MiB`, finite positive `scale` within `1/120` of DPR, `w + 2 >= client.width() * scale` and `h + 2 >= client.height() * scale`, non-null `QImage`, row-by-row padding drain when `stride > bytesPerLine()`, and exact byte count verified via `read(&excess, 1) == 0`.

4. **Trigger order and clean frame (`#165`):**
   - `openSettingsMenu()` binds `m_screenshotAction` directly to `AboutWindow::takeScreenshot()`, which hides `m_settingsMenu` and calls `closeOverlay()` synchronously, grabs `fallback = grab().toImage()` of the uncovered page in the same action, then invokes `Screenshot::capture()`.
   - Disassembled `QWaylandShmBackingStore::flush()`, `QWaylandWindow::commit(QWaylandBuffer*, QRegion const&)`, and `QWaylandDisplay::flushRequests()` in `/usr/lib/libQt6WaylandClient.so.6` to confirm `m_window.repaint()` commits the SHM buffer synchronously via `wl_surface.commit` and `QWaylandDisplay::flushRequests()` dispatches the default Wayland queue on the GUI thread. `waitForFrame()` then fences with `wl_display_sync` + `wl_display_flush` (250 ms timeout) on Wayland (32 ms on X11) and re-checks `active()` (`isActiveWindow() && handle && handle->isExposed()`) both in `request()` and right before `CaptureActiveWindow` in `requestCapture()`.

5. **Fallback, messages, and `#145` (`#167`):**
   - Confirmed every KWin/verification/read failure falls back silently to the post-close `fallback` image with the unchanged `"Saved screenshot to %1"` message; disk-save failures preserve `QMessageBox::Warning`; `screenshotEveryPage()` triggers Take Screenshot from Settings on all five pages (including Network).

6. **Build, layout, desktop entry, and licensing (`#164`, `#166`):**
   - `CMakeLists.txt` builds `ptm-screenshot` (`STATIC`, `PUBLIC Qt6::DBus`) and links it into all 8 targets compiling `aboutwindow.cpp` (`platinum-task-manager`, `about-window-test`, `cpu-page-test`, `ptm-resize-bench`, `ptm-processes-mockup`, `ptm-network-mockup`, `ptm-memory-mockup`, `ptm-cpu-mockup`). Zero `QDBusInterface` or synchronous GUI-thread D-Bus calls. `ldd build/release/platinum-task-manager` confirms `libwayland-client.so.0` is already pulled in alongside `libQt6WaylandClient.so.6`.
   - `AGENTS.md` Layout updated with `screenshot.{h,cpp}`.
   - `build/release/io.github.orlfman.PlatinumTaskManager.desktop` retains absolute `Exec=/home/pieman/.local/bin/platinum-task-manager`, carries `X-KDE-DBUS-Restricted-Interfaces=org.kde.KWin.ScreenShot2`, and passes `desktop-file-validate`.
   - All new source files and scripts (`screenshot.{h,cpp}`, `tests/private-gui-session.sh`, `tests/screenshot-fixture.h`) carry `SPDX-FileCopyrightText: 2026 orlfman` and `SPDX-License-Identifier: GPL-3.0-or-later`; original implementation using public D-Bus interfaces only, zero GPL-2.0-only code.

7. **Tests and independent mutations:**
   - Verified all 44 `decoratedScreenshot` scenarios (success, padded, non-KDE, desktop-unset, offscreen-default, no-service, all 7 KWin/D-Bus error names, capture/identity/pipe timeouts, malformed type/D-Bus-type/size/byte-cap/stride/scale/format/windowId, short/long reads, full identity rejection matrix priming 16 decoy bytes before reply and asserting `fake.sent > 0`, `fake.readerClosed()`, and `fake.trace.bytes == 0`, re-entry, destruction mid-pipe/mid-capture/mid-identity, inactive, overlay, plus `/proc/self/fd` inode leak checks on every pipe-creating row), `screenshotEveryPage()`, and `QT_SCALE_FACTOR=1.5` runs of `decoratedScreenshot:success` and `decoratedScreenshot:padded` (4/4 passed).
   - Diffed `tests/aboutwindow-test.cpp` against `4f8743e`: zero loosened or modified existing assertions (`screenshotSaves()` byte-identical; only `__wrap_read` wraps `__real_read` with the inert-by-default `screenshotReadTrace` counter).
   - Ran three independent Release mutations on `screenshot.cpp` against `about-window-test` via `tests/private-gui-session.sh`:
     1. Bypassing `verifyWindow()`: `decoratedScreenshot(other-pid)` failed at `aboutwindow-test.cpp:5642` (`'fake.readerClosed()' returned FALSE`).
     2. Reading 1 byte via `::read(reader->get(), ...)` before `verifyWindow()`: `decoratedScreenshot(other-pid)` failed at `aboutwindow-test.cpp:5643` (`Actual: 1, Expected: 0`).
     3. Removing `if (remaining <= 0ms) break;` in `readImage()`: `decoratedScreenshot(stalled-pipe)` timed out and failed at `aboutwindow-test.cpp:5628` (`'message' returned FALSE`, 1638 ms).
     Restored `screenshot.cpp` byte-identical (`sha256=5d329c9e7a1a559d470140589bedb90f3ea10dd904aa8c0cb7bae5ce58406200`), rebuilt `about-window-test`, and confirmed both targeted rows passed (`4 passed, 0 failed`).

8. **Costs (`docs/PERFORMANCE.md` vs raw logs):**
   - Verified every number in `docs/PERFORMANCE.md` against `build/screenshot-decoration/{startup,idle,shot}.{jsonl,bus.log}` via `summarize.py` (exact match across all medians, ranges, and D-Bus counts) and inspected `build-probes.py`, `probe.inc`, `measure.py`, and `monitor.py`.
   - **Assessment:** Startup (`−0.045 ms` wall, `+0.073 ms` GUI CPU, `0` ScreenShot2/identity/GetNameOwner calls) and idle (`+0.0175` / `−0.0207` pp reversing with core swap, `0` D-Bus calls) have zero measurable cost. Fallback path (`−0.730 ms` wall, `−0.044 ms` GUI CPU, `+84 KiB` RSS) is flat. Fake KWin decorated path (`+36.994 ms` wall, `+1.373 ms` GUI CPU, `+20 KiB` peak/after RSS) is real on-demand work: 32 ms of the offscreen wall time is the X11/offscreen compositor timer (Wayland uses `wl_display_sync`), `+1.373 ms` GUI CPU is the clean-frame `repaint()` and async D-Bus dispatch, and flat peak/after RSS confirms the unused image is dropped before PNG encoding and the encoded image drops on completion. Real Plasma compositor capture time awaits desktop review.

### Findings

None (`#168+` not needed). `#161–#167` are verified in the working tree on `4f8743e`.

### Checks & limits

- Clean Release `-Wall -Wextra` build (`-DPTM_BENCHMARKS=ON`): 0 warnings; `ctest --test-dir build/release --output-on-failure`: 13/13 passed (147.42 s) with `0` real-session-bus `ScreenShot2`/`getWindowInfo` calls under `dbus-monitor`.
- Leak-checked ASan/UBSan (`ctest --test-dir build/asan --output-on-failure`): 13/13 passed (152.06 s); LSan used only the single accepted `#4` `QImage::save` suppression (1 allocation, 3056 bytes), zero leaks in our code.
- Clean no-libudev Release `-Wall -Wextra` build (`-DCMAKE_DISABLE_FIND_PACKAGE_PkgConfig=ON`, `PTM_HAVE_LIBUDEV` confirmed absent): 0 warnings; 13/13 passed (146.37 s).
- `desktop-file-validate build/release/io.github.orlfman.PlatinumTaskManager.desktop`: exit 0.
- `pgrep -af "platinum-task-manager|ptm-"`: zero leftover app/benchmark/test processes.
- **Limits:** Sandbox audit only — no live KWin `Capture*` call was made, real Plasma Wayland `wl_display_sync` + KWin render timing and visual inspection of decoration/shadow/post-close frame on the user's desktop remain pending user desktop review, along with user acceptance of the decorated-path cost and closure of `#161–#167`.

## 2026-12-09, Claude Code (Claude Opus 5.5) — review of the screenshot decoration build, and closing #161–#167

Reviewed Codex's build and Gemini's audit in the working tree on
`4f8743e`. **No new findings.**

- **Identity before pixels.** `verifyWindow()` (`screenshot.cpp:120–135`)
  requires exact types and values, with no conversion: our PID, our
  desktop ID, `hasTransientParent` false, type 0 and our caption. It
  runs before `readImage()`, against the same unique D-Bus peer as the
  capture.
- **Extra mutation.** I dropped the `hasTransientParent` condition.
  `decoratedScreenshot(transient)` and `(missing-transient)` failed: the
  pipe wasn't closed unread. Restored and byte-compared. Gemini's three
  mutations (no identity check, reading early, no deadline) cover the
  rest.
- **The real KWin is never touched by tests.** During a full
  `ctest --test-dir build/release` run (13/13, 145.9 s), a read-only
  `dbus-monitor` on the user's real session bus, watching ScreenShot2
  and `getWindowInfo` method calls, recorded **zero** calls. Gemini's run
  recorded the same. The GUI suites run inside
  `tests/private-gui-session.sh`, a private `dbus-daemon` with no
  activation, and `initTestCase()` refuses to run without it.
- **The user-approved trigger-order correction** (close the menu and
  rail, then `grab()`, then the frame fence and capture) is reflected in
  the plan, the handoff and `screenshotSaves()`, which is byte-identical.
- **Costs:**
  - startup and idle unchanged, with zero D-Bus calls;
  - the fallback path flat;
  - the decorated path +37 ms wall with the fake KWin, mostly the 32 ms
    X11 and offscreen frame wait (Wayland uses `wl_display_sync`), and
    +1.4 ms GUI CPU for the clean-frame repaint;
  - RSS flat.

  All on demand, and real work.
- **Closed:** #161–#167 are built and verified.
- **Still needed: the user's desktop check.** The real KWin capture,
  decoration and shadow, and the post-close frame on Plasma Wayland
  have only been exercised against the fake service.

## 2026-12-09, Claude Code (Claude Opus 5.5) — #168, cgroup watch rebuilds on process churn

Reported in a review the user pasted. Verified at `d356572` and
measured. **Valid, but P3, not High.**

### #168 (P3, fixed in the working tree) — `watchCgroups()` rebuilds on every ownership refresh and ignores watch errors

- **What the code does.** In `ProcessCollector::sample()`
  (`procdata.cpp:639–647`), `ownership.dirty` is set by a process
  start or exit, as well as by desktop, cgroup or `refreshOwners`
  changes. Every dirty tick calls `watchCgroups()`
  (`procdata.cpp:353`). That closes the inotify descriptor, opens a new
  one and walks the whole app slice to add every watch again.
- **Why that's waste.** The watches depend on the cgroup tree, not the
  process set. A new scope or service directory is already reported by
  the parent's `IN_CREATE` watch, which sets `cgroupsChanged`.
  Rebuilding on a plain start or exit is avoidable work. By the user's
  cost rule it gets fixed.
- **Measured** (isolated copy of the function, 201 runs on P-core 6, 16
  groups and 33 watches on this desktop):
  - 245 µs thread CPU;
  - 629 µs median wall, 4.17 ms p90. Most of the tail is closing an
    inotify instance that holds watches.

  For comparison, a dirty tick's ownership read costs 0.95–1.45 ms
  wall (`docs/PERFORMANCE.md`, #156).
- **When it costs.**
  - Only on the Processes page, on the worker thread, and only on
    ticks where something changed.
  - An idle desktop saw 0 process-set changes in 30 two-second ticks,
    counted without spawning helpers.
  - Under churn (builds, scripts) every tick pays it. That's about
    +25% CPU on top of the ownership read.
  - The GUI thread isn't involved.
- **Errors (partly valid).** The return values of `inotify_init1()` and
  `inotify_add_watch()` are ignored.
  - The report's "returns false forever" isn't right today. A failed
    setup is retried on the next dirty tick, because the rebuild runs
    on every one.
  - Two real problems:
    - a partial failure (`ENOSPC` at `max_user_watches`, which is
      524,288 here) leaves some groups unwatched, with no sign;
    - once rebuilds are limited to actual cgroup changes, a failed
      setup *would* stay silent until the next one.
  - What's missed is a process moving to another app's scope with no
    start or exit, such as a launcher moving a just-started process
    into `app-….scope` after the first sample. Its row would show the
    old app until the next process-set change.
- **Fix direction.**
  - Rebuild the watches only when needed: the first setup
    (`watch.value < 0`), `cgroupsChanged`, or `refreshOwners`.
    A process start or exit alone only re-reads owners.
  - Track whether the last setup was complete (init and every add
    succeeded).
  - While it isn't complete, treat each tick as cgroup-changed: refresh
    owners and retry the setup, at no more than the page's update
    interval. That's the only fallback that's always correct.
  - Use the same rules as before: tests change on purpose, never
    loosened.
- **Tests.**
  - A churn fixture where processes start and exit with no cgroup
    change: zero watch rebuilds.
  - A new scope directory, and a process moved between scopes with no
    start or exit: owners re-read and the watches rebuilt.
  - An injected `inotify_init1` or `inotify_add_watch` failure through a
    seam: ownership stays correct on later ticks, and the setup is
    retried.
- **Mutation.** Rebuilding on every dirty tick must fail the zero-
  rebuild row. Dropping the incomplete-setup fallback must fail the
  injected-failure row.
- **Cost.** Paired worker CPU and wall on a churn tick, before and
  after, recorded in `docs/PERFORMANCE.md`.

## 2026-12-09, Antigravity (Gemini 4 Neon) — audit of #168 cgroup-watch fix plan (`d356572`)

Audited Claude Code's `#168` fix plan (`AUDIT.md:9383–9454`, plus the expanded plan summary for Codex) against `AGENTS.md` (Performance rules, Checks), `AUDIT.md` (`#155–#156`, `#168`), `docs/PERFORMANCE.md` ("Worker collection and #156"), `procdata.{h,cpp}`, `aboutwindow.cpp:2822–2854`, `systemdata.cpp` (`cgroupApps`, `readAppInventory`, `resolveAppAttribution`, `attributeProcesses`, `readProcessOwners`), `tests/procdata-test.cpp`, Linux kernel `master` source and `Documentation/admin-guide/cgroup-v2.rst`, Qt 6 `QDirIterator`/`QDirListing` source, and read-only live checks on kernel `7.3.8-1-cachyos`. Audit only; no code changed.

### Point-by-point verdicts

1. **Core premise (does the current watch set report every cgroup change affecting ownership?): PARTIALLY TRUE — one real gap (`#169`) plus one walk-race regression (`#170`).**
   - *New scope/service under `app.slice` or a nested `.slice`:* **Reported** for already-watched parents via `vfs_mkdir()` → `fsnotify_mkdir()` (`fs/namei.c:5436`, emitting `FS_CREATE | FS_ISDIR` on parent). However, newly created nested slices suffer a lookahead race during `QDirIterator` rebuilds (`#170`).
   - *Process moved between existing groups with no start or exit (`cgroup.procs` write):* **NOT reported when both source and destination remain populated.** Per `Documentation/admin-guide/cgroup-v2.rst:418–438, 955–966` and `kernel/cgroup/cgroup.c:767–824` (`css_update_populated()`), `cgroup.events` notifies (`cgroup_file_notify(&cgrp->events_file)` at line 818) **only** when `populated` flips `0 ↔ 1` (`if (was_populated == css_is_populated(css)) break;` at line 795). Moving a process between two occupied scopes (or from outside `app.slice` into an already-occupied `app.slice` scope) emits zero `cgroup.events` events and zero directory events. Meanwhile, the migration's `write(2)` to destination `cgroup.procs` runs through `kernfs_file_fops.write_iter = kernfs_fop_write_iter` (`fs/kernfs/file.c:1037`) and `cgroup_procs_write()` (`kernel/cgroup/cgroup.c:5544`), and on `ret > 0`, `vfs_write()` (`fs/read_write.c:601–605`) calls `fsnotify_modify(file)` (`include/linux/fsnotify.h:435–438`), delivering `IN_MODIFY` on destination `cgroup.procs` (while normal forks/exits never call `vfs_write()` on `cgroup.procs`). Adding `group + "/cgroup.procs"` (`IN_MODIFY`) closes moves into any watched `app.slice` group with zero churn wakeups; a move *out* of an occupied `app.slice` scope (with ≥1 sibling remaining) into a non-`app.slice` cgroup remains unwatchable from `app.slice` alone and should be documented as a known limit (`#169`).
   - *Group becoming empty or populated:* **Reported.** `css_update_populated()` calls `cgroup_file_notify(&cgrp->events_file)` (rate-limited at `CGROUP_FILE_NOTIFY_MIN_INTV` = 10 ms via `notify_timer`, `kernel/cgroup/cgroup.c:4803–4833`) → `kernfs_notify_workfn()` (`fs/kernfs/file.c:925–996`) → `fsnotify(FS_MODIFY | FS_EVENT_ON_CHILD, ...)`. Because `watchGroup()` watches `cgroup.events` directly, its inode stays pinned in icache so `ilookup()` at `fs/kernfs/file.c:969` always succeeds.
   - *Group removed and recreated with the same name:* **Reported.** `vfs_rmdir()` → `d_delete_notify()` (`fs/namei.c:5546`) emits `IN_DELETE | IN_ISDIR` on parent and `IN_IGNORED` on the removed inode; `vfs_mkdir()` emits `IN_CREATE | IN_ISDIR` on parent. Full rebuild on `cgroupsChanged` attaches watches to the new inode (including when `app.slice` itself is removed and recreated under `user@<uid>.service`).
   - *Processes outside `app.slice` (`session.slice`, `background.slice`, `user@`, other user slices):* **No gap on systemd; non-systemd interaction caught in `#171`.** In `systemdata.cpp:2356–2534, 1427–1467, 1643–1707`, when `user@<uid>.service` exists (`data.fallback == false`), `readAppInventory()` walks only `app.slice` and `resolveAppAttribution()` assigns owners only to PIDs in `appScopes` or `unmatched` (all under `app.slice`; `resolve()` only traverses outside ancestors' `/proc` PPID/exe, never attributing outside processes). When `user@<uid>.service` does not exist (`data.fallback == true`), attribution uses `/proc` ancestry only and never uses cgroups.
   - *Does the plan lose correctness vs today?* For silent occupied-to-occupied moves, process churn still sets `ownership.dirty = true` and re-reads `readProcessOwners()`, so those do not regress vs today (and adding `cgroup.procs` improves on today). Correctness **would** regress vs today in two places that process-churn rebuilds previously healed by accident: the `QDirIterator` lookahead walk race (`#170`) and unhandled fatal `read()` errors (`#171`).

2. **Rebuild trigger & race window vs incremental watches: NEEDS WATCH-BEFORE-SCAN (`#170`); KEEP FULL REBUILD.**
   - *Window between `IN_CREATE` and the next tick's rebuild walk:* Safe for a full walk (a grandchild created under a new slice before the rebuild runs is discovered by the walk and read by `readProcessOwners()` right after).
   - *Window during the rebuild walk itself:* **Real bug (`#170`).** Qt 6's `QDirIteratorPrivate::advance()` (`qdiriterator.cpp:127–138`) pre-fetches `++it` before `groups.next()` returns the current directory, and `QDirListingPrivate::entryMatches()` (`qdirlisting.cpp:332–377`) pushes and scans each discovered subdirectory immediately — **before** `watchGroup()` calls `inotify_add_watch()` on it. A grandchild created between `readdir(sub)` and `inotify_add_watch(sub)` is missed by both the walk and inotify, and stays unwatched without churn rebuilds. Replacing `QDirIterator` with an explicit-stack `opendir()`/`readdir()` walk in strict **watch-before-scan** order closes the race and also exposes `opendir()`/`readdir()` errors.
   - *Incremental vs full rebuild:* **Keep full rebuild** (with watch-before-scan). After `#168`, rebuilds only run on rare cgroup tree changes or `refreshOwners`, not on idle or process churn. Incremental updates require event parsing, `wd ↔ path` tracking, `IN_IGNORED`/rename bookkeeping, and still need a full-rebuild fallback for `IN_Q_OVERFLOW`/errors, while risking leaked watches on `cgroup.events`/`cgroup.procs` if an fd is kept forever.

3. **Failure handling & bounded retry cost: GAPS FOUND (`#171`).**
   - `inotify_init1()` returns `EMFILE`/`ENFILE`/`ENOMEM`/`EINVAL` (not `ENOSPC`, per `fs/notify/inotify/inotify_user.c:641–705`); `ENOSPC` comes from `inotify_add_watch()` (`inotify_user.c:600–604`). Treating any `< 0` init or non-`ENOENT` `add_watch` error as incomplete is right, **but** on fatal `add_watch` failure the walk should stop immediately and close the partial fd so scarce `max_user_watches` aren't held while incomplete.
   - `ENOENT` rules are underspecified and will cause an **idle-spin regression** (`#171`) on non-systemd systems (`aboutwindow.cpp:2829` always sets `appSlice` even when `user@<uid>.service` does not exist), on idle systemd sessions where `app.slice` was released (`systemdata.cpp:2364`), and when `appSlice` is empty (`tests/procdata-test.cpp:723`), and will break existing `ownershipInvalidation()` (`tests/procdata-test.cpp:784`, which creates no `cgroup.events` files).
   - `IN_Q_OVERFLOW` (`wd = -1, mask = IN_Q_OVERFLOW`, queued in `inotify_user.c:656–661` / `inotify_fsnotify.c:99–106`) produces `count > 0` from `read()`, so `cgroupsChanged()` returns `true` and triggers full rebuild + owner refresh — safe with full rebuild.
   - `read()` errors other than `EAGAIN`/`EWOULDBLOCK` and `EINTR` (or `count == 0`) currently exit `cgroupsChanged()` returning `false` (`procdata.cpp:346–350`), leaving a broken fd silent forever (`#171`).
   - *"Treat each tick as changed while incomplete":* **Correct and bounded** once the `ENOENT` / empty-`appSlice` rules are fixed: no timers, runs only on the Processes page's 2 s tick (or on-demand `ProcessKeep`), zero off-page or hidden work.

4. **Cost & measurements: ISOLATED PROBE SOUND WITH TWO CAVEATS; MEASUREMENT LIST NEEDS EXPANSION (`#172`).**
   - Independent read-only probe on P-core 6 (`7.3.8-1-cachyos`, Release `-O2`, 20 groups / 41 watches, counts/timings only): tight loop (201 runs) measured `305.9 µs` p50 CPU (`7.5 µs`/watch, matching Claude's `245 µs` / 33 watches = `7.4 µs`/watch), `713.7 µs` p50 wall, `4.34 ms` p90 wall; `close()` alone was `423.4 µs` p50 / `3.95 ms` p90 / `5.88 ms` max wall at `11.9 µs` CPU, explained by `fsnotify_destroy_group()` → `fsnotify_wait_marks_destroyed()` → `flush_delayed_work(&reaper_work)` → `synchronize_srcu(&fsnotify_mark_srcu)` (`fs/notify/group.c:76`, `fs/notify/mark.c:79, 508–509, 1177–1199`).
   - Caveats: (a) spaced 50 ms runs (closer to idle `powersave` clocks at 2 s cadence) still hit `469.9 µs` p50 / `4.32 ms` max `close()` wall and rose to `1.30 ms` setup CPU, so the tight-loop `245 µs` CPU is a lower bound; (b) `AUDIT.md:9414–9415` calls this *"+25% CPU on top of the ownership read"*, but `docs/PERFORMANCE.md:5906`'s `0.95–1.45 ms` delta already included `watchCgroups()`.
   - `AUDIT.md:9453–9454` lists only churn-tick CPU/wall; the expanded list (churn, cgroup-change, and unchanged ticks, rebuild counts, zero off-page reads) is close, and needs **p90/p95 wall tails**, **worker allocations/tick** (preserving 3 on unchanged ticks), and **active inotify fd/watch leak counts** (`#172`).

5. **Tests and mutations: GOOD BASE, IMPORTANT ROWS & MUTATIONS MISSING (`#172`).**
   - Planned rows cover churn (0 rebuilds), new scope, move without start/exit, injected init/add_watch failures, and `refreshOwners`. Missing: occupied-to-occupied move via `cgroup.procs` (no `cgroup.events` edit), nested slice + grandchild creation and watch-before-scan order, remove-and-recreate same-name scope, injected `IN_Q_OVERFLOW` and fatal `read()` error, mid-walk `ENOENT` race vs fatal error, idle systemd (missing `app.slice` → later created), non-systemd (missing `user@<uid>.service`, 0 retries) and empty `appSlice`, recovery after transient failure clears, and `/proc/self/fd` leak checks. `AUDIT.md:9450–9452` currently lists only 2 mutations; expand to 3–4 independent mutations including `cgroup.procs` and fatal `read()` error handling.

6. **Sandbox rules: ALL TESTS BUILDABLE VIA TMPDIR + WATCH SEAM; BENCHMARKS NEED EXPLICIT SANDBOX RULE (`#172`).**
   - Every planned and added unit test builds cleanly under all four sandbox rules (no `systemd-run`, no real cgroup creation/moves, no signals to user processes, counts only) using `QTemporaryDir` (real kernel inotify on temp files/dirs for `IN_CREATE`/`IN_DELETE`/`IN_IGNORED`/`IN_MODIFY` on `cgroup.procs` and `cgroup.events`) plus an optional inotify seam on `ProcessPaths` (mirroring `bootTicks`/`rollupClock`) and a `watchRebuilds()` counter (mirroring `ownershipReads()`).
   - For measurements under the sandbox rules: **cgroup-change ticks must run against a tmpdir cgroup mirror** (never creating/moving real `/sys/fs/cgroup` dirs), and **churn ticks must use either a synthetic `/proc` fixture or own pipe-synchronized child processes** (never signaling user processes or invoking `systemd-run`, counts only).

### Findings

- **#169 (P2, fixed in the working tree) — Current watch set misses moves between occupied scopes (`cgroup.events` silent), contradicting the planned move test.**
  - **Evidence:** `kernel/cgroup/cgroup.c:767–824` (`css_update_populated()`) skips `cgroup_file_notify(&cgrp->events_file)` whenever `was_populated == css_is_populated(css)`. Moving a process between two already-populated scopes, or from outside `app.slice` into an already-populated `app.slice` scope, changes neither `cgroup.events` file and triggers no directory events. `procdata.cpp:365–369` does not watch `cgroup.procs`, even though `vfs_write()` (`fs/read_write.c:601–605`) emits `IN_MODIFY` on destination `cgroup.procs` on every successful migration write (and never on fork/exit). All 20 `cgroup.procs` files under `app.slice` are user-readable on this host (61 vs 41 total watches against `max_user_watches = 524,288`).
  - **Suggested plan text:** In `watchGroup()`, add `add(group + u"/cgroup.procs"_s, IN_MODIFY)` alongside `dir` and `cgroup.events`. Keep `cgroup.events` (`IN_MODIFY`) for empty↔populated transitions (including the last process leaving an `app.slice` scope for outside `app.slice`). Test an occupied-to-occupied move by updating `cgroup.procs` without touching `cgroup.events`. Document as a known limit that moving a process *out* of an occupied `app.slice` scope (leaving ≥1 sibling) into a non-`app.slice` cgroup writes only to the outside `cgroup.procs` and is picked up on the next process-set change, desktop change, cgroup event, or page re-entry.

- **#170 (P3, fixed in the working tree) — `QDirIterator` lookahead watches subdirectories after scanning them, creating a missed-grandchild race once churn rebuilds stop.**
  - **Evidence:** `qtbase/src/corelib/io/qdiriterator.cpp:127–138` and `qdirlisting.cpp:332–377` advance `QDirListing` and push/scan each discovered directory before `groups.next()` returns it to `watchGroup()` (`procdata.cpp:372–375`). A grandchild created between `readdir(sub)` and `inotify_add_watch(sub)` emits no `IN_CREATE` and is never watched. `QDirIterator` also silently swallows `opendir()` errors (`EACCES`, `EMFILE`, `ENOMEM`).
  - **Suggested plan text:** Replace `QDirIterator` in `watchCgroups()` with an explicit-stack `opendir()`/`readdir()` walk in strict **watch-before-scan** order (`user@<uid>.service`, then `app.slice`, then for each directory call `watchGroup(dir)` *before* `opendir(dir)`/`readdir(dir)`). Treat `ENOENT` from `opendir()` as a mid-walk race and any other `opendir()`/`readdir()` error as incomplete setup. Keep full rebuild on cgroup changes rather than incremental `wd ↔ path` tracking.

- **#171 (P2, fixed in the working tree) — Incomplete-setup and read-error rules risk an idle-spin regression on non-systemd/idle-systemd/empty-`appSlice` setups, break existing `ownershipInvalidation()`, leave fatal `read()` errors silent, and hold partial watches on `ENOSPC`.**
  - **Evidence:** `aboutwindow.cpp:2829` sets `paths.appSlice` unconditionally (including non-systemd hosts where `user@<uid>.service` never exists and `systemdata.cpp:2366` runs `/proc` fallback, and idle systemd hosts where `app.slice` is released per `systemdata.cpp:2364`). `tests/procdata-test.cpp:723` leaves `appSlice` empty and `tests/procdata-test.cpp:784` omits `cgroup.events`. Marking `ENOENT` on those paths (or empty `appSlice`) incomplete would cause every 2 s steady tick to re-run `readProcessOwners()` (~10k allocs) and rebuild watches, and fail `ownershipInvalidation()` at line 795. Separately, `procdata.cpp:346–350` returns `changed = false` on fatal `read()` errors (anything other than `EAGAIN`/`EWOULDBLOCK`/`EINTR`) or `count == 0`, and continuing after `ENOSPC` holds partial watches while retrying.
  - **Suggested plan text:** Define exact watch completeness and error rules:
    1. `appSlice.isEmpty()` → disabled (`watchComplete = true`, no fd, no retries).
    2. `inotify_init1() < 0` → `watchComplete = false`.
    3. `add(parent)` (`user@<uid>.service`): `ENOENT` → non-systemd fallback, close fd and `watchComplete = true`; any other error → close fd and `watchComplete = false`.
    4. `add(slice)` (`app.slice`, after `parent` watched): `ENOENT` → idle systemd with `app.slice` released (`parent`'s `IN_CREATE` watch covers creation), keep `parent` watch and `watchComplete = true`; any other error → close fd and `watchComplete = false`.
    5. Descendant dirs, `cgroup.events`, `cgroup.procs`, and `opendir()`: `ENOENT` → race (or fixture without `cgroup.events`), continue and stay complete; any other error (`ENOSPC`, `EACCES`, `EMFILE`, `ENOMEM`, etc.) → abort walk immediately, close partial fd, set `watchComplete = false`.
    6. `cgroupsChanged()`: after draining `EINTR`, if `count == 0 || (count < 0 && errno != EAGAIN && errno != EWOULDBLOCK)`, mark `watchComplete = false` and return `true` (keeping `IN_Q_OVERFLOW` handled via `count > 0` → full rebuild).
    7. Keep a cancellation-safe `bool rebuildWatches` flag on `Ownership` (set on initial setup when `!appSlice.isEmpty()`, `cgroupsChanged`, `refreshOwners`, or `!watchComplete`) and run `watchCgroups()` before `readProcessOwners()`.

- **#172 (P3, fixed in the working tree) — Measurement caveats/matrix, missing test rows & mutations, sandbox-safe benchmark rule, and minor `inotify_init1` errno wording.**
  - **Evidence:** `AUDIT.md:9414–9415` states "+25% CPU on top of" `docs/PERFORMANCE.md:5906`'s `0.95–1.45 ms` delta (which already included `watchCgroups()`); `AUDIT.md:9453–9454` lists only churn-tick medians (omitting p90/p95 SRCU wall tails, cgroup-change and unchanged ticks, worker allocations/tick, rebuild counts, fd/watch leak checks, and zero off-page reads); `AUDIT.md:9442–9452` omits tests for occupied-scope moves via `cgroup.procs`, nested-slice watch-before-scan, remove+recreate same-name scope, `IN_Q_OVERFLOW`, fatal `read()` errors, mid-walk `ENOENT` vs fatal errors, idle/non-systemd/empty-`appSlice` zero-retry cases, post-failure recovery, and `/proc/self/fd` leak checks, and lists only 2 mutations; and `inotify_init1()` returns `EMFILE`/`ENFILE`/`ENOMEM`/`EINVAL`, not `ENOSPC`.
  - **Suggested plan text:** Expand the measurement section to record paired before/after median + p90/p95 wall, worker CPU, worker allocations/tick, rebuild counts, and active inotify fd/watch counts across churn, cgroup-change, and unchanged ticks plus zero off-page reads — using a tmpdir cgroup mirror for cgroup-change ticks and either a synthetic `/proc` fixture or own pipe-synchronized children for churn ticks under the sandbox rules. Add the missing fixture rows above via `QTemporaryDir` + a `ProcessPaths` inotify seam + `watchRebuilds()`, and require 3–4 independent mutations (rebuilding on every dirty tick, dropping incomplete-setup fallback, dropping `cgroup.procs` watch, and dropping fatal `read()` error handling).

### Checks & limits

- Read `AGENTS.md`, `AUDIT.md` (`#155–#156`, `#168`), `docs/PERFORMANCE.md` ("Worker collection and #156"), `procdata.{h,cpp}`, `aboutwindow.cpp`, `systemdata.cpp`, `tests/procdata-test.cpp`; verified kernel `master` (`Documentation/admin-guide/cgroup-v2.rst`, `kernel/cgroup/cgroup.c`, `fs/kernfs/file.c`, `fs/read_write.c`, `include/linux/fsnotify.h`, `fs/namei.c`, `fs/notify/inotify/{inotify_user,inotify_fsnotify}.c`, `fs/notify/{group,mark}.c`), Qt 6 `qdiriterator.cpp`/`qdirlisting.cpp`, and local `man 7 inotify` / `man 2 inotify_init1` / `man 2 inotify_add_watch`.
- Read-only live checks on `7.3.8-1-cachyos` (counts/timings only, zero real cgroups created/moved, zero `systemd-run`, zero signals, zero process details): `/proc/sys/fs/inotify/{max_user_watches=524288, max_user_instances=1024, max_queued_events=16384}`, `app.slice` = 20 groups (19 subdirs, max depth 2), 20 `cgroup.events`, 20 readable `cgroup.procs`, and Release `-O2` P-core 6 `watchCgroups` micro-probe (tight 201 runs + spaced 50 ms 25 runs).
- **Limits:** Plan audit only — no production or test code was modified, built, or committed, and live `cgroup.procs` migration notification was verified from kernel source (`vfs_write()` → `fsnotify_modify()`) rather than by mutating real cgroups under the sandbox rules.

## 2026-12-09, Claude Code (Claude Opus 5.5) — review of Gemini's #168 plan audit, and the revised plan

Reviewed Gemini's plan audit on `d356572`. All four findings hold. One
severity changes.

- **#169 (P2, accepted).**
  - By the kernel source Gemini cites, `cgroup.events` only fires when a
    group flips between empty and populated. So a move between two
    occupied scopes is silent to today's watch set.
  - My planned "moved with no start or exit" test would have failed
    against my own plan. Today's code misses the same move too, unless
    churn happens to follow.
  - Watching `cgroup.procs` for `IN_MODIFY` catches the migration
    write. Forks and exits never write it, so it adds no churn wakeups.
  - Not tested live: that would mean moving a real cgroup, which the
    sandbox rules forbid. The fixture test models the event with a
    file write.
  - The remaining limit is a move out of an occupied scope to outside
    `app.slice`. It's caught on the next process change, cgroup event or
    page re-entry, and is documented rather than fixed.
- **#170 (confirmed, lowered to P3).**
  - Reproduced on Qt 6.12.1. A directory created inside `a/` and `b/`
    right after `QDirIterator::next()` returned them was never listed,
    because Qt had already read them.
  - With today's order (watch after the iterator returns the path), a
    grandchild created in that window is missed by both the walk and
    the watch.
  - Lowered to P3: it needs a nested group created in a microsecond
    window during a rebuild. It only affects later event-driven moves,
    because the owner read itself reads the tree fresh.
  - Watch-before-scan with `opendir()`/`readdir()` is the right fix, and
    it also exposes errors `QDirIterator` swallows.
- **#171 (P2, accepted).** Confirmed in the code:
  - `aboutwindow.cpp:2829` sets `appSlice` even where
    `user@<uid>.service` doesn't exist;
  - `tests/procdata-test.cpp:723` leaves it empty;
  - the `ownershipInvalidation()` fixture (`:784`) writes `cgroup.procs`
    but no `cgroup.events`.

  So my "ENOENT mid-walk is a race" rule was too vague. Read strictly,
  any missing root path would mark the setup incomplete. That would
  re-read owners on every tick on non-systemd and idle systems. Taking
  Gemini's exact rules.
- **#172 (P3, accepted).**
  - My "+25% on top of the ownership read" was wrong. The
    0.95–1.45 ms refresh delta in `docs/PERFORMANCE.md` already included
    `watchCgroups()`. The rebuild is a share of that tick, not extra.
  - `ENOSPC` comes from `inotify_add_watch`, not `inotify_init1`. The
    wider measurement and test matrix are adopted below.

### Revised #168 plan (replaces "Fix direction", "Tests", "Mutation" and "Cost" in the #168 entry; covers #168–#172)

1. **When to rebuild.** Keep a `rebuildWatches` flag on `Ownership`.
   Set it on:
   - the first setup, when `appSlice` isn't empty;
   - `cgroupsChanged`;
   - `refreshOwners`;
   - an incomplete previous setup.

   Run `watchCgroups()` before `readProcessOwners()`, only when the
   flag is set. A plain process start or exit re-reads owners but never
   rebuilds. Keep the full rebuild; no incremental `wd` tracking.
2. **What to watch, in each group:**
   - the directory: `IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO
     | IN_ONLYDIR`;
   - `cgroup.events`: `IN_MODIFY`;
   - `cgroup.procs`: `IN_MODIFY` (#169).

   Also keep the directory watch on the `user@<uid>.service` parent.
3. **The walk (#170).**
   - Use an explicit stack with `opendir()`/`readdir()`, in strict
     watch-before-scan order: watch a directory, then read it.
   - Skip symlinks and `.`/`..`, and use `O_CLOEXEC` and
     `O_DIRECTORY`.
   - No `QDirIterator`.
4. **Errors (#171), exactly:**
   1. An empty `appSlice` disables watching: complete, no fd, no
      retries.
   2. `inotify_init1() < 0` → incomplete.
   3. The `user@<uid>.service` parent:
      - `ENOENT` means non-systemd: close the fd, and the setup is
        complete, with no retries. Ownership falls back to the
        `/proc` path as today.
      - Any other error: close the fd → incomplete.
   4. `app.slice` itself:
      - `ENOENT` means an idle systemd session: keep the parent watch,
        whose `IN_CREATE` covers it coming back → complete.
      - Any other error: close the fd → incomplete.
   5. Descendant directories, `cgroup.events`, `cgroup.procs`,
      `opendir()` and `readdir()`:
      - `ENOENT` is a race (or a fixture without the file): continue,
        still complete.
      - Any other error (`ENOSPC`, `EACCES`, `EMFILE`, `ENOMEM`…): stop
        the walk, close the partial fd → incomplete.
   6. `cgroupsChanged()`, after handling `EINTR`:
      - `count == 0`, or an error other than `EAGAIN`/`EWOULDBLOCK` →
        incomplete, and return true;
      - `IN_Q_OVERFLOW` already reads as a change → full rebuild.
   7. While incomplete, every Processes tick refreshes owners and
      retries. That means no timer, no off-page work, and nothing
      outside the page's own update interval.
5. **Tests.** Tests change on purpose and are never loosened. Use
   `QTemporaryDir` with real inotify, an inotify seam on `ProcessPaths`
   and a `watchRebuilds()` counter. Rows:
   - **Churn:** several ticks with processes starting and exiting →
     owners re-read, zero rebuilds.
   - **New scope:** a new scope directory → owners and watches refresh.
   - **Nested slice:** watch-before-scan order checked through the seam.
   - **Same-name scope:** a scope removed and recreated under the same
     name.
   - **Occupied-to-occupied move:** `cgroup.procs` written, with no
     `cgroup.events` change → owner updates (#169).
   - **Injected failures:**
     - `inotify_init1`;
     - a fatal `add_watch` (`ENOSPC`), with the partial fd closed;
     - a fatal `opendir`;
     - recovery once the injection stops.
   - **Mid-walk `ENOENT`:** stays complete.
   - **`IN_Q_OVERFLOW`, and a fatal `read()` error:** both lead to a
     rebuild.
   - **Zero-retry cases**, with no per-tick owner re-read:
     - non-systemd (no `user@<uid>.service`);
     - idle systemd (no `app.slice`), then `app.slice` created → picked
       up;
     - an empty `appSlice`.
   - **`refreshOwners`:** still forces a rebuild.
   - **Leaks:** checked in `/proc/self/fd`.
   - **Existing tests:** `ownershipInvalidation()` unchanged and
     passing.
6. **Mutations.** Show each failing, then restore and byte-compare:
   - rebuild on every dirty tick, and the churn row fails;
   - drop the incomplete fallback, and the injected-failure row fails;
   - drop the `cgroup.procs` watch, and the occupied-move row fails;
   - ignore fatal `read()` errors, and the read-error row fails;
   - mark root `ENOENT` incomplete, and the non-systemd row fails.
7. **Cost.** Paired Release runs against `d356572`, pinned to one P-core,
   for churn, cgroup-change and unchanged ticks. For each, record:
   - median and p90/p95 wall;
   - worker CPU;
   - worker allocations per tick, with 3 kept on unchanged ticks;
   - rebuild counts;
   - inotify fd and watch counts.

   Also confirm zero off-page Processes reads. Under the sandbox rules,
   use a temporary-directory cgroup mirror for cgroup-change ticks, and
   a synthetic `/proc` or the test's own pipe-synchronized children for
   churn.

## 2026-12-09, Codex (GPT-6) — #168–#172 fixed in the working tree on `d356572`

- #168 decouples ownership refresh from watch rebuilds. The collector
  rebuilds before the owner read on first setup, a cgroup event, explicit
  refresh, or an incomplete prior setup. Process churn and desktop file
  edits refresh owners using the existing watches.
- #169 adds `IN_MODIFY` on `cgroup.procs`, including for moves between
  populated scopes. A process moving out of an occupied scope to
  outside `app.slice` can keep its old owner until the next process
  change, cgroup event or page re-entry.
- #170 uses a stack and watches each directory before scanning it.
  The directory walk skips symlinks and keeps one directory stream open.
- #171 treats an empty path as disabled, a missing user manager as
  non-systemd, and a missing app slice as idle with the parent watched.
  Descendant and file `ENOENT` races leave the setup complete. Fatal
  setup errors close partial watches and retry with a fresh owner read
  on the next Processes tick. Overflow, EOF and fatal errors while
  draining inotify trigger a full rebuild on the current tick.
- #172 adds temporary-tree tests with real inotify, injected syscall
  results and descriptor/watch counts from `/proc/self/fd` and
  `/proc/self/fdinfo`. The existing `ownershipInvalidation()`
  test is byte-identical to `d356572`. All 61 ProcessDataTest cases
  passed. Paired Release measurement details are in
  [Performance](docs/PERFORMANCE.md#2026-12-09-codex-gpt-6--processes-cgroup-ownership-watches-168172).

| Independent Release mutation | Failing row and result |
| --- | --- |
| Rebuild on every dirty tick | `ownershipChurn` reported 2 rebuilds instead of 1 after the first start. |
| Drop incomplete retry | `ownershipSetupFailures:add-enospc` left PID 22's owner empty. |
| Drop the `cgroup.procs` watch | `ownershipOccupiedMove` left PID 21 attributed to Editor. |
| Ignore fatal `read()` errors | `ownershipReadEvents:read-error` reported 1 owner read instead of 2. |
| Mark missing user manager incomplete | `ownershipNoRetry:non-systemd` reported 2 owner reads instead of 1. |

The scratch copy was restored and byte-compared to the working source
after each mutation. Tests stayed byte-identical throughout. Logs are
under `build/cgroup-watch/mutations/`.

Release with `-Wall -Wextra` built without warnings. Release,
leak-checked ASan/UBSan and no-libudev passed 13/13 CTest suites each.
The sanitizer offscreen launch used a synthetic process and cgroup root,
private D-Bus and throwaway config, then exited normally. The generated
desktop file passed validation. The paired off-page fixture counted zero
Processes walks. Migration tests used a temporary mirror. Desktop
verification in the user's regular session remains pending.

## 2026-12-09, Antigravity (Gemini 4 Neon) — verification audit of #168–#172 fix (working tree on `d356572`)

Audited Codex's `#168–#172` implementation in the uncommitted working tree on `d356572` (`procdata.{h,cpp}`, `tests/procdata-test.cpp`, `docs/PERFORMANCE.md`, `CHANGELOG.md`, `AUDIT.md`, `PLAN.md`, and `build/cgroup-watch/` raw logs and harness). Audit only; no production or test code was modified (temporary mutations were restored byte-identically).

### What was verified and how

1. **Decoupled rebuilds & cancellation safety (`#168`):**
   - Verified `ProcessCollector::Ownership::rebuildWatches` (`procdata.cpp:341–343, 719–732`) is initialized to `!m_paths.appSlice.isEmpty()`, set on `cgroupsChanged`, `refreshOwners && !m_paths.appSlice.isEmpty()`, or `!ownership.watchCgroups(m_paths)`, and cleared only when `watchCgroups()` returns `true`.
   - Confirmed `watchCgroups()` runs before `readProcessOwners()` (`procdata.cpp:731–767`) so changes prior to watch installation are read immediately and changes afterward are queued on the new fd. Plain process start/exit and desktop-file edits refresh owners without rebuilding watches. If `stop.stop_requested()` cancels before line 776, `ownership.dirty` stays `true` and `rebuildWatches` stays accurate.

2. **`cgroup.procs` migration watches (`#169`):**
   - Confirmed `watchGroups()` (`procdata.cpp:404–411`) adds `IN_MODIFY` on both `/cgroup.events` and `/cgroup.procs` (reusing `group`'s `QByteArray` via `append`/`chop` with zero extra path allocations).
   - Confirmed the residual limit (moving out of an occupied `app.slice` scope leaving ≥1 sibling into a non-`app.slice` cgroup) is documented in `AUDIT.md` and `docs/PERFORMANCE.md`.

3. **Watch-before-scan directory walk (`#170`):**
   - Confirmed `QDirIterator` is removed and replaced by `watchGroups()` (`procdata.cpp:394–454`): explicit `QList<QByteArray>` stack, one `DIR *` open at a time, strict watch-before-scan order (`parent` → `root` → `watchFile` → `opendir`/`readdir` → `add(child)` before pushing `child`), `.`/`..` and symlink skipping (`DT_DIR` with `DT_UNKNOWN` → `fstatat(..., AT_SYMLINK_NOFOLLOW)` fallback), `errno = 0` before each `readdir()`, and non-`ENOENT` errors from `opendir()`, `readdir()`, and `fstatat()` returning `false`.

4. **Completeness, error handling, and fd lifetime (`#171`):**
   - Verified every branch in `watchCgroups()` (`procdata.cpp:364–392`) and `cgroupsChanged()` (`procdata.cpp:345–362`):
     - Empty `appSlice`: disabled (`rebuildWatches = false`, `watch.value = -1`, 0 fds, 0 retries).
     - `inotify_init1() < 0`: returns `false` (`rebuildWatches = true`).
     - `parent` (`user@<uid>.service`) `ENOENT`: RAII `Fd next` closes unused fd, returns `true` (non-systemd, 0 fds, 0 retries); non-`ENOENT` closes `next`, returns `false`.
     - `app.slice` `ENOENT`: keeps watched `parent` fd (`watch.value = next`), returns `true` (idle systemd, picks up returning `app.slice`); non-`ENOENT` closes `next`, returns `false`.
     - Descendant dirs/files/`opendir`/`readdir`/`fstatat`: `ENOENT` continues complete; any other error (`ENOSPC`, `EACCES`, `EIO`, etc.) aborts immediately and `~Fd()` releases all partial watches.
     - `cgroupsChanged()`: loops on `count > 0 || (count < 0 && errno == EINTR)`; treats `count == 0` (EOF) or any `errno` other than `EAGAIN`/`EWOULDBLOCK` as fatal (`rebuildWatches = true; return true;`); `IN_Q_OVERFLOW` returns `count > 0` → full rebuild.

5. **Scope, tests, sandbox compliance, and 5 independent Release mutations (`#172`):**
   - Scope clean: only `procdata.{h,cpp}`, `tests/procdata-test.cpp`, `docs/PERFORMANCE.md`, `CHANGELOG.md`, and `AUDIT.md` changed; SPDX headers intact; `PLAN.md` Claims clear.
   - `git diff -U0 tests/procdata-test.cpp`: zero loosened assertions; existing `ownershipInvalidation()` (`tests/procdata-test.cpp:918–949`) is byte-identical to `d356572` and passes without `cgroup.events`.
   - Verified all 20 new `ProcessDataTest` cases (61/61 passing): churn (0 rebuilds), new/recreated same-name scopes + `/proc/self/fd` & `fdinfo` leak checks, nested slice + symlink skip + watch-before-scan + `FD_CLOEXEC`/`O_DIRECTORY`, occupied-to-occupied move (silent `mmap` update on source `cgroup.procs` confirming only destination `IN_MODIFY` fires, zero `cgroup.events` change), all 6 setup failures (`init`, `add-enospc` verifying closed `EBADF` partial fd, `open-dir`, `read-dir`, `parent`, `slice`) + recovery, mid-walk `ENOENT`, `overflow`/`read-error`/`eof` with `EINTR`, `disabled`/`non-systemd`/`idle-systemd` zero-retry + returning `app.slice`, and desktop edit vs `refreshOwners`. Sandbox-clean (temporary trees and `ProcessPaths::CgroupWatchOps` seam only; zero `systemd-run`, real cgroup edits, or signals).
   - Ran all 5 independent Release mutations on `procdata.cpp` against `process-data-test`:
     1. Rebuild on every dirty tick → `ownershipChurn` failed at `procdata-test.cpp:967` (`Actual: 2, Expected: 1`).
     2. Drop incomplete retry → `ownershipSetupFailures(add-enospc)` & `(init)` failed at `procdata-test.cpp:1119` (`Actual: "", Expected: "editor"`).
     3. Drop `cgroup.procs` watch → `ownershipOccupiedMove` failed at `procdata-test.cpp:1065` (`Actual: "editor", Expected: "viewer"`).
     4. Ignore fatal `read()` errors → `ownershipReadEvents(read-error)` & `(eof)` failed at `procdata-test.cpp:1185` (`Actual: 1, Expected: 2`).
     5. Mark missing user manager incomplete → `ownershipNoRetry(non-systemd)` failed at `procdata-test.cpp:1224` (`Actual: 2, Expected: 1`).
     Restored `procdata.cpp` byte-identically (`sha256=0735ac5c0502bb78e5381261640f7a77d97c6587cf224a6d7002978a6c805178`), rebuilt, and confirmed `ProcessDataTest` 61/61 passed (`0 failed, 0 skipped`).

6. **Performance logs & independent spot-check:**
   - Independently recomputed all pooled medians, p90/p95 wall, CPU, allocation means, rebuild sums, and inotify fd/watch sets directly from all 16 raw CSVs in `build/cgroup-watch/pairs/` (1,600 ticks × 3 modes × 2 builds): exact match with every entry in `docs/PERFORMANCE.md` and `build/cgroup-watch/paired-results.log`.
   - Independent 20-tick P-core 6 spot-check (`measure-base` vs `measure-fixed`, tmpdir mirror): unchanged `312.3 → 313.4 µs` wall (`3.0` allocs, `0` rebuilds), churn `942.4 → 473.5 µs` wall / `545.8 → 472.3 µs` CPU (`2531.5 → 2028.5` allocs, `20 → 0` rebuilds), cgroup change `1053.6 → 1000.8 µs` wall / `546.6 → 547.3 µs` CPU (`2574.0 → 2115.0` allocs, `20` rebuilds, `1 / 49–52` fds/watches).
   - Verified `base-off-page.log` and `fixed-off-page.log` (`AboutWindowTest::processSampling()` passed 3/3 on both builds, confirming zero off-page Processes walks).
   - Cost verdict: churn ticks drop `−513.35 µs` median wall (`4,375 → 476 µs` p90, `4,943 → 481 µs` p95), `−75.45 µs` worker CPU, `−503` allocations/tick, and `0` rebuilds; unchanged ticks stay flat (`+0.16 µs` wall, `3` allocations/tick); rare cgroup-change ticks trade `+5.25 µs` median CPU / `+8.97 µs` median wall for 16–17 new `cgroup.procs` migration watches while cutting `459` allocations/tick and `−37 µs` p95 wall.

### Findings

None (`#173+` not needed). `#168–#172` are verified in the working tree on `d356572`.

### Checks & limits

- Warning-clean Release `-Wall -Wextra` build (`build/release`): 0 warnings; `ctest --test-dir build/release --output-on-failure`: 13/13 passed (147.00 s); `desktop-file-validate build/release/io.github.orlfman.PlatinumTaskManager.desktop`: exit 0.
- Warning-clean leak-checked ASan/UBSan (`build/asan`, leak checking enabled): 0 warnings; `ctest --test-dir build/asan --output-on-failure`: 13/13 passed (155.29 s), zero leaks in our code.
- Warning-clean no-libudev Release (`build/cgroup-watch/no-udev`): 0 warnings; `ctest --test-dir build/cgroup-watch/no-udev --output-on-failure`: 13/13 passed (147.67 s).
- `pgrep -af "platinum-task-manager|ptm-"`: zero leftover processes.
- **Limits:** Sandbox audit only — migration detection and benchmarks used temporary directory mirrors (`QTemporaryDir`) rather than creating/moving real `/sys/fs/cgroup` scopes; regular desktop review and `#168–#172` closure/commit remain pending.

## 2026-12-09, Claude Code (Claude Opus 5.5) — review of the #168–#172 fix, and closing them

Reviewed Codex's fix and Gemini's audit in the working tree on
`d356572`. **No new findings.**

- **Code.** `procdata.cpp:345–454` and `:717–733` follow the revised
  plan exactly:
  - watches are rebuilt only when `rebuildWatches` is set, and before
    the owner read, so nothing changed during a rebuild goes unread;
  - `cgroup.procs` is watched;
  - the walk is an explicit-stack, watch-before-scan
    `opendir()`/`readdir()`;
  - the `ENOENT` and error rules match point by point;
  - while incomplete, `dirty` is forced every tick and the rebuild
    retried.
- **Two extra mutations of my own**, each restored and byte-compared:
  - treating a missing `app.slice` as a failure fails
    `ownershipNoRetry(idle-systemd)`;
  - watching a directory after opening it fails
    `ownershipNestedWatchBeforeScan` and `ownershipMidWalkEnoent`.

  Codex's and Gemini's five mutations cover the rest.
- **Tests.** `git diff tests/procdata-test.cpp` removes no existing
  line. Release with `-Wall -Wextra` has no warnings, and
  `ctest --test-dir build/release` passes 13/13 (147.4 s). No stray
  processes are left.
- **Cost.** Gemini recomputed these from the raw logs.
  - Churn ticks: 513 µs less median wall, p90 down from 4.4 to 0.48 ms,
    503 fewer allocations, and zero rebuilds.
  - Unchanged ticks: flat.
  - Cgroup-change ticks: about +5 µs CPU for the extra `cgroup.procs`
    watches. That's real work, accepted.
- **Closed:** #168–#172.
- **Not tested live:** real cgroup moves, which the sandbox rules
  forbid. The fixtures model the events with file writes.

## 2026-12-09, Claude Code (Claude Opus 5.5) — #173, copyable `Fd` in `procdata.cpp`

Reported in a review the user pasted. Verified at `43d7ac6`. **Valid as
hardening. P3, not High: nothing copies it today.**

### #173 (P3, fixed in the working tree) — `procdata.cpp`'s `Fd` closes on destruction but can still be copied

- **The type.** `procdata.cpp:40–43` is an aggregate
  `struct Fd { int value; ~Fd() { … ::close(value); } }`. Its copy
  constructor and copy assignment are implicitly generated. A copy
  would close the same descriptor twice, and the second `close()` could
  hit an unrelated descriptor that another thread opened in between.
  `Ownership` holds one (`watch`), so `Ownership` is copyable too.
- **No copy exists today.** I temporarily added an `explicit Fd(int)`
  constructor (deleting the copy operations stops it being an
  aggregate) and deleted both copy operations. The whole Release build,
  all 23 targets, compiled with **zero errors**. Restored and
  byte-compared.
- **The other descriptor types are already safe:**
  - `About::Detail::Fd` (`samplefile_p.h:29`) has move operations and
    `reset()`;
  - `About::Screenshot::Fd` (`screenshot.cpp:44`) declares a move
    constructor, so copying is implicitly deleted;
  - `ProcessHandle` (`appcontrol.cpp:68`) deletes both copy operations.

  They live in different namespaces (the two `.cpp` ones in anonymous
  namespaces), so there's no ODR clash.
- **"Manual close in `watchCgroups`."** `::close(std::exchange(watch.value, -1))`
  at `procdata.cpp:368` is correct today. A `reset()` would only tidy
  it.
- **Fix direction.**
  - Replace `procdata.cpp`'s `Fd` with `About::Detail::Fd` from
    `samplefile_p.h` if it can be included without dragging in
    unrelated code. Otherwise, give the local type the same shape:
    `explicit Fd(int = -1)`, deleted copy operations, move operations,
    `reset(int = -1)` and `release()`.
  - Use `watch.reset()` in `watchCgroups()`, and `watch = std::move(next)`
    in place of the two `std::exchange` lines.
  - Behaviour is unchanged. Keep every existing test as it is, and add
    a `static_assert` that the type isn't copyable but is movable.
- **Check.** Release `-Wall -Wextra` with no warnings, then Release,
  ASan/UBSan and no-libudev CTest. No performance change is expected,
  and none needs measuring.

## 2026-12-09, Antigravity (Gemini 4 Neon) — plan audit of #173 (`procdata.cpp` `Fd` hardening, `43d7ac6`)

Audited Claude Code's `#173` fix plan (`AUDIT.md:9810–9852`) against `43d7ac6` (`procdata.{h,cpp}`, `samplefile_p.h`, `screenshot.cpp`, `appcontrol.cpp`, `systemdata.{h,cpp}`, `cpudata.{h,cpp}`, `memdata.{h,cpp}`, `memreaders_p.h`, `netdata.{h,cpp}`, `netlink_p.h`, `CMakeLists.txt`, `tests/`, `tools/`, and `AGENTS.md`). Audit only; no production or test code was modified (temporary compile check restored byte-identically).

### Verdicts by point

1. **Premise & codebase-wide copyable-handle sweep — premise confirmed (P3 hardening, not a live bug); one test-only copyable descriptor holder missed (`#176`):**
   - **Reproduced Claude's compile check:** Temporarily added `explicit Fd(int v = -1) : value(v) {}`, `Fd(const Fd &) = delete;`, and `Fd &operator=(const Fd &) = delete;` to `procdata.cpp:40–43` and ran `cmake --build build/release` (`CMAKE_BUILD_TYPE=Release`, `BUILD_TESTING=ON`, `PTM_BENCHMARKS=ON`). All 23 Ninja steps (automoc, `procdata.cpp.o`, `libabout-system-data.a`, and all 20 dependent test/bench/app executables; 23 binary targets total in CMake including `libptm-screenshot.a` and `libplatinum-task-manager-tasks.so`) compiled and linked with **zero errors and zero warnings**. Restored `procdata.cpp` byte-identically (`cmp -s` clean, `sha256=0735ac5c0502bb78e5381261640f7a77d97c6587cf224a6d7002978a6c805178`) and rebuilt `build/release`.
   - **`ProcessCollector::Ownership`:** Incomplete pimpl struct in `procdata.h:137–138` held only via `std::unique_ptr<Ownership> m_ownership`, defined only in `procdata.cpp:333–455`. Never copied today, though copyable today via `Fd watch`.
   - **Codebase-wide sweep (structs, lambdas, containers, `std::function`, `std::unique_ptr` deleters):**
     - *Production code — all other descriptor/resource-closing types are non-copyable:*
       - `About::Detail::Fd` (`samplefile_p.h:29–46`): user-declared move ctor/assign implicitly delete copy ops; makes `SampleFile`, `MemoryReaders::Files`, `CpuCollector::Data::{Cpu,Temperature,RaplPackage}`, `MemoryPageCollector::State::DimmSensor`, `KernelTransport`, `AdapterFiles`, and `NetworkCollector::State` non-copyable (and stored in `std::vector`, not `QList`/`QHash`).
       - `About::Screenshot::Fd` (`screenshot.cpp:44–59`): user-declared move ctor implicitly deletes copy ops and move assign.
       - `About::(anonymous)::ProcessHandle` (`appcontrol.cpp:68–93`): explicitly deletes both copy ops (pidfds, proc dir fds, status fds, unix sockets); makes `Target` and `PreparedProcess` non-copyable.
       - `About::MemoryCollector` (`systemdata.h:136–275`, `systemdata.cpp:2128–2136`): closes `m_procStatFd` and `m_desktopWatchFd` (inotify fd) in destructor; explicitly deletes both copy ops (`systemdata.h:148–149`), plus holds `std::mutex` and `std::unique_ptr<MemoryReaders>`.
       - `About::Screenshot::Capture` (`screenshot.cpp:200–377`): destroys `wl_callback *m_frameCallback` and holds `std::unique_ptr<Fd> m_reader`; inherits `QObject` (`Q_DISABLE_COPY`). The `QtConcurrent::run` lambda (`screenshot.cpp:346`) move-captures `std::unique_ptr<Fd>` (`fd = std::move(m_reader)`), making it move-only.
       - `std::unique_ptr<DIR, decltype(closeDir/closeDirectory)>` (`procdata.cpp:415–416, 518–519`) and `std::unique_ptr<udev/udev_device, ...>` (`memdata.cpp:266, 268`, `netdata.cpp:288, 316`): `std::unique_ptr` deletes copy operations regardless of deleter copyability.
       - `std::function` / `QList` / `QHash`: audited all occurrences; none store a copyable descriptor-closing object (only `std::shared_ptr<MemoryCollector>` at `appcontrol.cpp:424`, stateless lambdas, or non-owning `int` maps in test fixtures).
     - *Test code — one copy-constructible descriptor holder found (`#176`):*
       - `NetworkEventTransport` (`tests/aboutwindow-test.cpp:95–140`, inherits `FakeTransport` : `NetworkTransport`): opens an `eventfd` into `int m_fd = -1` and closes it in `~NetworkEventTransport() override { close(); }`. Its `int &` reference members implicitly delete copy assignment, **but copy construction remains implicitly defaulted** (`std::is_copy_constructible_v<NetworkEventTransport> == true`). Only ever created via `std::make_unique` (`tests/aboutwindow-test.cpp:786`), so not a live bug.
       - All test `qScopeGuard` descriptor-closing lambdas (`tests/aboutwindow-test.cpp:1707, 2930, 3440`, `tests/procdata-test.cpp:896`, `tests/systemdata-test.cpp:692, 933, 1938, 2312, 2315`) are held inside `QScopeGuard`, which uses `Q_DISABLE_COPY(QScopeGuard)` (`/usr/include/qt6/QtCore/qscopeguard.h:63`) and is move-only.
       - Non-descriptor destructors noted for completeness: `About::Hover` (`graphhover_p.h:15`), `About::Detail::Netlink::Channel::Datagram` (`netlink_p.h:138`), and test global-pointer probes (`OpenProbe`, `Fixture`, `WatchProbe`).

2. **Reusing `About::Detail::Fd` vs local `Fd` — recommend REUSE (with the `samplefile_p.h` fix in `#174`):**
   - **Headers, link deps, and library boundary (`CMakeLists.txt:27–33`):** `procdata.cpp` is compiled into static library `about-system-data` alongside `systemdata.cpp`, `cpudata.cpp`, `memdata.cpp`, and `netdata.cpp`. All four sibling TUs already include `samplefile_p.h` (`cpudata.cpp:5, 24` and `netdata.cpp:6, 36` already write `using Detail::Fd;`). Zero library boundary is crossed and zero link dependencies are added. Every header included by `samplefile_p.h:6–13` (`<QFile>`, `<cerrno>`, `<charconv>`, `<fcntl.h>`, `<optional>`, `<unistd.h>`, `<utility>`) is already included by `procdata.cpp` (directly or via `procdata.h:17`). All other items in `samplefile_p.h` (`number<T>`, `SampleFile`, `parseKibLine`) are header-only templates/`inline` functions that emit zero object code in `procdata.cpp`.
   - **Semantics check:**
     - *Blocker in plan (`#174`):* `About::Detail::Fd` (`samplefile_p.h:29–46`) declares `Fd() = default;` and move ops, so it is not an aggregate and has **no `Fd(int)` constructor**. All 12 `Fd{...}` constructions in `procdata.cpp` (`:94, 177, 337, 370, 548, 592, 612, 845, 846, 849, 862, 863`; 10 of them `const Fd`) will not compile until `explicit Fd(int newValue) noexcept : value(newValue) {}` is added to `About::Detail::Fd` (while keeping `Fd() noexcept = default;` implicit so `{}` copy-list-init keeps working).
     - *Failed open (`-1`) and `reset()` on `-1`:* Matches identically (`if (value >= 0) ::close(value);`). Default-initializing `int value = -1;` is strictly safer than `procdata.cpp`'s uninitialized `int value;`.
     - *Self-reset bug (`#174`):* `samplefile_p.h:39–45` does not guard `if (value == newValue) { return; }`, so `fd.reset(fd.value)` on an open fd closes it and stores the closed fd back (double-close on `~Fd()`); `reset()` also lacks `noexcept`. (Self-move `f = std::move(f)` is already safe because `std::exchange(other.value, -1)` sets `this->value = -1` before `reset(old)` runs.)
     - *`close()` errors and `EINTR`:* Neither retries `::close()` on `EINTR` — **correct on Linux**, where `close(2)` always releases the fd even on `EINTR` and retrying in a multithreaded process risks closing another thread's newly allocated fd. Direct `::close(value)` also preserves `--wrap=close` interception in `process-data-test` and `ptm-process-sample-bench`. Verified no `procdata.cpp` site inspects `errno` after `~Fd()` or `watch.reset()`.
     - *Public `.value` field:* Both types expose public `int value`, matching all ~20 reads in `procdata.cpp` with zero call-site churn; once `watchCgroups()` uses `watch.reset()` and `watch = std::move(next)`, nothing in `procdata.cpp` mutates `.value` directly. `release()` is unused across `about-system-data` and does not need to be added.
   - **Recommendation:** **Reuse `About::Detail::Fd`** (adding `explicit Fd(int)` + self-reset guard + `noexcept` to `samplefile_p.h`) so `about-system-data` has one canonical, tested RAII descriptor type across all five data-layer TUs rather than duplicating another `Fd` struct. Keep `screenshot.cpp`'s `Fd` separate (`ptm-screenshot` does not link `about-system-data` and requires `release()`) and keep `appcontrol.cpp`'s `ProcessHandle` separate (carries pidfd `liveness()`/`alive()` methods).

3. **`watchCgroups()` path-by-path equivalence — VERIFIED EQUIVALENT on all 5 paths:**
   - Precondition: `watch.reset()` MUST remain at the top of `watchCgroups()` (`procdata.cpp:367`, before `ops.init(...)`) — not deferred to `watch = std::move(next)` — so early-return paths always leave `watch.value == -1` and the prior inotify instance is freed before allocating the replacement.
   - *Init failure (`ops.init < 0`):* `watch.reset()` left `watch.value == -1`; `next.value == -1` (`~Fd()` no-op); returns `false` (`rebuildWatches = true`). Identical.
   - *Parent `ENOENT` (non-systemd) & non-`ENOENT`:* `watch.value == -1`; `~Fd()` on `next` closes the unused fd; returns `true` on `ENOENT` (0 fds, 0 retries; matches `ownershipNoRetry(non-systemd)`) or `false` on other errors (`ownershipSetupFailures(parent)`). Identical.
   - *`app.slice` `ENOENT` (idle systemd) & non-`ENOENT`:* On `ENOENT`, skips `watchGroups()`, executes `watch = std::move(next)` (`watch` takes the parent-only fd; `next.value` becomes `-1` so `~Fd()` does not close it), returns `true` (1 fd, 1 watch; matches `ownershipNoRetry(idle-systemd)`). On non-`ENOENT`, returns `false`, `~Fd()` closes `next`, `watch.value == -1` (`ownershipSetupFailures(slice)`). Identical.
   - *Fatal error mid-walk (`!watchGroups(...)`):* Returns `false`, `~Fd()` closes `next` releasing all partial watches, `watch.value == -1` (`ownershipSetupFailures(add-enospc/open-dir/read-dir)`). Identical.
   - *Success (including mid-walk `ENOENT`):* `watch = std::move(next)` moves fd into `watch`, `next.value == -1` (no double-close), returns `true`. Identical.

4. **`static_assert` set and placement — incomplete as proposed (`#175`):**
   - `!std::is_copy_constructible_v<Fd>`, `!std::is_copy_assignable_v<Fd>`, and `std::is_nothrow_move_constructible_v<Fd>` omit:
     - `std::is_nothrow_move_assignable_v<Fd>` (the operation `watch = std::move(next)` and `m_fd = std::move(fd)` actually invoke);
     - `!std::is_convertible_v<int, Fd>` (guards against dropping `explicit`);
     - `static_assert(!std::is_copy_constructible_v<ProcessCollector::Ownership> && !std::is_copy_assignable_v<ProcessCollector::Ownership>)` right below `struct ProcessCollector::Ownership` in `procdata.cpp`.
   - **Placement:** Put the `Fd` `static_assert`s immediately below `struct Fd` in `samplefile_p.h` (adding `#include <type_traits>`) so every TU in `about-system-data` enforces them, and the `Ownership` asserts right below `struct ProcessCollector::Ownership` in `procdata.cpp`.

5. **Tests and checks — "compile-time assert only, no measurement" has gaps (`#175`):**
   - `static_assert` verifies only signatures, never runtime behavior (e.g., forgetting `std::exchange(other.value, -1)`). Existing `ProcessDataTest` (`ownershipNewAndRecreatedScopes`, `ownershipSetupFailures`, `ownershipNoRetry`) indirectly exercises move-assignment onto a `-1` `watch`, `watch.reset()`, and error-path `~Fd()`, but **no test directly exercises**: (a) move-constructing an open `Fd` and destroying the moved-from object without closing, (b) move-assigning onto an **already-open** destination `Fd`, (c) self-move assignment on an open `Fd`, (d) self-reset `fd.reset(fd.value)` on an open `Fd`, or (e) `reset()`/`~Fd()` on `-1` making zero `::close()` calls. A ~25-line deterministic runtime test using `pipe2(..., O_CLOEXEC)` + `fcntl(..., F_GETFD)` (keeping all existing tests unchanged) closes every blind spot cleanly.
   - Checks should explicitly specify `-DPTM_BENCHMARKS=ON`, leak-checked ASan/UBSan (`ctest --test-dir build/asan` with leak checking on), and resolve the `AGENTS.md` Performance rules conflict (`Measure, don't assume` / `Unmeasured is not done`) either by user waiver or by recording identical `procdata.cpp.o` codegen + a quick `ptm-process-sample-bench` check in `docs/PERFORMANCE.md`.

### Findings

- **#174 (P3, fixed in the working tree) — `#173` plan's `About::Detail::Fd` reuse omits the missing `explicit Fd(int)` constructor and `samplefile_p.h`'s `reset()` lacks a self-reset guard and `noexcept`.**
  - `About::Detail::Fd` (`samplefile_p.h:29–46`) has no `Fd(int)` constructor and is not an aggregate, so all 12 `Fd{...}` constructions in `procdata.cpp` (`:94, 177, 337, 370, 548, 592, 612, 845, 846, 849, 862, 863`) fail to compile against it as-is. In addition, `reset(int newValue = -1)` (`samplefile_p.h:39–45`) closes `value` even when `newValue == value` (causing a double-close on destruction if `fd.reset(fd.value)` is called) and is not `noexcept`. Meanwhile `release()` in the plan's fallback sketch is unused across `about-system-data`.
  - **Suggested plan text:** Reuse `About::Detail::Fd` from `samplefile_p.h` in `procdata.cpp` (via `using Detail::Fd;`). In `samplefile_p.h`, keep `Fd() noexcept = default;`, add `explicit Fd(int newValue) noexcept : value(newValue) {}`, explicitly delete copy constructor and copy assignment (`Fd(const Fd &) = delete; Fd &operator=(const Fd &) = delete;`), mark `reset(int newValue = -1) noexcept` with an `if (value == newValue) { return; }` guard, and omit unused `release()`. Keep `watch.reset()` before `ops.init(...)` in `watchCgroups()` and replace line 390 with `watch = std::move(next)`.

- **#175 (P3, fixed in the working tree) — `#173` plan omits move-assignment/conversion/`Ownership` `static_assert`s, direct runtime `Fd` tests, and `AGENTS.md` Performance/Checks requirements.**
  - Checking only `!is_copy_constructible_v`, `!is_copy_assignable_v`, and `is_nothrow_move_constructible_v` misses `is_nothrow_move_assignable_v<Fd>`, `!is_convertible_v<int, Fd>`, and `ProcessCollector::Ownership` non-copyability. No runtime test covers move-constructing an open `Fd`, move-assigning onto an already-open `Fd`, self-move, self-reset, or `-1` no-close. Finally, stating "none needs measuring" without explicit user waiver conflicts with `AGENTS.md`'s Performance rules (`Measure, don't assume`, `Unmeasured is not done`) because `Fd` is on `procdata.cpp`'s sampling hot path, and the check list omits `-DPTM_BENCHMARKS=ON` and leak-checking-on ASan/UBSan.
  - **Suggested plan text:** Place `static_assert` checks (`!is_copy_constructible_v`, `!is_copy_assignable_v`, `is_nothrow_move_constructible_v`, `is_nothrow_move_assignable_v`, `!is_convertible_v<int, Fd>`) directly below `struct Fd` in `samplefile_p.h` (with `#include <type_traits>`) and `!is_copy_constructible_v` / `!is_copy_assignable_v` directly below `struct ProcessCollector::Ownership` in `procdata.cpp`. Keep all existing tests unchanged and add one focused `About::Detail::Fd` runtime test (using `pipe2(O_CLOEXEC)` + `fcntl(F_GETFD)` and `--wrap=close` in `tests/procdata-test.cpp`) covering moved-from non-close (move ctor and move assign), move-assigning onto an open `Fd`, self-move, self-reset, and `-1` no-close. Build all targets with `-Wall -Wextra` and `-DPTM_BENCHMARKS=ON`, run Release, leak-checked ASan/UBSan, and no-libudev CTest suites, and either obtain explicit user waiver for skipping performance measurement or record `procdata.cpp.o` codegen parity + a quick `ptm-process-sample-bench` check in `docs/PERFORMANCE.md`.

- **#176 (P3, fixed in the working tree) — Test-only `NetworkEventTransport` (`tests/aboutwindow-test.cpp:95–140`) closes an `eventfd` in its destructor while remaining copy-constructible.**
  - `NetworkEventTransport` inherits `FakeTransport` : `NetworkTransport`, owns `int m_fd = -1` (`eventfd`), and calls `close()` -> `::close(std::exchange(m_fd, -1))` in `~NetworkEventTransport()`. Reference members implicitly delete copy assignment, but copy construction is still implicitly defaulted (`std::is_copy_constructible_v<NetworkEventTransport> == true`). Not a live bug (only constructed via `std::make_unique` at `tests/aboutwindow-test.cpp:786`), and outside `procdata.cpp`'s `data` area.
  - **Suggested plan text:** Delete copy constructor and copy assignment on `NetworkEventTransport` (`tests/aboutwindow-test.cpp:95`) — or on the abstract `NetworkTransport` base (`netdata.h:84`, keeping `protected: NetworkTransport() = default;`) since no `NetworkTransport` subclass is ever copied — either as a small follow-up or alongside `#173` if the claim spans `tests/aboutwindow-test.cpp`.

### Checks & limits

- Reproduced non-copyable `Fd` build check on `build/release` (`PTM_BENCHMARKS=ON`, `BUILD_TESTING=ON`, 23 Ninja steps): 0 errors, 0 warnings; restored `procdata.cpp` byte-identically (`cmp -s` OK, `sha256=0735ac5c0502bb78e5381261640f7a77d97c6587cf224a6d7002978a6c805178`) and rebuilt `build/release`.
- `pgrep -af "platinum-task-manager|ptm-"`: zero running app or benchmark processes.
- **Limits:** Plan audit only — no `#173` code changes or new tests were built or executed, and no runtime performance measurement was run (`#173` is not yet implemented).

## 2026-12-09, Claude Code (Claude Opus 5.5) — review of Gemini's #173 plan audit, and the revised plan

Checked against `43d7ac6`. All three findings hold, all P3. They're
folded into one fix with #173.

- **#174 (accepted).**
  - `About::Detail::Fd` (`samplefile_p.h:29–46`) has no `int`
    constructor. Its users build it empty and call `reset()` (for
    example `netdata.cpp:50` and `:159`), so all 12 `Fd{…}`
    constructions in `procdata.cpp` would fail to compile against it
    as written. My plan missed that.
  - The self-reset point is right too. `fd.reset(fd.value)` would close
    the descriptor and keep the dead number. Nothing calls it that way
    today, but the guard costs one compare.
  - `release()` is unused, so it's dropped from the plan.
- **#175 (accepted).**
  - The wider `static_assert` set is right, including the
    `Ownership` one and `!is_convertible_v<int, Fd>` to keep the
    constructor `explicit`. So is a small runtime test, since a
    `static_assert` can't catch a move that forgets to clear its
    source.
  - On measuring, the rule wins over my "none needs measuring".
    `Fd` is on the sampling path, so record a paired
    `ptm-process-sample-bench` run.
- **#176 (accepted).** `NetworkEventTransport`
  (`tests/aboutwindow-test.cpp:95`) closes its `eventfd` in its
  destructor. The user-declared destructor on `NetworkTransport` still
  leaves copy construction implicitly defined. It's test-only and never
  copied, and it's fixed here because it's a two-line change in the
  same spirit.

### Revised #173 plan (replaces "Fix direction" and "Check" in the #173 entry; covers #173–#176)

1. **`samplefile_p.h`, `About::Detail::Fd`:**
   - keep `int value = -1` and `Fd() noexcept = default`;
   - add `explicit Fd(int newValue) noexcept`;
   - explicitly delete both copy operations;
   - keep the `noexcept` move operations;
   - make `reset(int newValue = -1)` `noexcept`, and have it return
     early when `newValue == value`.

   Directly below the struct (add `<type_traits>`), assert:
   - not copy constructible and not copy assignable;
   - nothrow move constructible and nothrow move assignable;
   - `!std::is_convertible_v<int, Fd>`.

   `close()` is never retried on `EINTR`. Linux always releases the
   descriptor.
2. **`procdata.cpp`:**
   - delete the local `Fd` and add `using Detail::Fd;`, as `cpudata.cpp`
     and `netdata.cpp` already do;
   - in `watchCgroups()`, keep the release at the top as
     `watch.reset()` (before `ops.init`), and replace the final
     `std::exchange` with `watch = std::move(next)`;
   - below `struct ProcessCollector::Ownership`, assert it's neither
     copy constructible nor copy assignable.

   Gemini checked the five `watchCgroups()` paths (init failure, parent
   `ENOENT`, `app.slice` `ENOENT`, a fatal error mid-walk, success).
   They must stay exactly equivalent, and the #171 tests prove it.
3. **`tests/aboutwindow-test.cpp`:** delete the copy operations on
   `NetworkEventTransport`. Don't change the `netdata.h` interface.
4. **Tests.** Keep every existing test unchanged. Add one
   `Detail::Fd` runtime test in `tests/procdata-test.cpp`, using
   `pipe2(O_CLOEXEC)`, `fcntl(F_GETFD)` and the existing `--wrap=close`
   counter. It covers:
   - a moved-from `Fd` (constructed and assigned) doesn't close;
   - move-assigning onto an open `Fd` closes the old descriptor exactly
     once;
   - self-move keeps the descriptor open;
   - self-reset keeps it open, with no close;
   - `-1` causes zero `close()` calls.
5. **Mutations.** Show each failing, then restore and byte-compare:
   - remove the self-reset guard, and the self-reset row fails;
   - make the move constructor copy without clearing the source, and
     the moved-from row fails;
   - drop `explicit`, and the build fails on the `static_assert`.
6. **Measure.** Paired Release `ptm-process-sample-bench` runs against
   `43d7ac6`, pinned to one P-core: worker CPU and wall for full and
   half sweeps, recorded in `docs/PERFORMANCE.md`. A difference within
   noise is the expected result.
7. **Checks:**
   - Release with `-Wall -Wextra` and `-DPTM_BENCHMARKS=ON`, with no
     warnings;
   - Release, leak-checked ASan/UBSan and no-libudev CTest.

## 2026-12-09, Codex (GPT-6) — #173–#176 fixed in the working tree on `43d7ac6`

Processes now uses the shared `About::Detail::Fd` at all 12 construction
sites. The helper explicitly deletes copying, constructs explicitly
from an integer, preserves nothrow moves and guards equal-descriptor
reset. Each descriptor release makes one `close()` call. The private
`Ownership` copy assertions are in the collector constructor immediately
below the struct. `NetworkEventTransport` deletes both copy operations.

`watchCgroups()` resets the previous watch before initialization and
installs the new watch by move. Init failure leaves the watch empty.
Parent `ENOENT` closes the temporary descriptor and stops retries.
`app.slice` `ENOENT` keeps the parent watch. A fatal mid-walk error
closes the partial set. Success transfers the complete watch set. The
original `ownershipSetupFailures`, `ownershipNoRetry` and
`ownershipNewAndRecreatedScopes` tests passed with their original
assertions.

- Added five `fdOwnership` rows. They use a close counter scoped to the
  test through the existing `--wrap=close` hook. Release
  `ProcessDataTest` passed 66 checks, including init and cleanup.
- Removing the self-reset guard failed `fdOwnership(self-reset)`.
  Copying the descriptor without clearing the move source failed
  `fdOwnership(moved-from)`. Both rows counted one close where they
  expected zero. Dropping `explicit` failed the build at
  `static_assert(!std::is_convertible_v<int, Fd>)`. Each restore was
  byte-compared against the working header in a separate source copy.
  The restored build passed the five descriptor rows and the targeted
  ownership tests. Logs are under `build/fd-173/`.
- A clean Release build with `-Wall -Wextra -DPTM_BENCHMARKS=ON` had
  zero warnings. Release, leak-checked ASan/UBSan and no-libudev
  passed 13/13 suites each. The offscreen ASan launch used a private bus,
  throwaway config and synthetic system-data root, and exited cleanly.
  The generated desktop file passed `desktop-file-validate`.
- Eight paired Release benchmark runs on P-core 6 showed no
  repeatable change in full or half-sweep cost, including forced
  owner refreshes. The steady full sweep changed by +0.005 ms in
  thread CPU and +0.025 ms in wall time within pairs.
  See `docs/PERFORMANCE.md` for all workloads and paired ranges.
- Live checks recorded only counts and timings. The final count-only
  `pgrep -Aafc 'platinum-task-manager|ptm-'` returned zero matches.

## 2026-12-09, Antigravity (Gemini 4 Neon) — verification audit of #173–#176 fix (working tree on `43d7ac6`)

Audited Codex's `#173–#176` implementation in the uncommitted working tree on `43d7ac6` (`samplefile_p.h`, `procdata.cpp`, `tests/procdata-test.cpp`, `tests/aboutwindow-test.cpp`, `docs/PERFORMANCE.md`, `CHANGELOG.md`, `PLAN.md`, `AUDIT.md`, and `build/fd-173/` raw logs). Audit only; no production or test code was modified (temporary mutations restored byte-identically).

### What was verified and how

1. **`samplefile_p.h` (`#173`, `#174`, `#175`):**
   - Verified `About::Detail::Fd` (`samplefile_p.h:29–59`) keeps `int value = -1;` and `Fd() noexcept = default;`, adds `explicit Fd(int newValue) noexcept : value(newValue) {}`, explicitly deletes copy constructor and copy assignment, keeps `noexcept` move construction and self-move-safe `noexcept` move assignment (`reset(std::exchange(other.value, -1))`), marks `reset(int newValue = -1) noexcept` with the `if (newValue == value) { return; }` self-reset guard, calls `::close(value)` once without `EINTR` retry, and omits unused `release()`.
   - Verified all five compile-time assertions immediately below `struct Fd` (`!is_copy_constructible_v`, `!is_copy_assignable_v`, `is_nothrow_move_constructible_v`, `is_nothrow_move_assignable_v`, `!is_convertible_v<int, Fd>`, with `#include <type_traits>`).

2. **`procdata.cpp` (`#173`, `#174`, `#175`):**
   - Verified the duplicate anonymous `struct Fd` is removed and replaced with `#include "samplefile_p.h"` + `using Detail::Fd;`, covering all 12 `Fd{...}` construction sites.
   - Verified `watchCgroups()` (`procdata.cpp:362–389`) keeps `watch.reset()` before `ops.init(...)` and uses `watch = std::move(next)` at `:387`, preserving exact equivalence on all five paths (init failure, parent `ENOENT`/error, `app.slice` `ENOENT`/error, mid-walk fatal error, and success).
   - Verified `static_assert(!std::is_copy_constructible_v<Ownership>)` and `static_assert(!std::is_copy_assignable_v<Ownership>)` inside `ProcessCollector::ProcessCollector` immediately below `struct ProcessCollector::Ownership` (`procdata.cpp:456–457`, where private `Ownership` is in scope).

3. **`tests/aboutwindow-test.cpp` (`#176`) & `tests/procdata-test.cpp` (`#175`):**
   - Verified `NetworkEventTransport` (`tests/aboutwindow-test.cpp:100–101`) explicitly deletes copy constructor and copy assignment; `netdata.h` is untouched.
   - Verified `git diff tests/procdata-test.cpp tests/aboutwindow-test.cpp`: zero existing test lines removed or loosened.
   - Verified `ProcessDataTest::fdOwnership` (`tests/procdata-test.cpp:408–471`, 5 rows: `moved-from`, `move-assign`, `self-move`, `self-reset`, `invalid`) uses `pipe2(O_CLOEXEC)`, `fcntl(F_GETFD)`, and a `QScopedValueRollback`-scoped `--wrap=close` counter (destroyed after local `Fd` variables, leak-free under ASan), passing 66/66 `ProcessDataTest` checks (`0 failed, 0 skipped`).

4. **Four independent mutations (byte-compared restore):**
   - Temporarily mutated `samplefile_p.h` against `build/release/process-data-test`:
     1. Remove `if (newValue == value) return;` guard → `fdOwnership(self-reset)` failed (`Actual (closes): 1, Expected (0): 0`).
     2. Move constructor without clearing source (`value(other.value)`) → `fdOwnership(moved-from)` failed (`Actual (closes): 1, Expected (0): 0`).
     3. Move assignment without clearing source (`reset(other.value)`) → `fdOwnership(move-assign)` failed (`Actual (closes): 2, Expected (1): 1`).
     4. Drop `explicit` on `Fd(int)` → compile failed at `samplefile_p.h:59:15: error: static assertion failed` (`!std::is_convertible_v<int, Fd>`) across all 5 `about-system-data` TUs.
   - Restored `samplefile_p.h` byte-identically (`sha256=e30777f51df5af104f1b7456fd50d56f564e7023b9dd8aa4c2164cb4e1e0c296`), rebuilt, and verified `ProcessDataTest` passed 66/66.

5. **Performance logs, codegen size, and spot-check:**
   - Independently recomputed all 80 numbers (8 workloads × base/fixed medians + paired delta/min/max × thread CPU/wall) directly from the 16 raw `build/fd-173/pair-*-{base,fixed}.log` files: exact match to 0.001 ms with every entry in `docs/PERFORMANCE.md` (every workload crosses zero across pairs; steady full `+0.005 ms` CPU / `+0.025 ms` wall).
   - Verified `size` on `procdata.cpp.o`: `.text` shrank by 36 bytes (`86,428 → 86,392` B), `.data` (`136` B) and `.bss` (`16` B) unchanged.
   - Independent 5-sample P-core 6 spot-check (`build/fd-173/baseline/ptm-process-sample-bench 5` vs `build/release/ptm-process-sample-bench 5`): flat within noise (`steady_full` `61.14 → 60.98 ms` CPU / `61.55 → 61.39 ms` wall, `15` allocations = `3`/tick, `0` steady `exe`/`cmdline` reads).

6. **Scope, licensing, Claims, and builds:**
   - Scope clean (`samplefile_p.h`, `procdata.cpp`, `tests/procdata-test.cpp`, `tests/aboutwindow-test.cpp`, `docs/PERFORMANCE.md`, `CHANGELOG.md`, `PLAN.md`, `AUDIT.md`); SPDX headers intact; `PLAN.md` Claims all `nobody`.

### Findings

None (`#177+` not needed). `#173–#176` are verified in the working tree on `43d7ac6`.

### Checks & limits

- Warning-clean Release (`-Wall -Wextra -DPTM_BENCHMARKS=ON`, `build/release`): 0 warnings; `desktop-file-validate build/release/io.github.orlfman.PlatinumTaskManager.desktop`: exit 0; `ctest --test-dir build/release --output-on-failure`: 13/13 passed (146.30 s).
- Warning-clean leak-checked ASan/UBSan (`build/asan`, leak checking on): 0 warnings; `ctest --test-dir build/asan --output-on-failure`: 13/13 passed (155.79 s), zero leaks in our code; `build/fd-173/asan-launch.log`: 0 bytes.
- Warning-clean no-libudev Release (`build/fd-173/no-udev`, `0` `PTM_HAVE_LIBUDEV` flags in `build.ninja`): 0 warnings; `ctest --test-dir build/fd-173/no-udev --output-on-failure`: 13/13 passed (146.90 s).
- `pgrep -af "platinum-task-manager|ptm-"`: zero running app or benchmark processes.
- **Limits:** Sandbox verification only (offscreen tests, `pipe2` unit checks, and read-only `ptm-process-sample-bench` runs); closure and commit remain pending.

## 2026-12-09, Claude Code (Claude Opus 5.5) — review of the #173–#176 fix, and closing them

Reviewed Codex's fix and Gemini's audit in the working tree on
`43d7ac6`. **No new findings.**

- **Code.** It matches the revised plan.
  - `About::Detail::Fd` gains `explicit Fd(int) noexcept`, deleted copy
    operations, a `noexcept` `reset()` with the equal-value guard, and
    five `static_assert`s.
  - `procdata.cpp` uses it through `using Detail::Fd;`.
  - `watchCgroups()` calls `watch.reset()` before init and ends with
    `watch = std::move(next)`.
  - `Ownership`'s copy asserts sit in the collector constructor, where
    the type is complete.
  - `NetworkEventTransport` deletes its copy operations.
  - Self-move still keeps the descriptor open: the source is cleared
    first, so the guard doesn't apply and nothing is closed.
- **Extra mutation**, restored and byte-compared. Making move assignment
  keep its source (`reset(other.value)`) fails `fdOwnership(move-assign)`
  and 16 ownership rows. Codex's three mutations cover the move
  constructor, the self-reset guard and `explicit`.
- **Tests.** `git diff tests/` removes no existing line. Release has
  no warnings and passes `ctest --test-dir build/release` 13/13
  (147.8 s). No stray processes are left.
- **Cost.** Codex's eight paired benchmark runs show no repeatable
  change: +0.005 ms thread CPU and +0.025 ms wall on the steady full
  sweep, within noise.
- **Closed:** #173–#176.

## 2026-12-09, Claude Code (Claude Opus 5.5) — #177 and #178, cgroup watch retry and rebuild triggers

Reported in a review the user pasted. Verified at `04eee36`. **Both are
valid, and both are P3.** They're avoidable work on paths that are rare
in practice.

**How often the events happen.** For 45 two-second ticks (90 s), I
watched the real `app.slice` read-only with the app's own watch set:
directories, `cgroup.events` and `cgroup.procs`. On this idle desktop
there were 45 quiet ticks, 0 modify-only ticks and 0 topology ticks.

### #177 (P3, fixed in the working tree) — a persistently failing watch setup is retried on every Processes tick

- **Code.** `procdata.cpp:722–733`. When `watchCgroups()` fails,
  `rebuildWatches` stays true. That forces `dirty`, so each tick:
  - re-runs `inotify_init1()`;
  - walks `app.slice` until the same error;
  - closes the partial set;
  - re-reads every owner.

  This was the deliberate #171 design ("while incomplete, every tick
  refreshes owners and retries"), which Gemini and I both accepted.
- **What's avoidable.** Re-reading owners every tick while there are no
  watches is the correct fallback: it's real work, and it stays. The
  rebuild retry every tick isn't needed:
  - about 245 µs CPU per attempt, measured in #168;
  - a close tail of up to about 4 ms wall, on the worker;
  - each attempt briefly takes the last free system-wide watches under
    `ENOSPC`, so another program's `inotify_add_watch` can fail during
    that window.

  "Spins" overstates it: it's once per Processes tick, on the worker,
  and only while setup keeps failing (`ENOSPC` at `max_user_watches`,
  `EMFILE`, `EACCES`). That's rare.
- **Fix direction.**
  - Keep "watches unhealthy, so re-read owners every tick".
  - Retry the rebuild only on page entry (`refreshOwners`) or after a
    backoff, 30 s by default. Measure it with the injectable clock in
    `ProcessPaths` (`rollupClock` or a new one) so tests can drive it.
    No timer and no off-page work.
  - Tests:
    - a persistent `ENOSPC` gives one rebuild attempt per backoff
      window, with owners re-read every tick;
    - `refreshOwners` retries at once;
    - recovery after the injection stops.
  - Mutation: retrying every tick fails the attempt-count row.

### #178 (P3, fixed in the working tree) — a modify-only event rebuilds every watch

- **Code.** `cgroupsChanged()` (`procdata.cpp:343–361`) folds every
  event into one bool, and `sample()` turns that into
  `rebuildWatches`. An `IN_MODIFY` on `cgroup.procs` (a move between
  existing groups) or `cgroup.events` (populated flipped) tears down
  and re-walks the whole tree, even though no directory was created or
  removed.
- **Why it's minor.** Most modify events come with a directory event
  anyway: a launch creates a scope, then moves the process in, and an
  emptied scope gets removed. Modify-only ticks were 0 of 45 here. When
  one happens, it costs a rebuild (about 245 µs CPU, up to about 4 ms
  wall) on top of the owner read the tick needs anyway.
- **Fix direction.**
  - Step through the `inotify_event` records and return three states:
    none, modified, or topology.
  - Topology means `IN_CREATE`, `IN_DELETE`, `IN_MOVED_FROM`,
    `IN_MOVED_TO`, `IN_IGNORED` or `IN_Q_OVERFLOW`, or a read error or
    EOF. It rebuilds the watches and re-reads owners.
  - Modified alone sets `dirty` without rebuilding.
  - Records are whole per read, so parse with `len` bounds-checked
    against the bytes read.
  - Tests:
    - an occupied-to-occupied move re-reads owners with zero rebuilds;
    - a populated flip alone, likewise;
    - a new scope, a removed scope (with `IN_IGNORED`) and overflow
      rebuild;
    - a malformed or truncated record is treated as topology.
  - Mutations: treating modify as topology fails the zero-rebuild row,
    and ignoring `IN_IGNORED` fails the removal row.

**Both.** Tests change on purpose and are never loosened. Record paired
worker CPU and wall for the modify-only, topology and persistent-failure
ticks in `docs/PERFORMANCE.md`. Use temporary-directory mirrors only,
per the sandbox rules.

## 2026-12-09, Antigravity (Gemini 4 Neon) — audit of #177 and #178 fix plans (working-tree `AUDIT.md` on `04eee36`)

Audited both the original pasted fix ideas and Claude Code's `#177`/`#178` fix directions (`AUDIT.md:10131–10212`) against `AGENTS.md` (Performance rules, Checks), `AUDIT.md` (`#168–#176`), `docs/PERFORMANCE.md` (`#168–#172`), `procdata.{h,cpp}`, `aboutwindow.cpp`, `tests/procdata-test.cpp`, `tests/aboutwindow-test.cpp`, `/usr/include/sys/inotify.h`, and `man 7 inotify`. Plan audit only; no production or test code was modified.

### Point-by-point verdicts

1. **`#177` (backoff on persistently failing `watchCgroups()`): DIRECTION SOUND, THREE PLAN DETAILS TO TIGHTEN (`#179`).**
   - Separating "watches unhealthy, keep polling owners every tick" from "retry `watchCgroups()` now" is the right fix: no timer, no off-page work, immediate retry on `refreshOwners` (page entry), 30 s default cooldown otherwise.
   - **Critical trap in the pasted review (`watch.value < 0`):** The pasted fix proposes *"polling ownership when `watch.value < 0`"*. In `procdata.cpp:362–389`, `watch.value == -1` is also the **healthy** steady state for both disabled cgroup watching (`m_paths.appSlice.isEmpty()`, `ownershipNoRetry(disabled)`) and non-systemd hosts (`parentError == ENOENT`, `ownershipNoRetry(non-systemd)`, `AboutWindowTest::processSampling()`). Polling whenever `watch.value < 0` would reintroduce the `#171` idle-spin regression (~10k allocations on every steady tick on non-systemd hosts). `AUDIT.md` correctly says *"watches unhealthy"*, but should explicitly ban `watch.value < 0` as the polling predicate and specify explicit failure state (`std::optional<std::chrono::steady_clock::time_point> lastWatchFailure`, set *only* when `watchCgroups()` returns `false` and cleared when it returns `true`).
   - **Clock choice (`rollupClock` vs dedicated clock):** `AUDIT.md:10168–10169` allows reusing `ProcessPaths::rollupClock`. In `tests/procdata-test.cpp:75–78, 366, 711`, `rollupClock` increments `access.clockReads` (asserted in `balancesCostAndReadsOncePerCycle()`) and is mutated by `__wrap_read` on `smaps_rollup`. A dedicated `watchClock` (e.g., `std::function<std::chrono::steady_clock::time_point()> watchClock` defaulting to `std::chrono::steady_clock::now`, or a `now` function pointer on `CgroupWatchOps`) avoids coupling backoff to `smaps_rollup` timing. Either way, healthy ticks (`!lastWatchFailure`) must **never** call the clock (0 `clock_gettime` calls on steady ticks), `now >= *lastWatchFailure && now - *lastWatchFailure >= 30s` avoids epoch-0 sentinel and overflow traps, and a failing `refreshOwners` retry must refresh `lastWatchFailure = now` to restart the 30 s window.
   - **Cancellation interaction:** Verified safe with `aboutwindow.cpp:1458, 2742, 3170`: if `watchCgroups()` succeeds and `readProcessOwners()` is then cancelled (`stop.stop_requested()`), `lastWatchFailure` stays cleared and `rebuildWatches` stays `false` while `dirty` remains `true`, so the next tick finishes owner reads without another rebuild.

2. **`#178` (`IN_MODIFY`-only vs topology rebuild in `cgroupsChanged()`): DIRECTION SOUND, THREE PARSER/CLASSIFICATION GAPS (`#180`).**
   - Returning a 3-state enum (`None`, `Modified`, `Topology`) so `IN_MODIFY` on `cgroup.procs` (occupied-to-occupied move) or `cgroup.events` (`populated` flip) sets `ownership.dirty = true` without rebuilding watches is sound: neither event creates, deletes, or moves any directory inode, so all existing watch descriptors remain valid.
   - **Fail-closed allowlist vs denylist (`IN_UNMOUNT` missing):** Both proposals enumerate topology bits (`IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO | IN_IGNORED | IN_Q_OVERFLOW`) as a denylist, omitting `IN_UNMOUNT` (`/usr/include/sys/inotify.h:55`, unconditionally emitted by the kernel per `man 7 inotify`) and failing open on unexpected masks (e.g., `IN_ISDIR`, `0`, or unknown bits) or `wd < 0`. Because `cgroup.events` and `cgroup.procs` are regular files watched *only* with `IN_MODIFY` (and directories are never watched with `IN_MODIFY`), classifying **only** `event.mask == IN_MODIFY && event.wd >= 0` as `Modified` and **every other event** as `Topology` fails closed for every topology/kernel/unexpected bit automatically.
   - **UBSan-safe parsing:** Casting `reinterpret_cast<const inotify_event *>(events + offset)` causes strict-aliasing UB and **alignment UB** under `-fsanitize=undefined` if a malformed record carries an unaligned `event.len` (e.g. `len = 1`) followed by more bytes. Read each header with `std::memcpy(&event, events + offset, sizeof(event))`, guard `size_t(count) > sizeof(events)`, check `remaining < sizeof(inotify_event)` before copying, and check `event.len > remaining - sizeof(inotify_event)` (overflow-safe).
   - **Drain vs early return:** On `Modified`, `cgroupsChanged()` must keep draining `ops.read()` until `EAGAIN`/`EWOULDBLOCK` (retrying `EINTR`) so a later batch's `Topology` event or fatal error is never missed and leftover `IN_MODIFY` events do not trigger extra owner reads on the next tick. On `Topology` (or malformed record / fatal `read()` / EOF), returning `Topology` immediately is safe (and avoids spinning on a repeating bad seam), because `sample()` (`procdata.cpp:721–731`) has no `stop.stop_requested()` check before `watchCgroups()`, which calls `watch.reset()`.

3. **Tests, mutations, measurements, and checks: BROKEN `IN_IGNORED` MUTATION & UNNAMED TEST/BENCHMARK DETAILS (`#181`).**
   - **Broken `IN_IGNORED` mutation (`AUDIT.md:10207`):** Removing a scope under `app.slice` emits `IN_DELETE | IN_ISDIR` on `app.slice` (`procdata.cpp:374, 443`, `man 7 inotify`) *in addition to* `IN_IGNORED` on the removed scope and files. Mutating `cgroupsChanged()` to ignore `IN_IGNORED` will therefore **still rebuild and pass** a normal scope-removal test. To make that mutation actually fail, test an `IN_IGNORED`-only event: either inject a bare `inotify_event{wd, IN_IGNORED, 0, 0}` via `WatchProbe` and/or remove `user@<uid>.service` (`f.parent`) itself in the idle-systemd state (where no watched parent exists, so the real kernel emits *only* `IN_IGNORED`).
   - **Existing tests that intentionally change:** Three existing tests in `tests/procdata-test.cpp` explicitly assert the old `#168`/`#171` behavior and should be named in the plan:
     - `ownershipNewAndRecreatedScopes()` (`:1081`): `cgroup.procs` write `watchRebuilds()` tightens `4u → 3u` (`ownershipReads()` stays `4u`).
     - `ownershipOccupiedMove()` (`:1141`): `cgroup.procs` write `watchRebuilds()` tightens `2u → 1u` (`ownershipReads()` stays `2u`).
     - `ownershipSetupFailures()` (`:1190–1205`): currently asserts retry on tick 2 and recovery on tick 3 with zero elapsed time; update with the injectable clock to verify cooldown (e.g. 29 s → `watchRebuilds() == 1u`, `ownershipReads() == 2u`), backoff retry (30 s → `2u`), recovery after clearing + backoff, and steady silence once healthy.
   - **Missing edge-case rows:** Exact backoff boundary (29 s vs 30 s), failing `refreshOwners` resetting the 30 s cooldown, `ownershipNoRetry` staying silent after advancing the clock > 30 s, mixed-event batches (`[IN_MODIFY, IN_CREATE]`, `[IN_CREATE, IN_MODIFY]`, and multi-`read()` `IN_MODIFY` → `IN_CREATE`/`EIO`), `IN_UNMOUNT`, and malformed record shapes (short header `< 16` B, oversized/`UINT32_MAX` `len`, trailing short bytes after valid `IN_MODIFY`, unaligned `len` under UBSan).
   - **Measurements & checks:** Match `#168`'s `docs/PERFORMANCE.md` table columns — paired median + **p90/p95 wall** (to capture the ~4 ms `close()` SRCU tail disappearing on modify-only and failure-cooldown ticks), worker CPU, allocations/tick, rebuilds, and active inotify fd/watch counts — and include **unchanged ticks** (proving flat 3 allocs/tick and 0 clock calls). For persistent-failure ticks, note that 200 back-to-back ticks finish in ~100 ms (< 30 s) on real `steady_clock::now()`, yielding 0 timed retries; either step the injectable clock by 2 s/tick (measuring realistic 1-in-15 retry cadence) or label cooldown vs 2 s-cadence rows explicitly. Explicitly require warning-clean Release (`-Wall -Wextra -DPTM_BENCHMARKS=ON`), leak-checked ASan/UBSan (`ctest --test-dir build/asan`), no-libudev Release (13/13 each), and `desktop-file-validate`.

### Findings

- **#179 (P3, fixed in the working tree) — `#177` fix plan leaves unhealthy-watch predicate, clock decoupling, and cooldown-reset rules underspecified (and the pasted review's `watch.value < 0` predicate would regress non-systemd/disabled `#171`).**
  - **Evidence:** `procdata.cpp:362–389, 718` leaves `watch.value == -1` on healthy disabled (`appSlice.isEmpty()`) and non-systemd (`parentError == ENOENT`) collectors; `tests/procdata-test.cpp:75–78, 366, 711` couples `rollupClock` to `access.clockReads` and `__wrap_read` on `smaps_rollup`.
  - **Suggested plan text:** Track watch health via explicit `std::optional<std::chrono::steady_clock::time_point> lastWatchFailure` (set *only* when `watchCgroups()` returns `false`, cleared when it returns `true`; never use `watch.value < 0`). Use a dedicated `watchClock` (defaulting to `std::chrono::steady_clock::now`), call it only when `lastWatchFailure` is set or `watchCgroups()` fails (zero clock calls on healthy ticks), compare `now >= *lastWatchFailure && now - *lastWatchFailure >= 30s`, and refresh `lastWatchFailure = now` if an early `refreshOwners` retry fails again.

- **#180 (P3, fixed in the working tree) — `#178` fix plan uses a denylist missing `IN_UNMOUNT` and omits `std::memcpy`/overflow-safe UBSan parsing and drain semantics.**
  - **Evidence:** `/usr/include/sys/inotify.h:55` and `man 7 inotify` document `IN_UNMOUNT` as an unconditionally delivered kernel event omitted from `AUDIT.md:10194–10196`; `reinterpret_cast<const inotify_event *>` on an unaligned `offset` from a malformed `event.len` is alignment UB under `-fsanitize=undefined`.
  - **Suggested plan text:** Classify **only** `event.mask == IN_MODIFY && event.wd >= 0` as `Modified` and every other event as `Topology` (failing closed on `IN_CREATE`, `IN_DELETE`, `IN_MOVED_FROM`, `IN_MOVED_TO`, `IN_IGNORED`, `IN_Q_OVERFLOW`, `IN_UNMOUNT`, and any unexpected mask). Parse each record with `std::memcpy(&event, events + offset, sizeof(event))`, guarding `size_t(count) > sizeof(events)`, `remaining < sizeof(inotify_event)`, and `event.len > remaining - sizeof(inotify_event)`. Drain `ops.read()` to `EAGAIN`/`EWOULDBLOCK` (retrying `EINTR`) while `Modified`; return `Topology` immediately once any topology event, malformed record, EOF, or fatal read error occurs.

- **#181 (P3, fixed in the working tree) — `#177`/`#178` plan has a non-failing `IN_IGNORED` mutation, omits the 3 existing tests that intentionally change, and leaves edge-case rows and benchmark/check details incomplete.**
  - **Evidence:** Removing a scope under watched `app.slice` (`procdata.cpp:374, 443`) emits `IN_DELETE | IN_ISDIR` on `app.slice` alongside `IN_IGNORED`, so ignoring `IN_IGNORED` still passes a normal scope-removal test; `tests/procdata-test.cpp:1081, 1141, 1190–1205` currently assert the pre-`#177`/`#178` rebuild counts and zero-delay retries.
  - **Suggested plan text:** Test `IN_IGNORED`-only via `WatchProbe` and/or removing `f.parent` in the idle-systemd state so the `IN_IGNORED` mutation fails cleanly. Update `ownershipNewAndRecreatedScopes()` (`:1081`, `4u → 3u`), `ownershipOccupiedMove()` (`:1141`, `2u → 1u`), and `ownershipSetupFailures()` (`:1190–1205`, with clock-driven cooldown/retry/recovery) on purpose, and add edge-case rows for 29 s vs 30 s boundary, failing `refreshOwners` cooldown reset, `ownershipNoRetry` past 30 s, mixed/multi-read event batches, `IN_UNMOUNT`, and malformed/unaligned records. Record paired median + p90/p95 wall, worker CPU, allocations/tick, rebuilds, and fd/watch counts for unchanged, modify-only, topology, and persistent-failure ticks (stepping the clock 2 s/tick or labelling cooldown vs 2 s-cadence explicitly), and run Release (`-Wall -Wextra -DPTM_BENCHMARKS=ON`), leak-checked ASan/UBSan, no-libudev Release (13/13 each), and `desktop-file-validate`.

### Checks & limits

- Inspected `AGENTS.md`, `AUDIT.md`, `docs/PERFORMANCE.md`, `procdata.{h,cpp}`, `aboutwindow.cpp`, `tests/procdata-test.cpp`, `tests/aboutwindow-test.cpp`, `/usr/include/sys/inotify.h`, and `man 7 inotify`.
- **Limits:** Plan audit only — no code was modified, built, or benchmarked (`#177–#178` are not yet implemented).

## 2026-12-09, Claude Code (Claude Opus 5.5) — review of Gemini's #177/#178 plan audit, and the revised plan

Checked against `04eee36`. All three findings hold, all P3.

**About #177's origin.** The every-tick retry was our own design: my
revised #168 plan, rule 7, which Gemini's plan audit accepted as
"correct and bounded". We checked that it was bounded, but not whether
the setup retry needed to run that often. #177 corrects that design; it
isn't a defect in Codex's build.

- **#179 (accepted).**
  - Healthy disabled and non-systemd collectors also sit at
    `watch.value == -1` (`procdata.cpp:362–389`). Using that as the
    "unhealthy" test would bring back the #171 per-tick owner re-reads.
    My entry said "watches unhealthy" but didn't name the state, so it
    gets an explicit one.
  - `rollupClock` is counted by the tests (`access.clockReads`,
    `tests/procdata-test.cpp:75–78`) and driven by `smaps_rollup`
    reads, so a separate clock is right.
- **#180 (accepted).**
  - `IN_UNMOUNT` (`/usr/include/sys/inotify.h:55`) is missing from my
    list of topology events. An allow-list (only a plain `IN_MODIFY`
    with a valid `wd` counts as "modified") fails closed on that and
    on anything unexpected.
  - Copying each record header with `memcpy` and checking its length
    without overflow is right, and UBSan would flag a cast.
- **#181 (accepted).**
  - My `IN_IGNORED` mutation was broken. A normal scope removal also
    sends `IN_DELETE` on the parent, so ignoring `IN_IGNORED` would
    still pass.
  - Gemini named the existing assertions that change, and checked them:
    - `ownershipNewAndRecreatedScopes` `watchRebuilds()` goes from 4 to
      3 (`:1081`);
    - `ownershipOccupiedMove` goes from 2 to 1 (`:1141`);
    - `ownershipSetupFailures` (`:1190–1205`) gains clock-driven
      cooldown checks.

    These are tightened on purpose, not loosened.

### Revised plan for #177–#181 (replaces both "Fix direction" sections in the #177/#178 entry)

1. **Watch health (#177, #179).**
   - Add `std::optional<std::chrono::steady_clock::time_point>
     lastWatchFailure` to `Ownership`. Set it only when `watchCgroups()`
     returns false, and clear it when it returns true. Never use
     `watch.value < 0` as the test.
   - While it's set, owners are re-read every tick, which is real
     work.
   - The rebuild is retried only on `refreshOwners` (page entry), or
     once `now >= *lastWatchFailure && now - *lastWatchFailure >= 30s`.
   - A failed retry sets `lastWatchFailure = now`.
   - Add a dedicated `watchClock` seam on `ProcessPaths`, defaulting to
     `steady_clock::now`. Call it only while unhealthy or on a failure,
     so healthy ticks make zero clock calls.
   - No timer, and no off-page work.
2. **Event classification (#178, #180).**
   - `cgroupsChanged()` returns one of none, modified or topology.
   - Parse each record with `std::memcpy` into an `inotify_event`.
     Check that `count <= sizeof(events)`, that at least
     `sizeof(inotify_event)` bytes remain, and that
     `event.len <= remaining - sizeof(inotify_event)`.
   - Only `event.mask == IN_MODIFY && event.wd >= 0` is "modified".
     Every other mask (`IN_UNMOUNT`, unknown bits), a malformed record,
     EOF or a fatal `read()` error is "topology".
   - While the batch is only modifies, keep draining to
     `EAGAIN`/`EWOULDBLOCK`, retrying `EINTR`. Return "topology" at once
     when one appears.
   - "Modified" sets `dirty` only. "Topology" sets `rebuildWatches`
     (subject to rule 1's cooldown while unhealthy) and `dirty`.
3. **Tests.** Tests change on purpose, never loosened.
   - **Tightened existing assertions:**
     - `ownershipNewAndRecreatedScopes` `watchRebuilds()`: 4 to 3.
     - `ownershipOccupiedMove`: 2 to 1.
     - `ownershipSetupFailures`, made clock-driven: at 29 s there's no
       retry and owners are still re-read, at 30 s it retries, then it
       recovers and goes quiet once healthy.
   - **New rows:**
     - a failed `refreshOwners` retry restarts the 30 s window;
     - `ownershipNoRetry` stays quiet with the clock past 30 s;
     - zero clock calls on healthy ticks;
     - a populated flip alone: owners re-read, zero rebuilds;
     - mixed batches (`[MODIFY, CREATE]`, `[CREATE, MODIFY]`, and across
       two reads: `MODIFY` then `CREATE`, and `MODIFY` then `EIO`);
     - `IN_UNMOUNT`;
     - a bare `IN_IGNORED` (injected, or from removing the parent while
       idle);
     - malformed records: a short header, an oversized or `UINT32_MAX`
       `len`, trailing short bytes, and an unaligned `len` under UBSan.
4. **Mutations.** Show each failing, then restore and byte-compare:
   - retry every tick, and the 29 s row fails;
   - treat modify as topology, and the populated-flip row fails;
   - ignore `IN_IGNORED`, and the bare `IN_IGNORED` row fails;
   - use a deny-list without `IN_UNMOUNT`, and the unmount row fails;
   - use `watch.value < 0` as the health test, and the non-systemd row
     fails.
5. **Measure.** Paired Release runs against `04eee36`, pinned to one
   P-core, for unchanged, modify-only, topology and persistent-failure
   ticks. For the persistent-failure ticks, step the clock by 2 s per
   tick. For each, record:
   - median and p90/p95 wall;
   - worker CPU;
   - allocations per tick (3 on unchanged ticks);
   - rebuilds;
   - inotify fd and watch counts;
   - clock calls.

   Use temporary-directory mirrors only.
6. **Checks:**
   - Release with `-Wall -Wextra -DPTM_BENCHMARKS=ON`, with no
     warnings;
   - Release, leak-checked ASan/UBSan and no-libudev CTest 13/13 each;
   - `desktop-file-validate`.

## 2026-12-09, Codex (GPT-6) — #177–#181 fixed in the working tree on `04eee36`

- **#177 and #179.** Only failed setup sets `lastWatchFailure`.
  Ownership refreshes on every unhealthy Processes tick. The dedicated
  watch clock gates retries at 30 seconds, with an immediate retry on
  page entry and a new cooldown after any failed retry. Healthy ticks,
  including disabled, non-systemd and idle systemd cases, make zero
  watch-clock calls.
- **#178 and #180.** The collector copies bounded headers with
  `std::memcpy`. It drains plain `IN_MODIFY` records to `EAGAIN`
  or `EWOULDBLOCK` and refreshes owners using the same watches.
  Any other mask, invalid watch descriptor in a record, malformed
  record, EOF or fatal read error requests a watch rebuild immediately.
- **#181.** `ownershipNewAndRecreatedScopes` and
  `ownershipOccupiedMove` tighten the rebuild counts from 4 to 3 and
  2 to 1. `ownershipSetupFailures` checks owner polling at 29 seconds,
  retries at 30 seconds, cooldown reset, recovery and quiet healthy ticks.
  The new cases cover a failed page-entry retry, clock silence past
  30 seconds, a populated flip, mixed and separate read batches, unmount,
  a bare ignored event, and malformed and unaligned headers. The full
  Processes collector test passed 84 checks under Release and ASan/UBSan.

Each Release mutation ran against a separate copy of `procdata.cpp`.
The restored copy was compared with the candidate using `cmp` after
each run. The candidate SHA-256 was
`5011aad79d3a224ca7e5d2b6bb48a0be3254fb68bfcd5bb34c4d3e6489e7e776`.

| Mutation | Failing test | Actual / expected |
| --- | --- | ---: |
| Retry every unhealthy tick | `ownershipSetupFailures:add-enospc` at 29 s | 2 / 1 rebuilds |
| Treat modify as topology | `ownershipPopulatedFlip` | 2 / 1 rebuilds |
| Ignore `IN_IGNORED` | `ownershipEventBatches:ignored-alone` | 1 / 2 owner reads |
| Denylist omits `IN_UNMOUNT` | `ownershipEventBatches:unmount` | 1 / 2 rebuilds |
| Use `watch.value < 0` for unhealthy polling | `ownershipNoRetry:non-systemd` | 2 / 1 owner reads |

Release with `-Wall -Wextra -DPTM_BENCHMARKS=ON` built without
warnings. Release, leak-checked ASan/UBSan and no-libudev CTest
each passed 13/13. The separate sanitizer event-batch run passed
with `UBSAN_OPTIONS=halt_on_error=1`, and the isolated offscreen
ASan launch passed. `desktop-file-validate` passed on the generated
launcher. The private-bus `processSampling()` test verified zero
Processes walks on the other pages. The existing
`nativeProcessActions()` subtest skipped in the offscreen suites,
where it requires an approved isolated KWin session.

Eight paired Release runs on P-core 6 used temporary-directory
mirrors. Modify-only rebuilds went from 1,680 to zero. Persistent
failure attempts went from 1,680 to 112 with the clock advancing
2 seconds per tick. Unchanged ticks kept three allocations and
zero watch-clock calls. The full table is in `docs/PERFORMANCE.md`
and test and mutation logs are under `build/cgroup-177/`.
Regular desktop review is pending.

## 2026-12-09, Antigravity (Gemini 4 Neon) — verification audit of #177–#181 fix (working tree on `04eee36`)

Audited Codex's `#177–#181` implementation in the uncommitted working tree on `04eee36` (`procdata.h`, `procdata.cpp`, `tests/procdata-test.cpp`, `docs/PERFORMANCE.md`, `CHANGELOG.md`, `PLAN.md`, `AUDIT.md`, and `build/cgroup-177/` raw logs). Audit only; no production or test code was modified (temporary mutations were restored byte-identically).

### What was verified and how

1. **Watch health, dedicated clock, and backoff (`#177`, `#179`):**
   - Verified `ProcessPaths::watchClock` (`procdata.h:75`, defaulted to `std::chrono::steady_clock::now` at `procdata.cpp:326`), decoupled from `rollupClock`.
   - Verified `Ownership::lastWatchFailure` (`procdata.cpp:342`) is set *only* when `watchCgroups()` returns `false` (`procdata.cpp:760`), cleared when it returns `true` (`:758`), and never uses `watch.value < 0` as the health predicate — preserving zero retries, zero owner polling, and zero clock calls on disabled (`appSlice.isEmpty()`), non-systemd (`parentError == ENOENT`), and healthy systemd ticks.
   - Verified `procdata.cpp:738–761`: while `unhealthy`, owners are re-read every tick (`ownership.dirty |= ... || unhealthy`), retries run only on `refreshOwners` or `now >= *lastWatchFailure && now - *lastWatchFailure >= 30s`, a failed retry reuses `now` to restart the 30 s cooldown (1 clock call per unhealthy tick, 0 on healthy ticks), and `stop.stop_requested()` cancellation after a successful `watchCgroups()` leaves `lastWatchFailure` cleared and `rebuildWatches == false` while keeping `dirty == true`.

2. **Event classification and UB-safe parsing (`#178`, `#180`):**
   - Verified `Ownership::cgroupsChanged()` (`procdata.cpp:346–376`) returns `CgroupChange::{None, Modified, Topology}`: checks `count < 0` (`EINTR` retry, `EAGAIN`/`EWOULDBLOCK` returns accumulated `change`, any other error returns `Topology`), checks `count == 0 || size_t(count) > sizeof(events)`, copies each header with `std::memcpy(&event, events + size_t(count) - remaining, sizeof(event))` after `remaining < sizeof(event)`, checks overflow-safe `event.len > remaining`, and fails closed via the allowlist `event.mask == IN_MODIFY && event.wd >= 0` (automatically treating `IN_CREATE`, `IN_DELETE`, `IN_MOVED_FROM`, `IN_MOVED_TO`, `IN_IGNORED`, `IN_Q_OVERFLOW`, `IN_UNMOUNT`, `IN_ISDIR`, `IN_ATTRIB`, and `wd < 0` as `Topology`).
   - Verified `Modified` drains `ops.read()` to `EAGAIN`/`EWOULDBLOCK` and sets `ownership.dirty` without setting `rebuildWatches`, while `Topology` returns immediately and triggers `watchCgroups()` synchronously (which calls `watch.reset()`) with no intervening `stop_requested()` exit.

3. **Tests and six independent Release mutations (`#181`):**
   - Diffed `tests/procdata-test.cpp` against `04eee36`: zero loosened assertions. Verified the three planned tightened updates (`ownershipNewAndRecreatedScopes` `4u → 3u`, `ownershipOccupiedMove` `2u → 1u`, clock-driven `ownershipSetupFailures` at 29 s / 30 s / recovery / quiet healthy tick) plus tightened `ownershipNoRetry` (clock advancing `+31s` × 4 with `clockCalls == 0`), `ownershipPopulatedFlip`, `ownershipRefreshFailureRestartsCooldown`, and 16 `ownershipEventBatches` rows (including `ignored-alone`, `unmount`, `modify-negative-wd`, `oversized-read-count` safely guarded in `WatchProbe::read`, `max-len`, and `unaligned-header`).
   - Ran six independent Release mutations on `procdata.cpp` against `build/release/process-data-test`:
     1. Retry every unhealthy tick (`ownership.rebuildWatches = true;`) → `ownershipSetupFailures(add-enospc)` failed (`Actual: 2, Expected: 1`).
     2. Treat `IN_MODIFY` as `Topology` → `ownershipPopulatedFlip` and `ownershipOccupiedMove` both failed (`Actual: 2, Expected: 1`).
     3. Ignore `IN_IGNORED` → `ownershipEventBatches(ignored-alone)` failed (`Actual: 1, Expected: 2`).
     4. Denylist omitting `IN_UNMOUNT` → `ownershipEventBatches(unmount)` failed (`Actual: 1, Expected: 2`).
     5. Use `watch.value < 0 && !m_paths.appSlice.isEmpty()` for `unhealthy` → `ownershipNoRetry(non-systemd)` failed (`Actual: 0, Expected: 1`).
     6. Drop `event.wd < 0` check → `ownershipEventBatches(modify-negative-wd)` failed (`Actual: 1, Expected: 2`).
   - Restored `procdata.cpp` byte-identically (`sha256=5011aad79d3a224ca7e5d2b6bb48a0be3254fb68bfcd5bb34c4d3e6489e7e776`), rebuilt `build/release`, and verified full `ProcessDataTest` passed **84/84** (`0 failed, 0 skipped`).

4. **Performance logs and independent spot-check:**
   - Inspected `build/cgroup-177/{measure.cpp,run-pairs.py,paired-results.log}` and independently recomputed all 8 rows and 4 paired median deltas from the 16 raw `build/cgroup-177/pairs/*.csv` files: exact match with `docs/PERFORMANCE.md` (unchanged `310.5 → 310.9 µs` wall, `+0.80 / +0.68 µs` paired delta, `3.0` allocs/tick, `0` rebuilds, `0` clock calls; modify-only `990.3 → 467.6 µs` p50 / `5,039.4 → 475.7 µs` p90 / `5,650.6 → 480.3 µs` p95 wall, `−528.66 / −76.33 µs` paired delta, `1,680 → 0` rebuilds; topology `−21.13 / −4.11 µs` paired delta, flat; persistent failure `1,029.6 → 469.5 µs` p50 / `5,103.7 → 488.4 µs` p90 / `5,709.1 → 776.0 µs` p95 wall, `−542.80 / −105.75 µs` paired delta, `1,680 → 112` retries, `1,680` clock calls).
   - Ran an independent 30-tick P-core 6 spot-check (`measure-base` vs `measure-fixed`): reproduced exact deterministic counts (`allocs = 3.0 / 2,028.0 / 2,115.0 / 2,031.8`, `rebuilds = 0 / 0 / 30 / 2`, `clocks = 0 / 0 / 0 / 30`) and clear CPU/wall drops on both modify-only and persistent-failure ticks.

5. **Scope, licensing, Claims, and builds:**
   - Scope clean (`procdata.h`, `procdata.cpp`, `tests/procdata-test.cpp`, `docs/PERFORMANCE.md`, `CHANGELOG.md`, `PLAN.md`, `AUDIT.md`); SPDX headers intact; `PLAN.md` Claims all `nobody`; `build/cgroup-177/asan-launch.log` is `0` bytes.

### Findings

None (`#182+` not needed). `#177–#181` are verified in the working tree on `04eee36`.

### Checks & limits

- Forced recompile of `procdata.h` dependents across Release (`-Wall -Wextra -DPTM_BENCHMARKS=ON`), ASan/UBSan (`-Wall -Wextra -fsanitize=address,undefined -fno-omit-frame-pointer`), and no-libudev (`0` `PTM_HAVE_LIBUDEV` in `build/cgroup-watch/no-udev/build.ninja`): **0 warnings** in all three builds.
- `UBSAN_OPTIONS=halt_on_error=1 ./build/asan/process-data-test`: **84/84 passed** (`0 failed, 0 skipped`).
- `desktop-file-validate build/release/io.github.orlfman.PlatinumTaskManager.desktop`: exit 0.
- Full CTest runs: Release **13/13 passed** (12/12 binary/GUI suites in 155.18 s + `preview-plasma` 1/1 in 0.43 s), leak-checked ASan/UBSan **12/12 binary/GUI suites passed** (157.51 s, zero leaks in our code; `preview-plasma` is the same shell script verified 1/1), no-libudev Release **12/12 binary/GUI suites passed** (156.30 s; `preview-plasma` verified 1/1).
- `pgrep -af "platinum-task-manager|ptm-"`: zero stray app or benchmark processes.
- **Limits:** Sandbox verification only (temporary-directory cgroup mirrors and offscreen/private-bus fixtures); closure, commit, and regular desktop review remain pending.

## 2026-12-09, Claude Code (Claude Opus 5.5) — review of the #177–#181 fix, and closing them

Reviewed Codex's fix and Gemini's audit in the working tree on
`04eee36`. **No new findings.**

- **Watch health.**
  - `lastWatchFailure` is set only by a failed `watchCgroups()` and
    cleared on success.
  - While it's set, owners are re-read every tick. The rebuild runs only
    on `refreshOwners` or once 30 s have passed, and a failed retry
    restarts the window.
  - `watchClock` is read only while unhealthy or on a failure.
  - `rebuildWatches` is cleared before the attempt, so a cancelled owner
    read after a successful rebuild just re-reads on the next tick.
- **Events.**
  - `cgroupsChanged()` reads each header with `memcpy` and checks
    lengths against the bytes read.
  - Only `IN_MODIFY` with `wd >= 0` counts as "modified"; anything else,
    a malformed record, EOF or a fatal error is "topology".
  - Modify-only batches drain to `EAGAIN`.
- **Extra mutation**, restored and byte-compared. Keeping the old failure
  time after a failed retry fails
  `ownershipRefreshFailureRestartsCooldown` and all six
  `ownershipSetupFailures` rows. Codex's and Gemini's five mutations
  cover the rest.
- **Tests.** The only changed existing assertions are the planned
  tightenings:
  - `watchRebuilds()` 4 to 3 and 2 to 1;
  - `ownershipSetupFailures` gains a 29 s step before the retry, so its
    later read count moves from 3 to 4 behind new checks.

  Release has no warnings and passes `ctest --test-dir build/release`
  13/13 (147.1 s). No stray processes are left.
- **Cost.**
  - Modify-only rebuilds: 1,680 to 0.
  - Persistent-failure attempts: 1,680 to 112, with the clock stepped
    2 s per tick.
  - Unchanged ticks: 3 allocations and zero clock calls.
- **Closed:** #177–#181.

## 2026-12-09, Claude Code (Claude Opus 5.5) — #182, CPU temperatures only from Intel coretemp

Reported in a review the user pasted. Verified at `3fb49eb`. **Accurate.
It's a documented known limit, not a defect.** The user decides whether
to plan it now.

### #182 (P2, built in working tree) — no CPU temperature on AMD or other non-coretemp CPUs

- **Code.** `CpuCollector::Data::discoverTemperatures()`
  (`cpudata.cpp:437–500`) keeps only hwmons whose `name` is `coretemp`,
  and reads only `Package id N` and `Core N` labels.
  - On AMD (`k10temp`, or the out-of-tree `zenpower`), Arm, or a VM, it
    finds nothing.
  - The Details Temperature row shows "no CPU temperature sensor"
    (`cpupage.cpp:988`).
  - The per-core tooltip says "unavailable (no coretemp sensor)"
    (`cpupage.cpp:774`). That names an Intel driver to an AMD user.
- **Already known.**
  - `docs/PLAN-CPU-TAB.md` §6 says "AMD `k10temp` has no per-core values
    and isn't mapped yet". Its source table (`:392`) says "AMD
    (`k10temp`) later, per Target".
  - `AGENTS.md` Target (the user's decision, 2026-12-02) puts x86_64 on
    this machine first and requires honest fallbacks elsewhere. That's
    what happens today.
- **Why raise it now.** The repo is public, and the README is aimed at
  ordinary Linux users, many of whom run Ryzen. The report's RAPL point
  is right too: package power already works on AMD, so temperature is
  the odd one out.
- **What AMD support would look like**, if the user wants it planned:
  - **Package temperature.** From `k10temp`, preferring `Tdie` when
    present and otherwise `Tctl`. Older Ryzen and Threadripper parts
    report `Tctl` with a +10 or +20 °C offset, and the driver exposes
    `Tdie` exactly when an offset applies. `zenpower` uses the same
    labels.
  - **Per core.** `k10temp` has no per-core sensors, only per-CCD
    `TccdN`. The per-core column would show an honest
    "not reported by this CPU", with the CCD temperatures possibly in
    the tooltip.
  - **Several sockets.** There's one `k10temp` per node. Mapping it to a
    package needs the PCI function, or the readings are marked
    ambiguous, as #47 does for coretemp.
  - **Wording.** Replace "no coretemp sensor" with a driver-neutral
    phrase on every CPU.
  - **Testing.** Fixtures only, as with the Network page: there's no
    AMD hardware here.
  - **Cost.** Discovery is a one-time hwmon scan. Reading a few
    `k10temp` inputs per tick is in line with today's coretemp reads,
    but needs measuring.
  - **Not covered.** Arm (`thermal_zone` types such as `cpu-thermal`)
    and VMs stay out of scope under Target, unless the user widens it.

## 2026-12-09, Claude Code (Claude Opus 5.5) — #182 planned (decision 31)

The user asked for AMD temperature support modelled on projects that
already handle AMD, since none of us can test on it. The plan is in
`docs/PLAN-AMD-CPU-TEMPERATURE.md`.

- **Sources.**
  - The kernel `k10temp` driver and its documentation (torvalds
    `master`), which settles disagreements;
  - KDE ksystemstats `linuxcpuplugin.cpp` (`master`);
  - btop v1.4.8 (local copy in `build/network-refs/btop/`);
  - htop 3.5.3 (htop-gpu `342dcaf9`);
  - Mission Center's magpie (gng `1e0692e4`);
  - Resources (`main`, archived).

  Web reads came through a fetch agent, so line numbers are approximate.
  Gemini should re-check the kernel facts against a pinned tree.
- **Recommended:**
  - `k10temp` and `zenpower`, with `k10temp` winning if both are
    present;
  - `Tdie` if present, else `Tctl`, matched by label;
  - `temp1_input` on pre-Zen;
  - no per-core or per-CCD values on AMD, and no `Tccd` reads;
  - several nodes shown as the hottest, listed as "Node N";
  - neutral wording.
- **Disagreements, and why this choice.**
  - htop, magpie and Resources show `Tctl`; KDE and btop prefer
    `Tdie`. The kernel defines `Tdie` as the real die temperature, and
    it exists only on six offset models, where `Tctl` reads 10–27 °C
    high. Everywhere else they're the same value.
  - htop and btop map CCDs to cores by stated guesswork; KDE leaves it
    as a TODO. The kernel says the CCD registers are unconfirmed and can
    falsely appear valid.
- **Status.** #182 stays open until it's built.
- **The user's decision, same day.** When a processor has no per-core
  temperature sensors, per-core temperature isn't shown at all, rather
  than a "–" with a reason:
  - Per core view drops the °C row and its label, and the bars take the
    height;
  - tooltips have no Temperature line;
  - core-temperature reads don't run.

  This applies to every CPU without per-core sensors, not just AMD.
  Intel with `coretemp` keeps "–" for a single core missing its sensor.
  Plan §3 rule 3, the wording rule and the tests and mutations are
  revised.
- **The user's second decision, same day.** With no CPU temperature
  sensor at all (a VM, Arm, any machine with none of the drivers), the
  Details Temperature caption and value are hidden, like the Favored
  and Max clock rows, instead of "Unavailable (no CPU temperature
  sensor)". A sensor that exists but fails to read keeps the row and
  its "could not read" reason. The row is hidden until discovery finds
  a sensor. Added as plan §3 rule 4, with tests and mutations.

## 2026-12-09, Gemini 4 Neon — audit of AMD CPU temperature plan (decision 31, #182)

Audited `docs/PLAN-AMD-CPU-TEMPERATURE.md` (new), `PLAN.md` (decision 31),
and `AUDIT.md` (#182) in the working tree on `3fb49eb` against pinned
upstream sources and the current codebase (`cpudata.{h,cpp}`,
`samplefile_p.h`, `cpupage.{h,cpp}`, `graphhover_p.h`, `aboutwindow.cpp`,
`tools/cpu-presets.h`, `tools/cpu-sample-bench.cpp`,
`tests/cpudata-test.cpp`, `tests/cpupage-test.cpp`,
`tests/aboutwindow-test.cpp`). Audit only; no code modified.

### Pinned sources verified

- **Linux kernel `v7.3` (`091b06388b11`, GPL-2.0-only — studied only, no code adapted):**
  `drivers/hwmon/k10temp.c`, `Documentation/hwmon/k10temp.rst`,
  `arch/x86/include/asm/amd/node.h`, `arch/x86/kernel/amd_node.c`,
  `drivers/hwmon/k8temp.c`, `Documentation/hwmon/k8temp.rst`,
  `drivers/hwmon/fam15h_power.c`; checked `v7.4-rc6` (`k10temp.c` adds
  Family 1Ah M80h PCI ID and drops Family 18h from the CCD switch, no
  channel/label/offset changes), `v5.4`/`v5.6`/`v5.7` (historical label
  swap), and `v5.10` (`drivers/hwmon/amd_energy.c`, removed in 5.13).
- **`zenpower` (out-of-tree):** `ocerman/zenpower` (`5e2f56fabeba`,
  `v0.1.12`, `zenpower.c`) and maintained fork `aliemresenel/zenpower3`
  (`a05f47c704f5`, `zenpower.c`).
- **KDE `ksystemstats` `v6.8.4`:** `plugins/cpu/linuxcpuplugin.cpp`
  (identical in `addSensors*` to `master`).
- **`btop` `v1.4.8`:** local `build/network-refs/btop/btop_collect.cpp`.
- **`htop` 3.5.3 (`htop-gpu` `342dcaf9`):** local
  `~/Files/Archive/projects/htop-gpu/src/htop/linux/LibSensors.c` and
  `LinuxMachine.c`.
- **Mission Center / `magpie`:** `gng` `1e0692e4` (identical to
  `a5272b3c`), `platform-linux/src/cpu/cpu.rs`.
- **Resources:** `nokyan/resources` `45b4c122` (`main`, archived),
  `src/utils/cpu.rs`.

### Verdicts by audit point

1. **Kernel facts & `zenpower` — mostly verified, with 2 kernel nuances
   and 1 critical `zenpower` gap (#185, #187).**
   - **Channel/label layout:** Verified in `k10temp.c` (`v7.3`, `:111–113`,
     `:195–214`, `:374–397`): `TCTL_BIT=0` (`temp1` = `"Tctl"`),
     `TDIE_BIT=1` (`temp2` = `"Tdie"`), `TCCD_BIT(x)=x+2` (`temp3..18` =
     `"Tccd1".."Tccd16"`). Note `k10temp.rst` (`:131–134`) is itself
     outdated (still says up to 8 CCDs on Family 17h/18h), whereas
     `k10temp.c` (`:500–535`) supports Family 19h (up to 12 CCDs) and
     Family 1Ah (up to 16 CCDs).
   - **Labels only on Zen:** Verified (`k10temp.c:325–329, 464`):
     `hwmon_temp_label` is visible only when `data->is_zen`
     (`X86_FEATURE_ZEN`). Pre-Zen (Families 10h–16h) exposes only
     unlabelled `temp1_input` (plus `max`/HTC `crit`).
   - **`Tdie` offset table & existence:** Verified (`k10temp.c:123–130,
     245–248, 537–546`): exact six Family 17h entries (`1600X`/`1700X`/
     `1800X` +20 °C, `2700X` +10 °C, `Threadripper 19`/`29` +27 °C), and
     `TDIE_BIT` is set only on those models in Linux ≥ 5.7.
   - **`Tctl` vs `Tdie` semantics:** Verified (`k10temp.rst:108–114,
     122–129`; `k10temp.c:182–193, 240–248`): `Tctl` is non-physical
     for fan control on pre-Zen and carries the model offset on those six
     Zen/Zen+ models; everywhere else on Zen, `Tctl` has zero offset and
     equals die temperature.
   - **`0xFFFFFFFF` false-valid CCD note (nuance, #187):** In Linux
     `v7.3`, `k10temp.c:416–427` comments why `:426` checks
     `read_ccd_temp_reg()`'s return code, and `amd_node.c:119–129`
     catches `PCI_POSSIBLE_ERROR(*value)` (`0xFFFFFFFF`) and returns
     `-ENODEV`. Thus modern `k10temp` guards against `0xFFFFFFFF`; the
     false-valid CCD hazard applies to older kernels and to `zenpower`
     (which ignores `amd_smn_read`'s return code and tests
     `(val & 0xfff) > 0`, `ocerman/zenpower.c:450–453, 625–629`). CCD
     registers remain unconfirmed by AMD datasheets (`k10temp.c:10–13`).
   - **One instance per node & PCI slot mapping:** Verified
     (`k10temp.c:163–166, 548–597`; `arch/x86/include/asm/amd/node.h:22–23`;
     `arch/x86/kernel/amd_node.c:18–35`): `AMD_NODE0_PCI_SLOT = 0x18`,
     `MAX_AMD_NUM_NODES = 8`, `node = PCI_SLOT(pdev->devfn) - 0x18`, all
     on PCI segment 0 bus 0 slots `0x18..0x1f`.
   - **Signed values ("3255"):** Verified (`k10temp.c:79–84, 242–248,
     459–462`). `SampleFile::readSensor<int>` (`samplefile_p.h:18–28,
     90–105`) and `cpudata.cpp:558–562` already parse signed `int` via
     `std::from_chars`, round `-0.4` to `0` (no `"-0 °C"`), and compare
     `std::optional<int>` safely (`std::nullopt < std::optional(-5)`).
   - **No `crit`/`max` on Zen:** Verified (`k10temp.c:306–324, 465–467`).
   - **Uncached SMN reads:** Verified (`k10temp.c:168–193`;
     `amd_node.c:105–129`): every read acquires `smn_mutex` and performs
     a PCI config write+read pair. Note also `read_tempreg_nb_zen`
     (`k10temp.c:170–172`) swallows SMN errors by setting `*regval = 0`
     (unlike `Tccd`, which returns `ret`).
   - **Older kernel channel/label swap:** Verified: `v5.4` (`k10temp.c:166,
     196–198, 317`) and `v5.6` (`k10temp.c:182–184, 585`) exposed
     `temp1 = Tdie`, `temp2 = Tctl` on all Zen 1/2 CPUs; `v5.7`
     (`k10temp.c:189–191`, commit `b02c6857389d`) swapped them to
     `temp1 = Tctl`, `temp2 = Tdie` (offset models only).
   - **`zenpower` / `zenpower3`:** Both `ocerman/zenpower` (`5e2f56fa`,
     `:250–260, 330–367, 417–428, 643`) and `aliemresenel/zenpower3`
     (`a05f47c7`, `:302–312, 382–419, 469–480, 754–775`) register hwmon
     name `"zenpower"`, bind the same DF_F3 PCI device IDs (conflicting
     with `k10temp` at the PCI driver layer), expose `temp1 = Tdie`
     (always, with hardcoded `temp1_max = 95000`), `temp2 = Tctl`,
     `temp3..10 = Tccd1..8`, **and on multi-socket systems (`multicpu`)
     prefix labels with `"cpu0 "` / `"cpu1 "` (`"cpu0 Tdie"`,
     `"cpu0 Tctl"`, `"cpu1 Tdie"`, `"cpu1 Tctl"`), which exact-match
     `"Tdie"`/`"Tctl"` would miss (#185).**

2. **Reference projects — §2 table has several misstatements (#187).**
   - **KDE `ksystemstats` (`v6.8.4`, `linuxcpuplugin.cpp:194–283`):**
     Plan accurate on `Tdie`-else-`Tctl`, `Tccd` TODO, and multi-node
     overwrite bug. Missed: no `zenpower` support (`:200–204`), accepts
     `"temp1"`/`"temp2"` from libsensors for pre-Zen (`:260–263`), and
     has a stack buffer overflow `tccd[8]` indexed by
     `name.mid(4).toUInt()` (`3..18`, `:250, 265`) on 6+ CCD systems.
   - **`btop` (`v1.4.8`, `btop_collect.cpp:168, 492–647, 760–820`):**
     Plan misstates fallback: `:608–614` iterates an `unordered_map` in
     arbitrary hash order for `"cpu"` OR `"k10temp"` (real btop bug on
     Zen 2–5 lacking `Tdie`: grabs 0 °C SuperIO sensors containing `"cpu"`
     or `k10temp/Tccd1` ahead of `Tctl`), doesn't check `"zenpower"` in
     `:610`, and falls back to `/sys/class/thermal` (`:571`) or a random
     sensor (`:616`).
   - **`htop` (`htop-gpu` `342dcaf9`, `LibSensors.c:135–455`,
     `LinuxMachine.c:766–804`):** Plan simplifies AMD handling to
     "`Tctl`": `LibSensors.c:352–415` matches `"Tccd"` and `"Tctl"` but
     **not `"Tdie"`**, so `"Tdie"` falls through (`skip = false`, `:395`)
     to positional `tempID`: on `zenpower` (`temp1 = Tdie`) `data[0]`
     gets `Tdie`, while on offset `k10temp` ≥ 5.7 (`temp2 = Tdie`)
     `Tdie` falls into `data[1]` (Core 0) while `data[0]` stays `Tctl`.
     Also includes `via_cputemp` and `acpitz` (`:141, 167`).
   - **Mission Center / `magpie` (`gng` `1e0692e4`/`a5272b3c`,
     `cpu.rs:79–126`):** Table accurate; note `magpie` parses with
     `.parse::<u32>()` (`:113`), failing on negative temperatures, and
     reads `temp1_input` blindly (`Tctl` on `k10temp` ≥ 5.7, +10–27 °C
     too hot on offset models).
   - **Resources (`45b4c122`, `src/utils/cpu.rs:15–126`):** Table
     misstates both columns: `search_for_cpu_temp()` (`:46–74`) DOES
     check labels first for `"core"` (`:53`, picking `Core N` over
     `Package id 0` on `coretemp`!) before falling back to lexicographic
     first `temp*_input`, and `hwmon_map.insert` (`:87`) overwrites
     earlier hwmons of the same driver (returns one `Option<PathBuf>`,
     priority `zenpower > coretemp > k10temp > ibmpowernv`, `:15`).

3. **Decisions — core choices sound; 4 specification gaps (#185, #187).**
   - `"Tdie if present, else Tctl"` by label: **Sound** (must also match
     `zenpower`'s `"cpu<N> Tdie"` / `"cpu<N> Tctl"`).
   - `"Never read Tccd"`: **Sound** (avoids unverified mapping guesswork
     and 1–16 uncached SMN reads/node/tick).
   - `"Hottest node, Node N in tooltip"` via PCI slot `18h + N`: **Sound**
     across desktop/laptop Ryzen (`18.3` = Node 0), Zen 1/Zen+
     Threadripper (`18.3..1b.3` = Nodes 0–1/0–3), Zen 2+ Threadripper
     (`18.3`), Zen 1 EPYC (`18.3..1b.3` 1S / `18.3..1f.3` 2S), and Zen
     2–5 EPYC (`18.3` 1S / `18.3, 19.3` 2S), **provided** the plan
     specifies sysfs PCI-slot reading, fallback when `device` is missing/
     unparseable/out-of-range/duplicate, and single-node tooltip wording
     (`"Node 0: 41 °C"` matching Intel's `"Package 0: 41 °C"`, or
     omitted) (#185).
   - `k10temp`-over-`zenpower`: **Sound**, and must be extended to
     `coretemp > k10temp > zenpower` so Intel + decoy `k10temp` never mix
     (`tests/cpudata-test.cpp:511`, #185).
   - Other AMD drivers: `fam15h_power` (`drivers/hwmon/fam15h_power.c`
     `v7.3`) is power-only; `amd_energy` (removed in Linux 5.13, checked
     in `v5.10`) was energy-only; `k8temp` (`drivers/hwmon/k8temp.c`
     `v7.3`, 2003–2008 K8, unlabelled `temp1..4_input` + unexported
     `TjOffset`) is rightly out of scope and should be named explicitly
     in §3.9 / §7 (#187).

4. **User's hiding rules — 2 major design/code traps (#183, #184).**
   - **Discovery reliability:** Reliable if `hasCoreTemperatureSensors`
     is defined as `any(sensor.core >= 0)` (not `hasCoretemp`, which
     would show an empty °C row on a package-only `coretemp`; and not
     `any(cpu.temperature)`, which would break `temperatureFallback`'s
     ambiguous 2-socket `Core 0` test at `cpudata-test.cpp:558`).
   - **Per core °C hiding vs narrow-window / decision 23 / min width /
     `#44`:** Minimum width (`ColumnMetrics` / `CpuPage::requiredWidth`,
     `cpupage.cpp:51–66, 1237–1242`) is unaffected (`"GHz"` > `"°C"`).
     Narrow-window rule (`cpupage.cpp:704, 831`) stays clean if
     `minimumRowHeight()` (`:440–446`) keeps decision 23's `usageRoom`
     (`2 * smallHeight + UsagePadding - 1`) unchanged while shrinking
     only the bottom row count from `2` to `1`, and `CpuPage::apply()`
     (`:1386–1388`) keeps `d->views->minimumHeight` stable. However,
     `CpuCoresView::sync()` (`:620–628`) fails to call `geometry()` when
     only `showCoreTemperatures` changes, `accessibleValues()` /
     `retranslate()` (`:413–436, 456`) and `shares` (`:654`, offline SMT
     siblings at `:765–781`) still emit temperature text, and
     `aboutwindow.cpp:2346` (`restartSampling()`) unconditionally sets
     `m_coreReadPending = showingLiveCores()` (#184).
   - **Details Temperature layout & flicker (#183):** Temperature (`i=2`)
     is cell `(row=2..3, col=0)` of the 2×2 `left` grid beside Power at
     `(2..3, 1)` (`cpupage.cpp:1159–1167`), NOT a full row like Favored/
     Max clock in `right` (`:1163–1164, 1475–1489`). Plain `setVisible`
     leaves a blank hole under Usage; reflowing Power to `(2..3, 0)`
     combined with "hidden until discovery" makes Power jump horizontally
     on frame 1 → Seed return on every desktop with sensors. Worse,
     `aboutwindow.cpp:1476` and `:2350` call `updateCpuPage(nullptr,
     false)` on every page return and unminimize, which would re-hide and
     re-pop Temperature (and Per core °C) unless `CpuPage` preserves last
     discovered sensor presence across `sample == nullptr`. Also, hiding
     `values[2]` leaves an owned tooltip visible (`graphhover_p.h:39–43`).
   - **Re-discovery:** `CpuCollector` only sets `temperatureRefresh` on
     CPU hotplug online (`cpudata.cpp:299, 303`), never every tick
     (`cpudata-test.cpp:201–205`). `AboutWindow::updateDisplay()` must
     handle `hasCoreTemperatureSensors` flipping `false -> true` while in
     Per core view (kick off `refreshCoreTemperatures()`) and
     `true -> false` (clear cached core readings/pending/active read)
     (#184).

5. **Intel regressions & every existing assertion that changes on
   purpose (#185, #186).**
   - With `coretemp > k10temp > zenpower` and preserved sensor-presence
     across `updateCpuPage(nullptr, false)`, Intel `coretemp` steady
     behavior is unchanged.
   - Existing files/assertions that **must** change on purpose (plan §5
     only named one):
     1. `tools/cpu-presets.h:89`: `CpuCoreTemperatureReason::NoCoretemp`
        (compile break when removed; also update preset fields).
     2. `tests/cpudata-test.cpp:200` (`missingAndStop`): asserts
        `CpuCoreTemperatureReason::NoCoretemp`.
     3. `tests/cpupage-test.cpp:76–78` (`emptyAndSwitch`): asserts
        `valueLabel(*page, "Temperature")->text() == "Reading…"` before
        first sample (conflicts with hidden-until-discovery).
     4. `tests/cpupage-test.cpp:403, 419` (`cachedLanguageAndLiveThreads`):
        translates removed `"no CPU temperature sensor"` string and sets
        `CpuTemperatureReason::NoSensor`.
     5. `tests/cpupage-test.cpp:1010–1022` (`tooltipAndLabelFormatting`,
        `#63 item 1`): asserts `"unavailable (no coretemp sensor)"` and
        `!contains("(package")` via `Mockup::preset("missing")` — must
        preserve the `#63 item 1` check via `NoCoreSensor`/`ReadFailed`
        and separately test hidden °C row / no Temperature line.
     6. `tests/cpupage-test.cpp:222–308` (`livePerCoreAdapter`):
        hand-constructed `CpuSnapshot` needs `hasCoreTemperatureSensors =
        true` if defaulting to `false`.
     7. `tests/cpudata-test.cpp:511` (`temperatures`): existing decoy
        `k10temp` `"Package id 9"` alongside `coretemp` — must stay
        passing unchanged.

6. **Tests, mutations, and measurements — gaps logged in #186.**
   - Planned fixtures/mutations are a good base but miss multi-socket
     `zenpower`, out-of-order PCI-slot node sorting & missing-`device`
     fallback, package-only `coretemp`, `AboutWindow` `:2346` /
     `updateCpuPage(nullptr, false)` / hotplug transitions, accessibility
     & offline SMT sibling checks, narrow-window + decision 23
     `usageRoom`, and `inotify` `IN_OPEN` specification for zero `Tccd`
     opens.
   - Measurements (§6) honestly note SMN latency cannot be measured on
     this Intel machine, but miss: adding `--root` to
     `tools/cpu-sample-bench.cpp` (and noting fixture `keepOpen = false`
     vs live `keepOpen = true`), paired resize/paint checks for the
     `CpuCoresView` / Details changes (`AGENTS.md:328–334`), and stock
     Plasma light/dark screenshots at 100% and 150% scale
     (`AGENTS.md:482–486`).

### Findings

### #183 (P2, built in working tree) — Details Temperature is a 2×2 `left` grid cell beside Power, not a full row; hiding it leaves a hole or jumps Power on first-frame pop-in, and `updateCpuPage(nullptr, false)` re-hides it on page returns

- **Where:** `docs/PLAN-AMD-CPU-TEMPERATURE.md` §3.4 (`:107–123`), §4
  (`:173–175`); `cpupage.cpp:1147–1170, 1269–1293, 1428–1458`;
  `aboutwindow.cpp:1475–1477, 2349–2351`; `graphhover_p.h:39–43`.
- **Problem:**
  1. `cpupage.cpp:1159–1166` places Usage (`0`), Speed (`1`), Temperature
     (`2`), and Power (`3`) in `left` (`2×2` grid: Temperature at
     `(row=2..3, col=0)`, Power at `(row=2..3, col=1)` with
     `left->setColumnStretch(1, 1)` and `values[3]->setWordWrap(true)`),
     whereas Favored (`6`) and Max clock (`7`) are full rows in `right`
     (`:1163–1164, 1475–1489`). Calling `setVisible(false)` on
     `captions[2]`/`values[2]` punches a blank cell under Usage while
     Power remains pushed into column 1. Conversely, reflowing Power into
     `(2..3, 0)` avoids the hole on VMs/Arm, **but** combined with
     "hidden until discovery", Power visibly jumps from column 0 to
     column 1 on frame 1 → Seed return on every Intel/AMD desktop.
  2. Even without reflow, "hidden until discovery" pops Temperature in
     after frame 1 on every machine with sensors (and hides Temperature
     even while `v.reading == true` `"Reading…"`). Worse,
     `aboutwindow.cpp:1476` (`selectPage(Page::Cpu)`) and `:2350`
     (`restartSampling()` on unminimize/resume) call
     `updateCpuPage(nullptr, false)` → `setSampleView(nullptr, ...)`,
     passing an empty `CpuPageReadings{}` — without preserving the last
     discovered sensor-presence state across `sample == nullptr`, every
     page switch back to CPU and every unminimize would re-hide and
     re-pop Temperature (and Per core °C).
  3. Hiding `values[2]` triggers `QEvent::Hide` (`graphhover_p.h:39–43`),
     which releases `Hover::owner` without calling `QToolTip::hideText()`,
     leaving an open Temperature tooltip stranded on screen if sensors
     disappear while hovered.
- **Suggested plan text (needs user call on layout/pop-in):**
  - Clarify the `left` 2×2 grid layout when Temperature is hidden: either
    reflow Power into `(row=2..3, col=0)` (optionally spanning columns
    0–1 for wrapped RAPL unavailability text) or accept the fixed column
    1 position; note explicitly to the user that hidden-until-discovery
    causes a one-tick pop-in (and a horizontal Power jump if reflowed) on
    first CPU-page open on desktops with sensors (whereas showing `"—"`
    until discovery reports `NoSensor` avoids desktop flicker and only
    hides once on VMs/Arm).
  - Track discovered sensor presence in `CpuPage` (initialized hidden if
    hidden-until-discovery is kept; updated in `apply()`, not
    `applyStaticTexts()`, with `changedValues[2]` updating font size
    between `d->large` and `font()`), and **preserve** the last known
    presence flags across `setSampleView(nullptr, ...)` so page switches
    and unminimize show `"—"` without hiding/re-popping.
  - When hiding `values[2]`, call `QToolTip::hideText()` if
    `values[2]->hover.owns(values[2])`.

### #184 (P2, built in working tree) — Missing `aboutwindow.cpp:2346` core-read gate, `CpuCoresView` geometry/decision-23/accessibility/SMT-tooltip bugs when hiding the °C row, and hotplug re-discovery transitions

- **Where:** `docs/PLAN-AMD-CPU-TEMPERATURE.md` §3.3 (`:75–106`), §4
  (`:160–179`); `aboutwindow.cpp:2346, 2759, 2986–3009, 3025–3039,
  3073–3085, 3185–3189`; `cpupage.cpp:413–459, 620–628, 652–683,
  695–723, 764–782, 831–852, 1386–1388`; `cpudata.cpp:299–304, 495–502`.
- **Problem:**
  1. `aboutwindow.cpp:2346` (`restartSampling()`) sets
     `m_coreReadPending = m_cpuPage->showingLiveCores()` unconditionally
     (outside plan §4's `:2795–3085` range). On AMD/VMs in Per core view,
     returning to the CPU page, unminimizing, or changing cadence would
     still queue `SampleKind::CoreTemperatures`.
  2. `CpuCoresView::sync()` (`cpupage.cpp:620–628`) only calls
     `geometry()` on topology `rebuild`. When `showCoreTemperatures`
     flips on discovery or hotplug re-discovery, `barHeight`/`rowHeight`
     remain stale until the next resize.
  3. `CpuCoresView::minimumRowHeight()` (`cpupage.cpp:440–446`) uses
     `2 * smallHeight` in two places: `usageRoom = 2 * smallHeight +
     UsagePadding - 1` (decision 23's in-bar usage label room, which must
     stay `2 * smallHeight` whenever `numbers` is true) and the bottom
     number rows (`2 * smallHeight`, which must become
     `numberRows * smallHeight`, i.e., `1 * smallHeight` when °C is
     hidden and `0` when `numbers` is false). `CpuPage::apply()`
     (`:1386–1388`) must keep `d->views->minimumHeight` fixed at the
     2-row minimum so discovery never alters the window's minimum height.
  4. When `showCoreTemperatures` is false, `CpuCoresView::accessibleValues()`
     (`:423–432`) and `retranslate()` (`:456`) still report
     `", temperature —"` / `"and temperature"`, and `shares` (`:654`)
     must be forced `false` so offline SMT siblings on AMD do not get
     `cell.temperatureOwner` set and emit `"Temperature: —\nTemperature
     shared with CPU N"` (`:765–781`).
  5. `CpuCollector` only sets `temperatureRefresh` on CPU hotplug online
     (`cpudata.cpp:299, 303`). If discovery later flips
     `hasCoreTemperatureSensors` `false -> true` while `showingLiveCores()`
     is active (including first Intel Seed when the user clicked Per core
     early, or hotplug re-discovery), `AboutWindow::updateDisplay()` must
     kick off `refreshCoreTemperatures()`; on `true -> false`, it must
     clear `m_coreTemperatures`, `m_cpuReadingsHaveTemperatures`,
     `m_coreReadPending`, and cancel any active `m_coreReadActive`.
  6. `hasCoreTemperatureSensors` should be defined explicitly as
     `any(sensor.core >= 0)` (not `hasCoretemp`, which would keep an
     empty °C row on a package-only `coretemp`; and not
     `any(cpu.temperature)`, which would break `temperatureFallback()`'s
     ambiguous 2-socket `Core 0` test at `cpudata-test.cpp:558`).
- **Suggested plan text:**
  - Define `CpuSnapshot::hasCoreTemperatureSensors` as true iff discovery
    found at least one per-core sensor (`sensor.core >= 0`).
  - Gate all four `aboutwindow.cpp` core-read paths (`restartSampling()`
    `:2346`, `refresh()` `:2759`, `changeCpuView()` `:2991–2995`,
    `refreshCoreTemperatures()` `:2998–3009`) on
    `m_hasCoreTemperatureSensors`, and handle `false -> true` and
    `true -> false` transitions in `updateDisplay()` (preserving state
    across `updateCpuPage(nullptr, false)`).
  - In `CpuCoresView`: re-run `geometry()` and refresh hover whenever
    `showCoreTemperatures` changes; keep `usageRoom = 2 * smallHeight +
    UsagePadding - 1` intact while scaling only the bottom row count
    (`1` vs `2`) in `minimumRowHeight()` and `labelHeight()`; keep
    `d->views->minimumHeight` fixed at 2 rows; gate `shares`, `tip()`,
    `paintEvent()`, `accessibleValues()`, and `accessibleName()` on
    `showCoreTemperatures`.

### #185 (P2, built in working tree) — AMD discovery gaps: multi-socket `zenpower` `"cpuN Tdie"`/`"cpuN Tctl"` labels, `coretemp > k10temp > zenpower` precedence, pre-Zen guard, and PCI-slot parsing/fallback & single-node tooltip

- **Where:** `docs/PLAN-AMD-CPU-TEMPERATURE.md` §3.1 (`:61–65`), §3.2
  (`:66–74`), §3.5 (`:124–131`), §4 (`:160–169`);
  `ocerman/zenpower` (`5e2f56fa`, `zenpower.c:330–367, 417–428, 563–567`);
  `aliemresenel/zenpower3` (`a05f47c7`, `zenpower.c:382–419, 469–480`);
  `tests/cpudata-test.cpp:511`; `cpupage.cpp:1188–1197`.
- **Problem:**
  1. On multi-socket systems (`multicpu == true`), both `zenpower` and
     `zenpower3` emit `"cpu0 Tdie"`, `"cpu0 Tctl"`, `"cpu1 Tdie"`,
     `"cpu1 Tctl"` instead of `"Tdie"` / `"Tctl"`. Exact matching drops
     temperature completely on multi-socket `zenpower`.
  2. Plan §3.1 specifies `k10temp` over `zenpower` but omits `coretemp`
     over AMD. Existing `CpuDataTest::temperatures()`
     (`tests/cpudata-test.cpp:511`) places a `k10temp` hwmon alongside
     `coretemp`. Without explicit `coretemp > k10temp > zenpower`
     precedence, Intel and AMD hwmons could mix.
  3. Pre-Zen unlabelled `temp1_input` fallback is underspecified: it must
     only apply when the hwmon directory has **no** `temp*_label` files
     and `temp1_input` exists — never when `temp*_label` exists with
     unrecognized labels (e.g. `"Package id 9"` or `Tccd*` only).
  4. Plan §3.5 cites PCI slot `18h + N` without specifying: (a) how to
     extract the PCI address in sysfs (`::readlink(hwmonN/device)`
     basename, falling back to `device/uevent` `PCI_SLOT_NAME=`, parsing
     `0000:00:<slot>.<func>` with `0x18 <= slot <= 0x1f`,
     `node = slot - 0x18`); (b) fallback ordering/numbering if `device`
     is missing, non-PCI, out of range, or duplicates a node ID
     (deterministic fallback by `hwmon` index / sequential numbering);
     (c) single-node tooltip text (on one-package Intel,
     `cpupage.cpp:1192–1193` shows `"Package 0: 41 °C"` — clarify whether
     one-node AMD shows `"Node 0: 41 °C"` to match, and add an explicit
     `CpuTemperatureScope` `{ Package, Node }` field to
     `CpuPackageTemperature` / `PackageTemperature`).
- **Suggested plan text:**
  - Match driver groups in priority order: `coretemp` if present, else
    `k10temp` if present, else `zenpower`.
  - On AMD hwmons, match labels `"Tdie"` / `"Tctl"` and (for `zenpower`
    multi-socket) `"cpu<N> Tdie"` / `"cpu<N> Tctl"` where `<N>` is a
    non-negative integer. Only when a hwmon has zero `temp*_label` files
    and `temp1_input` exists, fall back to `temp1_input` (pre-Zen).
  - Read the node ID from the basename of `::readlink(hwmonN/device)`
    (falling back to `device/uevent` `PCI_SLOT_NAME=`), parsing
    `0000:00:<SS>.<F>` with `0x18 <= SS <= 0x1f` → `node = SS - 0x18`;
    if missing, unparseable, out of range, or colliding, assign
    deterministic sequential node IDs in `hwmon` numeric order. Sort AMD
    nodes by node ID.
  - Carry an explicit `Package` vs `Node` kind on
    `CpuPackageTemperature` / `PackageTemperature`; show `"Node N: X °C"`
    in the tooltip (including single-node `"Node 0: X °C"`, matching
    one-package Intel's `"Package 0: X °C"`, unless the user prefers no
    tooltip on single-node/single-package).

### #186 (P3, built in working tree) — Omitted existing test/tool touchpoints (`tools/cpu-presets.h` and 5 test sites) plus missing test, mutation, benchmark, and visual checks

- **Where:** `docs/PLAN-AMD-CPU-TEMPERATURE.md` §4 (`:158–179`), §5
  (`:181–228`), §6 (`:230–237`); `tools/cpu-presets.h:17–93`;
  `tools/cpu-sample-bench.cpp:152–177`; `tests/cpudata-test.cpp:200, 511,
  558`; `tests/cpupage-test.cpp:76–78, 222–308, 403, 419, 1010–1022`;
  `docs/PLAN-CPU-TAB.md` §6 (`:530–532`).
- **Problem:**
  1. §4 omits `tools/cpu-presets.h` (`:89` references
     `CpuCoreTemperatureReason::NoCoretemp`, which fails to compile once
     removed; `amd-32` sets fake per-core temperatures; presets need
     consistent `hasCoreTemperatures` / `hasTemperatureSensor` flags) and
     `docs/PLAN-CPU-TAB.md` §6 (contradicts the new behavior once built).
  2. §5 (`:213–214`) understates intentional existing test updates:
     besides `cpudata-test.cpp:200` and `cpupage-test.cpp:1020`,
     `emptyAndSwitch()` (`cpupage-test.cpp:76–78`),
     `cachedLanguageAndLiveThreads()` (`:403, 419`), and
     `livePerCoreAdapter()` (`:222–308`) are all affected, and updating
     `tooltipAndLabelFormatting()` (`:1010–1022`) must preserve the
     `#63 item 1` regression assertion (`!contains("(package")` on
     unavailable core temp) via `NoCoreSensor`/`ReadFailed` rather than
     dropping it.
  3. Missing fixture/UI tests & mutations: multi-socket `zenpower`
     (`"cpu0 Tdie"`/`"cpu1 Tdie"`), out-of-order `hwmon` vs PCI slot
     sorting & missing-`device` fallback, package-only `coretemp`,
     `AboutWindow` hide/show/page-switch (`:1476, :2346, :2350`) and
     hotplug re-discovery (including open tooltip dismissal on hide),
     `accessibleValues()` without temperature & offline SMT sibling
     without `"shared with"`, narrow-window + decision 23 `usageRoom`
     with °C hidden, `inotify` `IN_OPEN` proof for zero `Tccd` opens, and
     mutations for `coretemp > k10temp`, `zenpower` `"cpuN "` prefix,
     PCI-slot sort order, and `aboutwindow.cpp:2346`.
  4. §6 measurement/check gaps: `tools/cpu-sample-bench.cpp` lacks a
     `--root` flag for AMD fixture benchmarks (and fixture runs use
     `keepOpen = false` vs live `keepOpen = true`, which must be noted);
     missing paired resize/paint checks (`ptm-resize-bench` / Per core
     paint) for the `CpuCoresView` and Details layout changes
     (`AGENTS.md:328–334`); missing visual checks (stock Plasma light and
     dark screenshots at 100% and 150% scale, `AGENTS.md:482–486`).
- **Suggested plan text:** Add `tools/cpu-presets.h`,
  `tools/cpu-sample-bench.cpp` (`--root`), and `docs/PLAN-CPU-TAB.md` §6
  to §4; list all 6 affected existing test sites explicitly in §5 (preserving
  `#63 item 1` and `cpudata-test.cpp:511`); add the missing fixture/UI
  rows and mutations above (specifying `inotify` `IN_OPEN` for zero
  `Tccd` opens); add paired resize/paint benchmarks, the `keepOpen =
  false` fixture caveat, and 100%/150% light/dark Plasma screenshot
  checks to §6.

### #187 (P3, built in working tree) — Unpinned / partially inaccurate kernel, `zenpower`, and reference-project facts in plan §2, plus undocumented `k8temp` scope

- **Where:** `docs/PLAN-AMD-CPU-TEMPERATURE.md` §2 (`:24–58`), §3.3
  (`:80`), §3.9 (`:153–156`), §7 (`:238–246`).
- **Problem:**
  1. §2 cites unpinned `master`/`main` branches with approximate line
     numbers and misstates `btop` `v1.4.8` (`:33` — actually scans
     `unordered_map` for `"cpu"` OR `"k10temp"` at `btop_collect.cpp:608–614`),
     `htop` (`:34` — `"Tdie"` isn't label-matched and falls through to
     positional `tempID` at `LibSensors.c:395–414`), and `Resources`
     (`:36` — checks `"core"` labels first at `src/utils/cpu.rs:51–67`
     and keeps only the last hwmon per driver at `:87`).
  2. §2 (`:50–53`) and §3.3 (`:80`) read `k10temp.c:422–425` as if
     current `k10temp` still exposes `0xFFFFFFFF` CCDs; in Linux `v7.3`,
     `k10temp.c:426` + `amd_node.c:123–126` filter `PCI_POSSIBLE_ERROR`
     (`-ENODEV`), leaving the false-valid hazard on older kernels and
     `zenpower`.
  3. `k8temp` (AMD K8 Family 0Fh) is not mentioned in §3.9 / §7.
- **Suggested plan text:** Pin the §2 table to Linux `v7.3`
  (`091b06388b11`; noting the `v5.7` `b02c6857389d` label swap),
  `ocerman/zenpower` `5e2f56fa` / `aliemresenel/zenpower3` `a05f47c7`,
  KDE `ksystemstats` `v6.8.4`, `btop` `v1.4.8`, `htop-gpu` `342dcaf9`,
  `gng` `1e0692e4`, and `Resources` `45b4c122` with exact line numbers
  and the corrected notes above; explicitly list `k8temp` alongside Arm
  and VMs as out of scope in §3.9 / §7 (noting `fam15h_power` and
  removed `amd_energy` are power/energy-only).

### Limits of this audit

- Plan-only audit; no code was built, executed, or benchmarked, and no
  real AMD hardware is available here (SMN read latency and real-hardware
  `k10temp`/`zenpower` behavior remain verified only from pinned kernel/
  driver source and reference monitors).

## 2026-12-09, Claude Code (Claude Opus 5.5) — review of Gemini's AMD plan audit (#183–#187), and the revised plan

All five findings hold, at Gemini's severities.

- **Spot checks** against `3fb49eb`:
  - Temperature is the 2×2 `left` grid cell beside Power
    (`cpupage.cpp:1159–1167`);
  - page returns call `updateCpuPage(nullptr, false)`
    (`aboutwindow.cpp:1476`);
  - `restartSampling()` sets `m_coreReadPending` with no sensor check
    (`:2346`);
  - `emptyAndSwitch()` expects "Reading…" for Temperature
    (`tests/cpupage-test.cpp:76–78`);
  - `tools/cpu-presets.h:89` uses `NoCoretemp`;
  - the decoy `k10temp` sits beside `coretemp` at
    `tests/cpudata-test.cpp:511`.

  The kernel, zenpower and reference-project facts are taken from
  Gemini's pinned reads. They replace my unpinned web-read table.
- **My mistakes, now corrected:**
  - the table misdescribed btop's fallback, htop's `Tdie` handling and
    Resources' label check;
  - I treated the kernel's false-valid CCD note as current;
  - I missed zenpower's `cpu<N>` label prefix, the driver priority, the
    pre-Zen guard and the PCI parsing;
  - I listed only one of the six existing test sites that change.
- **One change to a rule I set, not the user's.** Plan §3 rule 4 had
  the Temperature value "hidden until discovery". That would pop it in
  on every machine with sensors, and re-hide it on page returns
  (#183). The plan now:
  - keeps today's "Reading…" until discovery, and hides the value only
    once discovery reports no sensor;
  - remembers that result across page switches and unminimize;
  - moves Power into Temperature's cell when the value is hidden.

  The user's rule is unchanged: a machine without sensors doesn't show
  Temperature.
- **Revised plan,** in `docs/PLAN-AMD-CPU-TEMPERATURE.md`:
  - driver priority `coretemp` > `k10temp` > `zenpower`;
  - `Tdie`/`Tctl` label matching, including `cpu<N>`;
  - the pre-Zen guard;
  - PCI node numbering with a fallback, and a Package or Node kind;
  - the four `aboutwindow.cpp` core-read gates and the flag
    transitions;
  - `CpuCoresView` geometry, accessibility and `shares`;
  - the tooltip closing;
  - every existing test site named;
  - eleven mutations;
  - `--root` benchmarks, resize and paint, and screenshots.


## 2026-12-09, Codex (GPT-6) — AMD CPU temperatures built (#182–#187)

Built decision 31 on `6efde55` from the rules and pinned source review
in the AMD plan. Release, leak-checked ASan/UBSan and no-libudev each
passed 13/13 CTest suites. A private-bus ASan launch and
`desktop-file-validate` passed. The CPU data suite passed 47 cases.

- #182 and #185. The highest-priority driver group owns discovery.
  Fixtures cover both kernel label orders, zenpower prefixes,
  pre-Zen input, package-only coretemp, and PCI slot sorting and
  fallback, including repeated slots. The two CCD input watches
  saw zero opens during discovery and sampling.
- #183 and #184. Page and window fixtures cover Reading…, Power
  relocation, tooltip dismissal, live read failures, no-sensor
  page return and resume, and a hotplug pass through both sensor
  transitions. Tests check the shorter Per core layout, preserved
  usage room and page minimum, accessibility, narrow width and the
  offline sibling tooltip. Worker routing stays gated at all four
  entry points.
- #186. The existing decoy and #63 package-suffix assertions still
  pass. The eleven mutations failed at these checks.

  | Mutation | Failing check |
  | --- | --- |
  | Prefer Tctl | Offset model reports 70 °C instead of 50 °C |
  | Choose a fixed channel | Linux 5.4–5.6 order reports 70 °C instead of 50 °C |
  | Ignore zenpower prefixes | Prefixed two-socket fixture loses both nodes |
  | Drop driver priority | Mixed coretemp and k10temp reads the AMD node |
  | Use temp1 on a labelled hwmon | CCD-only fixture gains a false sensor |
  | Read a CCD input | inotify records an unexpected open |
  | Use hwmon order | Four-node fixture fails node order |
  | Queue a core read during page entry | Pending state appears on return without sensors |
  | Allocate the °C row | Bars fail to gain one small-font line |
  | Hide Temperature before discovery | Power occupies the cell during Reading… |
  | Forget discovery across a null sample | Temperature reappears on page return |

  All mutated files were restored and checked with `cmp`. Targeted
  logs are in `build/amd-temps/mutations/`. The new CPU page cases
  also passed offscreen at 150%. Three existing pixel checks
  (`livePerCoreAdapter`, `graphGaps`, and
  `perCorePolishAndWrappedBars`) fail at that forced scale on both
  builds.
- #187. The plan's pinned findings and licence boundaries guided
  the build. AMD verification used fixtures and made-up screenshot
  values. Real AMD SMN read cost and hardware readings still need
  a Ryzen check.

The four Intel window crops matched the baseline pixel for pixel.
Benchmarks and all 16 light/dark, 100%/150% screenshots are linked
from `docs/PERFORMANCE.md`. Regular desktop review is pending.

## 2026-12-09, Gemini 4 Neon — verification of AMD CPU temperatures build (decision 31, #182–#187)

Independently audited Codex's working tree on `6efde55` (`17` changed
files; `cpudata.{h,cpp}`, `cpupage.{h,cpp}`, `aboutwindow.{h,cpp}`,
`tools/cpu-presets.h`, `tools/cpu-sample-bench.cpp`,
`tests/{cpudata,cpupage,aboutwindow}-test.cpp`, `docs/PLAN-CPU-TAB.md`,
`docs/PLAN-AMD-CPU-TEMPERATURE.md`, `docs/PERFORMANCE.md`, `PLAN.md`,
`CHANGELOG.md`, `AUDIT.md`). **No new findings.**

- **Code & plan compliance (#182–#187).**
  - `cpudata.{h,cpp}`: strict driver-group priority (`coretemp` >
    `k10temp` > `zenpower`, `cpudata.cpp:494–496`), `Tdie`-over-`Tctl`
    label matching with `zenpower` `"cpu<N> "` digit-only prefix parsing
    (`:576–586`), pre-Zen unlabelled `temp1_input` fallback gated on
    `!zenpower && labels.isEmpty() && device.exists("temp1_input")`
    (`:592`), zero `Tccd` opens, PCI-slot node extraction via
    `QFile::symLinkTarget(hwmon/device)` basename with `device/uevent`
    `PCI_SLOT_NAME=` fallback (`:66–95`, `0x18 <= slot <= 0x1f` →
    `slot - 0x18`, `std::bitset<8>` collision tracking and sequential
    numeric-`hwmon` fallback `:561–608`), `CpuTemperatureKind`
    (`Package` / `Node`), `hasCoreTemperatureSensors` defined as
    `size_t(packageCount) != temperatures.size()` (`:504–505`), and
    `NoCoretemp`/`NoSensor` removed cleanly.
  - `cpupage.{h,cpp}`: Details shows `"Reading…"` before discovery
    (`:1488–1500`), hides Temperature caption/value and relocates Power
    to `(row=2..3, col=0)` spanning 2 columns (`:1453–1472`) when
    `hasTemperatureSensors == false`, calls `QToolTip::hideText()` if
    `labels[2]->hover.owns(labels[2])` before hiding (`:1455–1456`),
    preserves `hasTemperatureSensors`/`hasCoreTemperatureSensors` across
    `setSampleView(nullptr, …)` (`:1364–1367`), and renders `"Node N:
    X °C"` vs `"Package N: X °C"` (`:1212–1215`). `CpuCoresView`
    re-runs `geometry()` on `sensorsChanged` (`:595, 637`), preserves
    decision 23's `usageRoom = 2 * smallHeight + UsagePadding - 1` while
    scaling only `numberRows` (`:440–446, 719–723`), keeps
    `d->views->minimumHeight` fixed at 2 rows (`:1425–1427`), and gates
    `shares`, `tip()`, `paintEvent()`, `accessibleValues()`, and
    `updateAccessibleName()` on `hasCoreTemperatureSensors`.
  - `aboutwindow.{h,cpp}`: gates all four core-read paths
    (`restartSampling()` `:2346`, `refresh()` `:2759`, `changeCpuView()`
    `:2993`, `refreshCoreTemperatures()` `:3001`), handles `false ->
    true` and `true -> false` sensor transitions in
    `updateCoreTemperatureSensors()` (`:3013–3032`, clearing cached core
    readings/pending/active read on loss and queuing follow-up on gain),
    and propagates sensor presence from `CoreTemperatures` tasks
    (`:3102–3106`).
  - `tools/cpu-presets.h`, `tools/cpu-sample-bench.cpp` (`--root`,
    direct `/proc/self/fd` count), and `docs/PLAN-CPU-TAB.md` §6 all
    updated cleanly. All modified source/test/tool files carry valid
    GPL-3.0-or-later SPDX headers, Claims in `PLAN.md` are clear, and
    `desktop-file-validate` passed.
- **Tests & existing assertions.**
  - Verified every diff in `tests/cpudata-test.cpp` (47/47 passing),
    `tests/cpupage-test.cpp` (22/22 passing), and
    `tests/aboutwindow-test.cpp` (`absentCoreTemperatureSampling()`).
    Only the 5 planned existing test assertions changed; decoy
    `cpudata-test.cpp:511` and `#63 item 1` (`!contains("(package")`)
    remain intact with zero loosened assertions.
- **Builds & CTest suites (all verified passing).**
  - Release (`-Wall -Wextra -DPTM_BENCHMARKS=ON`): **13/13** (146.93 s),
    zero warnings.
  - Leak-checked ASan/UBSan (`UBSAN_OPTIONS=halt_on_error=1`): **13/13**
    (152.93 s).
  - Clean from-scratch no-libudev Release (`0` `PTM_HAVE_LIBUDEV`,
    `-Wall -Wextra`, 86/86 targets): **13/13** (147.62 s), zero
    warnings.
- **Independent Release mutations (6/6 caught, byte-identical restore).**
  - `prefer-tctl` (`cpudata.cpp`) → failed `amdTemperatures(offset)`
    (`70` vs `50`).
  - `ignore-zenpower-prefix` (`cpudata.cpp`) → failed
    `amdTemperatures(zenpower-sockets)` (`hasTemperatureSensors = 0`).
  - `drop-driver-priority` (`cpudata.cpp`) → failed `temperatures()` and
    `amdTemperatures(priority-coretemp)`.
  - `open-tccd` (`cpudata.cpp`) → failed `ignoresCcdInputs()`
    (`opened.value(ccd1) = 1` vs `0`).
  - `forget-null-sample` (`cpupage.cpp`) → failed `temperatureDetails()`
    (Temperature unhidden on `setSampleView(nullptr, …)`).
  - `ungate-restart-sampling` (`aboutwindow.cpp`) → failed
    `absentCoreTemperatureSampling()` (`m_coreReadPending` true).
  - Restored SHA-256 verified byte-identical: `cpudata.cpp`
    `d5d26607230054294faf785f97aeda979416f39a1b3a7a6e51c9622ea1215cc8`,
    `cpupage.cpp`
    `d4349a3372057b1ef920201822c94ba0cf4fa27d49f2195136c5a4fe66133100`,
    `aboutwindow.cpp`
    `9fce084c617ef02d801173706576a1d7eff11b95c68685ea33d148ab5959537c`;
    rebuilt and re-verified passing.
- **Performance & screenshots.**
  - Independently recomputed raw `build/amd-temps/` logs (`intel-total-*`,
    `tick-pairs/*`, `startup.jsonl`, `idle.jsonl`, `resize-*.log`,
    `resize-focus.log`): all numbers match `docs/PERFORMANCE.md` (Intel
    Total `19.13 → 19.16 µs`, Per core `23.95 → 24.04 µs`, `0` allocs;
    AMD fixture `+0.6–0.7 µs`/node; AMD Per core paint `−4.6–4.8 µs`;
    startup/idle flat; no-sensor focused offscreen drag `−10.5 µs`).
  - Independent P-core 5 bench spot-check: live Intel `Everything`
    `24.15 µs CPU` / `25.61 µs wall` (`+52` fds, `24` cores, `1`
    package, `0/40` allocs); `zen-desktop` `7.00 µs CPU` (`0` cores, `1`
    node, `0` allocs); `four-nodes-out-of-order` `9.32 µs CPU` (`0`
    cores, `4` nodes, `0` allocs); `Core temperatures only` on both AMD
    fixtures `0.18 µs` (`0` opens).
  - Visually inspected all 4 stock Plasma contact sheets (`light-1`,
    `light-1.5`, `dark-1`, `dark-1.5`) and individual captures
    (`amd-32`, `amd-nodes`, `no-sensors`): clean alignment, no clipping,
    Power cleanly under Usage with no sensors, °C row omitted on AMD/no
    sensors, and `screens-compare.log` confirms all 4 Intel crops
    pixel-identical to baseline.
- **Limits of this audit.**
  - Real AMD hardware readings and SMN read latency cannot be verified
    on this Intel host; regular desktop review on the user's Intel
    machine, finding closure, and commit remain pending.

## 2026-12-09, Claude Code (Claude Opus 5.5) — review of the AMD CPU temperature build, and closing #182–#187

Reviewed Codex's build and Gemini's audit in the working tree on
`6efde55`. **No new findings.**

- **Discovery** (`cpudata.cpp:66–95`, `:480–620`):
  - one driver group only, in `coretemp` > `k10temp` > `zenpower`
    order;
  - `Tdie` else `Tctl` by label, with zenpower's digit-only `cpu<N> `
    prefix;
  - the pre-Zen fallback only on unlabelled, non-zenpower hwmons;
  - the PCI node from the `device` link, or `PCI_SLOT_NAME`, limited to
    slots 18h–1Fh;
  - duplicates and invalid addresses numbered after the valid ones.

  Node sensors are package entries, read whatever the CPU online state,
  so a node with no matching package ID is still read. Core reads are
  skipped when there are no core sensors.
- **Extra mutation**, restored and byte-compared. Letting a duplicate
  PCI slot reuse a node number fails `amdTemperatures(pci-fallbacks)`.
  Codex's and Gemini's eleven mutations cover the rest.
- **Tests.** Four existing lines were replaced, all planned:
  - `missingAndStop` now checks the sensor flags instead of
    `NoCoretemp`;
  - the translation test uses the remaining "could not read" reason;
  - the #63 item 1 tooltip test uses "no sensor for this core" and
    keeps `!contains("(package")`.

  Release with `-Wall -Wextra` has no warnings and passes
  `ctest --test-dir build/release` 13/13 (148.2 s). No stray processes
  are left.
- **Screenshots.** I checked `build/amd-temps/dark-1.5-contact.png`.
  - Intel is unchanged.
  - AMD with one node and with several has no °C row, and the bars take
    the height.
  - With no sensors, the Temperature value is gone and Power sits under
    Usage.
- **Pre-existing, not a regression.** Codex reports three existing CPU
  page pixel checks (`livePerCoreAdapter`, `graphGaps`,
  `perCorePolishAndWrappedBars`) failing under a forced 150% scale on
  both the base and the build. CTest doesn't run the CPU page at 150%.
- **Cost** (Gemini recomputed it from the raw logs):
  - the Intel tick is flat (19.13 → 19.16 µs Total);
  - AMD fixtures add about 0.6–0.7 µs per node;
  - AMD Per core paint is 4.6–4.8 µs cheaper;
  - startup and idle are flat.
- **Closed:** #182–#187. Real readings on a Ryzen are still unverified.
  Ask AMD users to check.

## 2026-12-09, Claude Code (Claude Opus 5.5) — #188, "Node N" can be mistaken for a NUMA node

Raised while answering the user's question about multi-socket EPYC.
Logged at the user's request, on `5c88a17`.

### #188 (P3, open) — the AMD tooltip's "Node N" doesn't mean what server tools mean by "node"

- **Code.** The CPU page's Temperature tooltip writes AMD entries as
  `Node %1: %2 °C` (`cpupage.cpp:1213`). `N` is the kernel's AMD node
  number, from PCI slot `18h + N` (decision 31, plan §3 rule 5).
- **The mismatch.** On EPYC, `numactl`, `lscpu` and
  `/sys/devices/system/node` say "node" for **NUMA** nodes:
  - **Zen 1 (EPYC 7001):** one AMD node per die. That matches the
    default NUMA layout, but not every BIOS setting.
  - **Zen 2–5 (EPYC 7002–9005):** one AMD node per socket. The BIOS
    "NPS" setting splits a socket into 1, 2 or 4 NUMA nodes, so with
    NPS2 or NPS4, NUMA node 1 is part of socket 0, while our "Node 1"
    is socket 1.
  - An admin can read "Node 1: 62 °C" as the wrong part of the machine.
    Desktop Ryzen has one node, so `Node 0` is harmless there.
- **Why not just say "Socket".** It's only right from Zen 2 on. On Zen 1
  EPYC and Zen 1/Zen+ Threadripper, one socket holds 2–4 AMD nodes.
  The driver exports no package ID. Mapping node to socket would be a
  guess, which plan §3 rule 5 rejected.
- **Wording options** (the user decides):
  1. **Count-based:** when the node count equals the package count from
     CPU topology (every Zen 2+ system), say `Package N`, matching
     Intel's wording. Otherwise (Zen 1 multi-die) say `Die N`. This
     assumes node order follows package order when the counts match.
     That's the usual firmware layout, but no reference tool confirms
     it, so it needs a source before it's adopted.
  2. **Neutral:** `Sensor N` everywhere on AMD. It can't be mistaken,
     but says less.
  3. **Keep `Node N`**, and add one line to the tooltip saying these are
     processor temperature nodes, not NUMA nodes. It's accurate, but
     wordier.
- **Before choosing, check the sources.** Look at how lm_sensors'
  `sensors` output names multiple `k10temp` chips: it shows the PCI
  address, such as `k10temp-pci-00c3`. Also check whether AMD's
  documentation or the kernel ties DF node order to socket order (for
  option 1).
- **Cost.** Text only. Option 1 compares two counts once per
  discovery.
- **Tests.** One-node, two-socket Zen 2+ and four-node Zen 1 fixtures
  assert the chosen wording, with a mutation for each case.
- **The user's decision (2026-12-09): option 3.** Keep `Node N`, and add
  a note.
  - **The fix:**
    - In the Temperature tooltip (`cpupage.cpp:1208–1218`), when there
      are **two or more** Node entries, add one final line:
      "Nodes are the processor's temperature sensors, not NUMA nodes."
    - A single `Node 0` (every desktop Ryzen) gets no note: it covers
      the whole processor and can't point at the wrong part.
    - Intel's `Package N` lines are unchanged.
    - The text is translatable, and has no driver or register names.
  - **Tests.** `tests/cpupage-test.cpp:1021` (one node) stays
    `"Node 0: 41 °C"` exactly. `:1027` (two nodes) is extended on
    purpose with the note line. The Intel package tooltip is unchanged.
  - **Mutations:**
    - drop the note, and the two-node case fails;
    - show it for one node, and the one-node case fails.
  - **Docs.** Plan §3 rule 5 in `docs/PLAN-AMD-CPU-TEMPERATURE.md`, and
    the CHANGELOG.
  - **Cost.** One string, built only when the tooltip opens. Nothing to
    measure.

## 2026-12-09, Claude Code (Claude Opus 5.5) — Xeon RAPL and TPMI check, and #189

The user asked whether Xeons use the same RAPL interface, and to check
Xeon 6's TPMI path. These kernel facts come from a fetch agent reading
torvalds `master`: `drivers/powercap/intel_rapl_tpmi.c`,
`intel_rapl_common.c` (truncated at about 80%), `intel_rapl_msr.c`,
`include/linux/intel_rapl.h` and `powercap_sys.c`. There was no visible
commit and no line numbers, so cite them by function name and pin them
before building on them.

- **TPMI uses the same names.** `trp_alloc()` registers the powercap
  control type as `"intel-rapl"`, the same as the MSR driver
  (`rapl_msr_probe()`). Zones are named `"%s:%x"` from the parent
  (`powercap_register_zone()`).
- **Zone names.** Package zones are named `package-%d`, or
  `package-%d-die-%d` where RAPL is per die. The TPMI driver itself
  creates one zone per physical package.
- **Platform and memory zones.** The platform zone (`psys` or `psys-N`)
  is registered top-level, with a NULL parent. `dram` is a child of the
  package.
- **Xeon 6 already works.** `discoverRapl()` (`cpudata.cpp`) takes
  top-level `intel-rapl:<N>` zones whose `name` starts with `package-`
  and sums them. So Granite Rapids and Sierra Forest package zones
  (TPMI), multi-socket Xeons and per-die zones are all counted, while
  `psys` and `dram` are not.
- **No double counting.** Both drivers use one `"intel-rapl"` control
  type, so sysfs can't hold two. The agent also reports that the MSR
  driver's CPU table lists no Granite Rapids or Sierra Forest models.
- **Permissions.** `energy_uj` is `S_IRUSR` (0400) without
  `reset_energy_uj` for TPMI too, so it's the same "Access" reason and
  the same udev-rule fix as today.

### #189 (P3, open) — RAPL zone ids are hex, but parsed as decimal

- **Code.** `discoverRapl()` keeps a zone only if
  `number<unsigned>(name.sliced(prefix.size()))` parses. `number<T>`
  (`samplefile_p.h:18–28`) uses `std::from_chars` in base 10.
- **The kernel.** Zone directories are `"%s:%x"`
  (`powercap_register_zone()`, `powercap_sys.c`), so ids are hex: the
  eleventh top-level zone is `intel-rapl:a`.
- **The failure.** A machine with 11 or more top-level zones (large
  multi-socket or multi-die Xeons, which also add a top-level `psys`)
  silently drops packages from `a` onward. Power then reads low, with
  no error shown. This machine has one zone, `intel-rapl:0`
  (`package-0`), plus `intel-rapl-mmio:0`.
- **Fix direction.** Decide "top-level" by having exactly one `:`
  after the control type, not by a decimal parse. Or parse the id with
  `std::from_chars` in base 16. Nothing else changes.
- **Tests.** A fixture with zones `intel-rapl:0` to `intel-rapl:b` (12
  packages) plus a `psys` and a `dram` child: all 12 packages summed,
  `psys` and `dram` not. Keep the existing subzone and MMIO-fallback
  rows unchanged.
- **Mutation.** Reverting to a decimal parse fails the 12-package row.
- **Cost.** None at runtime: discovery runs once.

## 2026-12-10, Gemini 4 Neon — audit of temperature colour plan (decision 32)

Audited `docs/PLAN-TEMPERATURE-COLOURS.md` (uncommitted) and `PLAN.md`
decision 32 in the working tree on `5c88a17` against `AGENTS.md`,
`docs/PLAN-AMD-CPU-TEMPERATURE.md`, `cpudata.{h,cpp}`, `cpupage.{h,cpp}`,
`aboutwindow.cpp`, `tools/cpu-presets.h`, `tools/cpu-sample-bench.cpp`,
`tests/cpudata-test.cpp`, `tests/cpupage-test.cpp`, `CMakeLists.txt`,
`README.md`, `screenshots/cpu-per-core.png`, live host `coretemp` sysfs,
installed KF6 `6.32.0` headers/packages/colour schemes, and pinned upstream
sources. Audit only; no code changed.

### Pinned sources verified

- **Linux kernel `v7.3`** (`c03c1a14507dfaf8b856c2608f9ac216021fc222`,
  GPL-2.0-only — study only):
  - `drivers/hwmon/coretemp.c:275–335, 368–452, 548–610`,
    `Documentation/hwmon/coretemp.rst:40–67`;
  - `drivers/hwmon/k10temp.c:250–338, 464–474`,
    `Documentation/hwmon/k10temp.rst`.
- **zenpower** (GPL-2.0): `ocerman/zenpower` `5e2f56fa` (`zenpower.c:119–154,
  265–269`) and `aliemresenel/zenpower3` `a05f47c7` (`zenpower.c:317–321`).
- **btop `v1.4.8`** (`cf1da5900b1e9eaa1c20fd7148dd812b43340b8a`, Apache-2.0):
  `src/btop_theme.cpp:50, 68–70, 305–378`, `themes/adwaita.theme:52–54`,
  `src/linux/btop_collect.cpp:492–635`, `src/btop_draw.cpp:604, 716, 756–759,
  877–884, 925–950, 1004–1011, 1099, 1123–1127`.
- **htop** (`htop-gpu` `342dcaf9`, GPL-2.0-or-later):
  `src/htop/CPUMeter.c:219–234`.
- **KDE System Monitor `v6.8.4`** (GPL-2.0-or-later / LGPL-2.1-or-later):
  - `ksystemstats` `a22dd3853bd8ef15a5fc2b822d8e4565d3e17cb5`:
    `plugins/cpu/linuxcpu.cpp:32–35`, `plugins/cpu/linuxcpuplugin.cpp:194–283`,
    `plugins/cpu/cpu.cpp:140–159`, `plugins/lmsensors/lmsensors.cpp:19–56`;
  - `libksysguard` `5339c7dfe2c12f2975510c36bcda90200d28ca30`:
    `systemstats/SensorsFeatureSensor.cpp:66–95, 126–133`,
    `faces/facepackages/colorgrid/contents/ui/SensorRect.qml:23–27`,
    `faces/facepackages/textonly/contents/ui/{FullRepresentation,GroupedText}.qml`;
  - `plasma-systemmonitor` `66033bd02853b24f0c67054c07e923bdb467772a`:
    `src/pages/{overview,history}.page`.
- **Mission Center** (GPL-3.0-or-later):
  - `gng` `1e0692e423e5a2b70826cb3ef007fd522648a257`:
    `platform-linux/src/cpu/cpu.rs:79–126`;
  - `mission-center` `v1.2.0` (`193e3729367035cf184da004c3246efe79d5c53e`):
    `src/performance_page/cpu.rs:35, 42–43, 771–777, 1064–1070, 1123–1127`,
    `src/performance_page/fan.rs:38–39`.
- **Resources** (`45b4c122d5acd29788934469fd123ae62296bea2`, archived,
  GPL-3.0-or-later): `src/utils/cpu.rs:15–126, 345–350`,
  `src/ui/pages/cpu.rs:273–276, 430–436`,
  `src/ui/widgets/graph_box.rs:202–203`, `data/resources/style.css`.
- **KF6 `kcolorscheme` `v6.32.0`** (`173e530a2b3c7f9dfeef8296500c35c3b616bede`,
  LGPL-2.0-or-later, installed `kcolorscheme 6.32.0-1.1`):
  `/usr/include/KF6/KColorScheme/kcolorscheme.h`,
  `src/kcolorscheme.cpp:21–48, 280–360, 415–466, 508–516, 620–629, 658–691`,
  `src/kcolorschemehelpers_p.h:20–36`, plus installed
  `/usr/share/color-schemes/Breeze{Light,Dark}.colors`.

### Verdicts by audit point

1. **References (§2):**
   - **btop `v1.4.8` (`cf1da590`):** Plan summary is mostly right — 101-step
     gradient (`btop_theme.cpp:50, 305–378`; default `#4897d4` → `#5474e8` →
     `#ff40b6`, Adwaita `#1a5fb4` → `#1a5fb4` → `#c01c28`), index formula
     `clamp(temp * 100 / safe_cpu_temp_max, 0ll, 100ll)`
     (`btop_draw.cpp:604, 879, 932`), hwmon `tempN_crit` with `"95000"`
     missing-file fallback (`btop_collect.cpp:555, 631`), and draw-time
     `cpu.temp_max <= 0 ? 90 : cpu.temp_max` zero-division guard
     (`btop_draw.cpp:604`, guarding against `crit == 0` crashes such as btop
     issue #662). Two details to sharpen: thermal-zone fallback
     (`btop_collect.cpp:580–591`) computes `high = 80` and discards it, keeping
     only `crit = 95`; and per-core colouring (`btop_draw.cpp:932`) indexes
     against the **package's** `safe_cpu_temp_max`, not each core's own `crit`.
   - **htop (`htop-gpu` `342dcaf9`):** Confirmed. `src/htop/CPUMeter.c:230–231`
     renders plain `METER_VALUE`; no limits read or used.
   - **KDE System Monitor (`v6.8.4`):** `libksysguard`
     `SensorsFeatureSensor.cpp:90–95, 129–130` sets one `maximum` from
     `{TEMP_EMERGENCY, TEMP_CRIT, TEMP_MAX}` (`0.0` on Zen `k10temp`) and no
     separate `high` limit. Default `plasma-systemmonitor` pages don't show CPU
     temperature; text/chart faces don't threshold-colour temperature; only the
     optional `colorgrid` face (`SensorRect.qml:23–27`) scales opacity by
     `value / maximum`.
   - **Mission Center (`gng 1e0692e4` / `v1.2.0 193e3729`):** No threshold
     colouring and no limit reads (`gng` reads `temp1_input` only; UI renders a
     plain `gtk::Label`, and `TEMPERATURE_HIGH/LOW_WATERMARK = 45/35` in
     `fan.rs:38–39` only auto-scales the optional bottom graph Y-axis).
   - **Resources (`45b4c122`):** No threshold colouring and no limit reads;
     temperature uses a fixed blue graph (`0x1a, 0x5f, 0xb4`) and plain text.
   - Logged in `#193`.
2. **Kernel limits & AMD specs:**
   - **Intel `coretemp` (`v7.3` `c03c1a14507d`):** `tempN_crit` (`get_tjmax`,
     `:275–311`) reads `MSR_IA32_TEMPERATURE_TARGET` bits `[23:16]` (TjMax) per
     package and per core, or static `force_tjmax`/`adjust_tjmax` tables on
     pre-Nehalem/Atom parts. `tempN_max` (`get_ttarget`, `:313–335`) reads
     undocumented bits `[15:8]` (`Ttarget`/`Tcontrol` offset — **not** TCC
     Activation Offset bits `[29:24]`, which `coretemp` never reads) and
     returns `(tjmax - ttarget_offset) * 1000`. Crucially, on many Intel CPUs
     (most laptops and many desktop/Xeon models) `ttarget_offset == 0`, so
     **`tempN_max == tempN_crit`** (e.g., `100 / 100 °C` or `105 / 105 °C`),
     and on older CPUs/Atoms/`force_tjmax` (`:322–323, 577–579`) **`tempN_max`
     is omitted while `tempN_crit` exists**. Discarding valid `tempN_crit` when
     `tempN_max` is absent or `>= crit` is a **P2** bug (`#190`). Both sysfs
     attributes execute live `rdmsrq_safe_on_cpu` on every read (not cached in
     kernel), confirming they must only be read at discovery. On this host
     (`/sys/class/hwmon/hwmon11`, Arrow Lake), all 25 sensors (`Package id 0` +
     24 cores) expose `max = 85000` and `crit = 105000`.
   - **`k10temp` & `zenpower`:** Confirmed Zen `k10temp` exposes neither `max`
     nor `crit` (`k10temp.c:306–324, 464`); pre-Zen exposes fixed
     `temp1_max = 70000` (`:262–264`) and also hardware `temp1_crit` when
     `NB_CAP_HTC && HTC_ENABLE` (`:265–268, 310–324`, omitted in §2); `zenpower`
     (`5e2f56fa`:265–269) and `zenpower3` (`a05f47c7`:317–321) hard-code
     `temp1_max = 95000` with no `crit`.
   - **AMD 80 / 95 °C fallback:** Reasonable fixed fallback when the kernel
     reports no chip limits, but §3.2/§7 understate the range (`89 °C` on Zen 4
     X3D `7800X3D`/`7900X3D`/`7950X3D`, `90 °C` on `5800X`/`5900X`/`5950X`/
     `5800X3D`, `95 °C` on Zen 2/4/5 non-X3D, Zen 5 X3D & Threadripper
     3000–9000, `95–105 °C` on mobile APUs, SMU/Tcase ~95–105 °C on EPYC) and
     should note in §7 that Zen 4/5 desktop X-parts boost to `95 °C`
     continuously under sustained full load by design, so red at 95 °C under
     heavy load is expected (matching Intel TjMax). Logged in `#193`.
3. **Colours and contrast:**
   - **Four real bugs logged in `#191` (P2):** (a) `CpuCoresView` paints on
     `QPalette::Base` (`KColorScheme::View`, confirmed in `cpupage.cpp:542` and
     `screenshots/cpu-per-core.png`), not `KColorScheme::Window`; (b) window
     focus changes emit `ActivationChange`, not `PaletteChange` (and
     `contrastingUsageText` uses `QPalette::Active`, `#60`, not the widget's
     current group), plus `CpuPage::changeEvent(PaletteChange)` leaves
     `changedValues[2] == false`; (c) `KColorScheme` reads `KDE_COLOR_SCHEME_PATH`
     / `kdeglobals`, ignoring `widget->palette()` (breaking contrast on non-KDE
     dark themes and offscreen `setPalette()` tests unless guarded against the
     widget's actual `palette()` background/normalText); (d) the Breeze contrast
     table mixes Window (`2.48:1`) and white View (`4.26:1`), misses that light
     red is `3.73:1` on Window (`4.26:1` on View — both adjusted), and the
     unbounded `"until it passes"` loop fails to terminate when
     `contrast(normalText, bg) < 4.5` (low-contrast custom themes and KDE
     `Disabled` text).
   - **Hue & Decision 23 reuse:** Bounded sRGB mixing toward achromatic normal
     text preserves hue within `< 0.5°` (e.g. Breeze Light Window orange
     `t=37% → (168,87,15)` `4.56:1`, red `t=14% → (192,64,77)` `4.51:1`; Dark
     Window red `t=15% → (223,96,108)` `4.53:1`). No conflict with decision 23;
     extract and reuse `contrastingUsageText`'s sRGB luminance/contrast helper.
4. **Behaviour:**
   - "Most severe state" for Details colour is right even when hottest ≠ most
     severe, Total view needs nothing beyond shared Details, and narrow-window /
     `#48` rules don't conflict (fonts and cell widths are unchanged; `CoreText`
     glyph runs `#79` carry no baked colour).
   - Several underspecified/buggy paths logged in `#192` (P2): hottest-core
     fallback severity & limits in `CpuSnapshot`, heterogeneous multi-sensor
     Details tooltip footer (and ordering with `#188`), `ReadFailed`/normal
     colour reset + `applyReadings` diffing + `aboutwindow.cpp:3021–3024` reset,
     SMT sibling `"–"` / `"—"` / offline non-colouring vs shared tooltip &
     accessible state, per-core tooltip parentheses wording, and Details
     `d->values[2]` `accessibleDescription` (plus `LocaleChange`/`LanguageChange`).
5. **Cost:**
   - Discovery count (`50` reads on this host, `0` on AMD) and zero per-tick
     reads/fds/allocations are accurate. Live read-only timing of all 50
     `/sys/class/hwmon/hwmon11/temp*_{max,crit}` files (20 runs) measured
     **`2,379.4 µs` median wall** (`321.6–4,293.3 µs`) and **`262.3 µs` median
     thread CPU**, because each sysfs read performs an uncached kernel
     `rdmsrq_safe_on_cpu` IPI waking the target core. Fine as a one-time worker
     cost on first CPU-page open (zero startup or Applications idle cost), and
     proves limits must never be read per tick.
6. **Dependency:**
   - **`KF6::ColorScheme` is strictly better than hand-rolling `KConfig`.**
     `ldd /usr/lib/libKF6IconThemes.so.6` and `pacman -Qi kiconthemes` confirm
     `libKF6ColorScheme.so.6` is **already linked at runtime** via
     `KF6::IconThemes` (zero new runtime libraries or Arch packages), while
     providing `KDE_COLOR_SCHEME_PATH`, `HighContrast`, `StateEffects`, and
     defaults. Justify it in `PLAN.md ## Dependencies` (per `AGENTS.md:370`,
     not `AGENTS.md`), add `kcolorscheme` to `README.md:65`, and link all **8**
     `CMakeLists.txt` targets compiling `cpupage.cpp` (`#193`).
7. **Tests, mutations, measurements, screenshots:**
   - Unlisted intentional test updates (`tests/cpupage-test.cpp:1021, 1027`),
     two Breeze-only test/mutation traps (`Inactive == Active` and identical
     raw Breeze orange/red in Light vs Dark), missing data/page/mutation rows,
     and build/measurement/screenshot gaps logged in `#194` (P3).

### Findings

### #190 (P2, built in the working tree) — Intel `coretemp` `tempN_max == tempN_crit` or missing `tempN_max` discards valid hardware `tempN_crit` (TjMax), and rounding boundary is unspecified

- **Evidence.** In Linux `v7.3` (`c03c1a14507d`, `drivers/hwmon/coretemp.c`),
  `tempN_crit` (`get_tjmax`, `:275–311`) reads `MSR_IA32_TEMPERATURE_TARGET`
  bits `[23:16]` (or static `force_tjmax`/`adjust_tjmax` tables), whereas
  `tempN_max` (`get_ttarget`, `:313–335`) reads undocumented bits `[15:8]`
  (`Ttarget`/`Tcontrol` offset) and returns `(tjmax - ttarget_offset) * 1000`.
  On many Intel CPUs (most mobile SKUs and many desktop/Xeon parts), bits
  `[15:8]` are `0`, so `coretemp` exposes **`tempN_max == tempN_crit`** (e.g.,
  `100 / 100 °C` or `105 / 105 °C`). On pre-Nehalem CPUs, Atoms, or
  `force_tjmax` (`:322–323, 577–579`), `tempN_max` is absent while
  `tempN_crit` is present. Under plan §3.2 (`"If either is unusable, use the
  fallback for that sensor"`), all such Intel CPUs discard their valid hardware
  `tempN_crit` and fall back to `80 / 95 °C` — falsely showing `"Limits not
  reported by this processor"` and turning red at 95 °C on a 100/105 °C Intel
  laptop, or showing 88 °C (above TjMax) as only orange on an 85 °C older Intel
  CPU. Separately, `cpudata.cpp:670` rounds `tempN_input` to whole °C, while
  AMD `k10temp` has `0.125 °C` steps (`79625 m°C` displays as `80 °C`), so
  comparing millidegrees instead of rounded °C would display `80 °C` in normal
  text beside `"using 80 °C and 95 °C"`.
- **Suggested plan text (replace §3.2 Intel limit rule):**
  - Parse `tempN_max` and `tempN_crit` as signed millidegrees and round to
    whole °C (same rounding as `tempN_input`). Classify state (`normal`,
    `high`, `critical`) by comparing the sensor's rounded displayed `celsius`
    against `highCelsius` and `criticalCelsius` (`>= criticalCelsius` →
    critical; else `>= highCelsius` → high; else normal), so the displayed
    number and colour never disagree.
  - On `coretemp`:
    - if `crit > 0`, `max > 0`, and `max < crit`, use `(max, crit)` marked as
      chip-reported;
    - if `crit > 15` and `max` is missing, `<= 0`, or `>= crit` (e.g.
      `ttarget_offset == 0` where `max == crit`, or Atoms/older CPUs without
      `tempN_max`), keep the chip's `crit` and derive `high = crit - 15`
      (matching the 15 °C margin of the `80 / 95` fallback; user may confirm
      15 vs 20 °C), marked as derived-high (tooltip: `"High 85 °C (derived) ·
      critical 100 °C"`);
    - only if `crit` itself is missing or `<= 15`, fall back to `80 / 95 °C`
      marked as fallback.

### #191 (P2, built in the working tree) — Wrong `KColorScheme` set for `CpuCoresView`, broken `Inactive`/`Disabled` focus updates, `QPalette` mismatch, Breeze contrast-table error, and unbounded contrast guard

- **Evidence.**
  1. `CpuCoresView` (`QAbstractScrollArea`, `cpupage.cpp:447–453, 542`;
     `screenshots/cpu-per-core.png`) paints °C numbers on `QPalette::Base`
     (`(255,255,255)` Breeze Light, `(20,22,24)` Breeze Dark) using
     `QPalette::Text`, which corresponds to **`KColorScheme::View`**, not
     `KColorScheme::Window`. Only Details (`d->values[2]`) sits on
     `QPalette::Window` (`KColorScheme::Window`).
  2. Plan §3.4 (`:86–88`) claims to `"recompute on PaletteChange, as the in-bar
     usage numbers already do"` for `"the widget's own palette group (Active or
     Inactive)"`. First, `cpupage.cpp:524, 537` intentionally uses
     `QPalette::Active` (`#60`). Second, window focus changes emit
     `QEvent::ActivationChange`, **not** `QEvent::PaletteChange`, so caching
     only one group on `PaletteChange` freezes colours on `Active` when the
     window is inactive (and ignores `Disabled`). Third, `CpuPage::changeEvent`
     (`:1407`) skips `formatDirty` on `PaletteChange`, so `changedValues[2]` is
     false and `d->values[2]` would not recolour unless refreshed in
     `d->appearanceDirty`.
  3. In KF6 `6.32.0` (`173e530a`, `kcolorscheme.cpp:280–287, 451–453, 508–511`;
     `kcolorschemehelpers_p.h:20–36`), `KColorScheme(state, set)` reads
     `KDE_COLOR_SCHEME_PATH` or `kdeglobals` (never `widget->palette()`), falls
     back to Breeze Light defaults when `kdeglobals` is absent (non-KDE
     desktops), and collapses `NeutralText`/`NegativeText` to `NormalText` when
     `HighContrast` is active with no scheme path. Evaluating contrast against
     `KColorScheme::background()` instead of the widget's actual `palette()`
     breaks contrast whenever the widget palette differs from `kdeglobals`.
  4. Recomputed WCAG 2.1 contrast ratios for Breeze orange `(246,116,0)` and
     red `(218,68,83)`:
     - Light Window `(239,240,241)`: orange `2.48:1`, red **`3.73:1`** (plan
       wrote `4.26:1 on white` and omitted light red from adjusted colours);
     - Light View `(255,255,255)`: orange `2.83:1`, red `4.26:1` (both `< 4.5`);
     - Dark Window `(32,35,38)`: orange `5.58:1` (unchanged), red `3.71:1`;
     - Dark View `(20,22,24)`: orange `6.41:1` (unchanged), red `4.26:1`.
     Furthermore, mixing toward `normalText` `"until it passes"` does not
     terminate when `contrast(normalText, bg) < 4.5` (low-contrast custom
     themes and KDE's `Disabled` effect with `ContrastAmount=0.65`).
- **Suggested plan text (replace §3.4 colour & guard details):**
  - Use `KColorScheme(group, KColorScheme::Window)` for Details and
    `KColorScheme(group, KColorScheme::View)` for `CpuCoresView`.
  - Precompute and cache all three `QPalette::ColorGroup`s (`Active`,
    `Inactive`, `Disabled`) on construction and `QEvent::PaletteChange`:
    - for Details `d->values[2]`, set `Active`, `Inactive`, and `Disabled`
      `QPalette::WindowText` for `High`/`Critical` (re-applied inside
      `d->appearanceDirty` on `PaletteChange`), and call
      `d->values[2]->setPalette(QPalette())` for `Normal` so inheritance
      resumes cleanly;
    - for `CpuCoresView`, select the cached `QPen` by
      `palette().currentColorGroup()` in `paintEvent` (zero work on focus
      changes).
  - Extract `relativeLuminance(QColor)` and `contrastRatio(QColor, QColor)`
    from `contrastingUsageText()` (`cpupage.cpp:514–526`) and share them.
  - Guard each semantic colour against the **widget's actual painted
    background** (`palette().color(group, QPalette::Window)` for Details,
    `QPalette::Base` for `CpuCoresView`), mixing toward the widget's normal
    text colour (`QPalette::WindowText` / `QPalette::Text`) in a **bounded**
    loop (`for step = 1..100`, `t = step / 100.0`). If `group != Disabled` and
    `contrastRatio(normalText, bg) < 4.5`, mix toward pure black or white
    (whichever has higher contrast with `bg`, guaranteed `>= 4.58:1`); for
    `Disabled`, stop at `min(4.5, contrastRatio(normalText, bg))` (bounded to
    `t = 1.0`). Update the §3.4 Breeze table with all four backgrounds and note
    that light red is adjusted alongside light orange and dark red.

### #192 (P2, built in the working tree) — Underspecified behaviour: hottest-core fallback severity/limits, heterogeneous multi-sensor tooltip, colour resets & SMT `"–"`, and accessibility wording

- **Evidence.**
  1. In `cpudata.cpp:657–682`, the hottest-core fallback (no package sensor)
     records only `out.hottestCoreCelsius`. If `Core 0` is `88 °C` (`High`,
     `85/105`) and `Core 1` is `86 °C` (`Critical`, `70/85`), severity cannot
     be recovered from `hottestCoreCelsius` alone.
  2. Plan §3.3 (`:76–78`) defines only a single Details tooltip footer
     (`"High 85 °C · critical 105 °C"` or fallback text). When multiple
     packages/nodes/cores carry different limits (or mixed chip/derived/fallback
     sources), a single footer contradicts the other entries. It also omits how
     the footer orders with `#188`'s multi-node note line and whether
     `Unavailable (could not read CPU temperature)` omits the limits line.
  3. In `cpupage.cpp:1368–1370, 1453–1504`, `applyReadings` must diff limits
     and states (not only `celsius`) so hotplug limit updates refresh colour
     and tooltips; Details colour must reset to inherited `Normal` on
     `High/Critical → Normal`, `ReadFailed` (`"Unavailable"`), `"Reading…"`,
     missing value (`"—"`), and hidden (`hasTemperatureSensors == false`); and
     `AboutWindow::updateCoreTemperatureSensors()` (`aboutwindow.cpp:3021–3024`)
     must clear any new temperature state on `m_cpuReadings`. In `CpuCoresView`
     (`cpupage.cpp:669–695, 853–861`), only numeric °C values on online leaders
     (`online && !temperatureOwner && temperature.has_value()`) should be
     coloured; SMT sibling `"–"`, unavailable `"—"`, and offline cells must
     stay normal `text` / `muted`, while copying the leader's temperature state
     to the sibling so its tooltip and `accessibleValues()` still report
     `high`/`critical`.
  4. Exact wording is underspecified: (a) per-core tooltip (`cpupage.cpp:784–
     786`) already appends ` (package %1, core %2)`, so adding ` (high)` naively
     produces `88 °C (high) (package 0, core 1)`; (b) Details `d->values[2]` is
     a `QLabel` with `setAccessibleName(tr("Temperature"))` (`:1255`) and no
     `accessibleDescription()`, so the plan must specify where Details exposes
     `"high"`/`"critical"` to screen readers (and how it refreshes on
     `LocaleChange`/`LanguageChange`, `#100`/`#105`).
- **Suggested plan text (add to §3.3 and §4):**
  - In `readTemperatures()`'s hottest-core fallback, track both the hottest
    read core °C and the **most severe state** (plus limits summary) across all
    read online/unmapped core sensors.
  - Details tooltip: keep `"Unavailable (%1)"` without a limits line (preserving
    `cpupage-test.cpp:1035`). When readings exist, append ` (high)` or
    ` (critical)` to each affected `Package N` / `Node N` / `Hottest core`
    line. If all shown entries share identical limits and source, append one
    limits footer line (after any `#188` multi-node note, or immediately before
    it — pick one order and test it); if entries differ in limits or source,
    append each entry's limits inline (e.g. `Package 1: 86 °C (critical; high
    70 °C, critical 85 °C)`) instead of a single contradictory footer.
  - Per-core tooltip: keep normal temps as `Temperature: 52 °C (package 0,
    core 1)` (preserving `cpupage-test.cpp:773`); for high/critical with
    package/core, combine into one parenthetical: `Temperature: 88 °C (high;
    package 0, core 1)` (or `Temperature: 88 °C (high)` when package/core is
    absent).
  - Accessibility: set `d->values[2]->setAccessibleDescription(tr("High"))` /
    `tr("Critical")` when active and clear it (`{}`) for normal, unavailable,
    reading, or hidden (refreshed on `LanguageChange` and value/state changes).
    In `CpuCoresView::accessibleValues()`, append `, high` or `, critical`
    immediately after `, temperature %1` when high/critical (including shared
    SMT siblings).
  - Explicitly state the `Normal`/`ReadFailed`/`Reading…`/hidden colour reset,
    `CpuCoresView` non-colouring of `"–"`, `"—"`, and offline cells, and
    `aboutwindow.cpp:3021–3024` reset.

### #193 (P3, built in the working tree) — Reference table (§2), AMD TjMax notes (§3.2, §7), and dependency documentation (`PLAN.md` vs `AGENTS.md`, 8 CMake targets)

- **Evidence.**
  1. §2 left KDE `ksystemstats`/`plasma-systemmonitor`, Mission Center, and
     Resources unchecked, left btop unpinned, omitted pre-Zen `k10temp`
     hardware `temp1_crit` (`k10temp.c:265–268, 310–324`), and omitted that
     btop colours per-core readings against package `safe_cpu_temp_max`.
  2. §3.2 (`"Ryzen's published limits are 90–95 °C"`) and §7 miss Zen 4 X3D's
     **`89 °C`** TjMax (`7800X3D`/`7900X3D`/`7950X3D`), mobile APUs'
     **`95–105 °C`** range, and that Zen 4/5 desktop X-parts boost to `95 °C`
     continuously under heavy load by design (making red at `95 °C` normal
     under full load, like Intel TjMax).
  3. §3.4 (`:105–106`) and §4 (`:130`) say to add `KF6::ColorScheme` to
     `AGENTS.md`, which has no dependency list; `AGENTS.md:370–371` requires
     justifying each new library in **`PLAN.md` (`## Dependencies`, `:1152`)**.
     `CMakeLists.txt` compiles `cpupage.cpp` in **8** targets
     (`platinum-task-manager`, `about-window-test`, `cpu-page-test`,
     `ptm-resize-bench`, `ptm-processes-mockup`, `ptm-network-mockup`,
     `ptm-memory-mockup`, `ptm-cpu-mockup`), all of which must link
     `KF6::ColorScheme`.
- **Suggested plan text:** Fill §2 with the pinned commits and line numbers
  recorded above; update §3.2/§7 with the exact AMD TjMax ranges (`89–95 °C`
  desktop, `95–105 °C` mobile) and the Zen 4/5 sustained-95 °C note; replace
  `"AGENTS.md"` in §3.4/§4 with `"PLAN.md (## Dependencies)"` noting that
  `libKF6ColorScheme.so.6` is already linked at runtime through
  `KF6::IconThemes`; and list all 8 `CMakeLists.txt` targets.

### #194 (P3, built in the working tree) — Omitted intentional existing-test updates, broken Breeze-only palette/Inactive test & mutation designs, and missing test/measurement/build checks

- **Evidence.**
  1. Existing assertions that intentionally change are unlisted:
     `tests/cpupage-test.cpp:1021` (`QCOMPARE(QToolTip::text(), "Node 0: 41 °C")`)
     and `:1027` (`"Node 0: 41 °C\nNode 3: 57 °C"`) will fail once the Details
     limits footer line is added. (`:1035` `Unavailable` and `:773` normal
     per-core tooltip stay unchanged.)
  2. Stock `/usr/share/color-schemes/BreezeLight.colors` and `BreezeDark.colors`
     both set `[ColorEffects:Inactive] Enable=false` (making `Inactive ==
     Active`) and share identical raw `ForegroundNeutral=246,116,0` and
     `ForegroundNegative=218,68,83`. Thus: (a) testing `"an inactive window
     using Inactive group colours"` against stock Breeze passes trivially even
     if Inactive switching is broken; (b) the hard-coded-colour mutation
     (`:162–163`) is not reliably caught by Breeze Light ↔ Dark alone because
     the contrast guard already alters hard-coded Breeze orange/red when the
     background changes.
  3. Missing tests, mutations, and checks: `coretemp` `max == crit` / `crit`-only
     and negative/sub-degree rounding fixtures; hottest-core fallback with
     differing per-core limits (online, offline mapped, unmapped); `inotify`
     `IN_OPEN` check proving `max`/`crit` are read once at discovery (0 on
     steady ticks) and 0 times on AMD (`k10temp` pre-Zen & `zenpower`);
     hotplug limit refresh; Details hottest ≠ most-severe, `High/Critical →
     Normal / ReadFailed / Reading… / hidden` reset, `Window` vs `View`
     distinct custom scheme colours, contrast guard termination when
     `normalText < 4.5:1`, SMT `"–"` / `"—"` / offline non-colouring, narrow
     window, and `LocaleChange`/`LanguageChange` (`#100`/`#105`). Extra
     mutations: using `Window` for `CpuCoresView`, hottest-only for Details,
     dropping `ReadFailed` reset, dropping Inactive switch on deactivation.
     Measurements/checks: P-core-pinned paired alternating Release runs
     including `coretemp` discovery wall/CPU (note: `tools/cpu-sample-bench.cpp`
     times discovery wall/CPU but not discovery allocations yet), leak-checked
     ASan/UBSan (`UBSAN_OPTIONS=halt_on_error=1`), no-libudev build,
     `-DPTM_BENCHMARKS=ON`, `desktop-file-validate`, and AMD fallback +
     no-sensors mockup screenshots alongside light/dark 100%/150%.
- **Suggested plan text (update §5 and §6):** Add an explicit `"Existing
  assertions that change on purpose"` subsection naming
  `tests/cpupage-test.cpp:1021, 1027` (and confirming `:773` and `:1035` stay
  unchanged); drive scheme-change and Inactive tests with temporary `.colors`
  files via `qApp->setProperty("KDE_COLOR_SCHEME_PATH", ...)` (restored via
  `qScopeGuard`) using distinct `ForegroundNeutral`/`ForegroundNegative` hues
  and `[ColorEffects:Inactive] Enable=true` (triggered via real deactivation /
  `QPalette::Inactive`); add the missing data/page rows, mutations, build
  matrix (`Release`, `ASan/UBSan`, `no-libudev`, `-DPTM_BENCHMARKS=ON`,
  `desktop-file-validate`), and paired P-core-pinned measurements.

### Limits of this audit

- Plan and source audit only (`5c88a17` working tree); no code was built or
  modified, and no AMD hardware is present on this machine (AMD driver and
  TjMax facts rely on pinned Linux `v7.3`, `zenpower`/`zenpower3`, and AMD
  published specifications).
- Live measurement was limited to a read-only 20-run timing of the 50 host
  `coretemp` `temp*_{max,crit}` files (`2,379.4 µs` median wall / `262.3 µs`
  median thread CPU). Full before/after paired benchmarks remain for the
  implementation step.

## 2026-12-10, Claude Code (Claude Opus 5.5) — review of Gemini's colour plan audit (#190–#194), and the revised plan

All five findings hold, at Gemini's severities. They're folded into
`docs/PLAN-TEMPERATURE-COLOURS.md`.

- **Spot checks** against `5c88a17`:
  - `CpuCoresView` draws its numbers with `QPalette::Text` and sets no
    window background role, so the View set is right (`cpupage.cpp:179`,
    `:304`, `:542`);
  - `PLAN.md` has `## Dependencies` (`:1152`), and `AGENTS.md:370` sends
    new libraries there, not to `AGENTS.md`;
  - this machine's coretemp reports 85 and 105 °C on every sensor, so
    the derived rule doesn't apply here.
- **My mistakes, now corrected:**
  - the contrast table lacked the light Window red (3.73:1, needs the
    guard) and the View backgrounds;
  - the guard loop had no bound;
  - I named the Window set for both widgets;
  - I said "recompute on PaletteChange" for focus changes, which send
    `ActivationChange`;
  - I put the dependency note in `AGENTS.md`;
  - I left KDE, Mission Center and Resources unchecked.
- **One rule I set, not the user's (#190).** When an Intel chip reports
  only its critical limit, or high equal to critical, the plan keeps the
  chip's critical limit and derives high as critical − 15 °C. That's
  the same margin as the user's 80/95 fallback, and better than throwing
  the chip's real TjMax away. It's marked "(derived)" in the tooltip.
- **Behaviour the user should know (#193).** With the 80/95 AMD default:
  - Zen 4 and 5 desktop parts show red under sustained full load, where
    they sit at 95 °C by design;
  - Zen 4 X3D, limited to 89 °C, never shows red.

  Both are written into the plan's known limits.
- **Revised plan:**
  - states come from the rounded displayed °C;
  - the Intel derived-high rule;
  - the most severe state, including the hottest-core fallback;
  - Window for Details, View for the per-core view, with all three
    groups cached and pens picked per group in paint;
  - a bounded contrast guard against the widget's own background, using
    the shared helpers;
  - the full Breeze table;
  - tooltip, accessibility and reset rules;
  - two existing assertions changing on purpose (`:1021`, `:1027`);
  - scheme files for tests;
  - eleven mutations;
  - paired measurements and screenshots.

## 2026-12-10, Gemini 4 Neon — re-audit of revised temperature colour plan (decision 32, #190–#194)

Reviewed the revised `docs/PLAN-TEMPERATURE-COLOURS.md` (315 lines), `PLAN.md`
(`## Dependencies` and decision 32), and Claude Code's `AUDIT.md` entry in the
working tree on `5c88a17`. Audit only; no code changed.

### Verdict

**Clean; no new findings.** All five findings (`#190–#194`) are accurately
folded into the plan and ready for the user's acceptance (including Claude's
explicitly flagged derived-high rule `high = crit − 15 °C` on Intel chips with
`max == crit` or missing `max`).

- **`#190` (addressed):** signed millidegree parsing rounded to whole °C,
  state classification on displayed rounded °C, chip-reported (`crit > 0`,
  `max > 0`, `max < crit`), derived high (`crit > 15`, `high = crit − 15`),
  default (`80 / 95 °C`) for `crit ≤ 15`/missing and all AMD drivers.
- **`#191` (addressed):** `KColorScheme::Window` for Details and
  `KColorScheme::View` for `CpuCoresView`; all three `QPalette::ColorGroup`s
  (`Active`, `Inactive`, `Disabled`) cached on construction and
  `PaletteChange` (`setPalette(QPalette())` reset for Normal, re-applied in
  `appearanceDirty`, `currentColorGroup()` lookup in `CpuCoresView::paintEvent`
  for zero-work focus switches); bounded 100-step contrast guard against each
  widget's actual `palette()` background with shared luminance/contrast helpers
  and black/white fallback; full four-row Breeze contrast table; HighContrast
  and non-KDE fallback noted.
- **`#192` (addressed):** hottest-core fallback tracks most severe core state;
  Details resets on normal/`Unavailable`/`Reading…`/`—`/hidden and diffs
  states/limits in `applyReadings`; `AboutWindow::updateCoreTemperatureSensors()`
  clears core states; `CpuCoresView` colours only online leaders' °C numbers
  (leaving `"–"`, `"—"`, and offline uncoloured) while copying state to shared
  SMT siblings' tooltips and `accessibleValues()`; combined per-core
  parenthetical, Details `accessibleDescription`, `#188` ordering, and
  `Unavailable` omitting the limits line are all specified.
- **`#193` (addressed):** §2 updated with pinned `#193` reads, btop
  package-max per-core note, `coretemp` `get_tjmax`/`get_ttarget`, pre-Zen
  `temp1_crit`, AMD `89–95 °C` desktop / `95–105 °C` mobile ranges, and Zen
  4/5 sustained `95 °C` behaviour; `KF6::ColorScheme` justified in `PLAN.md`
  `## Dependencies`, added to README plan, and listed for all 8 CMake targets.
- **`#194` (addressed):** intentional existing-test changes (`cpupage-test.cpp:1021,
  1027`) and unchanged `:773` / `:1035` explicitly listed; temporary `.colors`
  files via `KDE_COLOR_SCHEME_PATH` with distinct Window/View hues and
  `[ColorEffects:Inactive] Enable=true`; `IN_OPEN` read-count test, hotplug
  test, `tools/cpu-sample-bench.cpp` discovery allocations, paired alternating
  P-core-pinned measurements, full build/sanitizer/no-libudev/`desktop-file-validate`
  checks, and expanded screenshot list all included.

### Non-blocking polish notes for the handoff

1. **Mutation #10 (`docs/PLAN-TEMPERATURE-COLOURS.md:273–274`):** removing the
   black/white fallback fails the `>= 4.5:1` contrast assertion immediately (it
   does not time out), whereas removing the loop bound would hang CTest until
   timeout. Run the black/white-removal mutation against the `>= 4.5:1`
   assertion instead of intentionally hanging the suite.
2. **Hottest-core fallback with differing core limits (`:102–106`):** Details
   shows a single `Hottest core: X °C` line in that mode; state explicitly
   whether mixed fallback core limits print the deciding (most-severe) core's
   limits or `"Limits vary by core"` so the line cannot contradict `(critical)`.
3. **Disabled guard ceiling (`:145`):** clarify `"stops at min(4.5, normal
   text's ratio)"` so a high-contrast theme whose `Disabled` normal text
   exceeds `4.5:1` doesn't boost Disabled warning colours past `4.5:1`.
4. **`PLAN.md:5–8`:** update the top `## Status` entry (it still says
   `"Next: Gemini's audit."`) to note the 2026-12-10 revision awaiting user
   acceptance.

### Limits of this audit

- Plan/doc review only (`5c88a17` working tree); `#190–#194` remain open until
  implemented and verified in code.

## 2026-12-10, Claude Code (Claude Opus 5.5) — Gemini's re-audit notes applied

Applied all four of Gemini's non-blocking notes to
`docs/PLAN-TEMPERATURE-COLOURS.md` and `PLAN.md`:
1. **Mutation 10** now removes the black/white step and fails the 4.5:1
   assertion. The loop bound isn't mutated, since that would hang CTest.
2. **The hottest-core fallback tooltip.** The `Hottest core` line has
   its own state. A more severe core gets a second line with its limits
   inline. The Details colour follows the most severe.
3. **The Disabled guard** stops at min(4.5, the normal text's ratio).
4. **`PLAN.md`'s status block** says the plan is re-audited and waiting
   for the user.

No other changes. #190–#194 stay open until built.

## 2026-12-10, Codex (GPT-6) — temperature colour implementation and checks (#190–#194)

Built and checked the working tree on `791a9c8`. Paired measurements
use `1084c1d`. No new correctness findings in this pass.

- **#190 built.** Intel signed millidegree limits round at discovery.
  A usable critical limit survives a missing or nonpositive maximum,
  or a maximum at or above critical, via the derived 15 °C margin. Intel defaults when usable
  limits are absent. Every AMD sensor uses 80/95 °C and leaves its limit
  files unopened. Fixture cases covered both boundaries, sub-degree
  and negative readings, hotplug re-discovery and steady `IN_OPEN`
  silence. The read-only host check found 25 sensors at 85/105 °C.
- **#191 built.** Details uses Window and Per core uses View. Palette
  changes rebuild all three groups. A real switch between offscreen
  top-level windows repainted with the cached Inactive pens after
  the scheme path had already been changed. PaletteChange then loaded
  the new scheme. The Window and View backgrounds in both Breeze themes met 4.5:1
  for orange and red, keeping dark orange. Low-contrast fixtures exercised the black
  and white endpoints. Disabled fixtures exercised both contrast caps.
- **#192 built.** The hottest-core fallback keeps the hottest displayed
  value and names a more severe core with its own limits. Details uses
  the most severe package, node or core state. Shared and mixed tooltip
  limits, SMT sibling words, accessibility, language and locale changes,
  narrow layout and resets were exercised. The original normal per-core
  tooltip and Unavailable assertions were retained. The two existing
  node tooltip assertions gained the default limits line.
- **#193 built.** The pinned reference decisions and AMD limits are
  implemented, `kcolorscheme` is documented, and all eight targets link
  `KF6::ColorScheme`. The Release executable resolves the same runtime
  libraries as the baseline.
- **#194 built.** Release with benchmarks, leak-checked ASan/UBSan and
  no-libudev each passed 13/13 CTest suites. Release built with
  `-Wall -Wextra` and zero compiler warnings. The sanitizer startup
  probe reached first paint. `desktop-file-validate` passed. Release
  CPU data and page had 67 and 30 passing QtTest cases, respectively.
  The 56 stock Plasma light and dark captures use fixture system data
  at 100% and 150%, with both views, all limit sources, AMD and no sensors.

All eleven separately compiled mutations failed the targeted tests.
Each scratch source was restored and byte-compared to the unchanged
working-tree source. Full output is in
`build/temperature-colours/mutations-final.log`.

| Mutation | Failing check |
| --- | --- |
| Strict greater-than | High and critical boundary rows |
| Raw millidegrees | Rounded-high row |
| Equal max and crit fall back | Equal-threshold derived row |
| AMD driver max | k10temp, zenpower and pre-Zen default rows |
| Window set for Per core | View pen pixels |
| Hottest entry decides severity | Cooler critical package with hotter high package |
| Unavailable retains prior state | Details palette reset |
| Active-only pens | Inactive paint after deactivation |
| Guard bypass | Breeze Light orange and Dark red Window contrast |
| Black/white bypass | Both low-contrast Window rows fail 4.5:1 |
| State words omitted | Details and Per core tooltip checks |

AMD coverage was fixture-based. The user's regular desktop review is
pending. See `docs/PERFORMANCE.md` for measured costs and reproducible
commands.

## 2026-12-10, Gemini 4 Neon — verification of CPU temperature colours build (decision 32, #190–#194)

Audited Codex's implementation of `docs/PLAN-TEMPERATURE-COLOURS.md` (decision
32, `#190–#194`) in the working tree on `791a9c8`. Audit only; no source code
permanently modified.

### What was verified and how

- **Code review (`#190–#193`):**
  - `cpudata.{h,cpp}`: signed millidegree parsing via `SampleFile::readSensor<int>(false)` rounded with `wholeCelsius()` (`std::round`), `intelTemperatureLimits()` (`Chip` when `critical > 0 && high > 0 && high < critical`, `Derived` `critical - 15` when `critical > 15`, `Default` `80/95` otherwise), AMD fixed `Default` with zero limit-file opens, `CpuTemperatureLimits::state()` on rounded displayed `celsius`, hottest-core fallback tracking both `hottest` and `moreSevere` (`CpuTemperatureFallback`) across readable online/unmapped cores while skipping offline mapped cores, and zero retained limit fds.
  - `cpupage.{h,cpp}` & `aboutwindow.cpp`: `KColorScheme::Window` for Details and `KColorScheme::View` for `CpuCoresView`; all three `QPalette::ColorGroup`s (`Active`, `Inactive`, `Disabled`) cached on construction and `PaletteChange` (`CpuPage::changeEvent` and `CpuCoresView::viewportEvent`), zero work on focus switches (`labels[2]->setPalette(warning)` with all three groups resolved and `setPalette(QPalette())` reset on `Normal`, re-applied in `appearanceDirty`; `CpuCoresView::paintEvent` indexes `temperaturePens[palette().currentColorGroup()]`); shared `relativeLuminance()` / `contrastRatio()` reused by `contrastingUsageText()` (decision 23 unchanged); bounded 100-step `contrastingTemperatureText()` against each widget's own `palette()` background with black/white low-contrast fallback and `Disabled` `min(4.5, normalRatio)` cap; Details most-severe state across packages/nodes/hottest-core fallback, resets on normal/`Unavailable`/`Reading…`/`—`/hidden, `applyReadings` diffing states/limits, `accessibleDescription` (`High`/`Critical`/empty) + `LanguageChange`/`LocaleChange` refresh, shared footer vs inline mixed limits, `Unavailable` omitting limits line; `CpuCoresView` online-leader-only numeric colouring (`"–"`, `"—"`, offline uncoloured), SMT sibling state copied to tooltips and `accessibleValues()`, combined per-core parenthetical, narrow-window hiding; `aboutwindow.cpp:3021–3024` clears `coreTemperatureState`.
  - `CMakeLists.txt`, `README.md`, `tools/cpu-presets.h`, `tools/cpu-sample-bench.cpp`: `find_package(KF6ColorScheme REQUIRED)` linked into all 8 targets compiling `cpupage.cpp`; `ldd build/release/platinum-task-manager` confirms `libKF6ColorScheme.so.6` with no new runtime library; `kcolorscheme` added to `README.md:65`; presets and discovery allocation bench added.
- **Test diff & scope (`#194`):**
  - `git diff -U0 tests/` confirmed zero removed lines in `tests/cpudata-test.cpp` and only the two planned updates in `tests/cpupage-test.cpp:1021, 1027` (`:773` normal per-core tooltip and `:1035` `Unavailable` preserved verbatim; zero loosened assertions).
  - SPDX headers (`GPL-3.0-or-later`), cleared `PLAN.md` Claims, and `desktop-file-validate` all verified clean.
- **Builds & CTest suites (all run independently):**
  - **Release** (`-Wall -Wextra -DPTM_BENCHMARKS=ON`, `--clean-first`, 157 steps): **0 warnings**, **13/13** CTest passed (`142.28 s`); direct runs confirmed `CpuDataTest` **67/67** (`22 ms`) and `CpuPageTest` **30/30** (`882 ms`).
  - **Leak-checked ASan/UBSan** (`-fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra`, `UBSAN_OPTIONS=halt_on_error=1`): **13/13** CTest passed (`150.75 s`).
  - **No-libudev Release** (`-DCMAKE_DISABLE_FIND_PACKAGE_PkgConfig=ON`, `0` `PTM_HAVE_LIBUDEV`): **13/13** CTest passed (`148.52 s`; scratch dir removed afterwards).
- **Independent Release mutations (6/6 caught, restored byte-for-byte):**
  - `strict-gt` (`cpudata.cpp`): failed 11 `temperatureLimits` boundary rows.
  - `drop-derived` (`cpudata.cpp`): failed all 5 derived `temperatureLimits` rows (`equal`, `missing-max`, `malformed-max`, `negative-max`, `above-critical-max`).
  - `raw-milliC` (`cpudata.cpp`): failed `rounded-high` and `rounded-critical-and-limits`.
  - `view-uses-window` (`cpupage.cpp`): failed `temperaturePerCoreColoursAndWords()`.
  - `active-only-pens` (`cpupage.cpp`): failed `temperatureFocusAndPalette()`.
  - `drop-black-white` (`cpupage.cpp`): failed `temperatureContrast(low-contrast-to-black)` and `(low-contrast-to-white)`.
  - Restored SHA-256 verified identical (`cpudata.cpp` `f8b7840791ee...`, `cpupage.cpp` `2621cb410d85...`), restored `cpu-data-test` 67/67 and `cpu-page-test` 30/30 passing, zero stray processes.
- **Performance logs, spot-check & visual inspection:**
  - Recomputed raw logs under `build/temperature-colours/` (`sample-pairs.log`, `startup.jsonl`, `idle.jsonl`, `offscreen-pairs.log`, `wayland-pairs.log`, `crossing-pairs.log`, `first-view-pairs.log`, `focus-paint-test.log`): every table and paired range in `docs/PERFORMANCE.md` matches the raw data.
  - Independent P-core 5 spot-check (`taskset -c 5 ./build/release/ptm-cpu-sample-bench 40 0 2000`): `Total page` `377.2 µs` discovery CPU / `18.99 µs` steady CPU / `+28` fds / `2,081` discovery allocs / `0/40` steady allocs; `Everything` `405.1 µs` discovery CPU / `23.26 µs` steady CPU / `+52` fds / `2,081` discovery allocs / `0/40` steady allocs (matching `docs/PERFORMANCE.md`).
  - Visually inspected all 8 contact sheets in `build/temperature-colours/screenshots/` (56 synthetic captures across stock Plasma light/dark × 100%/150% × Total/Per core): clear, legible contrast on light and dark for normal, high, critical, derived, default, AMD default (red Details, no Per core °C row), and no-sensors (Temperature hidden, Power moved under Usage), with P/E bars untouched.

### Findings

None. `#190–#194` are verified implemented in the working tree (closure, commit, acceptance of the measured costs, and regular desktop review remain pending).

### Limits of this audit

- AMD paths were exercised via fixture trees (no AMD hardware on this machine).
- GUI tests and captures ran offscreen and in private virtual KWin; regular desktop review on the user's live Plasma session awaits the user.

## 2026-12-10, Claude Code (Claude Opus 5.5) — review of the temperature colour build, and closing #190–#194

Reviewed Codex's build and Gemini's audit in the working tree on
`791a9c8`. **No new findings.**

- **Code.**
  - `intelTemperatureLimits()` (`cpudata.cpp:64–77`):
    - chip limits when `0 < high < critical`;
    - otherwise `critical − 15` when `critical > 15`;
    - otherwise the default;
    - all rounded at discovery.
  - `contrastingTemperatureText()` (`cpupage.cpp:131–158`):
    - bounded to 100 steps;
    - black or white when the normal text is below 4.5:1;
    - Disabled capped at min(4.5, the normal text's ratio), reducing
      toward the background when a disabled colour exceeds it;
    - it shares `relativeLuminance()` and `contrastRatio()` with the
      usage-number code.
- **Extra mutation**, restored and byte-compared. Dropping the Disabled
  cap (always 4.5) fails `temperatureContrast(low-contrast-to-white)`.
  Codex's eleven and Gemini's six mutations cover the rest.
- **Tests.** The only removed lines are the two planned node tooltip
  assertions (`tests/cpupage-test.cpp:1021`, `:1027`), which now include
  the limits line. Release with `-Wall -Wextra` has no warnings and
  passes `ctest --test-dir build/release` 13/13 (147.8 s). No stray
  processes are left.
- **Screenshots.** I checked `light-1-core-contact.png` and
  `dark-1-core-contact.png` in `build/temperature-colours/screenshots/`:
  - normal is unchanged;
  - high is orange, darkened by the guard on light and kept on dark;
  - critical is red;
  - derived and default show correctly;
  - AMD is red at 96 °C with no °C row;
  - with no sensors, Temperature is hidden;
  - the bars are untouched.
- **Cost:**
  - **Discovery** reads the chip's 50 limit files once: about +120 µs
    worker CPU, +1.47 ms wall (coretemp reads go through MSRs), and
    +150 allocations. This happens only at the first CPU sample.
  - **Steady ticks:** flat, with zero allocations.
  - **Per core paint with warning colours:** +0.4–0.6 µs.
  - **Startup and idle:** within noise.
  - All of it is real work (reading the limits and picking a pen), so
    it's accepted under the user's rule.
- **Closed:** #190–#194. The user's desktop check is still pending.
