# Plan: Network page

Started 2026-12-08 by Claude Code (Claude Opus 5.5) at the user's
request: a Network page modeled on Windows 11's Performance > Ethernet
and Wi-Fi pages (look only, `AGENTS.md` Legal). Decision 28. Revised the
same day after Gemini's audit (`AUDIT.md` #136–#142), with the user's
call on sampling (choice 7). Step 1 is built in the working tree.
The GPU page comes after Network.

## 1. What Windows 11 shows, and what we show

Windows gives each adapter its own sidebar entry, with a throughput
graph (receive and send) and a details block: adapter name, connection
type, IPv4 and IPv6 addresses, and, for Wi-Fi, the network name (SSID)
and signal strength.

We show the same on **one Network page** with an adapter switcher
(section 2), plus link speed or Wi-Fi link rate, band, and totals sent
and received.

We **don't** show:
- **Hardware addresses** of any kind: the adapter's MAC, the access
  point's BSSID or MLD address, or anything derived from one (section 4).
- **Public addresses.** Nothing looks up the public IP. Globally routable
  addresses are hidden (section 4).
- **Virtual adapters:** loopback, VPN tunnels, container bridges,
  `veth` and the like. VPN traffic still shows, because it flows through
  the physical adapter.
- **A per-app Network column.** Linux can't attribute traffic to apps
  accurately without root or kernel tracing.

## 2. Layout

- **Sidebar:** a **Network** row after Memory, with `Ctrl+4`.
  - Icon: `network-wired` through `RailIconEngine` (#119), with a
    fallback like the other rows. Check it in Breeze, Breeze Dark and
    `--theme current`.
  - The existing order and shortcuts stay.
- **Adapter switcher** at the top of the page.
  - **Order:** Ethernet before Wi-Fi, then by interface name in natural
    order.
  - **Labels:** "Ethernet" and "Wi-Fi", numbered in that order only when
    there are two of a kind ("Ethernet 2").
  - **Default selection:**
    1. the adapter carrying the default route with the lowest metric
       (section 4);
    2. else the first connected adapter in switcher order;
    3. else the first adapter.

    Live: both connected, Ethernet metric 100 and Wi-Fi 600, so Ethernet.
  - The choice lasts for the window's life and isn't saved.
  - A disconnected adapter is listed and marked "Not connected".
  - If the selected adapter is removed, select by the same rule.
  - With no physical adapters, the page shows "No network adapters"
    and nothing else.
- **Header:** the kind ("Ethernet" or "Wi-Fi") on the left, and the
  adapter's model name on the right, like the CPU and Memory pages.
  Model names follow section 4's naming rules. With no safe name, the
  right side stays empty.
- **Graph:** throughput over 2 minutes:
  - Receive is a solid line and Send a dashed one, in the CPU and Memory
    graphs' accent families.
  - **Fills (user, 2026-12-16):** both lines are filled down to the
    bottom like the CPU, Memory and GPU graphs, because Send carries the
    most traffic on some machines (uploads, seeding, backups, servers)
    and the graph shouldn't favour either direction. Receive uses
    `QPalette::Highlight`, Send the accent's second colour
    (`graphcolors_p.h`, the same rule as the CPU page's E-cores, so it
    follows any accent and turns grey accents by lightness). Both fills
    are alpha 40, light enough that the overlap shows both; both fills
    are drawn before both lines, so neither hides the other's line. Send
    keeps its dash, so the two stay apart for colour-blind users and
    when the two colours come out close. Costs in `docs/PERFORMANCE.md`
    (2026-12-16) and #343.
  - **Legend marks (user, 2026-12-16):** a 6 px bar beside the Receive
    and Send readouts, spanning each caption and its value, like the
    solid and dotted bars Windows Task Manager puts beside its readouts:
    the series' line (2 px, Receive solid, Send dashed) on the leading
    edge and a strip of its fill. Same colours as the graph from one
    helper (`seriesColors()`, Active group, #344). The marks sit in
    their own grid columns, so Received and Sent stay aligned under
    Receive and Send. Mirrored for right-to-left layouts.
  - Hover shows time, receive and send (`graphhover_p.h`).
  - **Scale:** the ceiling is the next value on a 1, 2, 5 × 10ⁿ ladder
    above the larger of the two lines' maximum **within the visible 2
    minutes**, never below **100 Kbps**. It drops again when the peak
    scrolls out. The ceiling is labelled at the top right.
- **Details**, in the CPU and Memory pages' two-column style:
  - **Receive** and **Send**: current rate.
  - **Received** and **Sent**: totals. The tooltip says "since the
    adapter was set up (at boot, when it was plugged in, or when its
    driver loaded)". Linux can't tell these apart.
  - **Link speed** (Ethernet) or **Link rate** (Wi-Fi). Wi-Fi shows
    receive and transmit, receive first, each with its own unit:
    "5.2 / 1.2 Gbps", "1.2 Gbps / 433 Mbps". The tooltip names them.
    When only one direction is known, only that one shows.
  - **Connection type:** "Ethernet", or the Wi-Fi generation
    (section 4).
  - **IPv4 address** and **IPv6 address.** Any further qualifying
    addresses go in the tooltip.
  - **Network name**, **Signal strength** and **Band**, Wi-Fi only.
  - Rows without a value are hidden, as on the Memory page.
- **Units:**
  - **Rates:** bits per second, "Kbps", "Mbps", "Gbps". One decimal
    below 10, none from 10 up. Below 1 Kbps shows as "0 Kbps", and an
    exact zero as "0 Kbps".
  - **Totals:** the app's byte units, one decimal (decision 26).
    `readableSize()` gains TB, and takes bytes rather than KiB for
    these.
- **Width:** the page must fit `W_page` (584 px Platinum, 548 px floor)
  with three or more switcher items and translated strings.
- **Settings:** the Update Interval submenu shows on Network with its
  own temporary override (0.5, 1, 2, 5 s or Paused). Default and a new
  launch use the saved General interval (initially 2 s).

## 3. Data sources

Checked on the user's machine on 2026-12-08, with Ethernet and Wi-Fi
both connected. Everything was read-only, as the user, with no root.
- **Adapters:** `eno1` (Intel I226-V, `igc`, 2.5 Gbit/s), `wlan0`
  (Intel BE200 Wi-Fi 7, `iwlwifi`), and `lo`.
- **Wi-Fi:** `speed` is unreadable on it, and `/proc/net/wireless` is
  empty, so neither is used. `nl80211` gives a signal of −26 dBm, 6 GHz
  at 320 MHz, EHT rates, and a **multi-link (MLO)** connection with the
  channel nested under link 0.
- **Addresses:** each adapter has one private IPv4 and one link-local
  IPv6 address.
- **Measured cost (#137)**, kept-open reads, thread CPU per read:

  | Read | Cost |
  | --- | --- |
  | `eno1` counter file | 92 µs each |
  | `wlan0` counter file | 0.5 µs |
  | a full `/proc/net/dev` | 93 µs |
  | `RTM_GETLINK` for `eno1` (Gemini) | 93 µs |
  | `eno1/speed` | 2 µs |
  | `nl80211` interface query (Gemini) | 1 µs |
  | `nl80211` station dump (Gemini) | 11 µs |

  The `igc` driver reads the card's registers on every stats request,
  so an Ethernet counter read on this machine costs about 93 µs no
  matter how it's asked. One request per adapter per tick halves what
  the first draft would have cost.

| Value | Source | Rules |
| --- | --- | --- |
| Adapter list | `/sys/class/net/*` with `type`, `device`, `uevent` | **Physical** means all of: `type` is 1 (`ARPHRD_ETHER`); `device` resolves outside `/sys/devices/virtual/`; no `IFLA_INFO_KIND`; `DEVTYPE` is not `bluetooth` or `wwan`. That keeps Ethernet, Wi-Fi, USB Ethernet, USB tethering and Thunderbolt networking, and drops `lo`, tunnels, bridges, `veth`, `mac80211_hwsim`, monitor interfaces, CAN, InfiniBand, 802.15.4, Bluetooth PAN and WWAN. **Wi-Fi** means a `phy80211` link or `DEVTYPE=wlan`; the old `wireless/` directory is only a fallback (`CONFIG_CFG80211_WEXT=n` removes it). USB tethering and Thunderbolt count as Ethernet. |
| Counters | `RTM_GETLINK` for one `ifindex` (`IFLA_STATS64`), one request per adapter per tick | One `dev_get_stats()` call gives an atomic receive and transmit pair. Skip adapters that are admin-down or `device/power/runtime_status` is `suspended`, so a sleeping NIC is never woken (`AGENTS.md`). Their history breaks, and reads resume on a link event. |
| Connected | `operstate`, `carrier`, `IFF_RUNNING` | Connected if `operstate` is `up`, or if it's `unknown` and the link is running (`Documentation/networking/operstates.rst`). `dormant` is not connected. An unreadable `carrier` (admin down) means not connected. |
| Link speed | `speed` (signed Mbit/s) | Read on page open and on link events, never per tick (it takes `rtnl_lock` and can do MDIO or USB transfers). Hidden when ≤ 0, unreadable, or not connected. |
| Default route | `RTM_GETROUTE` dump, IPv4 then IPv6 | Only routes that are up and not reject, in any table, whose output device is a connected physical adapter. Lowest metric wins; ties use switcher order. Read on page open and on route events. |
| Addresses | `RTM_GETADDR` dump | Prefer `IFA_LOCAL` over `IFA_ADDRESS`. Skip `IFA_F_DADFAILED` and `IFA_F_TENTATIVE`. Filtered and ordered as in section 4. |
| Model name | udev `ID_VENDOR_FROM_DATABASE` + `ID_MODEL_FROM_DATABASE`, else the USB `product` string | Through the optional `libudev`. Never read `ID_NET_NAME_MAC`, `ID_OUI_FROM_DATABASE` or `address`. Section 4 has the naming rules. |
| Changes | `NETLINK_ROUTE` on link, address and route groups | Open only while the Network page is shown and the window is visible (section 5). |
| Wi-Fi details | `nl80211` over generic netlink | Section 4. Our own minimal code, no new dependency: `libnl` and `libmnl` aren't loaded today, and `AGENTS.md` prefers the kernel interface directly. |

**Netlink parser invariants** (#138). These are required, and tested with
malformed-packet fixtures:
- Mask `nla_type & NLA_TYPE_MASK`, so `NLA_F_NESTED` doesn't hide
  nested attributes.
- Check `nla_len ≥ NLA_HDRLEN` and every aligned length against the
  remaining buffer. A zero-length attribute must end the walk.
- Use a receive buffer of at least 32 KiB, and handle
  `MSG_PEEK | MSG_TRUNC`.
- Drain `NLM_F_MULTI` through `NLMSG_DONE` or `NLMSG_ERROR`.
- Check `nlmsg_seq` and `nlmsg_pid`.
- Handle `NLM_F_DUMP_INTR` by redoing the dump.
- Bound every wait (`poll()` with a timeout).
- After `ENOBUFS` on the change socket, resync everything.
- Cache the resolved `nl80211` family ID.

**Reference projects** (`AGENTS.md`), as pinned by Gemini:
- Mission Center v1.2.0 with magpie `a5272b3c`;
- ksystemstats v6.8.4;
- btop v1.4.8;
- iw v6.17 (ISC).

Cite them next to each rule they support.

## 4. Values

- **Rates:**
  - (bytes now − bytes before) × 8 ÷ elapsed seconds, per direction,
    with elapsed time from `CLOCK_BOOTTIME`.
  - If elapsed ≤ 0, there's no point.
  - **Any counter rollback** (driver reset, re-registration, a new
    `ifindex`), a failed read (#67), a gap over 1.5 × the cadence, or a
    suspend: **no point**. The rate re-baselines, and the **next**
    valid point carries `breakBefore` (#70).
  - The counters are 64-bit (`rtnl_link_stats64`), so there's no 32-bit
    unwrap.
- **Totals:** the raw counters, with the honest tooltip in section 2.
- **Addresses:** never shown in the UI, logs, tests or screenshots
  except as allowed here.
  - **IPv4:** shown only for `10/8`, `172.16/12`, `192.168/16`,
    `100.64/10` (CGNAT) and `169.254/16`. Everything else is hidden,
    public addresses included.
  - **IPv6:**
    - Shown only for `fe80::/10` and `fc00::/7`, and only if the
      interface ID isn't EUI-64. Check that on the binary address:
      bytes 11 and 12 are `0xff` and `0xfe`.
    - Global, IPv4-mapped and all other IPv6 addresses are hidden.
  - **Order** when several qualify: non-deprecated before deprecated,
    then ULA before link-local, then stable before temporary, then
    numerically.
  - **Formatting:** `inet_ntop` with no zone ID, matching Mission
    Center, ksystemstats and btop.
  - **No DNS or network calls at all.** No `getnameinfo` without
    `NI_NUMERICHOST`, no `QHostInfo`, no pings, no public-IP lookups.
  - A machine whose only address is public shows no address row.
- **Hardware addresses never appear.** That covers `IFLA_ADDRESS`,
  `NL80211_ATTR_MAC`, `NL80211_ATTR_MLD_ADDR` and link addresses: they
  are parsed past, never stored, logged or put in fixtures.
- **Adapter names (#136, #141):**
  - **Vendor:** strip legal suffixes ("Corporation", "Corp.",
    "Semiconductor Co., Ltd.", "Co., Ltd.", "Inc.", "Inc. and
    subsidiaries", "Technologies", "Electronics Corp." and similar).
  - **Model:** drop a leading repeat of the vendor name. Keep the rest
    whole, and elide it to fit when it's too long. The full vendor and
    model are always in the tooltip.
  - Don't guess product codes out of brackets. That rule fitted only the
    user's card and misfires on Realtek, Qualcomm and MediaTek names.
  - Test against a corpus of real hwdb names from several vendors.
  - **Never show an interface name built from a MAC** (`enx` or `wlx`
    followed by 12 hex digits). With no safe model name, show nothing
    there.
- **Wi-Fi (`nl80211`, #138):**
  - **Gates:**
    - Query only `NL80211_IFTYPE_STATION` and `P2P_CLIENT`
      interfaces. AP, hotspot, mesh and IBSS interfaces show
      throughput only.
    - Check `NL80211_ATTR_IFINDEX` on every reply.
    - Skip TDLS peers (`NL80211_STA_FLAG_TDLS_PEER`).
  - **Station:** use one `NL80211_CMD_GET_STATION` with `NLM_F_DUMP`.
    When the interface reports multiple links, add
    `NL80211_ATTR_STA_DUMP_LINK_STATS` to that dump (user approved,
    2026-12-08). The kernel otherwise returns aggregate station
    measurements, which cannot be assigned to one of several links.
    Match station fragments against the interface's
    `NL80211_ATTR_MLO_LINKS` by `NL80211_ATTR_MLO_LINK_ID` so band,
    width, signal and rates refer to the same link. When the kernel or
    driver supplies only aggregate measurements for several links,
    leave link-specific details unknown.
  - **Which link:** with several, pick the link with traffic since
    the last tick. If none, the lowest `INACTIVE_TIME`, then the
    highest receive rate, then the lowest link ID.
  - **Link rate:** `NL80211_RATE_INFO_BITRATE32` first, then
    `BITRATE`, which overflows above 6.5 Gbps.
  - **Generation** from either direction's rate MCS attributes: EHT
    gives "Wi-Fi 7"; HE on 6 GHz "Wi-Fi 6E"; HE "Wi-Fi 6"; VHT
    "Wi-Fi 5"; HT "Wi-Fi 4". If an idle link falls back to a legacy
    rate with no MCS, keep the last generation for that connection
    rather than flicker.
  - **Signal:**
    - `SIGNAL`, else `SIGNAL_AVG`, else `BEACON_SIGNAL_AVG`, read as a
      signed 8-bit dBm. 0 dBm is rejected.
    - The four-step bar: ≥ −55 dBm is 4, ≥ −67 is 3, ≥ −75 is 2, and
      below that 1. Check these thresholds against Mission Center and
      NetworkManager before building, and cite them.
    - The exact dBm is in the tooltip.
  - **Network name:** the raw 0–32 byte SSID.
    - Decode it as UTF-8, replacing invalid bytes.
    - Strip control and bidirectional override characters.
    - A hidden or empty SSID shows "Hidden network".
  - **Band:** from the link frequency, 2.4, 5, 6 or 60 GHz. The width
    goes in the tooltip.

## 5. Sampling

**Network counters are read only on the Network page** (the user's
choice 7). The Network graph doesn't fill while another page is shown,
which saves this machine's 93 µs Ethernet read on every other page's
ticks.
- **Leaving the Network page is a stop.**
  - The Network history keeps its points.
  - The first point after returning carries a break.
  - Points older than 2 minutes scroll off as usual.

  So a quick trip to another page leaves a gap, and the graph only
  starts empty after more than 2 minutes away.
- **On the Network page,** each tick reads:
  - the counters of every connected, non-sleeping physical adapter, one
    request each, so switching adapters keeps each one's history;
  - for a shown, connected Wi-Fi adapter, `nl80211`.

  Each adapter has its own 241-point history ring, **keyed by
  `ifindex`**.
  - A new adapter is baselined first, so it never spikes on its first
    tick.
  - A removed adapter's ring is dropped on `RTM_DELLINK`.
- **Link speed, addresses, default route and model names** are read on
  page entry and when a netlink event says they changed.
- **The CPU and Memory graphs keep filling on the Network page** from
  `/proc/stat` and `/proc/meminfo`, as on the other pages (user,
  2026-12-08). The Applications process walk stays paused.
- **Capture order in `collect()`:**
  1. `/proc/stat` and the network counters at the tick;
  2. `/proc/meminfo`;
  3. `nl80211` last.

  Commit baselines only if the task wasn't stopped, as
  `captureStat()`/`finishCapturedUsage()` do.
- **The netlink change socket:**
  - Open only while the Network page is shown and the window is
    visible. It's closed on other pages, when hidden or minimized, and
    while Network is Paused. A full resync runs on return.
  - The GUI thread only drains it into a coalesced flag, and the worker
    does the resync on the next tick. No filesystem, udev or netlink
    dump work runs on the GUI thread.
  - Events for non-physical adapters, and address refreshes that change
    nothing shown, are ignored.
- **Startup:** nothing network-related runs until the Network page
  first opens (`AGENTS.md` Startup rule).
- **Stops and breaks (#113, #118):**
  - Hiding, minimizing and suspending break every history.
  - A page-switch seed onto Network re-baselines the counters without
    adding a point. Until the first real tick, the details are filled,
    rates show "—", and the graph shows its history as it stands.
  - Network Paused:
    - freezes the page, with hover, language, locale, font and palette
      changes served from cached readings (#100, #105);
    - switching adapters while Paused shows cached details and reads
      nothing;
    - resuming breaks the Network history.
- **Code to generalize from two pausable pages to three:**
  - `setPageInterval()`'s binary CPU/Memory choice and its pause-break
    flags (add `m_networkInterval` and `m_networkPauseBreak`);
  - `SettingsMenu::popupAbove()`'s page check;
  - the `Ctrl+1..3` wiring in `SettingsMenu::keyPressEvent()` and
    `createWindowActions()`;
  - the cross-page pause-break propagation in `updateDisplay()`;
  - `showHistoryThrough()` on returning to a Paused Network page.

## 6. Choices (the user's, 2026-12-08, decision 28)

1. A Network page now. The GPU page comes later, as it's more work.
2. One Network page with an adapter switcher, not one sidebar entry per
   adapter.
3. Local IPv4 and IPv6 addresses are shown.
4. The MAC address is never shown, and the public IP is never looked up
   or shown.
5. Only physical adapters are listed: no VPNs, container bridges or
   loopback.
6. Global IPv6 addresses are hidden as public, and EUI-64 IPv6 addresses
   as MAC-derived.
7. **Network counters are read only on the Network page.** Its graph
   doesn't keep filling on other pages, because on this machine each
   Ethernet read costs about 93 µs (#137).

## 7. Cost

Measure with paired Release runs against the base commit, as for the
Memory page (#114). Log everything in `docs/PERFORMANCE.md`:
- **Network page idle** at 0.5, 1, 2 and 5 s, Paused and hidden, with
  Ethernet shown and with connected Wi-Fi shown: process, GUI and worker
  CPU, and wakeups. Expected: about 93 µs per tick for this machine's
  Ethernet, plus `nl80211` with Wi-Fi shown. At 2 s it should stay at or
  below the CPU page's idle at 2 s. Report it either way.
- **Other pages unchanged:** Applications, CPU and Memory idle against
  the base, especially at 0.5 s. Expected unchanged, since no network
  reads happen there.
- **Zero netlink wakeups** while hidden, minimized, Paused or on other
  pages.
- **Zero steady-state worker allocations.**
- **The graph:** 241 points with two series, for sync, paint and hover,
  plus `ptm-resize-bench` with a Network preset.
- **Page and adapter switches,** cold and warm.
- **First open,** against the Memory page's.
- **RSS and PSS** after several minutes.
- **The submenu** on native Wayland (#99, #106).

Regressions need the user's OK.

## 8. Steps

1. **Data layer** (`netdata.{h,cpp}`):
   - adapter discovery and the physical rule;
   - counters through `RTM_GETLINK`;
   - connected state, speed, default route, addresses and names
     (section 4);
   - the change socket;
   - the netlink parser;
   - `nl80211`.

   Tested on fixture trees with the root-directory seam, and on
   **synthetic** netlink messages built in the tests with RFC 5737 and
   7042 documentation addresses and made-up SSIDs. **Never captured
   live packets.** Add a `ptm-network-sample-bench`.
2. **The page:**
   - the sidebar row and icon, and `Ctrl+4`;
   - the switcher, header, graph and details;
   - tooltips;
   - histories and stops (section 5);
   - the empty state;
   - language, locale, font and palette changes;
   - a `ptm-network-mockup` and the resize-bench preset;
   - screenshots in Breeze Light, Breeze Dark and `--theme current`, at
     100% and 150%.
3. **The Update Interval on Network:** its own preference, Paused, the
   submenu on Network and the three-page generalization (section 5), as
   Memory step 4 did.

Each step gets its own audit.

## 9. Hardware beyond this machine

The user's machine is the only live test bed. Everything must work on
other people's adapters through the kernel's standard interfaces,
never through anything specific to Intel, `igc` or `iwlwifi`. Rules for
hardware we can't test cite the reference project or kernel source
they came from. The fixture tests must cover at least:
- **Wi-Fi:**
  - Wi-Fi 4, 5, 6 and 6E single-link, legacy 802.11a/b/g, and Wi-Fi 7
    with one and several links;
  - an idle link with a legacy rate;
  - AP, hotspot and mesh modes;
  - TDLS peers;
  - non-UTF-8, hidden and control-character SSIDs;
  - 60 GHz.
- **Drivers that leave values out:** signal, rate, MCS or frequency.
  Those rows hide.
- **USB adapters:** Ethernet, Wi-Fi and tethering, plugged in and
  removed while the page is open, and one present from boot.
  Thunderbolt networking too.
- **Two adapters of one kind,** and an adapter renamed or replugged with
  a new `ifindex`.
- **Zero physical adapters.**
- **Not counted as adapters:** `bnep0`, `wwan0`, `can0`, `ib0`, `mon0`
  and `mac80211_hwsim`.
- **Link state and speed edge cases:**
  - `operstate` `unknown` with traffic, and `dormant`;
  - `speed` 0, and a stale speed while down;
  - runtime-suspended and admin-down NICs.
- **Names:**
  - no udev model name;
  - `enx…` and `wlx…` interface names;
  - a multi-vendor hwdb name corpus.
- **Routes:**
  - no default route, or IPv6 only;
  - reject routes on `lo`;
  - a policy-routed VPN moving the default out of the main table;
  - equal metrics.
- **Addresses:**
  - only public;
  - EUI-64;
  - temporary, deprecated, tentative and DAD-failed;
  - point-to-point `IFA_LOCAL` and `IFA_ADDRESS`.
- **Systems:**
  - no NetworkManager (iwd or systemd-networkd);
  - no systemd;
  - kernels with `CONFIG_CFG80211_WEXT=n`.
- **Counters** that reset, and `ENOBUFS` on the change socket.

## 10. Known limits

- **No per-app network usage** (section 1).
- **Virtual adapters are hidden,** so traffic that never leaves the
  machine isn't shown.
- **The Network graph doesn't fill on other pages** (choice 7). It
  breaks on return, and is empty after more than 2 minutes away.
- **Wi-Fi details need `nl80211`.** Without it, the Wi-Fi rows hide and
  throughput still works.
- **Totals count from when the adapter was set up,** which isn't always
  boot.
- **A machine with only a public address** shows no address row.
- **Ethernet reads cost what the driver costs:** about 93 µs per tick
  on the user's `igc` card while the Network page is shown.
