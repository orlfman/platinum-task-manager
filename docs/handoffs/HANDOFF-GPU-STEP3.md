# Hand-off: GPU page step 3, the Update Interval

Written 2026-12-12 by Claude Code (Claude Opus 5.5) for Codex, at the
user's request. Build **step 3 only** of `docs/PLAN-GPU-PAGE.md`, then stop
and hand back to the user. If something can't work as written, stop and ask.

Steps 1 and 2 are committed (`ef2e917`). The GPU page updates at a fixed
2 s and the Update Interval submenu is hidden there. This step gives it its
own setting, as Network step 3 did for Network. The base for paired
measurements is `ef2e917`.

## Read first

1. `AGENTS.md`: Performance rules, Checks, Legal.
2. `docs/HANDOFF-NETWORK-STEP3.md`: the same job for Network. What it says
   about the menu, Paused and the other pages applies here too, unless
   this file says otherwise. Skip the watcher, Wi-Fi and inventory parts.
3. `docs/PLAN-UPDATE-INTERVAL.md` sections 2 and 5.
4. `docs/PLAN-GPU-PAGE.md` sections 4.3 (quiet windows) and 5.
5. `AUDIT.md`: #93–#99, #113, #118, #126, #127, #239, #240 and #248.
6. Code:
   - `aboutwindow.cpp`: `SettingsMenu::popupAbove()`, `pageInterval()`,
     `setPageInterval()`, `updateSampling()`, `refresh()`, `refreshGpu()`
     and `updateDisplay()`.
   - `gpupage.{h,cpp}`: `apply()`, `stop()` and `gpuPointAt()`.

## What to build

**The setting**
- `m_gpuInterval`: 0.5, 1, 2, 5 s or Paused. 2 s at every launch, not
  saved. Independent of the other three pages.
- The submenu shows on the GPU page, with its own choice checked.
- Applications and Processes stay at 2 s without the submenu.

**The cadence reaches the page**
- `apply()` has a default of 2000 ms and `updateDisplay()` uses it. Pass
  the task's cadence and remove the default.
- `refreshGpu()` never sets `task.cadence`, so a card change would always
  claim 2 s. Set it.

**Changing the interval while running**
- Restart the timer and read at once, like the other pages. CPU and Memory
  get only new baselines. The GPU reading is real, so it **adds a point,
  without a break**.
- Today it would break. `apply()` compares the gap with the new cadence
  only. Reproduced: 2 s to 0.5 s after 1.9 s gives a break, and so does
  5 s to 0.5 s after 4 s. Keep the card's previous cadence and allow 1.5
  times the **longer** of the two.
- That allowance is for the first result after the change only. It also
  applies if that result is `Quiet`. After that, the new cadence counts.
- Each point keeps the cadence it was recorded with.
- A change during a quiet window doesn't end or extend the window.

**Paused**
- Cancel running work. No timer, no worker task, no reads.
- Values, tooltips, graphs and their end time stay frozen. Hover works, and
  language, locale, font and palette changes redraw from what's known.
- **Switching cards while Paused** shows that card's last values and graph
  and reads nothing. A card that was never read shows its name, its driver
  and "—", with no status.
- Visiting another page and coming back while still Paused shows the
  frozen page. The other pages sample as usual.
- **Resuming** reads the selected card at once. Its first point follows a
  break, even after a short pause. So does the next CPU and Memory point.
- `GpuPage::stop()` and `updateSampling()` already cover these breaks, as
  far as I can see. Don't add a GPU pause flag unless a test fails without
  it.
- Pausing before the first reading of the session has arrived leaves the
  page empty until resume, never "No graphics cards found".

**Nothing else changes.** `gpudata.*` stays as it is. The quiet windows
count real time and don't depend on the interval.

## Traps

- **Quiet windows at every interval.** On a laptop's second GPU that's
  idle, 0.5 s still means one reading about every 6.3 s once the low count
  is reached. That's intended. Don't shorten the windows.
- **Quiet updates must be on time at the new cadence too.** At 0.5 s a
  quiet window has about 12 of them, and the line must still join.
- **A slow read at 0.5 s** can cover several ticks. Run one catch-up, not
  one per missed tick (#248). A gap over 1.5 times the cadence is a break.
- **Choices that arrive late:** a choice applies to the page the menu was
  opened on. After a page switch it's ignored, between any two of the four
  pages.
- **Don't route the GPU's choice into another page's setting.** Keep the
  explicit `switch`es.
- **Tests change on purpose, never loosened.** The check that the submenu
  is hidden on GPU changes, and lists of three pausable pages become four.

## Tests

- **Settings:** every choice on each of the four pages leaves the other
  three alone. All back to 2 s in a new window.
- **Menu on GPU:** visible, right item checked, choosing the checked item
  does nothing, late choices ignored, `Ctrl+1` to `Ctrl+6` with it open, and
  hover-back (#126, #127).
- **Changing while running:** every pair of intervals, just after a tick and
  just before the next one: one new point, no break, the new cadence on it,
  and CPU and Memory without a break. Then a real gap at the new cadence
  does break.
- **Changing during a quiet window, and during a card-only read.** The late
  result is dropped, and the card is read again at the new cadence.
- **Card switch at 0.5 and 5 s:** the point carries the right cadence, and
  the regular ticks go on undisturbed.
- **Paused:** counted reads and tasks are zero, also after switching cards,
  hiding and showing, and visiting other pages. Frozen values, graph end
  and hover. Both cards. A card that was never read.
- **Resume:** one immediate reading with `gpuEntry`, and breaks on the GPU,
  CPU and Memory graphs, also after visiting another page while Paused.
- **Graphs at each interval:** a full ring at 0.5 s, mixed cadences in one
  graph, a joined quiet window at 0.5 and 5 s, hover every 100 ms across
  both, and "x.x s ago" with one decimal only for 0.5 s points.

**Mutations.** Show each failing its test, then restore and byte-compare:
- route the GPU's choice into `m_networkInterval`;
- leave `task.cadence` unset in `refreshGpu()`;
- pass a fixed 2000 to `apply()`;
- compare the gap with the new cadence only;
- keep the longer allowance after the first result;
- let a card switch read while Paused.

## Measure

Paired Release runs against `ef2e917`, host state noted, in
`docs/PERFORMANCE.md`:
- **GPU page idle at 0.5, 1, 2 and 5 s, Paused and hidden,** with the AMD
  card and the Intel card: process, GUI and worker CPU, and switches. Paused
  and hidden must be zero.
- **Compare with CPU Total at the same interval.** My rough run on a quiet
  machine gave, in % of one core: GPU 0.36–0.41 at 0.5 s, 0.24 at 1 s and
  0.04 at 5 s. CPU Total was 0.40–0.42 at 0.5 s. The GPU page shouldn't
  cost clearly more than CPU Total.
- **Actual tick spacing and late ticks** at 0.5 s.
- **Steady worker allocations:** zero.
- **The other pages, startup and the Settings menu's opening:** expected
  unchanged.

Any regression needs numbers, a reason and the user's OK.

## Check

- Release with `-Wall -Wextra -DPTM_BENCHMARKS=ON`, ASan/UBSan with leak
  checking, and the no-libudev build: no warnings, all suites.
- **Screenshots** from `ptm-gpu-mockup`: the Settings menu with the submenu
  open on GPU, and the page Paused, in Breeze Light, Breeze Dark and
  `--theme current`, at 100% and 150%. `ptm-gpu-mockup` needs a
  `--settings` option for this, like `ptm-network-mockup` has.

## Claims

Take `ui` (`aboutwindow.*`, `gpupage.*`), `tests` and `shared` (`tools/`).
Leave `data` alone. If `gpudata.*` seems to need a change, ask first. Clear
them when you hand back.

## Your sandbox

- Open the Codex chat on the project folder. No network access.
- Never wake the Intel GPU, and our code never opens `/dev/dri`.
- Never signal the user's processes. No `pkill` or `killall`.
- If something can't run, write "not measured: sandbox" with the exact
  command for the user.

## Hand back

- Update `CHANGELOG.md`, `PLAN.md` status with Claims cleared,
  `docs/PERFORMANCE.md` and `AUDIT.md`.
- Leave `README.md` to Claude Code.
- List the screenshot paths, and give the user steps to try it.
- Don't commit, push or install unless the user asks. Stop after step 3.
