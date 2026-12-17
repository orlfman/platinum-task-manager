# Plan: Preferences window

Written 2026-12-14 by Claude Code (Claude Opus 5.5) at the user's request.
Audited by Codex twice on 2026-12-15 (`AUDIT.md` #287–#295, #304–#307,
#310). **Second revision 2026-12-15 by Claude Code for the re-audit
(verified).** CPU page visibility (§4.5) committed in `bc51ff3`
(2026-12-15). **Third revision 2026-12-16 by Claude Code:** §4.4 and
§4.4b narrowed to RAPL for step 2 (committed `b7bad6a`, `6249b90`).
**Fourth revision 2026-12-16 by Claude Code:** §3a defines the read-only
step 3 window (committed `8d5f137`). **Fifth revision 2026-12-16 by Claude
Code:** §4.0, §4.2, §4.3 and §7's isolation rewritten for the CPU power
switch (step 4) after the user chose Turn Off after restart. Audited by
Codex and Gemini (#324, #325 new). **Sixth revision 2026-12-16 by Claude
Code:** off marker and Show commands dropped, `renameat2` publication, a
root-only 0600 lock, an installation ID, descriptor-based `chmod`,
PREFLIGHT and status 6 for partial results, no_new_privs test runners.
Re-audited by Codex and Gemini (#324, #325 fixed; #326 new). **Seventh
revision 2026-12-16 by Claude Code:** the root step becomes a small
root-owned compiled helper (user's choice and install spec) instead of a
shell script; statuses 0/3/4/6; fresh final selection after grants; row 7
reworded; one step order. Re-audited (#311, #326 fixed in plan; #327,
#328 new). **Eighth revision 2026-12-16 by Claude Code:** whole app
installed system-wide (user), helper in pure C++20 with no Qt, shared
record-based selector, closed argv grammar, `openat2`-confined sysfs
reads and fixed trusted write paths, `execveat` for `udevadm`, statuses
0/4/6, "Rule installed · Off/Partly on now". Re-audited (#287, #290,
#327 fixed in plan; #291, #292 fixed for power; #329, #330 new).
**Ninth revision 2026-12-16 by Claude Code:** version argument in the
launcher (#329), uninstall from four configured paths with parent
checks and no manifest (#330), install prefix check and the migration
sequence (#328), `renameat2`/`unlinkat` outcomes by re-inspection
(#288), both buttons gated on the helper check; for Gemini's check, then
building (`docs/HANDOFF-PREFS-STEP4-HELPER.md` for Codex,
`docs/HANDOFF-PREFS-STEP4-APP.md` for Gemini). Steps 1–3 are built, accepted by the user and committed
(through `5affa8f`). System actions remain unbuilt. All questions answered
(section 8). The first version has only the CPU power row (section 9);
everything about hardware counters and the config file is for later.

Read `AGENTS.md` first, especially "The two exceptions" under Performance
rules: this window is the only place the app may change system settings.

## 0. User decisions (2026-12-14, PLAN decision 38)

1. The Settings menu gets a Preferences window "to set things".
2. Its first two options change system settings, as the only exceptions to
   "no root, no setuid helpers, no polkit" and "commands that need root go to
   the user":
   - **Hardware counters for all CPUs:** `kernel.perf_event_paranoid` to 0,
     and back.
   - **CPU power:** make the RAPL energy counters readable (Intel and AMD
     Zen; the kernel names both `intel-rapl`).
3. Menu item "Preferences…"; Precise clocks is a checkbox there and is
   remembered; CPU power through powercap only, never the perf `power` PMU;
   warnings short, plain and human; Power hidden on the CPU page when no
   source can be read.

## 1. What others do (evidence)

- **Mission Center** (main at `b1967a80`, its Magpie backend `gng` at
  `513c7f3e`, both 2026-12-12): a first-run dialog, "Enabling Additional
  Values", with Run and Revert. Magpie writes a bundled shell script to a
  private folder and runs `pkexec --disable-internal-agent /bin/sh <file>`
  ([launch](https://gitlab.com/mission-center-devs/gng/-/blob/513c7f3e/platform-linux/src/setup_script.rs#L79-94)).
  For power the script writes `/etc/udev/rules.d/99-powercap.rules`
  (`SUBSYSTEM=="powercap", KERNEL=="intel-rapl*", RUN+="/bin/chmod a+r
  /sys%p/energy_uj"`), then reloads and triggers udev. The dialog warns
  about CVE-2020-8695 and CVE-2020-12912. Revert only deletes the rule
  ([removal](https://gitlab.com/mission-center-devs/gng/-/blob/513c7f3e/platform-linux/bin/missioncenter-magpie-setup-linux#L62-79)),
  so the counters stay readable until reboot. It has nothing for
  `perf_event_paranoid`.
- **KDE System Monitor:** no CPU power reading at all
  (`ksystemstats_plugin_power` is batteries only).
- **This machine (checked 2026-12-15):** `/etc/udev/rules.d/99-rapl-read.rules`
  (the user's, for MangoHud, 2026-10-19) runs `chmod 0444` on `energy_uj` for
  `intel-rapl:0|intel-rapl-mmio:0` **on `add` events only**. Both package
  aliases are 0444; the `core` and `uncore` subzones stay 0400.
  `perf_event_paranoid` is 2. Six vendor files sit in `/usr/lib/sysctl.d`
  (`10-arch`, `50-coredump`, `50-default`, `50-pid-max`,
  `70-cachyos-settings`, `99-splitlock`); none sets it; `/etc/sysctl.d` is
  empty. Boot loading is `systemd-sysctl` (systemd 262), which has
  `--cat-config`.
- **Kernel v7.3:** `perf_event_paranoid` is a plain signed int with no range
  ([handler](https://github.com/torvalds/linux/blob/v7.3/kernel/events/core.c#L578-L584)),
  so distros can ship any value (believed: Debian 3, Ubuntu 4). At ≤ 0
  system-wide events are allowed, still subject to
  [further checks](https://github.com/torvalds/linux/blob/v7.3/kernel/events/core.c#L14763-L14779);
  it creates no missing PMU, and a process with `CAP_PERFMON` may succeed at
  any value. The perf RAPL PMU (`power/energy-pkg/`) is gated the same way,
  so **option 1 also exposes package energy** to other programs, even
  though this app never reads it that way (decision 38, item 3).
- **pkexec** ([man page](https://polkit.pages.freedesktop.org/polkit/pkexec.1.html),
  installed copy agrees): 126 when the user dismissed the dialog; 127 when
  not authorized, authentication failed, or any other error; otherwise the
  program's own exit status. Whether a password is asked at all is polkit
  policy (`auth_admin` by default for `org.freedesktop.policykit.exec`, but
  local rules or cached authorization can change that).

## 2. Where it opens

A **Preferences…** item in the Settings menu (`aboutwindow.cpp`
`SettingsMenu`), icon `configure`, shortcut `QKeySequence::Preferences`.
Plain `QAction`, no new dependency. The shortcut is registered on the main
window at startup, not inside the lazily built menu (#294). One non-modal
window per app; a second click raises it.

## 3. Layout and states

The full window, once precise clocks exist. **The first version shows only
the CPU power row** (section 9).

```
┌ Preferences ─────────────────────────────────────────────────┐
│ CPU                                                          │
│   [ ] Precise clocks                                         │
│       Shows how fast your cores really ran, not just a       │
│       quick snapshot. Uses a bit more CPU. Needs hardware    │
│       counters turned on below.                              │
│                                                              │
│ System access (asks for permission)                          │
│   Hardware counters                        Off   [Turn On]   │
│     Lets any program see what all your CPUs are doing,       │
│     which can make some attacks easier. It can also let      │
│     them read CPU power.                                     │
│                                                              │
│   CPU power                                 On  (set outside │
│     Lets any program see how much power        this app)     │
│     your CPU uses. In rare cases that can                    │
│     help someone guess private data.                         │
│                                                       [Close]│
└──────────────────────────────────────────────────────────────┘
```

- **Warning texts (user, 2026-12-14): short, plain and human**, as drawn.
  Technical details go in each row's tooltip: the current system values,
  the files this app writes, and for CPU power the CVEs (CVE-2020-8694,
  CVE-2020-8695, AMD CVE-2020-12912).
- **Precise clocks** appears only once the CPU clocks plan's step 3 is
  built; no setting that does nothing (#304). App settings change at once;
  no OK/Apply.
- **Each system row keeps four things apart (#292)** and reads all of them
  fresh, on a worker, when the window opens and after every action:
  1. *policy:* what the system is set to now (live) and at next boot
     (files), which can differ;
  2. *access:* whether this app can actually use it now;
  3. *availability:* whether the hardware or kernel offers it at all;
  4. *ownership:* whether this app's own file exists and is intact.
- **Shown as one plain state** per row:

  | State | When | Button |
  | --- | --- | --- |
  | Off | policy off, nothing of ours | Turn On |
  | On | policy on, our intact file, matches live | Turn Off |
  | Readable now, no rule from this app | policy on, nothing of ours (§4.2 wording; step 3 said "On (set outside this app)") | none |
  | Partly on | power row: some zones of the selected set readable, others not, none unknown; with our rule "Rule installed · Partly on now" (§4.2) | Turn On; plus Turn Off if our intact rule exists |
  | Partly on | counters row: live and next boot differ | none; tooltip says which |
  | Changed outside this app | our file edited, replaced, a symlink, wrong owner, or live value differs from what we recorded | none (Details explains) |
  | Not available on this CPU | power row: no package zone in the selected set | none |
  | Unknown | anything could not be read | none |

  The app never changes or removes anything it can't prove it made, and
  never treats "no zones found" as "readable" (#292). An intact install of
  ours that is only partly effective always keeps a way out (Turn Off),
  except on a name conflict (§4.2), where removing ours would activate
  the other file.
- **Hardware counters, access (#292):** the window can't prove counter
  access without opening counters, which it never does. Until the CPU page
  has tried in the current generation, the row says "untested"; after
  that it shows the real result. Policy at ≤ 0 isn't sufficient (a missing
  PMU, other kernel checks) and isn't necessary (a program with
  `CAP_PERFMON`); the tooltip says so. The warning says it *can* let other
  programs read CPU power (where the perf power PMU exists).
- **CPU power with a locked primary and readable MMIO** (like a
  half-applied rule): the selected set is the primary (`discoverRapl()`
  prefix rule), so the row is Off; the tooltip notes the readable MMIO
  alias. (With the switch, Turn On grants the selected set now, and the
  rule grants both prefixes on every later add, including at restart,
  4.2.)
- Populating the window never opens perf groups or probes a GPU; it reads
  the sysctl file, `stat`s the powercap files and checks access with a fresh
  `open` on the worker, also before the first CPU page visit (#292).
- ~~Show commands~~ **Dropped in the sixth revision (#324):** printed
  commands can't carry the same checks as the guarded action, and a plain
  `install` or `rm` can overwrite or delete someone else's file. Details
  instead says what each action does, the exact file path and content, and
  for a conflict which paths to look at and why.
- Mockups in stock Plasma light and dark before building.

### 3a. Step 3: the read-only first window (fourth revision, 2026-12-16)

What step 3 builds, and what waits for step 4. Nothing in step 3 writes,
asks for permission or runs a command.

- **Window:** the Preferences… item (section 2), one non-modal window,
  title "Preferences", a "System access" heading, the CPU power row with
  its state, warning text and tooltip, and a Close button. No Turn On,
  Turn Off yet: what they run is exactly what the open
  P1s (#288, #290, #311) are about, so they arrive with the switch in
  step 4. No Precise clocks and no hardware-counters row (later).
- **States in step 3** (policy only; this app has never written a file,
  so ownership isn't read yet and no state claims a file of ours):

  | State shown | When |
  | --- | --- |
  | On (set outside this app) | every zone of the selected set is world-readable |
  | Off | no zone of the selected set is world-readable |
  | Partly on | some are, some aren't |
  | Not available on this CPU | powercap listed fine (or doesn't exist) and has no package zone in either prefix |
  | Unknown | powercap couldn't be listed (any error but `ENOENT`), the set is incomplete (#307 rules), or any `stat` failed |

  Not available is only for a confirmed absence (Codex, 2026-12-16):
  `QDir::entryList` can't tell an unreadable directory from an empty one,
  so the shared function lists `sys/class/powercap` itself and reports a
  listing error. The CPU page keeps hiding Power in both cases
  (`NoInterface`), as today.

  "World-readable" is the policy (`S_IROTH` on each zone's `energy_uj`),
  because the warning is about any program. Whether *this* app can read
  it is a separate fact (#292: a current-user open and world readability
  are different tests): one fresh `open` per zone, shown in the tooltip
  as "This app can read it: yes/no" (root, or a group grant, can read
  with the policy Off).
- **Selected set:** exactly the set `discoverRapl()` would select (prefix
  rule, hex IDs, package coverage, `IncompleteZones`), from one shared
  function, never a second copy of the rules. With a locked primary and a
  world-readable MMIO alias, the row says Off and the tooltip notes the
  alias (as above).
- **Tooltip:** the selected prefix and each zone with its mode
  (`intel-rapl:0  0444`), "This app can read it", the MMIO note when it
  applies, and the CVEs (CVE-2020-8694, CVE-2020-8695, AMD
  CVE-2020-12912).
- **Details button (user, 2026-12-16, from Codex's mockup review):** the
  tooltip's text is also reachable without a mouse. A small "Details"
  toggle on the row, collapsed by default, shows the same text inline
  under the warning; it's in the Tab order, its expanded state is exposed
  to screen readers, and the hover tooltip stays. Collapsed, the window
  looks like the mockups. Expanding grows the window; collapsing gives
  the height back.
- **Reading:** on a worker, never the GUI thread: when the window is
  opened or raised, and never while it's closed. The row shows "Checking…"
  only if the read takes longer than the first paint. No timers, no
  polling, no perf groups, no GPU access, no effect on CPU sampling.
- **Performance (#295 for this step):** first and repeat window open to
  first paint and to filled row, worker read CPU and wall, idle app CPU
  with the window closed (must equal today) and open, RSS/PSS settled
  after opening and closing it.

## 4. The two system actions

### 4.0 Common rules for both actions (eighth revision, 2026-12-16; #287, #288, #305, #311, #325, #326, #327, #328)

**Threat model.** The actions protect against other (unprivileged) users,
against stale, edited or colliding files, against ordinary system
activity between the app's read and the action (another session of this
app, a package update, udev events and hotplug, a slow authorization
prompt), against hostile or malformed helper arguments, and against a
crash or power loss at any point. They don't try to win a race against
another *root* process rewriting the same files at the same moment in
these trusted directories. A local build installed with `sudo` trusts
its own build tree at install time, like any `make install`; packages
are the trusted route. The next read shows the current state, not
necessarily everything that happened between reads.

**Install (user, 2026-12-16): the whole app is installed system-wide.**
Local builds use the default prefix `/usr/local` (one root command,
`sudo cmake --install <build>`, installs the app, plugin, launcher and
helper together, so they can't drift apart); distribution packages use
`/usr`. The `~/.local` install is retired (migration in PLAN.md). Because
the helper is part of the normal install, the separate CMake component
and its isolation problem (#328, first half) are gone.

- **Helper:** `${CMAKE_INSTALL_FULL_LIBEXECDIR}/platinum-task-manager-helper`
  (`/usr/local/libexec/...` for local builds, `/usr/lib/...` or
  `/usr/libexec/...` for packages), compiled into the app as an absolute
  path. Installed `root:root`, mode exactly 0755, never setuid or setgid.
  **Pure standard C++20, no Qt at all** (Gemini, after Codex): it links
  only libc, libstdc++ and their runtime, with `SKIP_BUILD_RPATH` and an
  empty `INSTALL_RPATH`; a test checks `readelf -d` shows no `RPATH` or
  `RUNPATH` and only those `NEEDED` entries.
- **App-side check (#328), before every pkexec call, on the GUI's worker:**
  the helper is a regular file, owner 0, group 0, mode exactly 0755
  (execute bits set, no set-ID); every directory from `/` down to it is
  owner 0, not group or world writable; no symlink in the path except the
  known top-level aliases (`/lib`, `/bin`, `/sbin` → `usr/...`), which are
  resolved explicitly and then checked the same way. `/usr/bin/pkexec`:
  owner 0, regular, mode 4755 (the one set-ID exception, for pkexec
  only). Anything else: buttons disabled, Details says the helper is
  missing or not installed safely, and the README explains.
- **Uninstall (ninth revision; #328, #330):** the `uninstall` target no
  longer reads `install_manifest.txt`. `cmake/uninstall.cmake` is
  generated at configure time with the four exact absolute paths from the
  configured directories (app, plugin, launcher, helper). Before removing
  anything it checks all four: every directory from the prefix down is a
  real directory, not a symlink (`IS_SYMLINK` and `REAL_PATH` equal to
  the lexical path), and each target is a regular file or absent. One
  failed check removes nothing. Files only, never `REMOVE_RECURSE`; the
  plugin directory is removed only if it's empty. Under `DESTDIR` the
  same checks run inside it, for unprivileged staging tests. Running it
  with `sudo` trusts the build tree, like the install (threat model).
  The README says: turn CPU power off in Preferences first if you want;
  uninstalling leaves an installed rule in place, and the rule is never
  a fifth uninstall target.
- **Install prefix check (#328):** an `install(CODE)` step fails the
  install if the install-time prefix differs from the configured one
  (`cmake --install --prefix` would otherwise put files in one place
  while the launcher's `Exec=` and the app's helper path point to
  another).
- **Moving from `~/.local` (#328), for the user, done once:**
  1. Quit Platinum Task Manager (every window; a new launch would be
     handed to the running copy).
  2. Configure a **fresh** build folder with the prefix given explicitly:
     `cmake -S <src> -B build/system -G Ninja -DCMAKE_BUILD_TYPE=Release
     -DCMAKE_INSTALL_PREFIX=/usr/local`, then build. Never reuse
     `build/release`, whose cache points at `~/.local`.
  3. As the user: `DESTDIR=<scratch> cmake --install build/system`, and
     check the four staged files, the launcher's `Exec=`, and the helper
     path compiled into the app.
  4. `sudo cmake --install build/system`, then check owners, modes and
     the helper's `readelf -d`.
  5. Only then, as the user: `cmake --build build/release --target
     uninstall` removes the three `~/.local` files (that build's own
     manifest; no root involved). If it fails partway, the system copy
     still works.
  6. Check `command -v platinum-task-manager`, the menu entry, the
     running binary, and that Preferences finds the helper.
  The same steps go in the README and in PLAN decision 38's status.
- **Shared selection, separate readers (Codex, Gemini):** the RAPL
  selection rules (`raplZoneId`, `raplZone`, prefix precedence,
  duplicates, package coverage) move into a pure C++20 unit
  (`raplselect.{h,cpp}`) that works on records only: zones as
  `(prefix, name, label or unreadable)`, CPUs as `(online, package)`. It
  never opens a file. `cpudata.cpp` and the window feed it from their
  existing unprivileged readers; the helper feeds it from its confined
  reads below. One copy of the rules, no Qt in root code.
- **Helper `main()`:** a plain `main` that first clears its environment
  (`clearenv()`), never calls `setlocale`, sets `umask 022`, closes every
  descriptor above 2, refuses to run unless its effective UID is 0, parses
  argv with the closed grammar below, opens its anchors (`/`, `/sys`,
  `/run`, `/etc/udev/rules.d` as directory descriptors under the path
  rules below) and hands them to the core. It takes nothing else from its
  caller: no environment, no path, no table, no option.
- **Closed argument grammar (#327),** checked on raw argv bytes before any
  path, file content or output line is built (ASCII only, no locale):
  - `argv[1]` is the protocol version `1`; `argv[2]` the action, exactly
    `rapl-on` or `rapl-off`; `argv[3]` the nonce, exactly 32 characters
    `[0-9a-f]`.
  - `rapl-off`: exactly one more argument, `intact:<id>` with `<id>`
    exactly 32 `[0-9a-f]`. No zones.
  - `rapl-on`: `absent` or `intact:<id>`, then 1 to 64 zone entries
    `<zone>@<inode>=<mode>`: `<zone>` matches the whole of
    `intel-rapl(-mmio)?:[0-9a-f]{1,8}`, all entries the same prefix;
    `<inode>` canonical decimal, no sign or leading zero, 1 to
    18446744073709551615; `<mode>` exactly four octal digits, at most
    0777 (no set-ID or sticky bits). No duplicate zone, no extra
    argument.
  Anything else, including control characters, separators, a different
  count or overflow: `PTM-PREFLIGHT`, exit 4. Argument zone names are
  only compared with names the helper discovered itself; a path component
  is never taken from argv.
- **Confined reads (#327):** every sysfs read (`/sys/class/powercap`
  listing, each zone's `name` and `energy_uj`, `/sys/devices/system/cpu/online`
  and each CPU's `topology/physical_package_id`) is
  `openat2(sysfd, …, RESOLVE_BENEATH | RESOLVE_NO_MAGICLINKS | RESOLVE_NO_XDEV)`
  with `O_NOFOLLOW` on the final component where it's a file, so the
  kernel's own relative links inside sysfs work but nothing can lead
  outside it. A zone directory is pinned as a descriptor and both its
  `name` and `energy_uj` are opened from it. No `/proc` fallback: an
  unreadable online mask is Unknown. Without `openat2` (Linux before
  5.6) the helper refuses with PREFLIGHT.
- **Trusted write paths (#327):** `/etc/udev/rules.d` and `/run` are
  opened from the root descriptor with `RESOLVE_NO_SYMLINKS`, and every
  component is checked owner 0, not group or world writable. The loader
  directories for the collision check are opened the same way, except
  that `/lib`, if it's a symlink, must be exactly `usr/lib` and is then
  treated as `/usr/lib` (already checked). `udevadm` (`/usr/bin/udevadm`,
  compile-time) is opened with `O_PATH | O_CLOEXEC` and
  `RESOLVE_NO_SYMLINKS`, checked (regular, owner 0, not group or world
  writable, executable, no set-ID bits, every parent directory owner 0
  and not group or world writable) and run from that descriptor (below).
  The rule's `/usr/bin/chmod` is checked the same way before publication.
  No caller can choose any of these paths. The only caller-derived part
  of any filename is the validated 32-character hex nonce in the staging
  name, generated fresh by the app for every request; the same ID syntax
  is enforced when reading a rule from disk.
- **Lock (#325):** relative to the `/run` descriptor,
  `openat(.., "platinum-task-manager.lock", O_RDWR | O_CREAT | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC, 0600)`
  under `umask 077`; `fstat`: regular, owner 0, mode 0600, one link, or
  status 4. `flock(LOCK_EX | LOCK_NB)` retried every 100 ms against a
  `CLOCK_MONOTONIC` deadline of 10 s; busy: status 4. Held until the
  helper exits.
- **Reading our files (#288):** open with `O_RDONLY | O_NOFOLLOW |
  O_NONBLOCK | O_CLOEXEC`, `fstat` first (a FIFO, device or directory is
  rejected before any read), then read in a loop up to a fixed bound
  (template size + 1) and compare exactly, including end of file.
- **Publishing (#288, #326):** `openat(rulesdir, ".platinum-task-manager-<nonce>.tmp",
  O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0644)`; only if
  that succeeds is the staging file this run's to remove. Write in a full
  loop, `fchmod 0644`, `fsync`, `renameat2(.., RENAME_NOREPLACE)` to the
  final name, `fsync` the directory, re-open and verify the target.
  When `renameat2` fails (ninth revision, #288), the helper re-inspects
  both names with `fstatat(.., AT_SYMLINK_NOFOLLOW)` and never unlinks
  the final name:
  - `EEXIST`: the destination is occupied by something else. Unlink only
    this run's staging file, status 4 (the next read shows Changed
    outside or Name conflict).
  - Our final name holds our file with **this run's ID** and the staging
    name is gone: the rename happened (possible on a network filesystem
    after an error). Continue: directory `fsync`, verify.
  - Final name absent and staging file still there: nothing happened.
    Unlink the staging file, status 4.
  - Anything else, or an inspection error: status 6.
  The same applies to `unlinkat` during Turn Off: afterwards the rule is
  absent (deleted, continue), still intact with the expected ID (nothing
  happened, status 4), or anything else (status 6). Never a fallback,
  never a copy. A missing `/etc/udev/rules.d` is refused (status 4) and
  the window disables Turn On with an explanation.
- **Our rule is intact:** regular, not a symlink, owner 0, mode 0644, one
  link, byte-identical to the template with its own ID.
- **Deleting:** open it as above, verify intact and the expected ID on
  that descriptor, check with `fstatat(.., AT_SYMLINK_NOFOLLOW)` that the
  name has the same device and inode, `unlinkat`, `fsync` the directory.
- **Lookups (#311):** entries checked with `fstatat(.., AT_SYMLINK_NOFOLLOW)`
  in directories opened as above. Only `ENOENT` means absent (a missing
  optional loader directory or entry). A dangling final link *is* an
  entry: at our own path it's Changed outside, elsewhere a Name conflict.
  Any other error (`EACCES`, `ELOOP` in an intermediate component, …) is
  Unknown: status 4 in the helper, "couldn't inspect" in the window. The
  window's step 4 reader uses the same rules.
- **Running `udevadm` (#291):** `fork`, then in the child
  `execveat(fd, "", {"udevadm", "control", "--reload", NULL}, {NULL},
  AT_EMPTY_PATH)` with stdout redirected to stderr and every other
  descriptor close-on-exec; the parent `waitpid`s that exact child,
  retrying on `EINTR`, and accepts only a normal exit with status 0. A
  failed `fork`, descriptor setup or `execveat` (the child exits 127
  without running anything) counts as a failed reload, never success. A
  successful reload request doesn't prove udev adopted the rules; the
  helper reports what's verified on disk and live, nothing more.
- **Staging debris:** removed only by the run that created it. A crash
  leaves an inert file (udev reads only `*.rules`); no sweep.
- **No name collisions (#311):** every loader directory (`/etc`, `/run`,
  `/usr/local/lib`, `/usr/lib`, `/lib`, each `.../udev/rules.d`),
  checked on every action.

### 4.1 Hardware counters for all CPUs (later, with precise clocks)

*Not revised in the fifth revision.* When this row is built it gets the
same treatment as 4.2 (4.0's threat model, nonce, collision check across
`/etc/sysctl.d`, `/run/sysctl.d`, `/usr/local/lib/sysctl.d`,
`/usr/lib/sysctl.d` and `/lib/sysctl.d`), and #289 and the sysctl part of
#311 stay open until then.

- **Our file:** `/etc/sysctl.d/99-platinum-task-manager-perf.conf`, exactly:
  ```
  # Written by Platinum Task Manager. Do not edit.
  # previous=3
  kernel.perf_event_paranoid = 0
  ```
  `previous` is canonical decimal, 1 to 2147483647 (no sign, no leading
  zeros, at most 10 digits, checked as text before any arithmetic) (#289).
- **Turn On** (live value ≥ 1, nothing of ours):
  1. Under the lock, the live value must equal the passed value.
  2. **Next boot (#289):** run `systemd-sysctl --cat-config` and find the
     last assignment of the key after normalizing it (`/` to `.`, a
     leading `-` dropped; any glob key that could match counts). The
     loader already applies masking, same-name overrides across
     directories and its own order. If anything after where our file would
     sort assigns the key, or a `sysctl.extra` system credential exists,
     refuse ("another setting would undo this at restart"). If
     `systemd-sysctl` isn't the boot loader or `--cat-config` is missing,
     next-boot state is unknown: refuse too.
  3. Publish our file (4.0).
  4. `sysctl -w kernel.perf_event_paranoid=0`, read back. On failure:
     restore the passed value, verify, delete our file, status 5. If 0 was
     set but can't be read back: keep the file, status 6.
- **Turn Off** (our valid file):
  - live = 0: set `previous`, read back, then delete the file (the record
    goes last);
  - live = `previous` (an enable interrupted before `sysctl -w`): only
    delete the file;
  - anything else: "Changed outside this app", Show commands only.
- Never write any value but 0 and the recorded `previous`; never −1.

### 4.2 CPU power switch (eighth revision, 2026-12-16; #288, #290, #291, #292, #311)

**User, 2026-12-16: Turn Off takes effect after the next restart.** It
removes this app's rule and never changes live permissions back, like
Mission Center. No off marker (sixth revision): after Turn Off the window
shows the live state as it is.

- **Our rule:** `/etc/udev/rules.d/90-platinum-task-manager-rapl.rules`,
  exactly (`<id>` is the Turn On run's nonce):
  ```
  # Written by Platinum Task Manager. Do not edit.
  # id=<id>
  SUBSYSTEM=="powercap", ACTION=="add", KERNEL=="intel-rapl:*|intel-rapl-mmio:*", KERNEL!="intel-rapl:*:*|intel-rapl-mmio:*:*", ATTR{name}=="package-*", RUN+="/usr/bin/chmod a+r /sys%p/energy_uj"
  ```
  Top-level package zones of **both** prefixes, on **any later add**
  (hotplug or boot): a reload alone doesn't reapply rules to existing
  devices. Turn On grants the selected set itself, at once. Details says
  "now: these zones; from now on and at every restart: all package zones"
  (#290).
- **Turn On** (shown only for a known, complete, non-empty selected set
  of at most 64 zones; above 64 it's disabled and Details says why):
  1. Preflight, START, lock, then under the lock a fresh selection with
     the shared rules (4.0) from confined reads, including online CPUs
     and package coverage. It must give the **same prefix** and exactly
     the argv set (`zone@inode=mode`); the other prefix's inventory is
     not compared and needn't be readable (#290). Collision check.
  2. If our rule is absent: publish it with this run's nonce as its ID.
     Then `udevadm control --reload` in either case.
  3. For each zone, from its pinned zone directory: open `energy_uj`
     (confined, `O_NOFOLLOW`), `fstat` (regular, same device as the
     selection saw, expected inode and mode), `fchmod(fd, mode | 0444)`,
     `fstat` again.
  4. Then a **fresh selection** again: same prefix, same zones and
     inodes, every one world-readable. Status 0 only then; otherwise 6
     with that snapshot in the log.
- **Turn Off** (shown when our intact rule exists and there is no name
  conflict, with or without zones):
  1. Preflight, START, lock, expected rule `intact:<id>`, collision check.
  2. Delete the rule (4.0), `udevadm control --reload`. Status 0. Live
     permissions are never touched.
- **States of the power row** (live policy and this app's access from
  §3a; first match):

  | Our rule | Namesake elsewhere | Live policy | State | Buttons |
  | --- | --- | --- | --- | --- |
  | couldn't inspect | any | any | Unknown | none |
  | changed outside | any | any | Changed outside this app | none |
  | intact or absent | yes | any | Name conflict | none |
  | intact | no | On | On | Turn Off |
  | intact | no | Off | Rule installed · Off now | Turn On, Turn Off |
  | intact | no | Partly on | Rule installed · Partly on now | Turn On, Turn Off |
  | intact | no | Not available, Unknown | (live state), this app's rule installed | Turn Off |
  | absent | no | On | Readable now, no rule from this app | none |
  | absent | no | Off, Partly on | Off, Partly on | Turn On |
  | absent | no | Not available, Unknown | (live state) | none |

  - "Rule installed" rows don't promise anything about the next boot:
    the rule's effect is only known after an add event (#292).
  - **Both buttons** are disabled, with the reason in Details, when the
    helper or pkexec fails the app-side check. Turn On is also disabled
    when `/etc/udev/rules.d` is missing or the set has more than 64
    zones. §4.2 overrides §3's generic table wherever they differ.
  - **Name conflict** names both paths in Details and says whether this
    app's rule is installed. It deliberately has no Turn Off, an
    exception to "Turn Off whenever ours is intact" (#311): removing
    ours would silently activate the other file.
  - **Readable now, no rule from this app** replaces step 3's "On (set
    outside this app)", which was false right after our own Turn Off.
    Details: "Programs can read CPU power now. This app has no rule for
    it, so this may last only until the next restart, and other rules
    may allow it again after that." Turn On isn't offered while
    everything is already readable; making it persistent then would need
    its own informed choice (Codex), which isn't planned.
- **Every interruption** (crash, kill, power loss, reboot) leaves a row
  of that table: before a new publication the absent rows (plus
  possibly inert debris); a retry with an intact rule, and anything after
  publication, through the reload, grants and final selection, the
  intact rows; Turn Off before the unlink the intact rows, after it the
  matching absent rows (also with a failed sync or reload). Power loss before a
  directory `fsync` can leave either the old or the new durable state.
  A reboot needs a fresh read of everything. A missing result is always
  uncertain (4.3).
- The user's own rules (`99-rapl-read.rules` here) are never read,
  changed or removed.

### 4.3 Running the helper (eighth revision, 2026-12-16; #291, #305)

- **Launcher (ninth revision, #329):** after the helper check (4.0),
  `/usr/bin/pkexec --disable-internal-agent <helper> 1 <action> <nonce> <expected…>`:
  the protocol version `1` comes first after the helper path, exactly as
  the grammar (4.0) requires. The app builds this vector with the same
  pure C++ unit that parses it in the helper (4.0), and the tests
  round-trip every vector the app emits through that parser.
  pkexec's prompt names the helper. If pkexec or the helper fails the
  check, the buttons are disabled.
- **Order inside the helper** (Gemini's note; one order everywhere):
  1. preflight: effective UID 0, environment cleared, argv grammar
     (4.0), `openat2` available, anchors and `udevadm` checked; failure →
     stdout `PTM-PREFLIGHT`, exit 4. Nothing opened for writing yet.
  2. `PTM-START <nonce>`; if the write fails, exit 4 without changes.
  3. lock (4.0); busy or unsafe → result 4.
  4. expected state and collision check; any difference or inspection
     error → result 4.
  5. the changes; then result 0, 4 or 6.
  6. `PTM-RESULT <nonce> <n>`, `exit <n>`.
- **Statuses (#291):** 0 done and verified; 4 refused or failed with
  **no effective change** (including a publication that is known not to
  have happened, and a retry with an existing rule that failed before any
  grant); 6 after a publication, a deletion, a changed mode, or any
  effect that can't be verified, "partly done, check the state". A
  failed reload after an unlink is 6. 3 and 5 are gone: stale state is
  4, and once a rule existed an add could have applied it, so a full
  rollback can't be proven. The lock file, a reload with no new rule and
  this run's own staging file don't count as changes.
- **Reading the outcome:** as in the sixth revision, with codes
  {0, 4, 6}: the app drains stdout and stderr while the process runs,
  keeps at most 1 KiB of stdout and 64 KiB of stderr, remembers that it
  truncated (an overflow is uncertain), and on a normal
  exit treats as certain only: 126 with no stdout (dismissed, no
  message); 127 with no stdout ("Couldn't get permission"); 4 with
  exactly `PTM-PREFLIGHT` ("Couldn't start the change"); code *n* with
  exactly `PTM-START <nonce>` and `PTM-RESULT <nonce> <n>`. Lines are
  LF-terminated and exact. Everything else is uncertain: "Unknown, check
  before trying again" beside a fresh read.
- **After every outcome** the window re-reads; after 0, 6 and uncertain
  outcomes the main window also gets `privilegesChanged()` (4.4).
- **Lifetime and quitting (#305):** unchanged: an app-level object, one at
  a time, Quit and last-window close intercepted, the app hides its
  windows and notifies "Finishing a system change…" until the process
  ends; a running `QProcess` is never destroyed or killed mid-change.
- **Prompt:** generic polkit text for running the helper as the super
  user; whether it asks for a password is the system's policy.

### 4.4 After a change

**Step 2 scope (third revision, 2026-12-16):** RAPL only. Perf groups get
the same treatment with precise clocks (CPU clocks plan §3.7, #285); other
power sources with the AMD plan (#296, #309, #312).

What already exists, checked 2026-12-16: leaving the CPU page, pausing,
hiding, a rate change and a background stretch all set
`m_resetPowerOnNextSample` (`aboutwindow.cpp` 1512–1578, 2420–2459), and
the seed then calls `resetPowerBaseline()` → `invalidateRapl()`
(`cpudata.cpp` 839–846): every held `energy_uj` is closed, baselines and
the retry timer cleared, and the next sample rediscovers with fresh opens.
So **every entry to the CPU page already checks access with a fresh open.**
A cached `Access` also reopens on every sample (`readPower()` resets the
descriptor after a failed read), so a grant shows up within one sample.

New in step 2: the **privileges-changed request.** A window method (no
menu or button yet; Preferences calls it in step 4, tests call it now)
that does what a CPU page re-entry does: cancel and discard the in-flight
CPU task, set the power reset, and seed at once if the CPU page is being
sampled. If it isn't (other page, paused, hidden), it only sets the reset,
which the next CPU sample applies. No result read before the request may
change what the page shows after it: the first result after the request
is the new state, without waiting for the regular tick. Presence follows
§4.5, so a row hidden for `Access` appears on the first sample after the
seed's baseline, and one that lost access hides on the seed.

### 4.4b Other running sessions (#306)

The lock only serializes writers. Another session of this app (another
user, or the same user's second graphical session) may hold an open
`energy_uj` that keeps working after Turn Off, because the mode is checked
only at `open` ([read_write.c](https://github.com/torvalds/linux/blob/v7.3/fs/read_write.c#L554-L568);
`samplefile_p.h` 63–89 keeps descriptors). Page entry already reopens
(4.4). What's missing is **a recheck while the page stays open:**

- **When:** inside `readPower()`, once a minute of boot time after the set
  was discovered, last rechecked or last opened fresh, only on a sample
  where the held set read successfully. A sample whose reads all opened
  fresh (after discovery, a failure or a denial) counts as the check and
  starts the next minute (#321). `readPower()` runs only while the CPU page is sampled,
  so nothing is probed while paused, hidden, on another page or with the
  window closed (#306). Not tied to Preferences being open.
- **How:** for every package of the held set, a fresh
  `open(O_RDONLY | O_CLOEXEC)` of the same path, `fstat` of the fresh and
  the held descriptor, then close the fresh one. No read.
- **Outcomes, per set (first match):**
  1. Any `EACCES` or `EPERM`: access was withdrawn. Close every held
     descriptor of the set and report `Access` for this sample, so the row
     hides (§4.5). From then on the existing per-sample reopen applies.
  2. Any `ENOENT`, or a fresh file whose device and inode differ from the
     held one (zone removed or replaced): drop the set (`invalidateRapl()`)
     so the next sample rediscovers and re-baselines.
  3. Any other error (`EMFILE`, `ENFILE`, `ENOMEM`, …): no conclusion.
     Keep the held set and its baseline, try again a minute later. Never
     shown as withdrawal (#306).
  4. All opened and match: nothing changes.
  The sample's watts are still computed from the held reads in cases 3
  and 4; in cases 1 and 2 the sample shows no watts.
- **Any failed read closes the whole set** (#320): every held descriptor,
  not only the failing package's, so the next sample opens all of them
  fresh. Otherwise a package read earlier in the failing sample would stay
  held and could outlive its own access until the next minute.
- **A vanished file during a normal read** (`ENOENT` from the held
  descriptor's reopen) keeps today's behavior: `NoInterface` for that
  sample and a reopen of the same path next sample, which recovers as soon
  as the path is back (`tests/cpudata-test.cpp` `power()`). A renamed zone
  is found only at the next page entry, pause/resume or privileges-changed
  request: the minute recheck runs only after a successful read, so it
  never runs while every read fails (Codex, 2026-12-16; corrected from the
  third revision, which said the recheck would find it). Bounded
  rediscovery for this case is later work in `docs/PLAN-AMD-CPU-POWER.md`
  §3 (#296).
- **Cost:** one open, two `fstat` and one close per package per minute
  (one package here), plus nothing on other samples except one time
  comparison. To be measured (§7).
- **Later:** with precise clocks, the same minute recheck for perf groups,
  reconciled with the CPU clocks plan's retry limit (§3.7). With the AMD
  plan, the RAPL set keeps being rechecked even when zenergy or an APU
  source is selected (#306).
- **Tests:** fixtures must hold descriptors like production (today
  `keepOpen` is off for fixture roots, so a fixture can't show a held
  descriptor outliving a `chmod`): add a collector option for tests only,
  production unchanged. Two collectors on one fixture tree, one sampling
  and one not; withdraw with `chmod 000` (skip when running as root, where
  modes don't block), grant back, in either order; replace a file
  (new inode), remove one, and inject `EMFILE`. Assert that the
  non-sampling collector does no opens, that cases 3 and 4 keep the
  baseline, and the minute boundary at 59 s and 60 s.

### 4.5 Power hidden on the CPU page when it can't be read

**User, 2026-12-14:** when CPU power can't be read, the CPU page doesn't
show Power at all.

- **Presence separate from watts (#293):** the snapshot carries
  `powerPresence` = unknown, present (with source), or absent (`Access` or
  `NoInterface` for every source). Seeds and null refreshes carry it too;
  today `cpuReadings()` copies power only on regular samples
  (`cpupage.cpp` 1033–1067), which would re-show a hidden row.
- The row's visibility changes only when presence changes. The first layout
  waits until presence is known; a present source that is still
  baselining shows "—", never "Reading…".
- `ReadFailed` stays visible as "Unavailable (<source>: could not read)".
- Temperature and Power reflow independently, including the single-cell
  spans and both hidden (`cpupage.cpp` 1556–1575).
- Tests: hidden → present → hidden with a hovered tooltip, equal watts with
  a changed source, page return, pause/resume, access changes, and the P/E
  speed layouts that change the grid.

### 4.6 CPU power without RAPL

AMD sources are planned in `docs/PLAN-AMD-CPU-POWER.md` (decision 39); Arm
stays later. Survey, 2026-12-14 (Linux v7.3, MangoHud v0.8.4, htop-gpu):

| CPUs | Source | Root needed | Notes |
| --- | --- | --- | --- |
| Intel since Sandy Bridge; AMD Zen | powercap `intel-rapl:*` package `energy_uj` (today) | yes, unless a rule | The power row in 4.2 covers both. |
| AMD APUs | amdgpu `gpu_metrics` | no | See the AMD plan. |
| Old AMD (15h, 16h) | hwmon `fam15h_power` | no | Left out: each read blocks (AMD plan 4.2). |
| AMD Zen, out-of-tree | `zenergy` | no (0444) | See the AMD plan; `zenpower` left out. |
| Arm servers, boards | `scmi-hwmon`, `apm_xgene` | no | Later. |
| Apple Silicon (Asahi) | `macsmc-hwmon` | no | Later. |
| `amd_energy` | removed in v7.3 | — | Don't add. |

The power row applies to powercap only: "Not available on this CPU" without
a package zone; with RAPL locked but another source in use, it still offers
Turn On and its tooltip names the current source.

## 5. App settings and the config file (#294) (later, with precise clocks)

- `KConfig` with an explicit file name, `platinum-task-managerrc`, opened
  with `KConfig::SimpleConfig` (no cascade from global KDE files), in the
  XDG config folder. `KF6::ConfigCore` linked directly to the target that
  uses it.
- One worker owns it: loaded once at startup, before the first CPU sample
  that needs it (that sample waits for the load); writes serialized there;
  results tagged so a late load can't overwrite a newer click; `sync()`
  errors shown in Preferences; a pending write is flushed on quit.
- First entry: `[CPU] PreciseClocks=false`.
- With Precise clocks on but no counter access, the checkbox stays on and
  its note gives the real reason from the CPU clocks plan (3.4), e.g.
  "Waiting for hardware counter access" or "Not supported on this CPU".

## 6. Power stays on powercap (decided)

User, 2026-12-14: CPU power is never read through the perf `power` PMU,
even with hardware counters on. "Powercap only" means exactly that; the
AMD sources of decision 39 still apply. With the power row off and no other
source, Power is hidden (4.5). The hardware-counters warning still says it
lets other programs read CPU power, because it does.

## 7. Tests and measurements

- **Agents never run the real actions** (AGENTS.md, General rules).
- **Test isolation (eighth revision, 2026-12-16; #287).** No test ever
  launches the production helper or the real pkexec:
  - the helper core (4.0) is tested **in process**, under ASan/UBSan,
    against a fresh private fixture directory (mode 0700, the test's
    ownership boundary) whose subdirectories are passed as the `/`,
    `/sys`, `/run` and rules anchors, with the expected owner set to the
    test user's UID **and group** for every file and directory check from
    the fixture root down, and an operations table that injects a failure into any
    system call (`openat2`, `openat`, `renameat2` with each listed errno
    and `EIO`, `fsync`, `fchmod`, `unlinkat`, `flock`, the reload
    callback). Sibling sentinel directories next to the fixture, reached
    through absolute and relative links planted in the fixture's sysfs,
    must never be opened. The production `main()` and the real
    `execveat` are in a separate file no test links;
  - the argv grammar is a pure function linked into tests and fuzzed
    with malformed, overlong and control-character input; every vector
    the app's launcher builds (both actions, absent and intact, 1 and 64
    zones) is parsed back by it, and a missing or unsupported version is
    refused (#329);
  - the installed Release helper is checked separately from sanitizer
    builds (`readelf -d`: no `RPATH`/`RUNPATH`, only the allowed
    `NEEDED`), since sanitizer runtimes add dependencies;
  - the app's launcher and outcome parsing are tested with a fake pkexec
    that prints each protocol case, bound in a test-only unit, with no
    production path reachable from tests;
  - every test binary calls `prctl(PR_SET_NO_NEW_PRIVS, 1L, 0L, 0L, 0L)`
    before starting threads, checks it succeeded, and refuses to run with
    effective UID 0 or any effective, permitted or ambient capability.
    Belt and braces: no test needs it, but even a wrong binding then
    couldn't raise privileges through a setuid binary.
  - the helper-path check (4.0) is tested on fixture trees: wrong owner,
    group- or world-writable parents, symlinks, setuid bit, missing file.
- **Power switch cases (ninth revision):** every row of the §4.2 state
  table; our basename in each loader directory, a non-searchable
  directory (`EACCES`) and an intermediate symlink loop
  (`ELOOP`), both Unknown, and a dangling **final** link, which is Changed
  outside at our path and Name conflict elsewhere; our rule edited, with a different ID, symlinked, hard-linked,
  wrong owner, wrong mode, a directory; an existing staging name (file,
  FIFO, symlink): exclusive create fails, status 4; a missing rules
  directory; the lock path as symlink, FIFO, wrong owner, mode or link
  count, and held (with an injected clock so nothing waits 10 s); a zone
  whose inode or mode changed, that vanished, replaced between two zones'
  grants (fresh final selection catches it), that isn't a package zone or
  is a subzone; an empty set, more than 64 zones, repeats, malformed
  fields, a bad nonce (PREFLIGHT); `renameat2` returning each listed
  errno (no publication, status 4); an **occupied** destination (status
  4, the occupant untouched, only our staging file removed); a failure
  reported **after** the rename took effect (continue) and one where it
  didn't (4) or can't be told (6); the same three for `unlinkat`; a FIFO at our rule path (no
  stall); `udevadm` exiting nonzero or by signal, and `waitpid` with
  `EINTR`; the helper-path check with wrong group, mode 0750 or 0644,
  a symlinked component, and pkexec without its set-ID bit; the generated uninstall script under a `DESTDIR` with a symlinked
  parent (e.g. `libexec` pointing at a sibling sentinel), an outside
  entry, a non-regular target and a partial failure: nothing outside is
  removed, and one failed check removes nothing; an install with a
  `--prefix` different from the configured one fails; a failure at every step
  with the resulting state and status (4 vs 6); a simulated reboot; the
  user's own rule present and untouched. Outcome protocol: each certain
  case and each uncertain one, stdout over 1 KiB, a failed START write.
  Quit and last-window close while a fake action runs. Assert every file
  and mode left behind.
- Cases: every state in section 3; previous values 1, 2, 3, 4, 5, missing,
  garbage, negative; later sysctl.d files; edited, symlinked, wrong-owner
  and wrong-mode files of ours; locks held by a second session; each step
  failing; boot id match and mismatch; mixed zone modes including 0440;
  zone IDs 9/a/10, a missing `name`, a repeated package, multi-die names;
  later and masked sysctl.d files, a same-name vendor file,
  `-kernel/perf_event_paranoid = 3`, an unknown loader; the user's add-only
  rule present (its zones untouched); expected state differing from the
  real one; a lock never released (status 4 after 10 s); delayed
  authorization; a helper stalling after the first write; pkexec
  0/3/4/5/6/126/127 with and without the start marker, crash, failed
  start, Quit and last-window close during an action. Assert argv, targets and the fakes'
  call log, failures included.
- **The real round trip:** only the user. For the power switch the user
  first moves their own rule aside (user, 2026-12-15, question 8.6):
  `/etc/udev/rules.d/99-rapl-read.rules` to a backup name, restart, check
  the row shows Off, Turn On, check Power appears, Turn Off, check the
  rule is gone and live permissions are unchanged, **restart**, check
  Power is gone, then put the rule back and restart (#292). The hardware-counters switch is
  tried when it is built, with precise clocks. Commands go to the user with
  absolute paths.
- **Measurements (#295), Release:** first frame and first usable sample with
  no config and with one; worker load/write CPU and wall; first and repeat
  window open; toggle to repaint; fake action to refreshed state;
  rediscovery to screen; Details reflow and resize; idle CPU at the default
  interval with the window closed (must equal today) and open; settled
  RSS/PSS; no timers or polling while closed or hidden; no pending writes
  left. Real authorization timing is the user's, measured separately.

## 8. Open questions for the user

1. ~~Menu text~~ **Answered 2026-12-14: "Preferences…".**
2. ~~Precise clocks in Preferences, remembered~~ **Answered: yes.**
3. ~~Power through perf~~ **Answered: no (section 6).**
4. ~~Warning texts~~ **Answered: short, plain and human (section 3).**
5. ~~Password wording~~ **Answered 2026-12-15: reworded in AGENTS.md
   ("whatever authorization the system's polkit policy requires").**
6. ~~Real test~~ **Answered 2026-12-15: the user moves their MangoHud rule
   aside for the test and puts it back after (section 7).**
7. ~~When to build the hardware-counters switch~~ **Answered 2026-12-15:
   together with precise clocks (section 9). The first version has only
   the CPU power row.**

## 9. Order of work (#304)

After the CPU clocks plan's step 1 (fixes):

**First version (user, 2026-12-15): only the CPU power row.**

0. The #307 fix in today's `discoverRapl()` (hex zone IDs, package
   coverage; `docs/PLAN-AMD-CPU-POWER.md` 10), which the power row's grant
   set depends on.
1. **Power hidden on the CPU page (4.5), with its presence state**, built
   now together with the CPU clocks plan's P/E row (user, 2026-12-15;
   `docs/HANDOFF-PE-ROW-AND-POWER-HIDING.md`). RAPL is the only source
   until the AMD plan adds more.
2. The privileges-changed request and the minute recheck for other
   sessions, RAPL only (4.4, 4.4b; third revision 2026-12-16,
   `docs/HANDOFF-PREFS-STEP2.md`). Doesn't depend on the open P1s, which
   are all about the root script and its tests (steps 4 and later).
3. The Preferences window and menu item with the CPU power row, read-only
   states first (section 3, §3a; fourth revision 2026-12-16,
   `docs/HANDOFF-PREFS-STEP3.md`): mockups for the user first, then the
   build.
4. The CPU power switch (4.2, with 4.0 and 4.3) and the isolated tests
   (section 7); the user's real try. **Fifth revision 2026-12-16**: Turn Off
   after restart (user); ninth revision with a root-owned pure C++20
   helper and a system-wide install (user). Gemini checks the ninth
   revision and both hand-offs, then Codex builds the helper
   (`docs/HANDOFF-PREFS-STEP4-HELPER.md`) and Gemini the app side
   (`docs/HANDOFF-PREFS-STEP4-APP.md`), in that order (user, 2026-12-16).

**Later, together with precise clocks** (CPU clocks plan step 3, which
waits): the config file and its worker (5, nothing to store before then),
the Precise clocks checkbox, and the hardware-counters row (4.1) with its
tests and the user's real try. Until then the window has no CPU section
and no hardware-counters row, and the app never changes
`perf_event_paranoid`.
