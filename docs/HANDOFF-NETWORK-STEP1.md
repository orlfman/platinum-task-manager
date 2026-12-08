# Hand-off: Network page step 1, the data layer

Written 2026-12-08 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request. Build **step 1 only** of `docs/PLAN-NETWORK-PAGE.md`,
the data layer, then stop and hand back to the user. If something can't
work as written, stop and ask.

The plan (`da6568a`, decision 28) adds a Network page: one page with an
adapter switcher, a receive/send graph and a details block. Step 1
builds everything the page will read, with **no UI changes**. Steps 2
(the page) and 3 (the Update Interval on Network) come later.

Privacy is a hard requirement here. No hardware address, network name or
IP address of the user's may reach code output, logs, tests, fixtures,
benchmarks or `AUDIT.md`.

## Read first

1. `AGENTS.md`:
   - **Performance rules**, including "never wake a sleeping device"
     and the Startup rule;
   - **Accuracy rules**;
   - **Reference projects** (pin versions, compare at least two, the
     licensing rules);
   - **Checks**, **Legal**.
2. `docs/PLAN-NETWORK-PAGE.md`, all of it. Sections **3**, **4**, **9**
   and **10** are this step. Section 5 tells you what the page will need
   from you.
3. `AUDIT.md` #136–#142, with my review and the revision entry. Gemini's
   pinned references are listed there: Mission Center v1.2.0 with magpie
   `a5272b3c`, ksystemstats v6.8.4, btop v1.4.8, iw v6.17.
4. Code, for patterns to copy:
   - `systemdata.{h,cpp}` and `memdata.{h,cpp}`: `SystemPaths`, the
     fixture-root seam, `libudev` behind `PTM_HAVE_LIBUDEV`, and
     kept-open reads (`samplefile_p.h`).
   - `memorysize_p.h`: `readableSize()`, which needs TB and a byte input
     for network totals (plan section 2).
   - `tests/systemdata-test.cpp` and `tests/memdata-test.cpp`: fixture
     style.
   - `tools/memory-sample-bench.cpp`, `sample-bench_p.h` and
     `allocation-counter_p.h`: the bench pattern.

## What to build

A new `netdata.{h,cpp}` in the `about-system-data` library, plus the
small private helpers it needs. Design the API for the page in step 2.
I'd expect roughly:

- **Inventory**, read on demand (page open, or after a change event):
  - the physical adapters in switcher order;
  - per adapter: `ifindex`, kind (Ethernet or Wi-Fi), its label number,
    a **safe** display name (vendor and model, or nothing) with the full
    name for the tooltip, connected state, link speed, runtime-suspended
    or admin-down;
  - the default adapter (section 4's route rules);
  - per adapter, the filtered, ordered addresses as text.
- **Counters**, per tick: for a given list of `ifindex`es, one
  `RTM_GETLINK` (`IFLA_STATS64`) each, returning receive and transmit
  bytes with the `CLOCK_BOOTTIME` sample time. Skip suspended and
  admin-down adapters without touching them.
- **Wi-Fi details**, per tick for one connected Wi-Fi adapter:
  - network name (sanitized);
  - signal dBm;
  - receive and transmit link rates;
  - generation;
  - band and width;
  - the chosen link for multi-link connections;
  - "unknown" for anything missing.
- **Change watcher:** a small class that owns a `NETLINK_ROUTE` socket
  on the link, address and route groups, can be opened and closed, and
  whose `drain()` returns a coalesced "something relevant changed"
  flag. It ignores non-physical adapters and handles `ENOBUFS` by asking
  for a full resync. No Qt notifier in this step: the page will wrap it
  in step 2.
- **The netlink parser** with every invariant in plan section 3, and
  the `nl80211` family lookup, cached.
- **Seams:**
  - the sysfs root (`SystemPaths`);
  - an injectable netlink transport, so tests feed **synthetic**
    messages and check what was sent;
  - the clock.

  Production uses the real kernel.

Every rule in plan sections 3 and 4 applies, including:
- the physical-adapter test;
- the connected rule;
- signed `speed`;
- the route filters;
- `RTM_GETADDR` handling;
- the IPv4 and IPv6 allow-lists with the binary EUI-64 check;
- `inet_ntop` with no zone ID;
- the name rules (vendor suffixes, no `enx`/`wlx` names);
- the `nl80211` gates (`iftype`, `ifindex`, TDLS);
- `BITRATE32` first;
- generation from MCS;
- the signal fallback and bar thresholds;
- SSID sanitizing;
- the multi-link choice.

Where the plan says to check against reference projects (the signal
thresholds, the name corpus, `operstate` handling), do it, and cite the
pinned file and line next to the rule.

**Rates and graph points are not in this step.** The page computes them
from your counters in step 2. Give it what it needs: monotonic sample
time, raw 64-bit counters, `ifindex`, and a way to tell a counter
rollback or re-registration apart.

## Traps

- **Privacy:**
  - **Never read** `address`, `ID_NET_NAME_MAC` or
    `ID_OUI_FROM_DATABASE`.
  - **Parse past** `IFLA_ADDRESS`, `NL80211_ATTR_MAC` and
    `NL80211_ATTR_MLD_ADDR` without storing them.
  - **Never call** DNS (`getnameinfo` without `NI_NUMERICHOST`,
    `QHostInfo`) or anything that sends packets beyond kernel netlink
    queries.
  - **Never trigger a Wi-Fi scan** (`NL80211_CMD_TRIGGER_SCAN`), connect,
    disconnect or change any setting.
- **Synthetic fixtures only.** Build netlink messages in the tests, with
  RFC 5737 and RFC 7042 documentation addresses and made-up SSIDs.
  **Never commit a captured live packet.**
- **Don't wake devices.** Check `device/power/runtime_status` and the
  admin state before any stats request.
- **No idle work.** Nothing in this step runs at startup or on a timer.
  It runs when the page calls it in step 2.
- **No new dependencies.** Own netlink code only, written from the
  kernel headers and documentation. Study references, and adapt code
  only under `AGENTS.md`'s licensing rules, with notices. Never adapt
  GPL-2.0-only code.
- **Tests change on purpose, never loosened.**

## Tests

Plan section 9's list, as fixtures and synthetic netlink, at least:
- **Adapters:**
  - the physical rule (including `bnep0`, `wwan0`, `can0`, `ib0`,
    `mon0`, `mac80211_hwsim`, USB Ethernet, tethering, Thunderbolt);
  - Wi-Fi detection with and without `wireless/`;
  - order and numbering with two of a kind;
  - zero adapters;
  - a renamed or replugged adapter with a new `ifindex`.
- **Link state:**
  - `operstate` `up`, `unknown` with traffic, `dormant`, and an
    admin-down adapter with unreadable `carrier`;
  - `speed` −1, 0, unreadable and stale-while-down.
- **Sleeping and down adapters:** runtime-suspended and admin-down
  adapters get no stats request, and the transport sees none.
- **Routes:**
  - none, or IPv6 only;
  - reject routes on `lo`;
  - a non-main table;
  - equal metrics;
  - a default on a non-physical adapter, which is ignored.
- **Addresses:**
  - every allowed and blocked range, IPv4-mapped, public-only and
    EUI-64;
  - temporary, deprecated, tentative and DAD-failed;
  - point-to-point `IFA_LOCAL`/`IFA_ADDRESS`;
  - the ordering;
  - no zone ID in the text.
- **Names:**
  - a multi-vendor hwdb corpus (Intel, Realtek, MediaTek, Qualcomm,
    Broadcom), with suffixes and vendor repeats;
  - `enx`/`wlx` names hidden;
  - no udev, and the no-libudev build.
- **Wi-Fi:**
  - Wi-Fi 4, 5, 6, 6E and 7 single-link, Wi-Fi 7 with one and several
    links, and legacy rates, including an idle link on a legacy rate;
  - AP, hotspot and mesh modes;
  - TDLS peers;
  - missing attributes;
  - `BITRATE` overflow against `BITRATE32`;
  - signal fallback and 0 dBm;
  - non-UTF-8, hidden and control-character SSIDs;
  - 60 GHz;
  - a reply for the wrong `ifindex`.
- **Parser:**
  - truncated, zero-length and oversized attributes;
  - `NLA_F_NESTED`;
  - multi-part dumps;
  - `NLMSG_ERROR`;
  - `NLM_F_DUMP_INTR`;
  - a wrong sequence number or port ID;
  - timeouts.
- **Change watcher:** relevant against ignored events, and `ENOBUFS`
  asking for a resync.
- **Counters:** raw values, and telling a rollback or re-registration
  apart.
- **Privacy:** a test that feeds hardware addresses and checks none
  appear in any returned struct or string.

**Mutation:** show these failing, then restore and byte-compare:
- removing the EUI-64 check fails the EUI-64 case;
- removing the `NLA_TYPE_MASK` mask fails the nested case;
- removing the suspended-adapter skip fails its no-request case.

## Measure

Add `ptm-network-sample-bench` (Release, like the memory bench). It runs
inventory, counters and Wi-Fi details on the live machine, read-only,
and prints **timings and counts only**.

Paired against `da6568a`, record in `docs/PERFORMANCE.md`:
- **Inventory**, cold and warm.
- **Counters per adapter.** Expected about 93 µs for `eno1` (the `igc`
  driver) and about 1 µs for `wlan0`.
- **The Wi-Fi interface and station queries.**
- **The change watcher's** open, drain and close.
- **Zero steady-state allocations** for counters and Wi-Fi details.
- **Startup and idle unchanged:** nothing is wired in yet, so confirm
  the app's idle and startup didn't move.

## Check

- Release `-Wall -Wextra` with no warnings, and
  `ctest --test-dir build/release` passes.
- `ctest --test-dir build/asan` passes with leak checking on.
- The no-libudev build and its tests.
- **Live, read-only:** run the bench and report adapter kinds, the
  default choice, counts of addresses by kind, whether Wi-Fi details
  were found, the generation, band and link count. **Never** print the
  network name, addresses, or any hardware address. The user's Ethernet
  and Wi-Fi are both connected for testing.

## Claims

Take `data` (the new `netdata.*` and `memorysize_p.h`), `tests` and
`shared` (`CMakeLists.txt`, `tools/`). Don't take `ui`. Clear the claims
when you hand back.

## Your sandbox

- Open the Codex chat on the project folder. **Never enable network
  access in the sandbox.**
- The only "network" activity allowed is netlink queries to the local
  kernel. **No scans, no connects, no setting changes, no packets.**
- **Never signal or kill the user's real processes.**
- If something can't run in the sandbox, write "not measured: sandbox"
  with the exact commands for the user. Never present unmeasured work
  as done.
- Check `pgrep -af "platinum-task-manager|ptm-"` before you finish.

## Hand back

- Update:
  - `CHANGELOG.md`, with an entry.
  - `PLAN.md` status, with the Claims cleared.
  - `docs/PERFORMANCE.md`.
  - `AUDIT.md`, with the data-layer parts of #136–#141 marked built in
    the working tree.
- Don't commit, push or install unless the user asks. Stop after step 1.
