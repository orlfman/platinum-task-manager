# Platinum Task Manager

A small, fast system information app for Linux. Right now it shows your
distribution, kernel and Plasma version, how much memory you have and how much
is free, your swap, and every running app with how much memory it uses.
Right-click an app to choose Close Application or End Task. With the app list
focused, you can also select an app and press Delete to open the End Task
confirmation. Click the Settings gear at the bottom of the sidebar or press
F10 to take a screenshot, switch the Share column between RAM and CPU, open
the GitHub repository, or quit.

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

## Seeing it with other Plasma themes

To check how it looks with stock KDE Plasma, whatever theme you use
yourself, run one of these from the source folder. Each opens the app in a
separate window running its own small KWin, and leaves your desktop
settings alone. Close that window when you're done.

```bash
tools/preview-plasma-light.sh
tools/preview-plasma-dark.sh
```

`tools/preview-plasma.sh --help` lists the options, such as `--installed` to
show the installed copy or `--screenshot file.png` to save a picture.

## License

GPL-3.0-or-later. See `LICENSE`.

## Credits

Tux by Larry Ewing (lewing@isc.tamu.edu), created with The GIMP. See
`tux/CREDITS.md`.
