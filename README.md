# Platinum Task Manager

A simple task manager for Linux, made for KDE Plasma.

![The Applications page](screenshots/applications.png)

I wanted something that opens fast, shows me what my computer is doing, and
doesn't eat up resources while it's at it. Most of the ones I tried were
either heavy or cluttered, so I made my own. It should barely show up in its
own list.

What it does right now:

- Shows your distro, kernel, Plasma version, processor and graphics card.
- Lists your running apps and how much memory or CPU each one is using.
  Right click an app to close it, or end it if it's stuck.
- A CPU page with a live graph, plus a view of every core.
- A Memory page with a live graph that shows what's using your RAM and swap.
- A Disk page for your SSDs, hard drives and USB sticks. See all of them in one
  list, or pick one for live graphs of how busy it is and how fast it reads
  and writes. It also shows how full it is, and the temperature of NVMe drives.
- A Network page for your Ethernet and Wi-Fi, with a live graph, link speed,
  signal strength and your local addresses.
- A GPU page with live graphs. AMD cards show usage, video and memory, plus
  temperatures, power, clocks and fan speed. Intel graphics show usage, video,
  shared memory and clock speed, for the whole card or just your own apps.
- A Processes page that lists every one of your processes, with a filter box.
  Right click one to ask it to quit, end it, or see its command line.
- You can choose how often it updates, or pause it.
- Press F10 or click the gear for settings and to take a screenshot of the
  window.

In Preferences → General, choose the default update interval for CPU,
Memory, Disk, Network and GPU. Faster updates use more CPU. To change just one
page, open its gear menu and choose Update Interval. A specific interval
or Paused lasts until you choose Default or restart the app.

The graphs keep the last two minutes, even while you use another page or
minimize the window. This uses a little power. In Preferences → General,
under Keep graphs going in the background, you can turn this off for CPU,
Memory, Disk, Network or GPU. That graph then stops when you leave its page and
shows a gap when you come back. Turn off When minimized or hidden to stop all
of them while you can't see the window.

You can also pause Disk, Network or GPU to stop recording that page. Pausing
CPU or Memory freezes its display while the graph keeps recording.

Disk shows the disks inside or plugged into your computer, not network drives.
Free space and temperature are only checked while you're on the page, and disks
that are asleep are left alone. SATA SSDs only show a temperature if the
`drivetemp` kernel module is loaded.

Network records connected adapters that are awake. Each GPU records from
launch if it can do so without keeping the card awake. For AMD cards that
can sleep, Intel Xe cards and Intel cards set to Apps only, the graph
updates only while you view that card.

In Preferences → CPU, turn on Precise clocks to see how fast your CPU cores ran
between updates. It uses a bit more CPU. If you need to turn on Hardware
counters, you'll be asked for your password. That gives all programs access
until you turn it off or restart your computer.

Live readings for NVIDIA graphics cards are planned for later.

It started out as the About This Computer window in my Mac OS 9 theme for
Plasma and grew into its own app. You can have both installed at the same
time.

## Screenshots

The apps, disks and networks in these pictures are examples.

The Applications page with the sidebar open:

![The Applications page with the sidebar open](screenshots/applications-expanded.png)

The Processes page:

![The Processes page](screenshots/processes.png)

The CPU page, as one graph or per core:

![The CPU page](screenshots/cpu.png)

![The CPU page showing every core](screenshots/cpu-per-core.png)

The Memory page:

![The Memory page](screenshots/memory.png)

The Disk page, with all disks or just one:

![The Disk page listing all disks](screenshots/disk-all.png)

![The Disk page showing one disk](screenshots/disk.png)

The Network page, for Ethernet and Wi-Fi:

![The Network page showing Ethernet](screenshots/network-ethernet.png)

![The Network page showing Wi-Fi](screenshots/network-wifi.png)

The GPU page, for AMD and Intel:

![The GPU page showing an AMD card](screenshots/gpu.png)

![The GPU page showing Intel graphics](screenshots/gpu-intel.png)

Preferences:

![The General tab in Preferences](screenshots/preferences.png)

![The CPU tab in Preferences](screenshots/preferences-cpu.png)

## Installing

There's no package yet, so for now you build it yourself. It only takes a
minute. On Arch or CachyOS, install what it needs first:

```bash
sudo pacman -S --needed git cmake ninja qt6-base kcolorscheme kconfig kcoreaddons kiconthemes kwindowsystem plasma-workspace
```

Then download it, build it and install it system-wide under `/usr/local`:

```bash
git clone https://github.com/orlfman/platinum-task-manager.git
cd platinum-task-manager
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr/local
cmake --build build
sudo cmake --install build
```

It installs the app, its window-task plugin, its desktop launcher and the root-owned helper used when you click Turn On or Turn Off for CPU power or Hardware counters in Preferences. You'll find Platinum Task Manager in your app menu under System. To update later, pull and run `cmake --build <build-dir>` and `sudo cmake --install <build-dir>` from the same build folder (`build` for a fresh install, or `build/system` if you followed the migration steps below).

If you installed an earlier version into `~/.local`, move to `/usr/local` once so the old launcher does not hide the system copy:

1. Quit Platinum Task Manager.
2. Configure and build in a fresh folder with `-DCMAKE_INSTALL_PREFIX=/usr/local` (do not reuse an older build folder configured for `~/.local`):
   ```bash
   cmake -S . -B build/system -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr/local
   cmake --build build/system
   ```
3. Stage as your normal user into a fresh private directory first to check the four installed files, the desktop launcher's `Exec=` line, and that the helper has no `RPATH` or `RUNPATH` and only the standard C/C++ libraries:
   ```bash
   stage=$(mktemp -d)
   DESTDIR="$stage" cmake --install build/system
   grep '^Exec=' "$stage/usr/local/share/applications/io.github.orlfman.PlatinumTaskManager.desktop"
   readelf -d "$stage/usr/local/libexec/platinum-task-manager-helper" | grep -E 'NEEDED|RPATH|RUNPATH'
   rm -rf "$stage"
   ```
4. Install system-wide and check that `/usr/local/libexec/platinum-task-manager-helper` is owned by `root:root` with mode `0755`:
   ```bash
   sudo cmake --install build/system
   stat -c '%U:%G %a %n' /usr/local/libexec/platinum-task-manager-helper
   ```
5. Remove the old `~/.local` copy as your normal user from your previous per-user build folder (for example `build/release`):
   ```bash
   cmake --build build/release --target uninstall
   ```
6. Check `command -v platinum-task-manager`, launch it from your app menu, verify the running binary is `/usr/local/bin/platinum-task-manager` (`readlink "/proc/$(pidof platinum-task-manager)/exe"`), and open Preferences to confirm it finds the helper.

## Removing it

From the build folder you installed from (`build` for a fresh install, or `build/system` if you followed the migration steps above):

```bash
sudo cmake --build <build-dir> --target uninstall
```

Uninstalling removes only the app, plugin, launcher and helper. It does not remove the CPU power udev rule (`/etc/udev/rules.d/90-platinum-task-manager-rapl.rules`); turn CPU power off in Preferences first if you want that rule removed too.

## Thanks

Tux was drawn by Larry Ewing (lewing@isc.tamu.edu) with The GIMP. See
`tux/CREDITS.md`.

I made this with help from three AI coding assistants: Claude by Anthropic,
Codex by OpenAI and Gemini by Google. They wrote and checked a lot of the code
with me, and they're credited on the commits they worked on.

## License

GPL-3.0-or-later. See `LICENSE`.
