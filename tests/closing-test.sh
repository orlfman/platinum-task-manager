#!/bin/bash
# SPDX-FileCopyrightText: 2026 orlfman
# SPDX-License-Identifier: GPL-3.0-or-later

# How the real program ends: normally with every destructor, and without them
# while a thread is still busy with a drive that doesn't answer.
set -euo pipefail
app=$1 preload=$2
scratch=$PTM_TEST_BUS_DIR
export XDG_CURRENT_DESKTOP=KDE QT_QPA_PLATFORM=offscreen HOME="$scratch/home"
mkdir -p "$HOME" "$scratch"/net/{wayland-sessions,Pictures,applications}
printf '[Desktop Entry]\nName=Plasma\nX-KDE-PluginInfo-Version=6.8.3\n' > "$scratch/net/wayland-sessions/plasma.desktop"
printf 'XDG_PICTURES_DIR="%s/net/Pictures"\n' "$scratch" > "$XDG_CONFIG_HOME/user-dirs.dirs"
# A sanitizer's library has to come first.
asan=$(ldd "$app" | awk '/libasan/ { print $3 }')

run() { # name, end: normal, early or either, environment
    local name=$1 end=$2 status=0 output start now
    shift 2
    start=${EPOCHREALTIME/./}
    output=$(env XDG_DATA_DIRS="$scratch/net:/usr/share" LD_PRELOAD="${asan:+$asan:}$preload" "$@" timeout -s KILL 20 "$app" 2>"$scratch/errors") || status=$?
    now=${EPOCHREALTIME/./}
    echo "$name: status $status, $(((now - start) / 1000)) ms, $(tr '\n' ' ' <<< "$output")"
    local expected=$'closing\ntorn down'
    [[ $end == early ]] && expected=closing
    # 100 ms for a thread that's stuck, and some for a slow computer.
    if [[ $name == version* || $name == "menu folder" ]] && ((now - start > 700000)); then
        echo "FAIL: $name takes too long"
        failed=1
    fi
    if [[ $status != 0 ]] || { [[ $end != either ]] && [[ $output != "$expected" ]]; }; then
        cat "$scratch/errors"
        echo "FAIL: $name"
        failed=1
    fi
}
failed=0
run "nothing busy" normal
run "version of the desktop" early PTM_CLOSE_HANG="$scratch/net/wayland-sessions"
# The app list. Closing before anybody has noticed the stall, and after it. The
# next start has the name of the service again (it would only activate the first).
for page in "" 1; do
    run "menu folder${page:+, noticed}" early PTM_CLOSE_HANG="$scratch/net/applications" PTM_CLOSE_LATER="$page"
    run "started again" normal
done
run "screenshot" early PTM_CLOSE_HANG="$scratch/net/Pictures" PTM_CLOSE_SCREENSHOT=1
[[ -z $(ls "$scratch/net/Pictures") ]] || { echo "FAIL: a picture that was never saved"; failed=1; }
# Fast enough for a normal end or not. It must not crash.
for ms in 1 10 30 100; do
    run "the drive comes back after $ms ms" either PTM_CLOSE_HANG="$scratch/net/wayland-sessions" PTM_CLOSE_RELEASE=$ms
    run "the menu folder comes back after $ms ms" either PTM_CLOSE_HANG="$scratch/net/applications" PTM_CLOSE_RELEASE=$ms
done
# A slow but healthy drive still gets the whole picture.
run "slow screenshot" normal PTM_CLOSE_HANG="$scratch/net/Pictures" PTM_CLOSE_SCREENSHOT=1 PTM_CLOSE_RELEASE=400
picture=$(ls "$scratch"/net/Pictures/*.png)
[[ $(tail -c 8 "$picture" | head -c 4) == IEND ]] || { echo "FAIL: half a picture"; failed=1; }
# One that takes too long leaves no picture that looks finished (#735).
rm "$picture"
run "half a screenshot" early PTM_CLOSE_SCREENSHOT=1 PTM_CLOSE_HALF=1
[[ -z $(find "$scratch/net/Pictures" -name '*.png') ]] || { echo "FAIL: half a picture"; failed=1; }
exit $failed
