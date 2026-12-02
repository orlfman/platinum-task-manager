# Platinum Task Manager

A small, fast system information app for Linux. Right now it shows your
distribution, kernel and Plasma version, how much memory you have and how much
is free, your swap, and every running app with how much memory it uses. You
can close an app or end it from the Edit menu.

CPU and GPU views, graphs, and more task manager features are on the way. The
main goal is to stay light: it should barely show up in its own list.

It started as the About This Computer window from my Mac OS 9 Plasma theme and
is now its own app. Both can be installed and run at the same time.

## Building

You need CMake, Ninja, Qt 6, and a few KDE Frameworks. On Arch or CachyOS:

```bash
sudo pacman -S --needed cmake ninja qt6-base kconfig kcoreaddons kiconthemes kwindowsystem plasma-workspace
```

Then build it from the source folder:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=$HOME/.local
cmake --build build
```

You can run it straight from there with `./build/platinum-task-manager`, or
install it for your user so it shows up in the app menu under System:

```bash
cmake --install build
```

That puts the program in `~/.local/bin`, a small helper in
`~/.local/lib/platinum-task-manager`, and the menu entry in
`~/.local/share/applications`. To remove all of it again, from the same build
folder:

```bash
cmake --build build --target uninstall
```

For a system-wide install, use `-DCMAKE_INSTALL_PREFIX=/usr` and run the
install with sudo.

## Credits

Tux by Larry Ewing (lewing@isc.tamu.edu), created with The GIMP. See
`tux/CREDITS.md`.
