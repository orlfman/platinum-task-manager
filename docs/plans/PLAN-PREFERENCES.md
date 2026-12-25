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
building (`docs/handoffs/HANDOFF-PREFS-STEP4-HELPER.md` for Codex,
`docs/handoffs/HANDOFF-PREFS-STEP4-APP.md` for Gemini). **Tenth revision 2026-12-17 by Claude Code:** §4.1 rewritten for the
hardware-counters switch, live until restart (user). Audited by Gemini
and Codex (#289, #311 fixed in plan; #292, #350, #351, #354, #355).
**Eleventh revision 2026-12-17 by Claude Code:** unreadable live value
and a neutral interrupted label in the counters table, the expected live
value in `counters-off`, exact status rules, action-specific preflight,
confined `/proc` access and parsing, a strict config reader and save
rules. Re-audited by Codex (#350–#352, #354, #356 and the counters part
of #292 fixed in plan; #294 reopened; #357, #358 new). **Twelfth revision
2026-12-17 by Claude Code:** `chmod` checked only when publishing the
rule (#358), the settings file written by the app itself instead of
KConfig (#294, #355), status and text corrections (#350, #351, #353).
Steps 1–4 (read-only window, CPU power switch,
system-wide install) are built, accepted and committed. Next: the
hardware-counters row, the config file and the Precise clocks checkbox,
with the CPU clocks plan's step 3. (Built, accepted and committed
2026-12-18.) **Thirteenth revision 2026-12-18 by Claude Code:** §3b, a
new look (cards, switches, notes; user chose it from sketches and Breeze
mockups) and Precise clocks usable only while hardware counters are
actually available (user). The user approved the mockups the same day
("Looks good"). Audited by Gemini 2026-12-19 (#370–#373).
**Fourteenth revision 2026-12-19 by Claude Code:** §3b: Preferences
checks the CPU itself and Not available replaces only Off (#370), one
owner for what the app remembers about refusals (#371), the Loading,
Checking and save-failed lines (#372), smaller corrections (#373).

**Fifteenth revision 2026-12-19 by Codex:** §3b also handles events
rejected after discovery (#374).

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

A **Preferences…** item in the Settings menu (`src/app/aboutwindow.cpp`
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
│       quick snapshot. Uses a bit more CPU. Uses hardware     │
│       counters when they're allowed (see below).             │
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
  Each row's Details section lists current system values,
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
  `CAP_PERFMON`); Details says so. The warning says it *can* let other
  programs read CPU power (where the perf power PMU exists).
- **CPU power with a locked primary and readable MMIO** (like a
  half-applied rule): the selected set is the primary (`discoverRapl()`
  prefix rule), so the row is Off; Details notes the readable MMIO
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

### 3b. New look, and Precise clocks only when counters are available (fifteenth revision, 2026-12-19)

**User, 2026-12-18:** from two sketches (A: cards with buttons, B: cards
with switches and soft notes) the user chose **B**, and set the rule for
Precise clocks: *greyed means disabled and does nothing; it is enabled
only when hardware counters are actually available; when it un-greys,
the saved position takes effect.* Breeze mockups, light and dark, 100 %
and 150 %, five states: `build/prefs-mockups/` (ignored; `sheet-light.png`,
`sheet-dark.png`, per-state PNGs, and `mockup-source.cpp`, a scratch
program that is not shipped). Nothing in the helper, the protocol, the
Details texts or the state texts of §3, §4.1 and §4.2 changes, except
where this section says so.

**Layout**

- Two sections. **CPU:** one card for Hardware counters with Precise
  clocks nested under it (indented, after a separator). **System
  access:** one card for CPU power. Close at the bottom right.
- **Card:** rounded frame, `Base` fill, border 20 % `WindowText` over
  `Window` (Kirigami cards use the View colours, so dark cards are a
  little darker than the window). Top row: 22 px icon (`cpu`,
  `preferences-system-power-management`; `speedometer` for Precise
  clocks), bold name, stretch, status pill, switch. Under it, indented:
  the outcome line (today's texts), the warning note, the Details toggle
  (content unchanged).
- **Status pill:** today's state text, tinted from `KColorScheme`
  (View set): Positive background and text for On and On until restart;
  Neutral background and text for Partly on, Rule installed · Partly on
  now, Change didn't finish and both Changed outside this app states;
  plain grey (10 % `WindowText` over `Window`) for the rest.
- **Warning note:** a small widget of our own: rounded rectangle in
  `KColorScheme` Window Neutral background, border half way to Neutral
  text, 16 px `dialog-warning`, wrapped text. **Not `KMessageWidget`:**
  KF6WidgetsAddons isn't loaded by the app today (`ldd` of the installed
  binary, 2026-12-18), and the note is a few dozen lines painting colours
  we already get from KF6ColorScheme (AGENTS.md, Dependencies). Counters
  text, shorter (user's B sketch): "Any program can see what all your
  CPUs are doing. This can make some attacks easier. Turns off at
  restart." The CPU power sentence moves to Details. CPU power text, as
  in the approved mockups: "Any program can see how much power your CPU
  uses. In rare cases that can help someone guess private data." The
  note is hidden only when a row's whole state is Not available on this
  CPU; "Not available on this CPU, this app's rule installed" keeps it.
- **Everyday wording (user feedback, 2026-12-19).** Keep the benefit
  visible when Details is closed. The Hardware counters switch lets
  Precise clocks measure CPU speed more accurately. The Precise clocks description
  explains average speed while a core was working, gives spotting
  slowdowns in games as an example and mentions the extra CPU use.
  Keep both access warnings. Hover tips are one short sentence. Move
  system paths, access modes and vulnerability IDs into Details only.
  Start counter Details with what the switches change before showing
  the technical information.
- **Precise clocks:** under the description show one status line when
  there is something to say (info icon, normal text colour, not greyed),
  and a separate save-failed line (both below).
- **Colours are resolved once** and cached in the widgets, again only on
  `PaletteChange` or `ApplicationPaletteChange`. No `KColorScheme` is
  built in `paintEvent()` (the mockup source does; don't copy that).

**The switch**

- Qt Widgets has none: a small `QAbstractButton` subclass, checkable,
  painted from the palette (`Highlight` track when on; 12 % `WindowText`
  over `Window` with a 35 % border when off; `Button` knob), sized from
  the font height (track = font height × twice that), a `Highlight`
  focus ring, Space toggles, accessible name = the row's name and the
  checked state through `QAbstractButton`. Paints only when its state,
  focus or enabled state changes. **No animation timer** (Performance
  rules); it jumps.
- **A system switch shows what is, never what was asked.** Flipping it
  doesn't move it: it stays put, disabled, with "Changing setting…" until
  the outcome, then the row is read again and the switch shows the new
  state. A cancelled password prompt leaves it exactly as it was.
  The two system switches override `nextCheckState()` to do nothing, so a
  click, Space or an accessibility press only sends the request and never
  changes `isChecked()` by itself. Precise clocks is an ordinary toggle.
- **Mapping** (states from §4.1 and §4.2):

  | Row | State | Switch | Flip does |
  | --- | --- | --- | --- |
  | Counters | Off | off | Turn On |
  | Counters | On until restart, Change didn't finish | on | Turn Off |
  | Counters | Allowed now, not by this app | on, disabled | nothing |
  | Counters | Changed outside this app (both) | live ≤ 0 → on, else off; disabled | nothing |
  | Counters | Unknown | hidden | — |
  | Counters | Not available on this CPU (new, below; replaces only Off) | hidden | — |
  | Power | Off, Partly on | off | Turn On |
  | Power | On | on | Turn Off |
  | Power | Rule installed · Off now, · Partly on now | on, plus an **Apply now** button for Turn On | Turn Off |
  | Power | *x*, this app's rule installed | on | Turn Off |
  | Power | Readable now, no rule from this app | on, disabled | nothing |
  | Power | Changed outside this app, Name conflict, Unknown, Not available on this CPU | hidden | — |

  **Gates, as today's buttons:** every action needs the helper check
  (§4.3). CPU power's Turn On also needs `buildTurnOnRequest()` to
  succeed (`/etc/udev/rules.d` exists, at most 64 zones, usable modes).
  When Turn On is blocked: in Off and Partly on the switch is disabled;
  in the two Rule installed states only Apply now is, and the switch
  still does Turn Off. Details says why.
- **Counters, Not available on this CPU (new state, #370).** Turning
  counters on would do nothing for this app here, so it isn't offered.
  - **Checked by the Preferences read itself**, not learned from the CPU
    page: the `msr` PMU's `type`, `events/aperf` and `events/mperf` files
    (the same parser as the clock session's `discover()`) and CPUID leaf
    0x16 with a non-zero base on the CPU it runs on. So an AMD CPU, which
    has the PMU but not that leaf, shows it **before** anyone lowers the
    setting for nothing. No perf event is opened. The CPUID answer is
    injectable for tests.
  - **Missing** = a confirmed `ENOENT`, an event format we can't use, or
    no leaf 0x16. Any other read error (`EACCES`, `EIO`, `EMFILE`) =
    **can't tell**, read again next time.
  - **It replaces exactly one state: Off** (no record, live value ≥ 1).
    "Can't tell" turns Off into Unknown. Every other row of the §4.1
    table wins and looks as usual, switch, warning and Turn Off
    included: an intact record always keeps its way out, and a live
    value ≤ 0 always keeps its warning.

**Precise clocks: available or greyed (user's rule)**

- **Available** needs all of these:
  1. the CPU offers what precise clocks need (the check above);
  2. neither the reference clock nor an actual event has been rejected (#374),
     and an inconclusive reference check isn't awaiting retry;
  3. live `perf_event_paranoid` ≤ 0, or the app has a working capability;
  4. the system hasn't refused this app at this live value.

  Ownership doesn't matter: "Allowed now, not by this app" is available.
- **Greyed = disabled, and does nothing.** The switch keeps its saved
  position, can't be changed, and the app **opens no counters and tries
  none**: the CPU page shows the sysfs speeds and its tooltip says why.
  The saved setting only changes when the user flips the enabled switch.
- **Capability:** `CAP_PERFMON` (38) or `CAP_SYS_ADMIN` (21) in the
  effective set, read once at start with `capget` version 3 and **two**
  data words (38 is in the second); an error means no capability. The
  result is a value passed in, so tests that run with `no_new_privs` can
  set it. In a container the app can look capable and still be refused:
  a refusal while the live value is ≥ 1 or unreadable means the
  capability doesn't count, until the app restarts.
- **What the app remembers (#371).** Three facts, and whether the
  capability counts (above), owned by `AboutWindow`,
  handed to the worker with each CPU task, returned with the sample, and
  given to Preferences. Not in `ClockSession`, which is destroyed on
  every page change, pause and hide:
  - **refused at live value *n*** (*n* ≤ 0): forgotten when any read
    (worker or Preferences) sees another value, and after this app's own
    Turn On or Turn Off;
  - **reference rejected:** a zero or differing CPUID base on some
    online CPU, or the 1.01 × check (clocks §3.2). Forgotten when the set
    of online CPUs changes or the app restarts, **not** on a page visit.
    A check that couldn't run (no thread, CPU affinity refused, stopped)
    is not a rejection; it is tried again at the next minute check.

  - **event rejected (#374):** after successful discovery, an actual
    leader or member open fails with `ENOENT`, `EINVAL` or `EOPNOTSUPP`
    (clocks §3.4 row 4). Close the set, including on a per-CPU reopen.
    Allow one whole-set retry next sample, showing the open error while
    pending. If that retry also reports row 4, or no retry remains,
    disable Precise clocks as unsupported. No more event attempts until
    the observed online CPU set changes or the app restarts. Then clear
    the rejection, rediscover and seed if otherwise allowed. A successful
    retry clears the error. Other retry failures follow their own rules.
    A held-set minute probe alone remains inconclusive for these errors.

  Results from an older clock generation change none of these facts.
  Neither file discovery nor changing policy clears either rejection.
  They affect only Precise clocks. The system row, warning and Turn Off
  still follow the record and live value. Publish the worker result
  directly to an open dialog. Compare only independent observations
  (support and live value) for re-reads, never a file check against
  the combined result. A repeated identical read must not restart work.
- **A denial is checked before it counts as a refusal (#371).** After
  `EACCES` or `EPERM` anywhere (first open, minute probe, reopening one
  CPU) the worker reads the live value again. If it no longer allows
  access, someone just turned counters off: plain "not available",
  nothing remembered. If it still does, the set is closed and tried once
  more at the next sample; only a second denial at the same value is
  remembered as refused.
- **The line under Precise clocks** (first match, #372):

  | Case | Switch | Line |
  | --- | --- | --- |
  | setting not loaded yet (§5) | off, disabled | Loading… |
  | first read of the window pending, or re-read after an action | saved position, disabled | Checking… |
  | CPU doesn't offer it or event rejected (#374) | saved position, disabled | Precise clocks aren't supported on this CPU. |
  | can't tell whether it does | saved position, disabled | Can't tell whether this CPU supports precise clocks. |
  | reference rejected or verification waiting for its minute retry | saved position, disabled | Couldn't confirm this CPU's reference clock. |
  | refused at this value | saved position, disabled | This system refused hardware counters. |
  | live value ≥ 1, no capability | saved position, disabled | Turn on hardware counters to use this. |
  | live value unreadable, no capability | saved position, disabled | Can't tell whether hardware counters are allowed. |
  | available, on, and opening failed (clocks §3.4 row 4 pending retry or rows 5–7) | on, enabled | that reason, as a sentence |
  | available otherwise | saved position, enabled | none |

  Per-sample reasons ("starting", "too little activity") stay in the CPU
  page's tooltip; here they would make the window change height while
  you read it. Today's "Open the CPU page to check access" goes away.
  **Save failed** is its own line below, with the warning icon, in any
  case except Loading: "Couldn't save this setting. It applies only to
  this session." The switch's accessible description is the description
  plus the lines shown.
- **When the live value is read:** when Preferences opens and after every
  action; by the worker when a clock session starts, at the minute check
  (clocks §3.7) and after a denial. The minute check is one `pread` on a
  descriptor kept open, and it runs only while precise clocks are wanted
  (setting on, CPU page shown and sampling). So a change by another tool
  shows within a minute there; otherwise at the next read.
- **Keeping both sides in step:** if a Preferences read changes the
  answer, `AboutWindow` restarts the clock session through the existing
  stop-then-seed path, so counters still held from before are closed. If
  the worker's answer disagrees with what an open Preferences window
  shows, the window reads again.
- **Own Turn On and Turn Off:** as today, the app closes its counters and
  seeds again once the action has finished (`privilegesChanged()`), also
  when the result is partial or uncertain.
- **Saved position on, becomes available:** counters start at the next
  sample, with no click.

**Costs to measure when built:** Preferences first paint and reopen
(today 1,121 and 280 µs), resize, PSS with the window open, one switch
repaint, the added CPU check in the Preferences read; the CPU sample path
while greyed (no open attempts, one `pread` at session start and one a
minute) and while available (must stay unchanged).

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
  are different tests): one fresh `open` per zone, shown in Details
  as "This app can read it: yes/no" (root, or a group grant, can read
  with the policy Off).
- **Selected set:** exactly the set `discoverRapl()` would select (prefix
  rule, hex IDs, package coverage, `IncompleteZones`), from one shared
  function, never a second copy of the rules. With a locked primary and a
  world-readable MMIO alias, the row says Off and Details notes the
  alias (as above).
- **CPU power Details:** the selected prefix and each zone with its mode
  (`intel-rapl:0  0444`), "This app can read it", the MMIO note when it
  applies, and the CVEs (CVE-2020-8694, CVE-2020-8695, AMD
  CVE-2020-12912).
- **Details button (user, 2026-12-16, from Codex's mockup review):** the
  technical information is reachable without a mouse. A small "Details"
  toggle on the row, collapsed by default, shows it inline under the
  warning. It's in the Tab order and exposes its expanded state to
  screen readers. The hover tooltip stays short (§3b). Collapsed, the window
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
  (`src/cpu/raplselect.{h,cpp}`) that works on records only: zones as
  `(prefix, name, label or unreadable)`, CPUs as `(online, package)`. It
  never opens a file. `src/cpu/cpudata.cpp` and the window feed it from their
  existing unprivileged readers; the helper feeds it from its confined
  reads below. One copy of the rules, no Qt in root code.
- **Helper `main()`:** a plain `main` that first clears its environment
  (`clearenv()`), never calls `setlocale`, sets `umask 022`, closes every
  descriptor above 2, refuses to run unless its effective UID is 0, parses
  argv with the closed grammar below, opens the anchors its action needs
  (RAPL: `/`, `/sys`, `/run`, `/etc/udev/rules.d`; counters, §4.1: `/`,
  `/run`, `/proc`; as directory descriptors under the path rules below)
  and hands them to the core. It takes nothing else from its
  caller: no environment, no path, no table, no option.
- **Closed argument grammar (#327),** checked on raw argv bytes before any
  path, file content or output line is built (ASCII only, no locale):
  - `argv[1]` is the protocol version `1`; `argv[2]` the action, exactly
    `rapl-on`, `rapl-off` or (§4.1) `counters-on`, `counters-off`;
    `argv[3]` the nonce, exactly 32 characters `[0-9a-f]`. The RAPL forms
    follow; the counters forms are in §4.1.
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

### 4.1 Hardware counters switch (eleventh revision, 2026-12-17; #289, #292, #311, #350, #351)

**User, 2026-12-17: until restart.** Turn On sets
`kernel.perf_event_paranoid` to 0 right away and writes **no** file in
any `sysctl.d` directory, so the boot value comes back at every restart.
Turn Off puts the previous value back at once. This removes everything
#289 and the sysctl half of #311 were about (other `sysctl.d` files,
credentials, loader order, same-name masking): nothing of ours is loaded
at boot. Built together with precise clocks (CPU clocks plan step 3).

- **Same helper, same rules (4.0, 4.3):** two more actions in the closed
  grammar, `counters-on` and `counters-off`, protocol version still `1`
  (the app and helper are always installed together). Same lock, START /
  RESULT lines, statuses 0/4/6, no caller-supplied paths.
  `src/helper/privprotocol.{h,cpp}` gets distinct payloads per action family: no
  zones in a counters request, no counter fields in a RAPL request,
  exact argument counts, and a mixed request is refused; both directions
  round-trip in tests (#329). The helper branches by action under the
  same 10 s lock, before any RAPL inspection. The shared
  `publishFile()`/`removeFile()` steps of 4.0 serve both the udev rule and
  this record (Gemini).
- **Preflight per action family (#351, #358):** RAPL actions need the
  root, `/run`, `/sys`, rules directory and `udevadm` anchors and never
  `/proc`; `chmod` stays checked **only when a new rule is published**,
  as today (`src/helper/privhelper.cpp` `publish()`), so Turn Off can still remove an
  intact rule if `chmod` went missing or unsafe (Codex reproduced this).
  Counters actions need only the root, `/run` and `/proc` anchors and
  never `/sys`, the rules directory, `udevadm`, `chmod` or the reload
  callback. Owner **and** group 0 checks stay as they are (Codex:
  `hidepid=…,gid=proc` sets PID visibility, not the inodes' owner).
- **The value (#351):** `/proc` is opened from the root descriptor with
  `RESOLVE_NO_SYMLINKS` (it's a separate mount, so `NO_XDEV` can't apply
  to that step), and must be a procfs directory (`fstatfs` magic) owned
  by 0:0 and not group or world writable. From that descriptor:
  `openat2(procfd, "sys/kernel/perf_event_paranoid", …, RESOLVE_BENEATH |
  RESOLVE_NO_MAGICLINKS | RESOLVE_NO_XDEV | RESOLVE_NO_SYMLINKS)` with
  `O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC`, then `fstat` must show a regular
  file; a submount or unsupported resolution fails closed.
  - **Reading:** a fresh read-only open each time, `pread` at offset 0,
    at most 12 bytes plus one to detect overflow. One canonical signed
    32-bit decimal: optional `-`, no leading zeros, no `-0`, at most 11
    characters plus an optional final newline (`-2147483648\n` is 12
    bytes), parsed with `std::from_chars` into a 32-bit int, which must
    consume everything after stripping at most one final LF.
    `-2147483648` is a valid live value but never a restore value
    (`previous` is 1 or more). `fstatfs`, `pread` and `pwrite` go through
    `src/helper/privhelper.h`'s `Operations` so tests can inject them; the fixture
    fakes procfs's magic only at that boundary and tests a mismatch.
  - **Writing:** for Turn On the file is opened for writing (no
    `O_TRUNC`) **before** the record is published, so a read-only `/proc`
    fails with status 4 and nothing written (Gemini). One `pwrite` of the
    whole number at offset 0, retried only on `EINTR` before any byte was
    taken; a short write is a failure, never followed by a second write
    of the rest. The live result is always decided by a fresh read-back.
    Production never truncates; fixture operations may.
  - The helper only ever writes `0` or the recorded previous value.
- **The record:** `/run/platinum-task-manager.counters`, created by the
  helper with the 4.0 publishing rules (exclusive staging name, no-replace
  rename), root-owned, mode 0644 so the window can read it, exactly:
  ```
  # Written by Platinum Task Manager. Do not edit.
  id=<32 hex>
  previous=<value>
  ```
  `previous` is canonical decimal 1 to 2147483647. `/run` is cleared at
  boot, exactly when the live value returns to its boot value, so the
  record never outlives what it describes.
- **argv** (after pkexec's options and the helper path, #329/#350):
  `1 counters-on <nonce> absent <live>` and
  `1 counters-off <nonce> intact:<id> <previous> <live>`. `<previous>` is
  canonical decimal 1 to 2147483647; `<live>` is the value the window
  showed: for Turn On the same range as `<previous>`, for Turn Off exactly
  `0` or `<previous>`.
- **Turn On** (shown when the live value is 1 or more and there's no
  record):
  1. Preflight, START, lock; the record must be absent and the live value
     must equal `<live>`; otherwise 4.
  2. Open the value for writing (above); failure: 4, nothing written.
  3. Publish the record with this run's nonce as ID and `previous=<live>`.
  4. Write `0` and read back. Read back 0: status 0.
  5. Otherwise, if the read-back is still `<live>`: remove the record
     (pinned deletion, confirmed absent by re-inspection, `/run` synced).
     All of that verified: status 4, an **explicit exception** to §4.3's
     "4 only before any change", because the only change was fully
     reversed and verified. Anything short of that (deletion failed,
     re-inspection unsure, sync failed, read-back neither `0` nor
     `<live>`): status 6. The helper then re-inspects: the record may or
     may not still exist (an `unlink` can succeed before a failed sync),
     and it is never recreated on that account.
- **Turn Off** (shown when our intact record exists):
  1. Preflight, START, lock; the record must be intact with the expected
     ID and `previous`, **and** the live value must equal `<live>`;
     otherwise 4, nothing touched. A cleanup request (`<live>` =
     `<previous>`) therefore can never turn into a restore if someone set
     the value to 0 in the meantime.
  2. `<live>` = 0: write `previous` and read back; a failed write with the
     read-back still 0 is status 4. Once the read-back shows `previous`,
     remove the record; from here on **any** failure (deletion, re-inspection,
     sync), even a no-op deletion, is status 6: the counters caller maps a
     failed removal after a restore to 6 itself, even where the shared
     `removeFile()` would report 4 for its own step. A read-back after the
     write that is neither 0 nor `previous` (or unreadable) also leaves the
     record and gives 6.
  3. `<live>` = `<previous>`: never opens the value for writing; only
     removes the record. Removed and confirmed: 0; anything else: 6.
  4. Status 0 when the record is confirmed gone and the live value reads
     `previous`.
- **States of the counters row** (first match; #292):

  | Record | Live value | State | Buttons |
  | --- | --- | --- | --- |
  | couldn't inspect | any | Unknown | none |
  | any | missing, unreadable or not a number | Unknown | none |
  | not ours or malformed | number | Changed outside this app | none |
  | intact | 0 | On until restart | Turn Off |
  | intact | = previous | Change didn't finish | Turn Off |
  | intact | other number | Changed outside this app (until restart) | none |
  | absent | 0 or less | Allowed now, not by this app | none |
  | absent | 1 or more | Off | Turn On |

  "Change didn't finish" covers both an interrupted Turn On and an
  interrupted Turn Off (Gemini); its Turn Off is the cleanup request.
  "Other number" requires an actual parsed number (Codex).
  **Access is separate from policy (#292, #352):** whether this app can
  open the counters is known only from the CPU page's attempt in the
  current generation; Details says "untested" until then. An open
  Preferences window updates when that result arrives, and a policy change
  (any counters or power action, `privilegesChanged()`) clears an earlier
  success back to "untested".
  Both buttons need the 4.0 helper and pkexec check, as for CPU power.
- **Warning** (user's rule: short, plain): "Lets any program see what all
  your CPUs are doing, which can make some attacks easier. It can also
  let them read CPU power. Until the next restart." Details: the live
  value, the previous value, that nothing is written to `/etc`, that a
  program with `CAP_PERFMON` doesn't need this, and that Turn Off stops
  new access while programs that already opened counters may keep using
  them (#306).
- **Interruptions:** before the record, nothing changed; after the record
  and before the write, "Change didn't finish" (Turn Off removes the
  record); after the write, "On until restart". Turn Off before the write
  back: still "On until restart"; after it and before removing the record,
  "Change didn't finish" with the live value at `previous`, and Turn Off
  finishes the cleanup. A restart clears everything.
- **After every outcome:** as 4.3; the main window's `privilegesChanged()`
  also closes and reopens the CPU page's counter groups (4.4).
- **Tests:** helper core in process on fixture trees (fake `/proc` with a
  value file, and `/run`), every row, every interruption, malformed and
  out-of-range values (`-0`, `-2147483648`, `2147483648`, `9999999999`,
  leading zeros, a 13-byte file), `-1`, `2147483647`, a value changed
  between read and action (including 0 set by someone else before a
  cleanup request), a short write, a write error, a read-only value file,
  each deletion and sync failure with its status, the record edited or
  replaced, mixed RAPL/counters requests refused, both directions of the
  argv round trip; window rows from fixtures, including unreadable live
  values and the access result arriving while the window is open.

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
     (4.0, §4.1), `openat2` available, the action family's anchors
     checked (RAPL: with `udevadm`; counters: with `/proc`); failure →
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
`m_resetPowerOnNextSample` (`src/app/aboutwindow.cpp` 1512–1578, 2420–2459), and
the seed then calls `resetPowerBaseline()` → `invalidateRapl()`
(`src/cpu/cpudata.cpp` 839–846): every held `energy_uj` is closed, baselines and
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
`src/data/samplefile_p.h` 63–89 keeps descriptors). Page entry already reopens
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
- **A vanished zone** (`ENOENT` or `ENODEV`) is `NoInterface` for that sample.
  The set is dropped, and the zones are listed again on the next five
  samples, then once a minute, so a zone that returns under any name is
  found without leaving the page. Each zone's label and files are opened
  through one held directory, so the energy can't come from another zone
  with a reused name (#296, #437, built 2026-12-21;
  `docs/plans/PLAN-AMD-CPU-POWER.md` §3).
  `readRaplAccess()`, which fills the Preferences row, does the same for the
  permissions and starts over once if zones change meanwhile (#439).
- **Cost:** one open, two `fstat` and one close per package per minute
  (one package here), plus nothing on other samples except one time
  comparison. To be measured (§7).
- **Perf groups (eleventh revision):** the minute recheck for perf groups,
  both directions, is specified in the CPU clocks plan §3.7, separate from
  its retry limits; `privilegesChanged()` also closes all perf groups and
  resets their strikes and retry budgets (#306). With the AMD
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
  (`src/cpu/cpupage.cpp` 1033–1067), which would re-show a hidden row.
- The row's visibility changes only when presence changes. The first layout
  waits until presence is known; a present source that is still
  baselining shows "—", never "Reading…".
- `ReadFailed` stays visible as "Unavailable (<source>: could not read)".
- Temperature and Power reflow independently, including the single-cell
  spans and both hidden (`src/cpu/cpupage.cpp` 1556–1575).
- Tests: hidden → present → hidden with a hovered tooltip, equal watts with
  a changed source, page return, pause/resume, access changes, and the P/E
  speed layouts that change the grid.

### 4.6 CPU power without RAPL

AMD sources are planned in `docs/plans/PLAN-AMD-CPU-POWER.md` (decision 39); Arm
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

## 5. App settings and the settings file (#294, #354, #355) (twelfth revision)

**No KConfig for this (twelfth revision).** KF6's config library waits up
to 45 s per lock attempt and syncs again on destruction (Codex, #355), and
no timer can stop a write it has started. The app keeps
its own tiny file instead, which also drops the `KF6::ConfigCore` link
this would have added.

- **File:** `$XDG_CONFIG_HOME/platinum-task-managerrc` (usually
  `~/.config/platinum-task-managerrc`), INI style, written by this app
  only, exactly:
  ```
  [CPU]
  PreciseClocks=true
  [General]
  DefaultUpdateIntervalMs=2000
  RecordCpu=true
  RecordMemory=true
  RecordGpu=true
  RecordNetwork=true
  RecordHidden=true
  ```
  PreciseClocks and the five Record keys (since 2026-12-21, the background
  graph switches) can also be `false`. Each atomic save writes every key.
  Unknown entries are discarded. No lock file. Across sessions the last
  save wins for all values, even if only one was edited.
- **Record keys:** only a single plain `false` turns one off. Missing,
  repeated or malformed means on, each key on its own.
- **General** accepts exactly 500, 1000, 2000 or 5000 milliseconds.
  Invalid, duplicate and missing keys fall back independently (off for
  clocks, 2000 for interval). Loading applies both settings together
  without rewriting legacy files. Both controls wait for load. The
  [tabbed dialog](PLAN-DEFAULT-UPDATE-INTERVAL.md) shows a shared error
  and Retry on failure, retaining live choices until the next launch.
- **Reading (#354):** at most 4 KiB, read as text; the value is on only if
  the `[CPU]` group has exactly `PreciseClocks=true`. A missing file or
  key, an empty value, `True`, `1` or anything else means off. Parsed
  without locale, never through a boolean conversion.
- **Loading (#294):** on a worker at startup. No CPU sample waits for it:
  until it arrives Precise clocks counts as off and the checkbox is shown
  disabled with "Loading…". When it arrives the checkbox reflects it, and
  if it's on and the CPU page is shown, counters start with a seed. A
  click can't race the load because the checkbox is disabled until then.
- **Saving (#355):** on its own single worker thread, never the sampling
  worker and never blocking the stop request or a sample. Write to a
  temporary file in the same folder, `fsync`, rename over the old one.
  Coalesced: a newer click replaces a pending save; results are tagged so
  an older save's result can't overwrite a newer state. No lock and no
  retry loop, so a save takes only as long as the filesystem.
- **Quit:** a pending change is handed to the save thread; the app closes
  its windows at once and waits for that one small write to finish before
  the process exits (the thread is joined, never destroyed while running).
  A failed save is shown in Preferences, or if Preferences is closed, the
  next time it opens in this session; on quit it goes to the log. A save
  never holds up a running privileged action (§4.3).
- With Precise clocks on but not available, the switch keeps its position,
  greyed, and the line under it gives the cause (§3b).
- **Tests:** absent file, absent key, empty, `true`, `false`, `True`,
  `fals`, `2`, `garbage`, an oversized file; a click while the load is
  pending (impossible: disabled) and the load arriving with on and off; a
  newer click during a save; quit with a save pending, measured as process
  exit time and the file's final contents; a failed save; immediate
  relaunch reading the new value.

## 6. Power stays on powercap (decided)

User, 2026-12-14: CPU power is never read through the perf `power` PMU,
even with hardware counters on. "Powercap only" means exactly that; the
AMD sources of decision 39 still apply. With the power row off and no other
source, Power is hidden (4.5). The hardware-counters warning says it *can*
let other programs read CPU power: true wherever the perf `power` PMU
exists, which this app never uses.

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
- Cases (eleventh revision; the earlier list for a persistent sysctl
  file is gone with that design): every state in §3a and §4.2 and the
  counters table of §4.1; the 4.1 test list; locks held by a second
  session; each step failing; the user's add-only RAPL rule present and
  untouched; expected state differing from the real one; a lock never
  released (status 4 after 10 s, injected clock); delayed authorization;
  pkexec 0/4/6/126/127 with and without the start marker, plus 3 and 5
  only as **negative** cases (uncertain); crash, failed start, Quit and
  last-window close during an action. Assert argv, targets and the fakes'
  call log, failures included.
- **The real round trip:** only the user. For the power switch the user
  first moves their own rule aside (user, 2026-12-15, question 8.6):
  `/etc/udev/rules.d/99-rapl-read.rules` to a backup name, restart, check
  the row shows Off, Turn On, check Power appears, Turn Off, check the
  rule is gone and live permissions are unchanged, **restart**, check
  Power is gone, then put the rule back and restart (#292). The
  hardware-counters switch (§3b): with `perf_event_paranoid` at 2, the
  row shows Off and Precise clocks is greyed. Turn On, check "On until
  restart" and that Precise clocks un-greys; switch it on, open the CPU
  page and keep some load running: after a regular interval the Speed
  tooltip says precise. Turn Off: the value is 2 again, Precise clocks is
  greyed with its position kept, and after the next interval the tooltip
  says "needs hardware counter access". Turn On again: precise comes back
  with no other click. Restart: back to 2 and greyed. Commands go to the
  user with absolute paths.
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
   coverage; `docs/plans/PLAN-AMD-CPU-POWER.md` 10), which the power row's grant
   set depends on.
1. **Power hidden on the CPU page (4.5), with its presence state**, built
   now together with the CPU clocks plan's P/E row (user, 2026-12-15;
   `docs/handoffs/HANDOFF-PE-ROW-AND-POWER-HIDING.md`). RAPL is the only source
   until the AMD plan adds more.
2. The privileges-changed request and the minute recheck for other
   sessions, RAPL only (4.4, 4.4b; third revision 2026-12-16,
   `docs/handoffs/HANDOFF-PREFS-STEP2.md`). Doesn't depend on the open P1s, which
   are all about the root script and its tests (steps 4 and later).
3. The Preferences window and menu item with the CPU power row, read-only
   states first (section 3, §3a; fourth revision 2026-12-16,
   `docs/handoffs/HANDOFF-PREFS-STEP3.md`): mockups for the user first, then the
   build.
4. The CPU power switch (4.2, with 4.0 and 4.3) and the isolated tests
   (section 7); the user's real try. **Fifth revision 2026-12-16**: Turn Off
   after restart (user); ninth revision with a root-owned pure C++20
   helper and a system-wide install (user). Gemini checks the ninth
   revision and both hand-offs, then Codex builds the helper
   (`docs/handoffs/HANDOFF-PREFS-STEP4-HELPER.md`) and Gemini the app side
   (`docs/handoffs/HANDOFF-PREFS-STEP4-APP.md`), in that order (user, 2026-12-16).

**Now, together with precise clocks** (user, 2026-12-17; CPU clocks plan
step 3): the config file and its worker (5), the Precise clocks checkbox,
and the hardware-counters row (4.1, until restart; twelfth revision) with its
tests and the user's real try. Until it's built the window has no CPU
section and no hardware-counters row, and the app never changes
`perf_event_paranoid`.
