# Hand-off: AMD CPU temperatures

Written 2026-12-09 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request. Build `docs/PLAN-AMD-CPU-TEMPERATURE.md` (decision 31,
#182–#187) in one step, on `c8db184`, then stop and hand back to the
user. If something can't work as written, stop and ask.

There's no AMD hardware here. **Every AMD behaviour is proven with
fixture trees**, and the rules come from the pinned sources in plan §2.
Don't invent rules those sources don't support.

## Read first

1. `AGENTS.md`:
   - **Target**;
   - **Reference projects** and **Licensing**: the kernel and zenpower
     are GPL-2.0(-only): read them, but adapt nothing;
   - **Performance rules**, **Layout**, **Checks**, **Legal**.
2. `docs/PLAN-AMD-CPU-TEMPERATURE.md`, all of it. §3 is the spec, §5 the
   tests, §6 the measurements.
3. `AUDIT.md`, starting with #182:
   - the two user decisions;
   - Gemini's audit (#183–#187, with pinned line numbers);
   - my review.
4. `docs/PLAN-CPU-TAB.md`: the per-core view, decision 23, #44, #47,
   #48, #63, and §6.
5. The code at `c8db184`:
   - `cpudata.{h,cpp}`: `discoverTemperatures()` (`:437–500`), the
     reads and mapping (`:540–590`), `temperatureRefresh`
     (`:299–304`);
   - `cpupage.{h,cpp}`:
     - `CpuCoresView` (`:413–459`, `:620–683`, `:695–782`, `:831–852`);
     - the Details grid (`:1147–1170`);
     - the tips (`:1188–1197`);
     - `apply()` (`:1386–1489`);
   - `graphhover_p.h`;
   - `aboutwindow.cpp`: `:1476`, `:2346–2351`, `:2759`, `:2795–3085`;
   - `tools/cpu-presets.h` and `tools/cpu-sample-bench.cpp`;
   - `tests/cpudata-test.cpp`, `tests/cpupage-test.cpp`,
     `tests/aboutwindow-test.cpp`.

## What to build

Plan §3 rules 1–9 and §4, in short:
- **Discovery** (`cpudata.cpp`):
  - driver priority `coretemp` > `k10temp` > `zenpower`, by `name`;
  - `Tdie` else `Tctl` by label, including zenpower's `cpu<N> ` prefix;
  - the pre-Zen fallback only when there are no `temp*_label` files;
  - the node number from the hwmon's PCI parent (slots 18h–1Fh), with
    the stated fallback, sorted by node;
  - a Package or Node kind on each entry;
  - `hasCoreTemperatureSensors` (any `sensor.core >= 0`) and an
    any-sensor flag;
  - **`Tccd` files are never opened.**
- **Per core view** (`CpuCoresView`), when there are no core sensors:
  - no °C row, label, tooltip line, "shared with" or accessible
    temperature;
  - decision 23's usage room is unchanged; only the number rows below
    the bars shrink;
  - geometry is recomputed when the flag changes;
  - the page's minimum height is unchanged.
- **Details:**
  - "Reading…" until discovery;
  - the Temperature caption and value hidden only when discovery finds
    no sensor, with Power moving into that cell;
  - a read failure keeps the value with its reason;
  - the flags remembered across `setSampleView(nullptr, …)`;
  - an open tooltip closed when the value hides;
  - `Node N: X °C` tooltip lines.
- **`aboutwindow.cpp`:**
  - gate all four core-read paths (`:2346`, `:2759`, `:2991–2995`,
    `:2998–3009`) on the flag;
  - on false → true while Per core is live, start a read;
  - on true → false, clear the cached readings and the pending and
    active reads;
  - keep state across `updateCpuPage(nullptr, false)`.
- **Text:** remove "no coretemp sensor" and "no CPU temperature
  sensor". No driver or register names in the UI.
- **Tools and docs:**
  - `tools/cpu-presets.h`: the new flags, no `NoCoretemp`, and no fake
    `amd-32` core temperatures;
  - `tools/cpu-sample-bench.cpp`: a `--root` option;
  - `docs/PLAN-CPU-TAB.md` §6.
- **On this Intel machine** nothing changes except that the
  "no coretemp sensor" case is gone.

## Traps

- **Never match AMD sensors by channel number.** Linux 5.4–5.6, 5.7 and
  later, and zenpower all order them differently.
- **Don't fall back to `temp1_input`** on a hwmon that has labels.
- **Don't mix driver groups.** The decoy `k10temp` at
  `tests/cpudata-test.cpp:511` must stay ignored.
- **Don't hide Temperature before discovery,** and don't re-hide it on
  page returns or unminimize (#183).
- **Don't define the core flag as `hasCoretemp`,** or as "some CPU has a
  sensor" (#184).
- **Existing assertions change only where plan §5 lists them,** and #63
  item 1's `!contains("(package")` check is kept. Tests change on
  purpose and are never loosened.

## Tests, mutations, measurements

Everything in plan §5 and §6:
- the six existing sites;
- every new fixture row, including zero `IN_OPEN` events on `Tccd` files
  through inotify on the fixture tree;
- every page and window row;
- all eleven mutations, each shown failing, then restored and
  byte-compared;
- paired Release measurements against `c8db184`:
  - the Intel CPU-page tick, unchanged;
  - the AMD fixture ticks through `ptm-cpu-sample-bench --root`, noting
    that fixture runs use `keepOpen = false`;
  - `ptm-resize-bench` and Per core paint, with and without the °C row;
  - Applications idle and startup;
- screenshots from the mockup presets, on stock Plasma light and dark at
  100% and 150%, for:
  - AMD with one node;
  - AMD with several nodes;
  - no sensors;
  - Intel.

  They use made-up data only.

## Check

- Release with `-Wall -Wextra -DPTM_BENCHMARKS=ON`, with no warnings,
  and `ctest --test-dir build/release`.
- `ctest --test-dir build/asan` with leak checking.
- The no-libudev build and its tests.
- `desktop-file-validate`.
- **For the user to try after install,** on this Intel machine:
  - CPU page, Total and Per core: temperatures unchanged;
  - switching pages and unminimizing: no flicker.

## Claims

Take `data` (`cpudata.*`), `ui` (`cpupage.*`, `aboutwindow.*`), `tests`,
`tools` and `shared` (`docs/PLAN-CPU-TAB.md`). Clear them when you hand
back.

## Your sandbox

- Open the Codex chat on the project folder. **Never enable network
  access in the sandbox.**
- Pinned upstream sources are cited in `AUDIT.md` #187. If you need
  text from them, ask the user. Don't fetch.
- Never signal or kill the user's real processes.
- **Read-only checks of this machine's `/sys/class/hwmon` report counts
  only.** Never print serials or hardware addresses.
- GUI test instances run with a private D-Bus session and throwaway
  config.
- Screenshots come from mockups with made-up data only.
- If something can't run, write "not measured: sandbox" with the exact
  commands for the user.
- Check `pgrep -af "platinum-task-manager|ptm-"` before you finish.

## Hand back

- Update:
  - `CHANGELOG.md`, with an entry;
  - `PLAN.md` status, with the Claims cleared;
  - `docs/PERFORMANCE.md`;
  - `AUDIT.md`, with #182–#187 marked built in the working tree.
- Give the user's try-it steps.
- Don't commit, push or install unless the user asks.
