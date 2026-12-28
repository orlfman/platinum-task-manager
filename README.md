# Platinum Task Manager

A simple task manager for Linux, made for KDE Plasma. It also works on LXQt.

![The Applications page](screenshots/applications.png)

I wanted something that opens fast, shows me what my computer is doing, and
doesn't eat up resources while it's at it. Most of the ones I tried were either
heavy or cluttered, so I made my own. It should barely show up in its own list.

## What it does

- **System info:** Shows your distro, kernel, Plasma or LXQt version, CPU, and graphics
  card.
- **Applications:** Lists your open apps with their CPU and memory use.
  Right-click an app to close it, or end it if it's stuck.
- **Steam games:** Each running Steam game gets its own row with its name, CPU
  and memory use, so you can close a game without touching Steam, or end it if
  it hangs.
- **Processes:** Shows all of your running processes with a search filter.
  Right-click one to quit it, end it, or see its command line.
- **CPU:** Live usage graph, plus a view of every core.
- **Memory:** Live graph showing what's using your RAM and swap.
- **Disk:** Covers your internal drives and USB sticks, either in one list or
  individually, with live activity and read/write graphs, free space, and NVMe
  temperatures.
- **Network:** Ethernet and Wi-Fi graphs, link speed, signal strength, and local
  IP addresses.
- **GPU:** Live graphs for AMD (usage, video, memory, temperatures, power,
  clocks, fan speed) and Intel (usage, video, shared memory, clocks). Live
  readings for NVIDIA cards are planned for later.
- **Settings & screenshots:** Press `F10` or click the gear menu to change how
  often graphs update, pause them, or take a screenshot of the window.

<details>
<summary>More screenshots</summary>

*The apps, disks, and networks shown here are examples.*

**Applications (sidebar open)**

![The Applications page with the sidebar open](screenshots/applications-expanded.png)

**Processes**

![The Processes page](screenshots/processes.png)

**CPU (overall and per-core)**

![The CPU page](screenshots/cpu.png)
![The CPU page showing every core](screenshots/cpu-per-core.png)

**Memory**

![The Memory page](screenshots/memory.png)

**Disk (all drives and single drive)**

![The Disk page listing all disks](screenshots/disk-all.png)
![The Disk page showing one disk](screenshots/disk.png)

**Network (Ethernet and Wi-Fi)**

![The Network page showing Ethernet](screenshots/network-ethernet.png)
![The Network page showing Wi-Fi](screenshots/network-wifi.png)

**GPU (AMD and Intel)**

![The GPU page showing an AMD card](screenshots/gpu.png)
![The GPU page showing Intel graphics](screenshots/gpu-intel.png)

**Preferences**

![The General tab in Preferences](screenshots/preferences.png)
![The CPU tab in Preferences](screenshots/preferences-cpu.png)

</details>

## Installing

There's no package yet, so for now you'll need to build it from source. It only
takes a minute.

First, install the dependencies. On Arch or CachyOS:

```bash
sudo pacman -S --needed git cmake ninja pkgconf qt6-base wayland kcolorscheme kconfig kcoreaddons kiconthemes kwindowsystem plasma-workspace
```

*(On other distros, install `git`, `cmake`, `ninja`, `pkg-config`, and the development
packages for Qt 6 including Wayland Client, Wayland (with `wayland-scanner`),
KDE Frameworks 6, Plasma Workspace, and systemd.)*

Then download, build, and install it:

```bash
git clone https://github.com/orlfman/platinum-task-manager.git
cd platinum-task-manager
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr/local
cmake --build build
sudo cmake --install build
```

You'll find **Platinum Task Manager** in your app menu under **System**.

### Updating

From inside the `platinum-task-manager` folder:

```bash
git pull
cmake --build build
sudo cmake --install build
```

### Removing it

From the same folder:

```bash
sudo cmake --build build --target uninstall
```

If you turned on CPU power readings in Preferences, turn that off first if you
also want its udev rule (`/etc/udev/rules.d/90-platinum-task-manager-rapl.rules`)
removed.

<details>
<summary>Upgrading from an older <code>~/.local</code> install</summary>

Earlier versions installed into `~/.local`. To move cleanly to `/usr/local` so
the old launcher doesn't hide the new version:

1. Quit Platinum Task Manager.
2. Uninstall the old copy from your previous build folder (for example
   `build/release`), then remove that folder:
   ```bash
   cmake --build build/release --target uninstall
   rm -rf build/release
   ```
3. Run the normal `cmake` build and install steps above.

</details>

## Good to know

- **Supported desktops:** KDE Plasma and LXQt, both on Wayland and with systemd.
  X11 sessions and other desktops aren't supported. On LXQt you still need
  the packages listed under Installing, including `plasma-workspace`.
- **Close or end:** Close Application asks an app's windows to close, so the app
  can still ask you to save. End Task stops the app right away, and anything
  you haven't saved is lost. If Platinum can't see which windows are open,
  it tells you instead of guessing.
- **Closing Steam games:** For a game, Close Application only ever asks its
  windows to close. Ending Steam leaves your games running, but some stop
  working without it, so save your progress first.
- **LXQt with labwc:** labwc doesn't say which app a window belongs to, so
  Close Application shows you a list to pick from. If the app is still running
  afterwards, perhaps in the system tray, you can ask it to quit.
- **Background graphs & power:** Graphs keep the last two minutes of history by
  default, while leaving sleeping drives and GPUs alone. If you want even less
  background activity, you can turn off background recording per page (or when
  minimized) in **Preferences → General**.
- **Optional password-protected metrics:** In **Preferences → CPU**, you can
  turn on **CPU power** (to see how many watts your CPU is using) and
  **Hardware counters** (for more accurate CPU clock speeds under load). Linux
  locks both behind root by default, so turning them on asks for your password.
  CPU power stays on across reboots until you turn it off; Hardware counters
  reset when you reboot.

### Hardware notes

- **AMD CPUs:** Shows usage, per-core speeds, chip temperature (`k10temp` or
  `zenpower`), and CPU power in watts via RAPL when turned on in Preferences
  (untested on real AMD hardware). Per-core temperatures aren't available, and
  **Precise clocks** isn't supported on most AMD CPUs.
- **Intel CPUs:** Shows usage, per-core speeds, package and per-core
  temperatures (`coretemp`), CPU power in watts, and **Precise clocks** on
  supported CPUs (generally Skylake and newer) once turned on in Preferences.
- **AMD GPUs:** Shows usage, video activity (where the driver exposes it), VRAM
  and shared memory, temperatures (edge, hotspot, memory), power draw, clocks,
  and fan speed on cards using the `amdgpu` driver. Older cards on the legacy
  `radeon` driver don't have live graphs, and cards that sleep to save power
  only update while you're viewing them.
- **Intel GPUs:** Shows usage, video activity, shared memory, and clock speed
  on `i915` and `xe` drivers, either for the whole card (using KDE's
  `ksystemstats` helper when installed) or just your own apps. Temperatures,
  power draw, fan speed, and dedicated VRAM aren't shown. On `xe` cards, or when
  set to *Apps only*, the graph updates while you're viewing the card rather
  than in the background.
- **NVIDIA GPUs:** Your card shows up in system info, but live graphs and
  sensor readings aren't supported yet (planned for later).
- **Disk:** Shows internal drives (NVMe, SATA SSDs, hard drives), SD/eMMC, and
  USB drives with live activity, speeds, response time, and free space. Network
  drives aren't listed, and sleeping drives are left alone. NVMe temperatures
  work out of the box; SATA SSDs need the `drivetemp` kernel module loaded, and
  hard drive or USB drive temperatures aren't read.
- **Ethernet:** Shows physical wired adapters (including USB Ethernet) with
  live graphs, link speed, and local IP addresses. Virtual interfaces (like
  VPNs, Docker bridges, and loopback) aren't listed, and disconnected or
  sleeping adapters aren't recorded.
- **Wi-Fi:** Shows connected Wi-Fi adapters with live graphs, network name,
  signal strength, Wi-Fi generation (Wi-Fi 4–7), band and channel width,
  send/receive speeds, and local IP addresses. Disconnected or sleeping
  adapters aren't recorded, and Bluetooth or mobile broadband adapters aren't
  listed.

## Thanks

Tux was drawn by Larry Ewing (lewing@isc.tamu.edu) with The GIMP. See
`tux/CREDITS.md`.

I made this with help from three AI coding assistants: Claude by Anthropic,
Codex by OpenAI, and Gemini by Google. They wrote and checked a lot of the code
with me, and they're credited on the commits they worked on.

## License

GPL-3.0-or-later. See `LICENSE`.
