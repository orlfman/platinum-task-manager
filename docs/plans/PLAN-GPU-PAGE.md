# Plan: GPU page

Started 2026-12-11 by Claude Code (Claude Opus 5.5) at the user's
request. Decision 33: the user settled every choice in section 2 the same
day. It includes a comparison with seven other monitors' GPU code
(section 4.4). Revised after Codex's audit and re-check (`AUDIT.md`
#198–#218) and the handoff review (#219–#227). Step 1 is built in
the working tree as of 2026-12-12. No UI or application caller yet.

## 1. What it shows

One **GPU** page with a switcher for the graphics cards, built like the
Network page and modeled on Windows 11's Performance > GPU page (look
only, `AGENTS.md` Legal).

First version: AMD cards on `amdgpu` in full, Intel integrated graphics
on `i915` and `xe` with what Linux gives an ordinary user. Other drivers
show the card's name and say that live readings aren't supported.

Not in this version:
- A GPU column on Applications or Processes. It needs the process walk in
  section 4.2, which costs about 9 ms here. It should get its own plan.
- Fan, clock or power controls. The page only reads.
- PCIe link speed. The card's own file can describe a link inside the
  card instead of the slot, so it needs separate checking.

## 2. The user's choices (2026-12-11, decision 33)

| # | Question | Choice |
| --- | --- | --- |
| 1 | Graphs | Three boxes: **Usage** and **Video engine** side by side on top, **Memory** across the full width below. Usage and video shared one graph at first; the user split them because the lines are hard to tell apart where they overlap. |
| 2 | When to read | Full details for the selected card on the visible page. History for all eligible cards from launch, including while hidden (decision 42, section 11). |
| 3 | Intel usage | On `i915`, use KDE's helper, which sees the whole card, and fall back to **App usage** (4.2) if it's missing or fails. The user can switch between the two in the Settings menu (3.1). On `xe`, start on App usage. Whole card is there to choose, marked as keeping the GPU awake (#198). |
| 4 | NVIDIA | Postponed to a later date (user, 2026-12-14), was last. Name only until then. Live readings through NVIDIA's NVML library, loaded only if installed. There's no NVIDIA card here to test on. |
| 5 | Place in the rail | Last, after Network, with `Ctrl+6` (`Ctrl+7` since the Disk page, decision 45). No existing shortcut moves. |

## 3. Layout

- **Rail:** a **GPU** row. Breeze has no `video-card` icon (checked:
  only `video-card-inactive`), so try `video-card`, then `video-display`,
  and check the result in Breeze, Breeze Dark and `--theme current`.
- **Switcher:** "GPU 1", "GPU 2", in the order and with the numbers
  System Information already uses (boot GPU first). Hidden with one card.
  The first card is selected at launch. The choice lasts for the window's
  life and isn't saved.
- **Header:** "GPU" on the left, the card's name on the right.
- **Usage and Video engine graphs:** two boxes side by side, the same
  size, each 2 minutes wide and 0–100%. Each has its name at the top left
  and "100%" at the top right.
  - Both use the same fill under the line as the Memory graph. Gaps stay
    empty and isolated samples appear as dots.
  - Video needs its own box: in a 4K encode on this machine the video
    engine sat at 100% while GPU usage read 9–10%.
  - Both draw the same points in time, so they line up.
  - With no source for video, its box is hidden and Usage takes the full
    width, also while the card sleeps. Until that's known, the box stays
    and shows no reading.
  - On Intel, Usage is titled App usage when it comes from the apps (3.1).
- **Memory graph:** 2 minutes, dedicated memory in use, scaled to the
  card's total. Intel integrated graphics have no total, so the graph is
  hidden there, the two boxes above take its height, and only the details
  row shows.
- **Linked hover** (user, 2026-12-11): pointing at a moment in any graph
  marks the same moment in all of them with a thin vertical line.
  - Qt shows one tooltip at a time, so a single tooltip lists the time,
    usage, video and memory. Graphs that are hidden are left out, and a
    value missing at that moment shows "—".
  - **One owner** for the page finds the sample once on the card's shared
    timeline: the nearer point where the line is joined, also across a
    quiet window, else the `nearestHistoryPoint()` rule (#239). Each graph then
    places that time using its own width. Separate lookups could pick
    different samples, and the memory graph is twice as wide (#206).
  - **The timeline holds only what the graphs show** (#216). A point is
    added when a value for a visible graph arrives, with the spacing its
    source really has (a helper line every 1 s, a scan every 2 s). A new
    memory figure on Intel, where there's no memory graph, changes the
    details only. No repeated or made-up points, and a value that wasn't
    due isn't a failed read.
  - **The lines must go when the tooltip goes.** Qt hides a tooltip after
    about 10 s without telling the graph, so the owner watches the tooltip
    itself for hiding. Qt reuses the same tooltip when another widget
    shows one, without hiding it first, so the owner also clears the lines
    when the tooltip changes hands. A late hide from an earlier tooltip is
    ignored. Also clear on leave, press, hide and destruction. No polling
    and no mouse-move handler.
  - Repaint only the strips where the line was and is now, when the sample
    or its position changes (new samples, resizing).
  - It works while Paused from the kept history. Switching cards, pages or
    the Intel source clears it.
  - The other pages' graphs keep their current hover.
- **Details,** two columns. A row the card has no source for is hidden. A
  row whose read fails stays, with "Unavailable" and a reason.

| Row | Example here |
| --- | --- |
| Usage | 5% |
| Video engine | 0% |
| Memory | 1.2 of 15.9 GB |
| Shared memory | 95 MB |
| Temperature | 37 °C |
| Hot spot | 40 °C |
| Memory temperature | 38 °C |
| Power | 30 W (limit 304 W in the tooltip) |
| GPU clock (on Intel under Usage, where Memory would be) | 116 MHz |
| Memory clock | 456 MHz |
| Fan | Stopped, or 1,193 RPM |
| Driver | amdgpu |

- **Temperature colours** follow decision 32. amdgpu gives a critical
  limit per sensor and no high limit, so high is critical − 15 °C, as the
  CPU page already derives it. Here: 95/110 °C for the GPU and hot spot,
  93/108 °C for memory.
  - Each sensor is judged on its own. With a missing, unreadable or
    too low limit (15 °C or less), use decision 32's fixed 80/95 °C and
    say "default limits". Integrated AMD graphics have no limit file
    (#218).
- **Width:** must fit the existing `W_page` with translated strings. With
  the margins and a 12 px gap, each of the two boxes is 252 px wide at the
  548 px floor and 270 px at 584 px (#207). The English headings fit. Long
  labels in the details shorten with "…", with the full text in the
  tooltip and for screen readers. Numbers never shorten.
- **Height:** check the window's minimum height with two rows of graphs
  and a sixth rail row. Opening the page must not widen the window.
- **No cards:** "No graphics cards found" and nothing else.

### 3.1 Intel usage switch in the Settings menu

User, 2026-12-11. With an Intel card selected on the GPU page, the
Settings menu has an **Intel Usage** submenu, built like Update Interval
with one item checked:
- **Whole card (KDE helper)**
- **Apps only**

Rules:
- **Hidden** on other pages, and for AMD and other cards.
- **Default** at every launch, not saved: Whole card
  on `i915`, Apps only on `xe`.
- **On `xe`,** the first item reads **Whole card (KDE helper, keeps this
  GPU awake)**. KDE's `xe` helper works, but the GPU can't sleep while it
  runs. Choosing it is the user's informed exception to 4.3 (user,
  2026-12-11). The app never starts that helper unless it was picked in
  this window, not even to test whether it works. Like the other choices,
  the pick lasts for the window's life, so it starts again on returning to
  the page or resuming.
- **No helper installed:** Whole card is greyed out, its text says why, and
  Apps only is checked. Installed means the file for that driver exists and
  can be run. The worker checks that, not the GUI thread.
- **Helper fails while running:** fall back to Apps only, caption it App
  usage, and give the reason in the tooltip. The failure is remembered
  across page visits. Only picking Whole card again retries, once.
- **Every change of source,** by the user or by falling back, starts the
  card's graphs empty, because the two sources mean different things and
  one line shouldn't mix them. Intel cards have no memory graph to keep.
- **The choice belongs to the card,** so an `i915` and an `xe` card in the
  same computer each have their own.
- **While Paused** the choice is stored, nothing is read, and the old
  readings keep their caption. It applies on resume.
- The submenu must follow the Update Interval rules for hover, keyboard,
  Escape and page switches (`AUDIT.md` #99, #126).

## 4. Data sources

Checked on 2026-12-11, kernel 7.3.8, as the user, read-only. Kernel
behavior below was read in Linux v7.3.

### 4.1 AMD (`amdgpu`)

Under the card's PCI folder, `/sys/bus/pci/devices/<address>/`. `hwmon`
channels are found by label, never by number.

| Value | File | Unit |
| --- | --- | --- |
| Usage | `gpu_busy_percent` | % |
| Video engine | `vcn_busy_percent`, else the RDNA 2 fallback below | % |
| Memory | `mem_info_vram_used`, `mem_info_vram_total` | bytes |
| Shared memory | `mem_info_gtt_used` | bytes |
| Temperatures | `tempN_input`, `tempN_crit`, labels `edge`, `junction`, `mem` | m°C, signed (#230) |
| Power | `power1_average`, else `power1_input` | µW |
| Power limit | `power1_cap`, else `power1_cap_default` if it's missing or 0 (as nvtop does), labelled "default limit" | µW |
| Clocks | `freqN_input`, labels `sclk`, `mclk` | Hz |
| Fan | `fan1_input` | RPM |
| Graphics version | `ip_discovery/die/0/GC/0/major`, `minor`, `revision`, read once | |
| Display connected | `drm/card<N>/card<N>-*/status` (4.3) | |
| Sleep settings | `power/runtime_status`, `power/control`, `power/autosuspend_delay_ms` (4.3) | ms |

**Cost, measured** (`pread` on kept-open files, thread CPU, median):

| Read | Claude | Codex |
| --- | ---: | ---: |
| `runtime_status` or `mem_info_vram_used` | 10–12 µs | 5–8 µs |
| `runtime_status` and usage | 518–544 µs | 582 µs |
| the 12 files read every tick | 558–637 µs | 622 µs |
| the same 12 and `power1_cap` | 902–977 µs | 854 µs |

The 12 are `runtime_status`, used dedicated and shared memory, usage,
video, three temperatures, power, two clocks and the fan.

Most sensor files make the driver fetch one table from the card,
busy-waiting for it, and then reuse that table for a moment
(`smu_cmn_get_metrics_table()`): 1–2 ms on this kernel, longer on kernels
with a slower timer. So:
- **Read the 12 back to back.** Splitting them up would cost more.
- **The power limit needs its own request to the card** (#204), 200–340 µs
  more. It rarely changes and only the tooltip shows it, so read it on
  page entry, resume and card change, then once a minute.
- **Use the separate files, not `gpu_metrics`.** They cost no more, are a
  stable interface, and don't need a layout per card generation.
- The cost is the driver's, not ours. Older cards use other paths and can
  cost more. Their timing is unknown.

**Power only on cards that have a `gpu_metrics` file** (#209). On older
AMD cards (Hawaii to Polaris), one power read can sleep 0.5 to 5 s inside
the driver (`smu7_get_gpu_power()`), and nothing can interrupt it.
MangoHud warns about the same files. The kernel creates `gpu_metrics` only
from graphics version 9.1 on, and those cards use other code. So check
that the file exists, without reading it. Without it, never open
`power1_average`, `power1_input` or the power limit files, and hide the
Power row. This also drops power on Vega 10, which is the safe side.

**Power limit details** (#210).
- The driver can return an empty line when the request fails. Treat empty,
  0 and unreadable the same: try `power1_cap_default`, which must be above
  0, else show no limit. Never show an old limit as current.
- A refresh that falls in a quiet window waits for the next allowed batch.

**RDNA 2 video fallback** (#205). Those cards have no
`vcn_busy_percent`. Use `average_mm_activity` from `gpu_metrics` only when
all of this holds: the file is absent, the graphics version is 10.3.0,
10.3.2, 10.3.4 or 10.3.5, the table says 120 bytes and version 1.3, and
the read returned exactly that. Denied isn't absent. There it's a whole
percent (checked in `sienna_cichlid_ppt.c`). Read it first in the batch,
because it always fetches a new table. `0xffff` means unset. Everywhere
else the unit isn't known for certain, so the video box is hidden.
**Never guess the unit from the size of the number.**

**A percentage above 100** is a failed read in every file. A read that
answers "not supported" (`EOPNOTSUPP`) means the card doesn't have that
value, the same as a missing file.

**Integrated AMD graphics:** dedicated memory is a small slice of system
memory, so Shared memory matters more there. Keep the two apart, as
Mission Center does (nvtop adds them together). The app can't
tell such graphics apart for certain without opening the card, so the
Power tooltip always says "On processors with built-in graphics, this
includes the processor" (#218). Missing sensors hide their rows.

### 4.2 Intel integrated (`i915`, `xe`)

**App usage** adds up per-app engine time from `/proc/<pid>/fdinfo`, as
htop-gpu, nvtop and Mission Center do. The whole-card counters need more
privileges than the app has.
- Count each client once, by card and `drm-client-id`, and keep its
  earlier reading under those two. Several processes can share a client,
  so it must survive the first one exiting (#215). The process ID and
  start time only guard against a reused process.
- **Usage** is render plus compute time, capped at 100%.
- **Video engine** is the average over the card's video engines, so 100%
  means all of them are busy. This machine has two, so one busy engine
  shows 50%. KDE's helper and Intel's `gputop` count the same way.
  htop-gpu, nvtop and Mission Center add the engines up instead, so they
  can show twice our number (#203). The tooltip says what it means.
- **Fields:**

  | | `i915` | `xe` |
  | --- | --- | --- |
  | Render, compute, video | `drm-engine-render`, `-compute`, `-video` (ns) | `drm-cycles-rcs`, `-ccs`, `-vcs` against the matching `drm-total-cycles-*` |
  | Engine count | `drm-engine-capacity-*`, 1 if absent | the same |
  | Memory | `drm-total-system0` | `drm-total-system` plus `drm-total-gtt` |

  Accept bytes, KiB and MiB, with overflow checks. A missing field isn't
  zero. Follow htop-gpu `342dcaf9` (`linux/IntelGPU.c`) for parsing and
  for counters that jump.
- **New clients** (2026-12-12, #249). The kernel numbers clients from one
  counter that only goes up (`drm_file.c`). A number above the highest seen
  since the last fresh start counts as new, from zero, unless its total is
  more than the GPU could have done in that time. A lower one was hidden
  before and only sets a baseline. So does a new one on xe when the last scan
  had no `drm-total-cycles-*`. htop-gpu shows no reading for new clients,
  which would leave a hole in the graph whenever an app starts.
- **Sleep on i915** (2026-12-12). Reading `fdinfo` doesn't wake it (awake
  50–59% of the time with and without reads) and the counters stand still
  while it sleeps. So the baselines are kept. This GPU wakes about every 20 s
  here, and each wake would otherwise leave a hole. `runtime_active_time`
  tells whether the GPU ran since the last scan: if it did, one scan while it
  sleeps brings the baselines up to date. If not, the interval starts again
  at that tick (#250).
- **Spacing** (#251). A scan comes about every 2 s at any interval, so the
  points carry that spacing for the hover and the on-time check.
- **Memory** is approximate, because shared buffers can count twice.
- **Clock:** `gt/gt0/rps_act_freq_mhz` on i915, `tile0/gt0/freq0/act_freq` on
  xe. The actual clock reads 0 whenever the graphics part naps, which during
  a light video is most of the time (#259). On a 0, read the requested clock
  next to it (`rps_cur_freq_mhz`, `cur_freq`) and show that. If both are 0,
  it's idle and shows 0 MHz. The kernel's own i915 counter falls back the
  same way (`i915_pmu.c`). On i915 it's one quick read, so it follows the
  Update Interval with both sources (user, 2026-12-13). On xe with Apps only
  it's read together with a scan.
- **Temperature, power, fan:** hidden. This iGPU has no sensors, and the
  CPU package's readings aren't the GPU's.

**What it misses:** processes we can't read, such as `kwin_wayland`
(confirmed here), and clients that start and end between two scans.

**Scanning** (#202). A full walk costs 9.0–9.4 ms here (86–100 processes,
3,300–3,900 open files).
- The first draft skipped processes whose open-file count hadn't changed.
  That can miss a whole workload: replacing one file with another leaves
  the count the same (reproduced here). **Dropped.**
- **Apps only:** a full walk for every reading, at most every 2 s. With a
  0.5 or 1 s interval, these readings still change every 2 s. Divide by
  the time between the two walks, not the interval. Never catch up on
  missed walks.
- **Whole card:** the walk is only needed for Memory, so run it every
  10 s. The tooltip says so.
- Look only at links to the selected card's own nodes under `/dev/dri/`,
  and check the link **before** reading its `fdinfo`, because on xe that
  read can wake the card. Then check the driver, card address and client
  in the text, and drop anything that doesn't match. A file can still be
  replaced between the two, so in a rare case the read could reach another
  card. Known limit.
- Check for cancellation between files as well as processes, and before
  each `fdinfo` read. A walk that was cut short gives no reading and
  changes no baselines.

### 4.3 Sleeping cards

A task manager must not wake a card, **or keep it awake**. These are
separate problems:

- **Waking.** amdgpu's sensor files refuse while the card sleeps
  (`pm_runtime_get_if_active()`), but xe's clock and app-usage reads wake
  it. So read `power/runtime_status` first on every tick:

  | Status | What to do |
  | --- | --- |
  | `active` | Read. |
  | `unsupported`, or no such file on a card that's still there | Read. The card can't sleep right now. |
  | `suspended`, `suspending`, `resuming` | Read nothing else. Plot 0% and show "Asleep". Start all baselines again afterwards. App usage on `i915` is the exception (4.2). |
  | `error`, anything unknown, denied, cut off, or an old file handle failing | Read nothing else. "Unavailable" with the reason. |

  **A card can fall asleep between the status check and the reads.** amdgpu
  can refuse with either `EPERM` or `EBUSY` (#221, #226). The latter
  can also mean a reset. Recheck status once after either error and
  apply the table above. If awake, fail only the affected values.
  See [Linux v7.3 access checks](https://github.com/torvalds/linux/blob/v7.3/drivers/gpu/drm/amd/pm/amdgpu_pm.c#L141-L199).

  **Asleep** means usage is 0%. Every other value has no reading, and the
  old ones aren't shown. **Video depends on what's known about this card**
  (#228), remembered until the card is replaced:
  - it gave a video reading before: 0%;
  - it was found to have no video source while awake: still "not there";
  - not known yet, or it only ever failed: no reading.

  Don't read or look for anything extra while it sleeps. A file that
  exists doesn't prove that the card can supply the value.

  After waking, or after the
  computer was suspended, the low count starts over and the power limit is
  due (#222).

  On xe, check it again right before the clock and the `fdinfo` reads.
  The card can still fall asleep between that check and the read, and
  nothing in Linux closes that gap. The cost would be one brief wake. The
  alternative is no readings on xe at all, so this follows `AGENTS.md`
  (check first) and htop-gpu.
- **Keeping awake.** Each amdgpu sensor read of an awake card restarts its
  sleep timer, 5 s by default (`pm_runtime_put_autosuspend()`). At a 2 s
  update a laptop's second GPU would never sleep while the page is open.
  So some cards get **quiet windows** with only `runtime_status` read.
  Which ones (#211):

  | Card | Quiet windows |
  | --- | --- |
  | `amdgpu` with a display connected | None. The card can't sleep then. |
  | `amdgpu`, `control` is `on`, or the status is `unsupported` or missing | None. |
  | `amdgpu`, otherwise (`auto`, or `control` can't be read) | By the rules below. |
  | `i915` | None. Its clock, `fdinfo` and helper don't hold it awake. |
  | `xe`, Apps only | One between any two sets of reads. |
  | `xe`, Whole card | None. The user accepted that (3.1). |

  - **Connected displays** (#219). The driver refuses to sleep while any
    display is connected to the card
    (`amdgpu_runtime_idle_check_display()`), and it turns `auto` on by
    default for most cards. So without this rule, an ordinary desktop with
    one AMD card would update every 6 s or so while idle, for nothing. Read
    the connectors' `status` when a window is about to start. It comes from
    memory, about 0.2 µs each, and doesn't touch the card. `connected` on
    any of them means no window.
  - **Length:** `autosuspend_delay_ms` plus a quarter plus 50 ms, counted
    from the end of the last read, failed or not. The kernel may fire the
    timer a quarter late. This is htop-gpu's formula (its finding 28), so
    6.3 s for AMD's default. If the delay can't be read, use the driver's
    default: 5 s for `amdgpu`, 1 s for `xe` (#252). A negative delay means the card never sleeps, so no windows.
  - **A low reading** is usage **and** video at 5% or less, both freshly
    read. A card without a video source counts on usage alone. A failed
    read isn't low.
  - **When (AMD):** after three low readings in a row. If the card is still
    awake afterwards, read once. If that's low too, the next window starts
    right away. Anything else starts the count again.
  - **At least once every 2 minutes** whatever the usage, because some
    cards report a high number while idle (#199). This clock runs on its
    own, through failed reads and page changes.
  - **Time without reads counts.** If nothing was read for at least a
    window's length, because the page was closed or the card slept, the
    card has had its chance. The low count and the 2 minutes start over
    (#222).
  - Example at a 2 s update: low at 0, 2 and 4 s, then nothing until the
    first tick after 10.3 s, which is 12 s.
  - **A window beats everything else:** looking up files again, retries,
    the power limit, returning to the page and resuming all wait for it.
    Checking the status never extends it.
  - **Real sleep ends the window** (#229). `suspended` or `resuming` proves
    that the card slept, so the window has done its job. The next awake
    tick reads at once, with the low count, the 2 minutes and the power
    limit starting over. `suspending` and an unreadable status prove
    nothing: the window keeps running, and the values saved before it stay
    available, so a tick after that shows them as kept instead of blank.
  - **Suspending the computer ends the window too** (#232). The window's
    clock stops while the computer sleeps, so without this the page could
    show readings from hours ago. Start over as after real sleep.
  - **Known and accepted** (#235): after two long breaks, the longer one
    first, the 2-minute pause can come early. It costs one 6 s pause.
  - Details keep their last values. The graph joins the real readings on
    each side, unless the card slept, a read failed or the page was left.
    It never invents points in between.
  - A window only gives the card a chance to sleep. Other programs and the
    driver can still keep it awake.
- **Never open `/dev/dri`.** Every amdgpu request through it wakes the
  card first (`amdgpu_drm_ioctl()` calls `pm_runtime_get_sync()`).
- This card never sleeps (`control` is `on`), so the AMD rule can only be
  tested with fixtures here. The thresholds are a first guess to check on
  a real laptop. The Intel GPU does sleep and gets a live test.

### 4.4 How other monitors do it

Read on 2026-12-11 at the versions in section 10.

| Monitor | AMD | Intel |
| --- | --- | --- |
| **Mission Center** | Uses nvtop's code. Encode and decode come from per-app counters. | Uses nvtop's code. Refreshes the per-app part every third update because it's "very expensive". |
| **nvtop** | Asks the driver through `/dev/dri`; fan and power limit from hwmon. | Sums render and compute time over the apps it can read. Clock, and hwmon sensors on cards that have them. |
| **KDE System Monitor** | `gpu_busy_percent`, `mem_info_vram_used`, and hwmon. No video engine. | A helper with the `CAP_PERFMON` privilege reads whole-card counters. Usage is the render engine only; video is separate. |
| **Resources** | The same files as KDE, plus per-app video. Usage is the larger of the card's figure and the apps' sum. | Per-app counters only. |
| **btop** | AMD's ROCm library if installed, else the same files. | Whole-card counters, only after the user grants btop extra privileges. Usage is the busiest engine, video included. |
| **MangoHud** | `gpu_metrics`, else the separate files. | Per-app counters for the game it runs in. |
| **amdgpu_top** | `gpu_metrics` and `/dev/dri`. Checks `runtime_status` first and backs off on an idle card. | None. |

What that means here:
- **AMD:** the plan's files are the ones KDE, Resources and btop use.
  `vcn_busy_percent` adds a whole-card video figure. Mission Center, nvtop
  and Resources show only video use by apps they can read.
  Ours reads a little higher than theirs. Measured 2026-12-12 on the
  RX 9070 XT, decoding one video: the card's figure vs the app's engine time
  was 6.2 vs 4.1% at 1080p24, 6.4 vs 3.9% at 1080p30, 13.5 vs 8.5% at
  1080p60, 23.9 vs 13.6% at 1080p120, 34.2 vs 29.2% at 4K60. The gap is
  about 0.85 ms per frame at every size, so it isn't a sampling effect.
- **Sleeping cards:** of the seven, only amdgpu_top checks
  `runtime_status`. The plan does it for every card.
- **Intel:** there are only two ways, per-app counters or a privileged
  helper. "Usage" also means something different in each tool, so our
  number won't match all of them. Render plus compute matches nvtop and
  Mission Center.

### 4.5 KDE's Intel helper

`ksystemstats_intel_helper` is installed here and works as an ordinary
user. It counts KWin, which the per-app way can't. Running it is fine
(user, 2026-12-11). Shipping our own privileged helper would break the
rule in `AGENTS.md`.
- **It's normally already there.** The app requires LibTaskManager from
  `plasma-workspace`, and on Arch that package depends on `ksystemstats`.
  Look for it in the few system folders distributions use, with a CMake
  option for others, as an absolute path and without a shell. Our own
  install prefix says nothing about KDE's. It stays optional at run time.
- **`xe` has its own helper,** `ksystemstats_xe_helper`, with a different
  output. It's used only when the user picks it (3.1). The `xe` driver
  keeps the GPU powered for as long as a counter is open
  (`xe_pmu.c`, #198), so it can't sleep until the helper stops. That's
  from the source. It hasn't been run here.

**Sleep, measured here** (the GPU's own awake and asleep time):

| Test | Without | With the helper |
| --- | --- | --- |
| Claude: four 28 s runs each, helper started every time | awake 44–50% | awake 61–64% |
| Claude: 60 s stretches, helper already running | awake 49% and 55% | awake 48% and 54% |
| Codex: first 16 s after waking | awake 12.3 s | awake 11.4 s |
| Codex: the next 45 s | awake 24.0 s | awake 24.1 s |

In the first test the helper looked costly to start. Codex repeated it
with every run starting from the same point, right after the GPU woke by
itself, and found no extra awake time, at the start or later (#217). My
28 s runs didn't control for that, so they don't show a startup cost.

**So the helper lets this GPU sleep.** Start it when the GPU is awake and
leave it running through sleep. Each tick that finds the GPU asleep makes the
newest line the baseline. Its time keeps running during sleep and its totals
stand still (60 lines, 30 of them asleep, 2026-12-13), so the first reading
after waking is right and leaves no hole. A small cost can't be ruled out, and
it still wakes the CPU once a second: 7 ms of CPU in 60 s.

**On `xe`,** also start it only when the GPU is already awake. If the GPU
is asleep, show "Asleep" and wait until something else wakes it. From then
on the helper holds it awake until it's stopped: by leaving the page,
hiding, pausing, or picking Apps only. While it runs, the sleep rules
in 4.3 have nothing to protect, so the clock and memory can be read
normally.

**Output on `i915`.** Always pass the card's PCI address. One line a second:
`time|Frequency|n|Interrupts|n|Render|n|Copy|n|Video|n|Enhance|n`.
- `time`, `Render` and `Video` are **running totals in nanoseconds**, not
  percentages. Usage is 100 × change in Render ÷ change in `time`, and the
  same for Video. Both are already averaged over the engines of their
  kind. Compute is left out.
- The first line is only a baseline. After that, a point is added only
  when a new line has arrived, so a 0.5 s interval updates once a second.
  At 2 and 5 s, use the totals over the whole interval.
- Read fields by name. `time`, `Render` and `Video` must be there.
  `Frequency` and `Interrupts` are optional (#213).
- Unchanged time, totals going back, a missing or repeated name, or a
  number that doesn't fit is a failed line. Three in a row is a failure.
- It prints 0 for engines it couldn't open, and can't say so. Whether the
  card has video engines at all is already known from its `engine` folder
  (4.2). One that didn't open still counts as 0. Known limit.
- It always warns about `ccs0-busy` on its error output here. Send that
  output to `/dev/null`.
- `Frequency` is a running total here too. It isn't used. The clock comes
  from 4.2.

**Output on `xe`.** Always pass the card's PCI address here too. The first
line is empty, then one line a second:
`|Frequency|n|Render|n|Video|n`.
- Every line starts with `|`, so splitting gives an empty first piece.
  Drop it, and the rest must be pairs (#212). The empty first line isn't a
  failure.
- There's no time at the start, and `Render` and `Video` are **already
  percentages**, whole numbers averaged over the engines of their kind.
  Never take differences of them.
- A name is left out when the helper has no reading for it. That's a
  missing value, not 0. A line without `Render` gives no usage point, but its
  `Video` counts. Three in a row is a failure (#261).
- `Render` or `Video` over 100, a repeated name or a missing half of a pair
  is a failed line. `Frequency` is in MHz, so it's normally over 100.
- At 2 and 5 s, use the average of the lines received in the interval,
  separately for each name. Each line counts once.
- Compute is left out here too.

The two formats get separate parsers, picked by the card's driver and
never guessed from the text.

**Running it** (#201).
- One owner per card on the GUI thread with a `QProcess`. The sampling tasks run on
  changing threads without an event loop, so they can't own it. The owner
  only reads the pipe. For i915 it keeps the newest totals, for xe a sum
  and a count per name. Unfinished lines have a size limit.
- **Read only when a GPU reading is due** (#426). The helper writes to a pipe
  of our own, and `totals()` empties it without blocking just before the
  sample is dispatched. `QProcess` would wake the app for every line. One
  call takes 64 KiB at most, the rest waits for the next one. Without a
  reader the helper waits once the pipe is full, after about ten minutes.
- **Starting:** the worker reads `runtime_status` once more as the last
  thing before asking for a start, and the owner drops the request if the
  card, source or visit has changed since. A start that's waiting for the
  GPU to wake is cancelled by anything that would stop the helper.
- Each start gets a number. Output from an earlier start, card or source
  is dropped.
- **Failed** if there's no first line within 5 s, no new line for 5 s, or
  it exits. Then fall back (3.1). It was 3 s at first, but a busy computer
  shouldn't cost the source for good. When the time is up, allow one more
  second and read again, in case the app and the helper were both stopped
  for a while (#260, #426). An exit is noticed at once. Bad output and
  silence are noticed at a reading. The limit there is 4.2 s plus the extra
  second, so that at the 5 s rate one missed reading is enough. Those readings
  are 4.5 to 6 s apart, depending on the open page (#427). Silence takes
  7 to 9 s at the 2 s rate and at most about 13 s at 5 s. The failure is
  reported after the sample is dispatched, never from inside `totals()`.
- **Stop** on GPU Pause, a change to Apps only or quit, even during
  startup, and close the pipe. Switching pages or cards, hiding and
  minimizing stop a helper only if its card cannot continue recording
  (section 11). Ask it to end and kill it after 1 s. An intentional stop is never a failure. Never
  touch any process but our own child.
- **Never block on it** (#214). Deleting a running `QProcess` waits for it,
  so keep the object until it reports that it has ended. It normally ends
  0.6 ms after being asked. On quit the window is already gone, so wait at
  most 1 s, kill it, and wait at most 1 s more, for all that haven't ended
  yet together (#260).
- **If the app crashes,** the helper ends when it next writes, because the
  pipe is closed. Set `QProcess`'s `ResetSignalHandlers` flag, since an
  inherited signal mask can prevent that. A helper that has stalled and
  never writes again would stay.

The caption says **Usage** with the helper and **App usage** without.

## 5. Sampling

- `gpudata.{h,cpp}`: a worker-owned `GpuCollector` with kept-open files,
  a fixture root, and no allocations on steady ticks. The helper's owner
  is separate (4.5).
- **Cards** are the ones System Information already found at startup
  (`MachineInfo::gpus`), in the same order. No second search.
  - Each gets an internal number. A card without a PCI address shows its
    name only, and two of them are never mixed up (#208).
  - Before reading, resolve `cardN`, `hwmonN` and the sensor labels from
    the PCI address, on the worker and after the sleep check.
  - **One failed file affects only its own value** (#210). Each value has
    its own state (fine, not there, failed and why). Reopen that file on a
    later tick, and break only its own graph line. A fan that always fails
    must not disturb the other values or cause a new lookup every tick.
  - **The whole card starts over** only when it's confirmed gone or
    replaced: the PCI device, its driver link or its node no longer match
    what was resolved. Check that on page entry, when files fail, and when
    the sleep status changes, because a card that lost its driver can
    report `suspended` (#225). Check again on repeated sleeping states
    too (#227), using only metadata for the PCI directory, driver link
    and DRM node. A replacement can have the same address, driver and numbers, so compare
    the folder's own identity too.
  - A result for a card, source or visit that's no longer current is
    dropped, also after switching away and back.
- **Step 1 contract for the page.** Keep one collector for the window.
  Call `sample(index, entering, stop)` for the selected inventory index,
  setting `entering` on entry, resume or card change. Copy the result
  before another publication. A null pointer publishes nothing. A
  generation change invalidates the old card's history. Visit identity
  remains the caller's responsibility. Use `time.boottime` for history,
  `crossedSuspend` for a gap and only `Fresh` graph fields for points.
  `Kept` is a quiet-window detail with the original `at` timestamp.
  The two metadata fields, total memory and power limit, also retain
  their acquisition times on active ticks when no refresh was due.
  Check the card state before reading fields. Asleep explicitly gives
  zero usage and video. An unavailable status hides every value.
  Under i915 and xe an active result carries no live readings yet.
- `collect()` takes `/proc/stat` first, then the GPU, then
  `/proc/meminfo`, so the CPU and Memory graphs keep filling as on the
  Network page. The Applications walk stays paused.
- One `HistoryRing` per card, with usage, video and memory as separate
  optional values and breaks. A new source clears the card's ring.
  A stop, suspend or failed read breaks the line. Section 11 defines
  when recording continues. Quiet windows follow section 4.3.
- Intel's first tick only sets the baseline and shows "—". AMD shows
  values at once.
- Update Interval starts at the saved General default (initially 2 s).
  Page overrides (0.5, 1, 2, 5 s or Paused) are temporary, with
  Network's pause and resume rules. Generalize the page checks from three
  pausable pages to four.
- Before the first visit, only the graph work in section 11 runs.
  Apps only never scans in the background.

## 6. Steps

Each step is audited and measured before the next.

1. **AMD data layer:** `GpuCollector`, sleep rules, fixture tests,
   `ptm-gpu-sample-bench`. No UI.
2. **The page:** rail row, `Ctrl+6`, switcher, graphs, details, history,
   mockup tool, and screenshots in Breeze Light, Breeze Dark and the
   user's theme at 100% and 150%.
3. **Update Interval** for the page.
4. **Intel,** in two parts. **4a:** the `fdinfo` reader on i915 and xe, shown
   on the page as App usage (`docs/handoffs/HANDOFF-GPU-STEP4A.md`). **4b:** KDE's
   helpers, the Intel Usage switch (3.1) and the clock fix (#259)
   (`docs/handoffs/HANDOFF-GPU-STEP4B.md`).
5. **NVIDIA through NVML:** postponed to a later date (user, 2026-12-14).
   Steps 1 to 4 are done. Don't start this one until the user asks.

After step 2 the Intel card shows its name, "Asleep" or awake, and that
live readings aren't supported yet.

## 7. Tests

- **AMD fixtures:** this card; RDNA 2 without `vcn_busy_percent`; an
  integrated GPU with no fan, hot spot or memory clock; `power1_input`
  only; missing limits and a default limit; garbage, empty and denied
  files; a file that fails and recovers; 101% and, for the fallback, 0,
  50, 100, 101, 10,000, `0xffff`, a short table and another version with
  the same size.
- **Old AMD cards:** no `gpu_metrics` file, with a check that no power file
  is ever opened, and a file that takes seconds, to measure the wait on
  leaving the page and quitting.
- **Failures:** a fan that never reads, a power limit that's empty or fails
  at the one-minute mark, and recovery. Healthy values and all three
  graphs must carry on.
- **Identity:** renumbered `cardN` and `hwmonN`, a card removed or replaced
  while selected and during a scan, two cards without a PCI address, and
  switching away and back with a result still on its way.
- **Sleep:** every row of the status table, with a check that no other file
  is opened while asleep; a status that changes during a walk; quiet
  windows with a fake clock at 0, 250, 1,000, 5,000 and 10,000 ms, and
  with a negative, missing, denied and oversized delay; 5% and 6%; usage
  low with video at 100%; failed video; an interrupted count; a power limit
  coming due inside a window; a card stuck at a high usage; leaving and
  returning inside a window; real sleep inside a window; the AMD rules not
  applying to i915; a display connected, unplugged and plugged in again;
  a card that falls asleep between the status check and the reads.
- **Intel fixtures:** one client open in several processes, exits, reused
  IDs, one and both of two video engines busy, a missing field, units,
  unreadable processes, a file replaced with the count unchanged, a client
  that lives between two scans, a client shared by two processes when the
  first one exits, a process with thousands of files, a walk cut short,
  mixed AMD and Intel clients.
- **Helper and switch:** a fake helper that is missing, denied, silent,
  garbled, stalled, floods without a line end, sends half lines, ignores
  the request to end, or exits early. Check each card against section 11
  after switching, leaving the page, hiding and pausing. Check quit and
  crash cleanup even during startup, late output after returning, a failure
  remembered across visits; the submenu hidden for AMD; on xe, Apps only
  at launch, no helper started until it's picked, and none started while
  the GPU is asleep; switching while Paused and during a read; the
  graph reset.
- **Linked hover:** the same sample marked in every graph, missing values
  in only one of them, a hidden graph, both edges, new samples arriving
  under the pointer, a full ring, 0.5 s spacing, the tooltip timing out
  with a still pointer, another widget taking the tooltip, a memory-only
  update on Intel, Paused, 150%
  scale, and clearing on every switch.
- **Page:** zero, one, two and five cards; switching while Paused; long
  translated names; language, font and palette changes.
- **Helper output:** real and made-up lines for both formats, an xe line
  fed to the i915 parser and the other way round, an empty first line,
  missing names, `Frequency` over 100, several lines at once, and the
  right folder with two Intel cards.
- **Live on xe: done 2026-12-24** (user, kernel 7.4.0-3,
  [measured](../PERFORMANCE.md#2026-12-24-claude-code-claude-opus-56--first-live-run-on-intels-xe-driver)).
  One boot of the test machine on the `xe` driver, as htop-gpu did on
  2026-11-19. Both sources work. Apps only lets the GPU sleep, Whole card
  keeps it awake as its menu entry says, and it sleeps again after the
  helper stops. During a film, App usage and Video engine matched the
  kernel's counters, and Whole card's usage fit its render counter. One
  short run each. Not covered: Whole card's video figure, clock and memory
  on the page, other intervals, and the app's own cost on xe.
- **Live, side by side:** amdgpu_top 0.11.5, nvtop 3.4.0, MangoHud 0.8.4,
  Mission Center 1.2.0 and KDE System Monitor 6.8.4, idle and during a GPU
  and a video load. For Intel, also compare with KDE's helper to see how
  much App usage misses.
- **Live sleep test:** how long the Intel GPU sleeps with the page open
  against closed. Close Steam first, because it draws on the Intel GPU here
  and keeps it awake, and the other monitors, since some of them wake
  cards.

## 8. Cost to expect

Paired Release runs as for Network. Measure every interval, Paused,
hidden, page switches, first open, painting three graphs, moving the
linked hover, RSS and PSS.
- **AMD selected:** about 0.6 ms per tick on the worker. That's 0.03% of
  one core at 2 s and 0.12% at 0.5 s, plus painting and the power limit
  once a minute. For comparison, the whole app on CPU Total measured about
  0.047% at 2 s.
- **Intel, Whole card:** a 9 ms walk every 10 s, about 0.1% of one core,
  plus the helper, which used 0.02%.
- **Intel, Apps only:** a 9 ms walk every 2 s, about 0.5% of one core. This
  is the price of missing fewer apps. It's real work, not waste, and the
  Applications page uses about 2.4% for its own walk.
- **Other pages:** no change.

Count the helper's CPU, memory and wakeups with the app's. These are
estimates from the single reads above, not app measurements.

## 9. Known limits

- AMD's usage is the card's own short average at the moment of the read,
  so a burst between two ticks can be missed.
- Only an RX 9070 XT and an Arrow Lake iGPU are here. Everything else
  rests on kernel source, fixtures and the reference projects.
- App usage and Intel memory leave out programs we can't read, including
  the desktop, and programs that start and end between two scans. Whole
  card leaves out compute.
- App usage can count an older client too high once, when it was unreadable
  before and then becomes readable (#249).
- On xe, a reading can rarely wake a card that fell asleep a moment before
  (4.3).
- With the driver option `runpm=-2`, an AMD card can sleep with a display
  connected. The page would keep it awake while it's open.
- AMD cards without a `gpu_metrics` file (before graphics version 9.1) show
  no power.
- AMD cards without `vcn_busy_percent`, other than RDNA 2, show no video
  engine.
- nvtop's authors note that some integrated AMD graphics report 100% while
  apps use little. We'd show the card's figure, and can't test it here.
- Intel Arc cards get the same readings as integrated graphics. Their
  temperature, fan, power and dedicated memory are left out for now:
  nvtop and KDE read them, but the hwmon reads wake the card, and there's
  none to test.
- `nouveau` and other drivers show a name only.
- A card plugged in while the app runs appears after a restart, as in
  System Information.

## 10. References

- Linux v7.3: `amdgpu_pm.c`, `swsmu/smu_cmn.c`, `amdgpu_vram_mgr.c`,
  `i915/gt/intel_rps.c`, `i915/i915_hwmon.c`, `xe/xe_gt_freq.c`,
  `xe/xe_drm_client.c`, `include/linux/pm_runtime.h`,
  `Documentation/gpu/drm-usage-stats.rst`.
- htop-gpu `342dcaf9`: `linux/AMDGPU.c`, `linux/IntelGPU.c`,
  `PLAN-AMD-DGPU.md`, `PLAN-AMD-AGNOSTIC.md`, `PLAN-INTEL-IGPU.md`.
- Linux v7.3 `amdgpu_drv.c` (`amdgpu_drm_ioctl()`); v6.1 and v6.2
  `fs/proc/fd.c` (the open-file count, no longer used).
- Mission Center v1.2.0 (`193e372`) with its backend magpie (`a5272b3c`,
  `platform-linux/src/gpus/`), which builds nvtop `3d4a953d`.
- nvtop 3.4.0 (`fbe1027`): `extract_gpuinfo_amdgpu.c`,
  `extract_gpuinfo_intel.c`, `extract_gpuinfo.c`.
- ksystemstats v6.8.4 (`a22dd38`), `plugins/gpu/`.
- Resources `45b4c12` (2026-05-12), `src/utils/gpu/` and
  `lib/process_data/`.
- btop v1.4.8 (`cf1da59`), `src/linux/btop_collect.cpp`.
- MangoHud v0.8.4 (`992103e`), `src/amdgpu.cpp`, `src/gpu_fdinfo.cpp`.
- amdgpu_top v0.11.5 (`2dd52ab`), `crates/libamdgpu_top/src/app.rs`.
- Intel's `intel_gpu_top` and `gputop`, igt-gpu-tools `f1f2f342`, read by
  Codex (`AUDIT.md`). Both average over the engines of a kind.
- Linux v7.3 `xe/xe_pmu.c`, `i915/i915_pmu.c`,
  `drivers/base/power/runtime.c`, `swsmu/amdgpu_smu.c`,
  `smu11/sienna_cichlid_ppt.c`, `powerplay/hwmgr/smu7_hwmgr.c`.
- Qt 6.12.1 `qprocess.cpp`, `qprocess_unix.cpp`, `qtooltip.cpp`.
- NVIDIA, for step 5: nvtop and btop use NVML. KDE runs `nvidia-smi`.

## 11. History on other pages

Decision 42 (user, 2026-12-20) extends decision 35. After the first page
result and settings load, every eligible GPU records, including while the
window is hidden or minimized. No first visit is needed. The GPU page
remains lazy. See `PLAN-BACKGROUND-GRAPHS.md` §§3.4–3.5.

| Card | On other pages |
| --- | --- |
| `amdgpu` that can't sleep anyway (4.3: a connected display, `control` `on`, status `unsupported` or missing) | Recorded |
| `amdgpu` that could sleep, or is asleep | Not recorded. Reading it all day would take away its chances to sleep. |
| `i915` on Whole card | Recorded with the KDE helper. Do not start it on a sleeping card. |
| Any Intel card on Apps only | Not recorded. The search through all apps costs about 0.33% of one core. |
| `xe` | Not recorded. Whole card keeps it awake, Apps only is too expensive. |

- The visible GPU page reads full details for the selected card. Other
  eligible cards share one history task after the foreground result.
  With another page shown or the window hidden, the batch covers all
  eligible cards. It checks for cancellation between cards. Each card
  has its own source, helper, visit counter, last start and history.
- Read graph data only. Keep VRAM capacity and missing-engine flags so
  the graphs have the correct scale and layout on first visit. No
  temperature, power, clock, fan or per-process scan in the history task.
- Use the GPU interval with the current page cadence. A regular tick
  at the same or a slower cadence is always due. Otherwise, including
  after a seed, wait for 85% of the card's interval. A quick return
  refreshes details without advancing the i915 baseline. A gap over
  2.25 times the longest applicable interval, suspend or interrupted
  recording breaks the line. Switching cards alone leaves no gap for
  a card that keeps recording.
- Each i915 card defaults to Whole card when the helper is installed.
  Show zero usage while asleep. If the helper is unavailable, Apps only
  waits until the card is shown. Never start Xe's helper in the background.
  Stop it on leaving the card. A helper failure affects only its card.
- GPU Paused stops all GPU readings and helpers. Other pages can be
  paused without stopping GPU history. Closing stops recording. Hidden
  ticks settle to 2 s, with longer GPU intervals still respected.
- See `PERFORMANCE.md` for paired runs and the limits of the hardware
  checks. The original RX 9070 XT measurement on 2026-12-14 was
  0.55–0.70 ms per reading of graph values.
