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

Live readings for NVIDIA graphics cards are planned for later.

It started out as the About This Computer window in my Mac OS 9 theme for
Plasma and grew into its own app. You can have both installed at the same
time.

## Screenshots

The Applications page with the sidebar open:

![The Applications page with the sidebar open](screenshots/applications-expanded.png)

The Processes page:

![The Processes page](screenshots/processes.png)

The CPU page, as one graph or per core:

![The CPU page](screenshots/cpu.png)

![The CPU page showing every core](screenshots/cpu-per-core.png)

The Memory page:

![The Memory page](screenshots/memory.png)

The Network page, for Ethernet and Wi-Fi:

![The Network page showing Ethernet](screenshots/network-ethernet.png)

![The Network page showing Wi-Fi](screenshots/network-wifi.png)

## Installing

There's no package yet, so for now you build it yourself. It only takes a
minute. On Arch or CachyOS, install what it needs first:

```bash
sudo pacman -S --needed git cmake ninja qt6-base kcolorscheme kconfig kcoreaddons kiconthemes kwindowsystem plasma-workspace
```

Then download it, build it and install it:

```bash
git clone https://github.com/orlfman/platinum-task-manager.git
cd platinum-task-manager
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=$HOME/.local
cmake --build build
cmake --install build
```

That installs it just for you, nothing system wide. You'll find it in your app
menu under System.

## Removing it

From the same folder:

```bash
cmake --build build --target uninstall
```

## Thanks

Tux was drawn by Larry Ewing (lewing@isc.tamu.edu) with The GIMP. See
`tux/CREDITS.md`.

I made this with help from three AI coding assistants: Claude by Anthropic,
Codex by OpenAI and Gemini by Google. They wrote and checked a lot of the code
with me, and they're credited on the commits they worked on.

## License

GPL-3.0-or-later. See `LICENSE`.
