# Plan: Preferences window

Written 2026-12-14 by Claude Code (Claude Opus 5.5) at the user's request.
Audited by Codex twice on 2026-12-15 (`AUDIT.md` #287–#295, #304–#307,
#310). **Second revision 2026-12-15 by Claude Code for the re-audit
(verified).** CPU page visibility (§4.5) committed in `bc51ff3`
(2026-12-15). **Third revision 2026-12-16 by Claude Code:** §4.4 and
§4.4b narrowed to RAPL for step 2 (committed `b7bad6a`, `6249b90`).
**Fourth revision 2026-12-16 by Claude Code:** §3a defines the read-only
step 3 window. **Step 3 built 2026-12-16 by Codex (GPT-6)** in the working
tree on `6abc8fe`. See `build/prefs-window/index.html` and the step 3
measurements in `docs/PERFORMANCE.md`. Independent audit, desktop review
and cost acceptance pending. System actions remain unbuilt. All questions answered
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
│                                       [Show commands] [Close]│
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
  | On (set outside this app) | policy on, nothing of ours | none |
  | Partly on | power row: some zones of the selected set readable, others not, none unknown | Turn On (finishes the rest); plus Turn Off if our intact rule exists |
  | Partly on | counters row: live and next boot differ | none; tooltip says which |
  | Changed outside this app | our file edited, replaced, a symlink, wrong owner, or live value differs from what we recorded | Show commands only |
  | Not available on this CPU | power row: no package zone in the selected set | none |
  | Unknown | anything could not be read | none |

  The app never changes or removes anything it can't prove it made, and
  never treats "no zones found" as "readable" (#292). An intact install of
  ours that is only partly effective always keeps a way out (Turn Off).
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
  alias, which this app never changes.
- Populating the window never opens perf groups or probes a GPU; it reads
  the sysctl file, `stat`s the powercap files and checks access with a fresh
  `open` on the worker, also before the first CPU page visit (#292).
- **Show commands** opens the exact commands for the user's own terminal,
  always available, never offered as a workaround after a failure (#291).
- Mockups in stock Plasma light and dark before building.

### 3a. Step 3: the read-only first window (fourth revision, 2026-12-16)

What step 3 builds, and what waits for step 4. Nothing in step 3 writes,
asks for permission or runs a command.

- **Window:** the Preferences… item (section 2), one non-modal window,
  title "Preferences", a "System access" heading, the CPU power row with
  its state, warning text and tooltip, and a Close button. No Turn On,
  Turn Off or Show commands yet: their commands are exactly what the open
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
  alias, which this app never changes (as above).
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

### 4.0 Common rules for both actions (#288, #305)

- **One fixed root script** (4.3) per action, under a system-wide lock:
  `flock -w 10` on `/run/lock/platinum-task-manager.lock` (created with
  `noclobber` if missing; must be a regular, root-owned, non-symlink file).
  If the lock isn't free in 10 s: status 4, "another session is changing
  this", nothing changed (#305).
- **Expected state as data (#288).** The app passes what the window showed
  as extra argv entries: for the counters row the live value
  (`perf-on 2`), for the power row the selected zones with their modes
  (`rapl-on intel-rapl:0=0400`). The script validates them strictly (zone
  names `intel-rapl(-mmio)?:[0-9a-f]+`, modes four octal digits, values
  canonical decimal), then, after authorization and under the lock,
  compares them with the real state and refuses (status 4) on any
  difference.
- **Publishing a file:** write a temporary file in the target directory
  (`mktemp`, then `chmod 0644`), validate it, then `ln temp target`
  (`link(2)` fails if the target exists: atomic and never replaces), then
  remove the temporary name. A plain `rename` would replace (#288).
  Parent directories must be root-owned, non-symlink, not group or world
  writable.
- **Validating a file of ours:** regular file, not a symlink, owner root,
  mode 0644, and **byte for byte** equal to the content the script
  regenerates from the parsed fields (`cmp`), so embedded NULs or extra
  bytes fail even though `read` would hide them.
- **Deleting a file of ours:** re-validate, note its device and inode,
  then delete only if they still match.
- **Never lose the restore record (#288):** every action keeps our file
  until the live state is confirmed back; if a step fails after a change,
  the script tries the inverse change, verifies it, and returns 5; if it
  can't verify, it returns 6 (partial, state unknown) and leaves the file
  as the record. Both actions also accept the state an interrupted earlier
  run leaves behind (below).

### 4.1 Hardware counters for all CPUs (later, with precise clocks)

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

### 4.2 CPU power (RAPL energy counters) (#290, #307)

- **Grant set:** exactly the package zones `discoverRapl()` selects, once
  #307 is fixed there: top-level zones only (the ID after the colon parsed
  as **hex**, as the kernel names them), `name` = `package-*`, every
  package and die present exactly once; the `intel-rapl` set if it has any
  package zone, otherwise the MMIO set. Never subzones, never the unused
  alias. A set with a missing `name` or an incomplete package list is
  "Unknown", never partly granted.
- **Our rule**, generated for that prefix:
  ```
  # Written by Platinum Task Manager. Do not edit.
  # boot=<boot_id> intel-rapl:0=0400
  SUBSYSTEM=="powercap", ACTION=="add", KERNEL=="intel-rapl:*", KERNEL!="intel-rapl:*:*", ATTR{name}=="package-*", RUN+="/usr/bin/chmod a+r /sys%p/energy_uj"
  ```
  (`intel-rapl-mmio:*` instead when the MMIO set is selected.) The
  `KERNEL!=` match excludes subzones even when one is named `package-*`
  (as `tests/cpudata-test.cpp` 946 does); udev can read `name` on `add`
  because powercap installs its attributes before `KOBJ_ADD`
  ([powercap_sys.c](https://github.com/torvalds/linux/blob/v7.3/drivers/powercap/powercap_sys.c#L519-L556),
  [udev](https://github.com/systemd/systemd/blob/v259/src/udev/udev-rules.c#L1997-L2033)).
  `a+r` adds read bits and keeps any others, instead of forcing 0444.
  The comment records each zone's **original mode** and the boot.
- **Turn On** (set not fully world-readable, nothing unknown):
  1. Under the lock, compare each zone's mode with the passed values.
  2. Publish the rule (4.0), `udevadm control --reload`, then
     `udevadm settle --timeout=5` so pending events are done.
  3. `chmod a+r` each zone of the set that lacks world read; read the modes
     back; status 0 only if every zone is world-readable.
- **Turn Off** (our valid rule):
  1. If the recorded boot is this boot: for each recorded zone whose mode
     is still exactly original | 0444, set the recorded original mode back;
     zones changed since are left alone and reported.
  2. Then delete the rule, `udevadm control --reload`, `udevadm settle
     --timeout=5`.
  3. If the boot differs, change no modes: at boot the rule (or something
     else) did the granting, and only a restart without our rule shows the
     real result. Status 0 with "fully off after the next restart".
  4. The final state is read fresh and shown as it is: other rules (like
     the user's) may still grant access, and that is reported, not undone.
- Zones added after Turn On that the record doesn't list are never touched
  by Turn Off; they are reported as possibly readable until restart.
- No `udevadm trigger`.

### 4.3 Running them as root (#291, #305)

- **Launcher:** `/usr/bin/pkexec --disable-internal-agent /bin/sh -c
  '<script>' sh <action> <expected state…>`. Absolute launcher path; if
  it's missing, the buttons are disabled and Show commands remains. The
  script is a fixed string compiled into the app.
- **Inside the script:** `PATH=/usr/bin:/bin`, `umask 022`, `LC_ALL=C`;
  every tool by absolute path from a compile-time table; files parsed only
  with `read`/`case` and checked with `cmp` (4.0), never sourced or
  evaluated.
- **Result line:** the script prints `PTM-START` as its first output and
  `PTM-RESULT <n>` as its last; every tool call is wrapped so its failure
  becomes 5 or 6, never 126 or 127. Statuses: 0 done and verified; 3
  nothing to do; 4 refused (state changed, conflict, lock busy); 5 failed
  and rolled back; 6 partial, state unknown.
- **Reading the outcome:** the result line wins. pkexec 126 with no
  `PTM-START` means the prompt was dismissed (no message); 127 with no
  `PTM-START` means not authorized or a pkexec error ("Couldn't get
  permission"). `PTM-START` without `PTM-RESULT` (crash, kill) is
  **uncertain**: the row shows "Unknown, check before trying again", even
  if a fresh read looks normal. Nothing is ever read as "no agent".
  After every outcome the window re-reads the state.
- **Lifetime and quitting (#305):** the operation belongs to an app-level
  object, not the window: one at a time; closing Preferences doesn't stop
  it. Both Quit and closing the last window are intercepted before Qt
  starts tearing down (`aboutwindow.cpp` 2122–2134, `main.cpp` 88 on): the
  app hides its windows, keeps its event loop running and shows a
  notification "Finishing a system change…" until the process ends. A
  running `QProcess` is never destroyed or killed mid-change. The lock wait
  is bounded (4.0); a polkit prompt the user leaves open keeps the app
  waiting by design, since cancelling it is the user's choice.
- **Prompt:** polkit shows its generic "run /bin/sh as the super user";
  whether it asks for a password is the system's polkit policy (AGENTS.md
  since 2026-12-15).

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
- **Test isolation (#287).** The production table and the test table are
  in different compile units; the production binary contains no test
  table and accepts no root, argument, environment variable or file that
  could select one. The test build generates the same script text with:
  - a **private fixture tree** made fresh per test (`mkdtemp`, mode 0700,
    owned by the test user), with every target file the script may write,
    check or delete at a fixed relative name under it;
  - **fake tools copied** (not linked) into it for every command the script
    uses, including `flock`, `mktemp`, `ln`, `rm`, `cmp`, `stat`, `chmod`,
    `sysctl`, `udevadm`, `systemd-sysctl` and the fake `pkexec`; each fake
    is checked by hash before the run;
  - `/bin/sh` as the one trusted interpreter in both builds, and an
    **empty `PATH`** in test mode, so a missing binding can't fall through
    to a real tool;
  - a check at the top of the script that every table entry exists and is
    executable (else it exits before doing anything), and at each use that
    the target's resolved path is inside the fixture root with no symlink
    in it.
  Generated rule and sysctl contents are compared as text and never given
  to a real udev or sysctl. Negative tests: a missing binding, a
  substituted fake (hash mismatch), the production script with a fixture
  path, targets swapped for links after the preflight; each must end with
  no tool outside the fixture having run, shown before any log check.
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
  the row shows Off, Turn On, check Power appears, Turn Off, check it's
  gone, then put the rule back and restart. The hardware-counters switch is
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
   (section 7); the user's real try.

**Later, together with precise clocks** (CPU clocks plan step 3, which
waits): the config file and its worker (5, nothing to store before then),
the Precise clocks checkbox, and the hardware-counters row (4.1) with its
tests and the user's real try. Until then the window has no CPU section
and no hardware-counters row, and the app never changes
`perf_event_paranoid`.
