# Platinum Task Manager: plan

## Status

**Independent recheck of the #774 fix, 2026-12-31 (Antigravity, Gemini Neon).** [Entry](docs/changelog/2026/12/31.md#2026-12-31-antigravity-gemini-neon--independent-recheck-of-the-774-fix) · [Audit](docs/audits/2026/12/31.md#2026-12-31-antigravity-gemini-neon--independent-recheck-of-the-774-fix) · [Current findings](AUDIT.md)
Verified #774 in both Release and leak-checked ASan/UBSan across both update orders with the replaced process, non-read stalls, normal End Task and full suites (28 targets, 216 window functions each). No new findings; #654 awaits installation and user screen review. Cost accepted (decision 54). Step 3 is committed and not installed; steps 1 and 2 are installed.

### Claims

| Area | Claimed by |
| --- | --- |
| data | nobody |
| ui | nobody |
| control | nobody |
| tests | nobody |
| packaging | nobody |
| shared | nobody |
| audit | nobody |

## Next work

The feature freeze continues (decision 44). See the [register](AUDIT.md) for open findings and rechecks.

- **Drives that don't answer (#654)** — All Step 3 code findings through #774 are verified and the cost is accepted (decision 54); install on the user's word. Keep #654 active until the user has reviewed step 3 on screen.

### For the user to decide

The first two are left over from the proposals for the freeze in decision 44. The
findings from then are settled, #439 is verified in the index, and the screenshots were added on
2026-12-22.

- **Measure the whole app again.** Resizing the Applications window, the
  Preferences window and Intel's xe driver have no
  [current baseline](docs/PERFORMANCE.md#current-baselines).
- **Tag a first release.**

### Later

- **AMD CPU power without RAPL** ([plan](docs/plans/PLAN-AMD-CPU-POWER.md)):
  after the freeze (decision 44). Eight findings are deferred until then: #292,
  #297, #300, #301, #306, #308, #309 and #312.
- **NVIDIA readings** ([plan](docs/plans/PLAN-GPU-PAGE.md)): postponed by the user
  on 2026-12-14. Don't start or offer it, or write its handoff, until the user asks.
- **AMD processors:** temperature and power were never tried on real AMD
  hardware. There is none here.
- **Idea, not decided:** ask Qt for the size of the Wi-Fi name buffer instead of
  using a fixed 34 ([record](docs/WORKAROUNDS.md#the-utf-8-decoder-needs-at-most-34-characters-for-32-bytes--a-silent)).

## Goals

See `AGENTS.md` → Goals. In short: CPU and GPU first, then grow into a task
manager with bars and graphs, with speed and low resource use above all.

## Dependencies

- **libsystemd (required, decision 48)** gives Close and End Task the user's
  session IDs, owners and types through the supported logind API. It also
  identifies graphical session scopes for process warnings. This removes two
  private file parsers. Qt already loads the library on this machine.
  The build uses pkg-config. See the [session plan](docs/plans/PLAN-LIBSYSTEMD.md).

- **KF6 ColorScheme (decision 32):** gives the colour scheme's
  own warning colours (NeutralText, NegativeText) for every scheme,
  light or dark, so the app doesn't parse `kdeglobals` itself. It
  already loads at runtime through KF6 IconThemes, so the process gains
  no new library. Linked into the 8 targets that compile `cpupage.cpp`.

- **libudev (optional):** fetches systemd's decoded `MEMORY_DEVICE_*`
  properties as an ordinary user. This provides slot and module metadata
  without reading root-only SMBIOS tables or invoking an external
  command. Builds without the development package keep the rest of the
  collector and omit module data. See Memory plan 3.3.

## Order of work

The order planned on 2026-12-02. Its steps are built, apart from what is listed
in [Next work](#next-work). The state of every plan is in the
[overview](docs/README.md#plans).

1. Performance baseline of the app (`docs/PERFORMANCE.md`).
2. CPU: model, topology (P and E cores), total and per-core usage, frequency,
   temperature, package power.
3. GPU: model, usage, VRAM, clock, temperature, power, for amdgpu, i915, and
   xe; idle devices are never woken.
4. History graphs for CPU, GPU, and memory.
5. Process view: per-process CPU and memory, sorting, process controls.
6. Packaging: the install step. A first release isn't decided.

## Decisions

1. 2026-12-02: separate project, no sync with the theme's copy; both must
   install and run side by side (user).
2. 2026-12-02: name "Platinum Task Manager", folder
   `~/Files/Archive/projects/platinum-task-manager/platinum-tm` (user). App ID
   `io.github.orlfman.PlatinumTaskManager`, executable `platinum-task-manager`
   (Claude Code, following the name).
3. 2026-12-02: private GitHub repo orlfman/platinum-task-manager (user).
4. 2026-12-02: CMake install step with an `uninstall` target, installed for
   the user under `~/.local` (user OK'd). Menu category System;Monitor.
5. 2026-12-02: app PSS refreshes every 4 s, the rest every 2 s (user). The
   heading was "Memory (4 s)"; since the CPU column (also 2026-12-02) it is
   "Memory", with the interval in its tooltip (user accepted, #33). No
   further reuse of PSS for processes that look unchanged (Codex's 8 s /
   12 s candidates): declined by the user, since
   unchanged counters give no bound on PSS error (a 32 MiB change was
   reproduced with identical keys).
6. 2026-12-02: Applications table CPU usage column labeled `CPU`, Memory heading
   shortened from `Memory (4 s)` to `Memory` to match (keeping the 4 s PSS
   cadence and tooltip), ordered `Application | CPU | Memory | Share of RAM`,
   using 0–100% of total online CPU capacity so apps + System sum to total load (user).
7. 2026-12-02: the CPU column's resize cost (+4–8% per drag step, #31) is
   accepted; Codex's RAM-meter pixmap cache was reverted as not worth its
   complexity (user, like #20).
8. 2026-12-02: the CPU column's per-sample cost (+0.58 ms median worker
   time, #37) is accepted (user).
9. 2026-12-02: dynamic Share bar switches between `Share of RAM` (default) and
   `Share of CPU` (absolute 0–100% of total CPU capacity) via a single View menu
   toggle item (`Show Share of CPU` ↔ `Show Share of RAM`) (user). CPU
   mode's repaint cost (about 1.1 ms per sample, #38) is accepted (user).
10. 2026-12-02: the core/thread and favored-core lines under the processor
    name are hidden; that information goes on the planned CPU tab. Data
    collection, formatting and the Processor tooltip stay (user).
11. 2026-12-02: the table sorts by clicking its headings: Application A–Z,
    then Z–A, case-insensitive; CPU and Memory highest first, then lowest
    first; Application A–Z at launch. Clicking the Share heading switches
    RAM ↔ CPU instead of sorting (user). CPU sort's extra repainting while
    values change (about 0.84 ms per changing sample, #42) is accepted
    (user).
12. 2026-12-02: pages are chosen from a collapsible icon rail on the left
    (icons with names, a button folds it to icons only), not tabs across
    the top (user; `docs/plans/PLAN-CPU-TAB.md` 1.1). Nothing about it is
    remembered: every launch opens expanded on Applications, no state
    file (user). The rail folds on its own when the window gets too
    narrow for the expanded rail and unfolds when it's wide again; a
    manual fold or unfold wins until the next threshold crossing (user).
13. 2026-12-02: the CPU page is "graph first" (like Windows 11): a big
    total usage graph, a Total / Per core switch under it (Total at every
    launch, not remembered), then live values (usage, speed, temperature,
    power) and CPU facts in two columns (user; `docs/plans/PLAN-CPU-TAB.md`
    1.3).
14. 2026-12-02: Per core shows one vertical usage column per CPU (P and E
    groups side by side, favored dot) with two number rows under it,
    clock in GHz (one decimal) and temperature in °C; tooltips give full
    precision, e.g. "4,327 MHz", locale-formatted. Number rows hide on
    narrow windows instead of clipping (user; `docs/plans/PLAN-CPU-TAB.md` 1.4).
15. 2026-12-02: the Total graph covers 2 minutes and is stacked by core
    type: P-cores at the bottom, E-cores on top, a dashed line where the
    P-cores are full; plain total on CPUs that aren't hybrid (user;
    `docs/plans/PLAN-CPU-TAB.md` 1.3.1).
16. 2026-12-02: while the CPU page is shown, the Applications page's
    sampling pauses (process walk, PSS, meminfo, swaps). Switching back
    samples at once; the CPU column shows "—" until the second sample
    2 s later (user; `docs/plans/PLAN-CPU-TAB.md` 3).
17. 2026-12-02: the CPU page's Speed value is the usage-weighted average
    clock (each CPU's clock weighted by its busy time over the last
    interval); busiest, fastest and plain average in the tooltip. First
    chosen as the busiest CPU's clock, switched the same day (user;
    `docs/plans/PLAN-CPU-TAB.md` 1.3).
18. 2026-12-03: unfolding the rail by hand while the window is too
    narrow for it opens the rail as an overlay panel over the page (closed
    by choosing a page, clicking outside or Esc); the window doesn't
    resize (user, #45; `docs/plans/PLAN-CPU-TAB.md` 1.1).
19. 2026-12-03: the Per core number rows (%, GHz, °C) use the desktop's
    small font, and the opening width grows by what they need (user, #48;
    `docs/plans/PLAN-CPU-TAB.md` 1.4).
20. 2026-12-03: the rail's resize cost (#50: +14–17% per Wayland resize
    step expanded, +9% folded, idle unchanged) is accepted; most of it is
    the wider window, the rail's own painting is about 5% of a step (user).
21. 2026-12-03: the rail starts collapsed on every launch, as if folded by
    hand, and the window opens at its minimum width (the Applications
    table keeps the width it had before the rail); ≡ opens it docked when
    there's room, as the overlay otherwise. Replaces "opens expanded" from
    decision 12 / plan 5.1a (user; `docs/plans/PLAN-CPU-TAB.md` 1.1, 1.6).
22. 2026-12-03: the window's minimum width includes room for the Per core
    view's small-font number rows (about 50 px on this machine, measured in
    CPU step 2), so the window still opens at its minimum and the numbers
    fit there; number rows hide only as a fallback (many CPUs). Applications
    gets the same minimum (user; `docs/plans/PLAN-CPU-TAB.md` 1.4, 1.6).
23. 2026-12-03: Per core usage moves into the bars (mockup A, picked
    from A "inside the fill" and B "top of the track"): each CPU's usage
    number sits inside its fill at the fill's top edge, in a text color
    that contrasts with the fill; when the fill is too short to hold it,
    the number sits just above the fill in normal text color. The "%"
    row goes away and the bars get its height; GHz and °C rows stay
    (user; `docs/plans/PLAN-CPU-TAB.md` 1.4). Built in `ca59d5f`.
24. 2026-12-03: the menu bar goes away; a gear "Settings" row at the
    bottom of the rail opens the app menu (picked from a "More" row, a gear
    row and a small ⋮ button); Close Application and End Task move to a
    right-click menu on application rows, which on the System row opens
    with both items greyed out; F10 opens the gear menu; Delete runs End
    Task with its confirmation; "Close Application" replaces "Close
    Selected Application"; the Preferences placeholder is dropped; nothing
    is exported to a Global Menu applet (user; `docs/plans/PLAN-MENU.md`).
    Built in `5cf7363` and `98da1f0`.
25. 2026-12-04: the CPU page gets an Update Interval submenu in the
    Settings menu, shown only on the CPU page: 0.5 s, 1 s, 2 s (default),
    5 s and Paused, labelled as times; the graph keeps a 2-minute span at
    every speed. Originally reset to 2 s at launch. As of 2026-12-19
    it inherits the saved General default. Per core follows it.
    The Applications page stays at 2 s (user; `docs/plans/PLAN-UPDATE-INTERVAL.md`).
    See [saved default revision](docs/plans/PLAN-DEFAULT-UPDATE-INTERVAL.md).
26. 2026-12-05: a Memory page modeled on Windows 11's (look only): an In
    use graph over 2 minutes (Windows uses 60 s), a composition bar (In
    use, Modified, Standby, Free), Linux names where Windows' mean
    nothing here (Kernel reclaimable and unreclaimable for Paged and
    Non-paged pool), plus Swap with the zram ratio, memory Pressure, DIMM
    temperature and a per-slot tooltip; it gets the Update Interval
    submenu with its own preference, originally 2 s at every launch.
    As of 2026-12-19 it inherits the saved General default. The GPU page
    waits until after it (user; `docs/plans/PLAN-MEMORY-PAGE.md`). After
    Gemini's audit (#107–#114): sizes stay "GB"/"MB" app-wide with one
    decimal, and DIMM temperature is read every 10 s on the Memory page
    only (user). Built in `f9b2ba2`,
    `3d97b0f`, `9e1ea2b` and `0c4c9c3`.
27. 2026-12-07: Close Application and End Task work on every app row,
    with or without a window (tray-only and background apps included),
    and on the task manager's own row; only the System row stays greyed
    out. Close asks the app to quit (its windows first, then `SIGTERM`)
    and never escalates; End Task forces it (`SIGKILL`) after the
    confirmation (user; `docs/plans/PLAN-APP-CONTROL.md`). After Gemini's audit
    (#128–#134): apps started at login get their own rows when their
    desktop entry is shown in the app menu; hidden desktop parts stay in
    System (user). Built in `f8a7aab`, `b625e57` and `d3ca6bd`.
28. 2026-12-08: a Network page modeled on Windows 11's Ethernet and
    Wi-Fi pages (look only): one sidebar row with an adapter switcher,
    a receive/send graph over 2 minutes, link speed, totals, local IPv4
    and IPv6 addresses, and Wi-Fi network name and signal; the MAC
    address is never shown and the public IP never looked up or shown;
    only physical adapters are listed (no VPNs, container bridges or
    loopback); its own Update Interval preference; the GPU page comes
    after it; global and MAC-derived (EUI-64) IPv6 addresses are hidden
    as public or MAC-revealing (user; `docs/plans/PLAN-NETWORK-PAGE.md`).
    After Gemini's audit (#136–#142): network counters are read only on
    the Network page, so its graph doesn't fill on other pages (an
    Ethernet read costs about 93 µs on this machine's `igc` NIC) (user).
    Built in `de72b8a`, `660f986` and `dfa9bee`.
29. 2026-12-08: a Processes page directly under Applications, before
    the GPU page, modeled on Windows 11's Details tab (look only): only
    the user's own processes (no system, other users' or kernel
    threads); Memory is PSS like Applications, with RSS and a mark
    wherever Linux won't give PSS (any number of processes, not just
    this machine's four); ending a desktop-critical process is allowed
    with a strong warning; a flat sortable list with a filter box, no
    tree view; shortcuts follow the new rail order (Ctrl+1 Applications,
    Ctrl+2 Processes, Ctrl+3 CPU, Ctrl+4 Memory, Ctrl+5 Network) (user;
    `docs/plans/PLAN-PROCESSES-PAGE.md`). After Gemini's audit (#148–#154):
    command lines are shown only on request, through right-click > Show
    Command Line (bounded and sanitized); hovering a name shows only the
    program's file path (user). PSS is read in two staggered halves,
    one per 2 s update, so each process stays fresh every 4 s without a
    single burst (user, from Gemini's htop and KDE System Monitor
    notes). Built in `9c3e7f2`, `c67e406` and `b7ea5a0`.
30. 2026-12-09: Take Screenshot includes the window's title bar, border
    and shadow through KWin's `org.kde.KWin.ScreenShot2` service when
    allowed (desktop-file permission key), and falls back to today's
    contents-only grab on other desktops or on any failure; it runs
    only when the user takes a screenshot, and captures only this
    app's own window, verified before saving (user;
    `docs/plans/PLAN-SCREENSHOT-DECORATION.md`). After Gemini's audit
    (#161–#167): the window is verified through KWin's getWindowInfo
    (our PID, desktop file, not a dialog) before any pixels are read,
    failing closed to the contents-only grab; Plasma 6.8 no longer
    checks the desktop-file key, which stays for 6.7 and earlier.
    Built in `64211a9`. Close Settings and the
    floating rail before grabbing the fallback, as approved by the user.
    The Wayland frame fence uses the connection's display sync before
    sending the capture request.
31. 2026-12-09: AMD CPU temperatures, modelled on established monitors
    because there's no AMD hardware here (user;
    `docs/plans/PLAN-AMD-CPU-TEMPERATURE.md`, `AUDIT.md` #182). The plan is
    recommended and not yet confirmed: `k10temp` and `zenpower` beside
    `coretemp`; the package value is `Tdie` if present, else `Tctl`,
    matched by label (as KDE and btop do, and the kernel describes); no
    per-CCD values on AMD; several nodes shown as the hottest, with a
    "Node N" tooltip; neutral wording. User, same day: when a processor
    has no per-core temperature sensors (AMD, or any CPU without them),
    per-core temperature isn't shown at all. There's no °C row, no
    tooltip line and no core-temperature reads in Per core view. And
    with no CPU temperature sensor at all (VMs, Arm), the Details
    Temperature row is hidden, not "Unavailable"; a sensor that fails to
    read keeps the row. Revised after Gemini's audit (#183–#187):
    - driver priority `coretemp` > `k10temp` > `zenpower`;
    - zenpower's `cpu<N> Tdie` labels;
    - the pre-Zen guard;
    - PCI node numbering;
    - "Reading…" until discovery, then hidden only when there's no
      sensor, remembered across page switches;
    - Power moving into Temperature's cell;
    - gates on every core-read path.

    Accepted by the user, 2026-12-09.
32. 2026-12-09: CPU temperature colours, in steps, not a gradient (user;
    `docs/plans/PLAN-TEMPERATURE-COLOURS.md`). Normal text below the high
    limit, the colour scheme's orange (NeutralText) at or above it, and
    its red (NegativeText) at or above the critical limit. They apply to
    the Details Temperature value and each per-core °C number; the bars
    are unchanged.
    - Limits come from Intel `coretemp` (`tempN_max` and `tempN_crit`;
      85 and 105 °C here). AMD and anything without usable limits uses
      a fixed 80 and 95 °C.
    - Tooltips and accessibility add "high" or "critical" and the
      limits used.
    - A contrast guard raises colours to 4.5:1.
    - `KF6::ColorScheme` is a new dependency.

    Revised 2026-12-10 after Gemini's audit (#190–#194):
    - states come from the rounded displayed °C;
    - an Intel chip reporting only its critical limit keeps it, with
      high derived as critical − 15 °C;
    - Window colours for Details, View colours for the per-core view;
    - Active, Inactive and Disabled colours cached;
    - a bounded contrast guard against each widget's own background;
    - full tooltip, accessibility and reset rules.

    Accepted by the user, 2026-12-10. Built in `5a7b507`.
33. 2026-12-11: a GPU page with a switcher for the cards, built like the
    Network page (user; `docs/plans/PLAN-GPU-PAGE.md`):
    - three graphs over 2 minutes: usage and video engine in separate
      boxes side by side, memory below, with linked hover across them;
    - readings only while the page is shown, and only for the selected
      card;
    - last in the rail, with `Ctrl+6`;
    - AMD first, then Intel, NVIDIA last;
    - Intel usage on `i915` from KDE's `ksystemstats` helper when it's
      installed, else added up from the user's readable apps and captioned
      App usage; an Intel Usage submenu in the Settings menu switches
      between them.

    After Codex's audit (#198–#208): `xe` starts on App usage, and KDE's
    helper can be chosen there, marked as keeping that GPU awake (user);
    App usage scans every app each time,
    at most every 2 s; the video engine is the average over the card's
    video engines. Built for AMD and Intel (steps 1 to 4).
    NVIDIA is postponed (user, 2026-12-14).
34. 2026-12-12: all rail icons are plain (user). GPU uses the plain monitor
    (`monitor`, then `video-display`). CPU uses the plain chip, which Breeze
    calls `show-gpu-effects`, then `cpu-symbolic`, `cpu` and `computer`.

35. 2026-12-14: the GPU graphs keep recording on other pages once the GPU page
    was opened (user; `docs/plans/PLAN-GPU-PAGE.md` section 11). Only the selected
    card, and only where it doesn't keep a card awake or need the search
    through all apps. Replaces "only while the page is shown" in 33.
36. 2026-12-14: Paused only freezes the page it was set on (user, #273;
    `docs/handoffs/HANDOFF-PAUSE.md`). CPU and Memory keep recording every 2 s behind any
    paused page, also their own, and so does the GPU unless its page is Paused.
    The user accepted that Paused no longer brings the app to almost no CPU
    use. Hiding the window still stops everything.
37. 2026-12-14: CPU clocks (user; `docs/plans/PLAN-CPU-CLOCKS.md`). An optional
    precise mode reads APERF/MPERF through the `msr` perf PMU and falls back
    to the sysfs clocks on its own when access is refused or anything fails.
    The Speed weighting formula stays. Hybrid systems show P and E speeds
    alongside the combined Speed. #278–#281 get fixed. 2026-12-15 (user):
    precise mode waits; the fixes and P/E speeds go ahead; too-idle per-core
    cells show their latest sysfs reading. 2026-12-15 (user, from Codex's
    mockups): layout B, with P speed and E speed side by side on their own
    row between Usage/Speed and Temperature/Power (§4.2). Status of the plan: see its header and `AUDIT.md`.
    2026-12-17 (user): step 3, precise clocks, starts now, together with
    the hardware-counters switch, which lasts until restart (no sysctl.d
    file); plans revised (clocks third, Preferences tenth revision).
38. 2026-12-14: a Preferences window (user; `docs/plans/PLAN-PREFERENCES.md`). Its
    first two options are the only exceptions to "no root, no setuid
    helpers, no polkit" and "commands that need root go to the user":
    `perf_event_paranoid` 0 and back, and read access to the RAPL energy
    counters, each only on the user's click, through `pkexec` with whatever
    authorization the system's polkit policy requires, reversible, with the
    security warning shown (AGENTS.md, Performance rules). Answered
    2026-12-14 and 2026-12-15 (user): menu item "Preferences…"; Precise
    clocks a remembered checkbox there; CPU power only through powercap and
    the udev rule (no perf `power` PMU); short, plain warnings; Power hidden
    on the CPU page when **no power source** can be read (with AMD sources
    from decision 39, a machine without RAPL access can still show it); the
    first version has only the CPU power row, and the hardware-counters
    row, config file and Precise clocks checkbox come later with precise
    clocks; the real power-switch test with the user's MangoHud rule moved
    aside and back. 2026-12-16 (user): CPU power's Turn Off removes the
    app's rule and takes effect after the next restart; it never changes
    live permissions back (fifth revision of the plan). The root step is
    a small compiled helper installed root-owned by the user with one root
    command, never setuid, checked by the app before every pkexec call
    (user, 2026-12-16; seventh revision). The whole app is installed
    system-wide, `/usr/local` for local builds and `/usr` for packages,
    with the helper as part of the normal install; the `~/.local` install
    is retired (user, 2026-12-16; eighth revision; six-step migration from
    `~/.local` to `/usr/local` in `docs/plans/PLAN-PREFERENCES.md` §4.0 and
    `README.md`). Status of the plan:
    see its header and `AUDIT.md`.
39. 2026-12-14: AMD CPU power beyond RAPL (user; `docs/plans/PLAN-AMD-CPU-POWER.md`).
    RAPL stays first; when it can't be read, zenergy socket energy, then the
    AMD APU's `gpu_metrics` (CPU only: direct fields, then MangoHud's "chip
    minus graphics" as a labeled estimate). zenpower and `fam15h_power` are
    left out (user). The Power tooltip names the source and field. Every
    AMD source stays labeled untested in the README until an AMD owner
    confirms it (plan section 12). Nothing tested yet; fixtures only, once
    built. Status of the plan: see its header and `AUDIT.md`.
40. 2026-12-18: Preferences gets a new look (user; `docs/plans/PLAN-PREFERENCES.md`
    §3b): cards with icons, status pills, switches and soft warning notes
    (sketch B, Breeze mockups in `build/prefs-mockups/`). Hardware counters
    moves to the CPU section with Precise clocks nested under it. Precise
    clocks is greyed, disabled and does nothing unless hardware counters
    are actually available; its saved position takes effect when it
    un-greys (user's rule). Own switch and note widgets, no new library.
41. 2026-12-18: For the source layout move alone, the user accepts
    byte equality of all four staged Release files in place of runtime
    performance measurements (#366). Compare the actual move with its
    immediate baseline using identical settings. If the comparison is
    incomplete or differs, investigate and measure as usual. Full tests
    and sanitizer checks still apply. See `docs/plans/PLAN-SOURCE-LAYOUT.md`.
42. 2026-12-20 (user, `docs/plans/PLAN-BACKGROUND-GRAPHS.md`). Record CPU,
    Memory, connected awake network adapters and every eligible GPU from
    launch, across page switches and while hidden or minimized. This
    supersedes the Network page restriction in decision 28 and the first
    visit and selected card limits in decision 35. It replaces the
    stop-on-hide rule in decision 36. Only graph readings continue while
    hidden. Never keep a device awake to fill a graph. Pausing
    GPU stops its helpers. Pausing Network stops the watcher. CPU and Memory
    Pause freeze their views and leave shared histories running. Part 1 adds
    no settings. User controls are separate work for part 2.
43. 2026-12-20, built 2026-12-21 (user, `docs/plans/PLAN-BACKGROUND-GRAPHS.md`
    section 2). Preferences > General has five switches, all on by default and
    saved: CPU, Memory, Network, GPU, and When minimized or hidden. The first
    four decide whether a graph records away from its own page, the last
    whether any graph records while the window is hidden, minimized or covered.
    What is switched off isn't read. Until the settings are loaded no graph
    counts as switched on, so nothing is read that the user turned off. A
    page's own Paused keeps its meaning.
44. 2026-12-22 (user): feature freeze. The Disk page is the last major
    feature set before it. AMD CPU power (39) and live NVIDIA readings,
    neither built, therefore wait until after the freeze unless the user
    says otherwise. Proposed for the freeze, not decided yet: settle every
    open finding from one list, measure the whole app, correct the records
    that say #439 wasn't checked by another agent (Codex verified it on
    2026-12-21), add the missing screenshots, and tag a first release.
45. 2026-12-22 (user, `docs/plans/PLAN-DISK-PAGE.md`): one Disk page after Memory
    (`Ctrl+5`; Network becomes `Ctrl+6`, GPU `Ctrl+7`), with an active time
    graph and a transfer rate graph. The switcher says "Disk 1", "Disk 2",
    with the model above the graph. Every filesystem on the disk is listed
    with its mount point and a usage bar. From drivehealth, the user's own tool:
    an "All disks" view first in the switcher, its main mount point rule,
    temperature colours from each drive's own limits, its 70, 85 and 95%
    usage colours, and short model names. Codex audited the plan and Claude
    Code builds it. All five steps are done.
46. 2026-12-25 (user): the changelog is organized like the audit and
    performance logs. `CHANGELOG.md` is a short page that is kept up to date,
    the entries are in append-only daily files in `docs/changelog/`.
47. 2026-12-25 (user): `PLAN.md` holds only what is current. The status note is
    replaced each time, the changelog keeps the history, and the notes from
    before are in `docs/STATUS-HISTORY.md`, which stays as it is.
48. 2026-12-25 (user): which desktops the app is for. KDE Plasma is the
    primary target and LXQt the secondary one. All others are not supported.
    This is a Wayland application. XWayland is the only X11 support, and full
    support for X11 sessions is never planned.
    systemd is the supported base. What is there for systems without it can be
    removed.
49. 2026-12-27 (user) approved [the fourth LXQt starts plan](docs/plans/PLAN-LXQT-STARTS.md),
    including Steam game rows during the feature freeze. Close on a game row
    only asks windows to close and never sends SIGTERM. End Task stays separate.
50. 2026-12-28 (user), during the feature freeze: Show Command Line shows all
    that was read, up to 4 KiB, instead of 512 characters (#683), and the
    filter on Processes also matches the application name (#684). Case doesn't
    matter, PIDs stay exact.
51. 2026-12-28 (user): ownership is checked once per signal batch. That a menu
    entry, start script or link in a command changes after the check and isn't
    noticed is [accepted](docs/audits/2026/12/28.md#2026-12-28-user-with-claude-code-claude-opus-56--changes-during-a-signal-batch-accepted-694-707)
    (#694, #707, both stay P1), without a promised time. Look at it again if a
    wrong process is ever ended in real use, or if the delivery changes.

52. 2026-12-29 (user, [#745](docs/audits/2026/12/29.md#2026-12-29-claude-code-claude-opus-56--the-user-accepts-two-differences-of-icon-files-745)): for icon files with a full path,
    an `icon@2x.png` with another picture but as many pixels as `icon.png` isn't
    shown, and `icon@2x.9.png` isn't looked for. Qt does both.
53. 2026-12-29 (user, [#753](docs/changelog/2026/12/29.md#2026-12-29-claude-code-claude-opus-56--the-user-accepts-that-processes-can-pause-753)): if a process is stuck on
   a drive that doesn't answer in a way that blocks reading it, Processes keeps its
   last rows and says that they aren't updating. Graphs, actions and closing go on.
   Leaving out only that process isn't worth a thread for each one.
54. 2026-12-31 (user, [#654](docs/changelog/2026/12/31.md#2026-12-31-claude-code-claude-opus-56--the-user-accepts-the-cost-of-step-3-654)): the cost of step 3 for
   drives that don't answer is accepted: up to about 0.3 ms more CPU for an update of
   Processes, about 0.5 to 1 ms until it shows, and about 0.4 MB of memory.
