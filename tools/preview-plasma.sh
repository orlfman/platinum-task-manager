#!/bin/bash
# SPDX-FileCopyrightText: 2026 orlfman
# SPDX-License-Identifier: GPL-3.0-or-later
# Open Platinum Task Manager in a nested KWin window on your desktop, by
# default with stock KDE Plasma 6.8 settings (Breeze style and title bar,
# Breeze Light colors, Noto Sans, Breeze icons), whatever theme your own
# session uses. Shortcuts: tools/preview-plasma-light.sh, -dark.sh.
#
#   tools/preview-plasma.sh [options]
#
#   --theme light|dark|current
#                           light: stock Plasma, Breeze Light (default).
#                           dark: stock Plasma with Breeze Dark colors and
#                           Breeze Dark icons.
#                           current: your own Plasma settings and theme.
#   --installed             run ~/.local/bin/platinum-task-manager instead of
#                           the build in build/release.
#   --binary PATH           run this executable instead.
#   -- [ARG ...]            pass arguments to the binary (e.g. -- this --per-core).
#   --size WxH              nested window size (default 1000x700).
#   --screenshot FILE       save a PNG of the nested screen after 6 s.
#   -h, --help              show this help.
#
# Close the nested window (or press Ctrl+C) to stop. Everything runs on its
# own D-Bus session, so it can't touch your real desktop's services or your
# running copy of the app, and the temporary config is deleted afterwards.
set -euo pipefail

here=$(cd "$(dirname "$(readlink -f "$0")")/.." && pwd)

usage() { sed -n '4,26p' "$0" | sed 's/^# \{0,1\}//'; }

preview_args=("$@")
theme=light
binary=$here/build/release/platinum-task-manager
size=1000x700
shot=
binary_args=()
while [ $# -gt 0 ]; do
    case $1 in
    --) shift; binary_args=("$@"); break ;;
    --theme) theme=${2:-}; shift 2 ;;
    --installed) binary=$HOME/.local/bin/platinum-task-manager; shift ;;
    --binary) binary=$(readlink -f -- "${2:-}"); shift 2 ;;
    --size) size=${2:-}; shift 2 ;;
    --screenshot) shot=$(readlink -m -- "${2:-}"); shift 2 ;;
    -h | --help) usage; exit 0 ;;
    *) echo "Unknown option: $1 (see --help)" >&2; exit 2 ;;
    esac
done
case $theme in light | dark | current) ;; *) echo "--theme must be light, dark or current" >&2; exit 2 ;; esac
[[ $size =~ ^([0-9]+)x([0-9]+)$ ]] || { echo "--size must look like 1000x700" >&2; exit 2; }
width=${BASH_REMATCH[1]} height=${BASH_REMATCH[2]}
[ -x "$binary" ] || {
    echo "No executable at $binary. Build first (cmake --build build/release) or use --installed." >&2
    exit 1
}
[ -n "${WAYLAND_DISPLAY:-}" ] || { echo "Run this from your Plasma Wayland session." >&2; exit 1; }
tools=(kwin_wayland dbus-run-session setsid)
[ "$theme" != dark ] || tools+=(plasma-apply-colorscheme kwriteconfig6)
for tool in "${tools[@]}"; do
    command -v "$tool" >/dev/null || { echo "Missing $tool." >&2; exit 1; }
done
[ -z "$shot" ] || command -v spectacle >/dev/null || { echo "--screenshot needs spectacle." >&2; exit 1; }

# Outer half: start a private D-Bus session and run the inner half in it.
# The bus daemon and the portals it starts are chatty, so their output goes
# to a log that is only kept if something fails.
if [ -z "${PTM_PREVIEW_INNER:-}" ]; then
    session=
    stop_status=0
    stop_session() {
        if [ -z "$session" ]; then
            stop_status=$1
            return
        fi
        trap '' INT TERM HUP
        if ! kill -TERM -- "-$session" 2>/dev/null; then
            # The child may still be on its way into setsid, or just entering it.
            kill -TERM -- "$session" 2>/dev/null || true
            kill -TERM -- "-$session" 2>/dev/null || true
        fi
        wait "$session" 2>/dev/null || true
        # A bus service activated during shutdown joins the group after the
        # first signal (#27); signal the group once more now that it's done.
        kill -TERM -- "-$session" 2>/dev/null || true
        rm -f "$log"
        exit "$1"
    }
    trap 'stop_session 130' INT
    trap 'stop_session 143' TERM HUP
    log=$(mktemp "${XDG_RUNTIME_DIR:-/tmp}/ptm-preview-log.XXXXXX")
    if [ "$stop_status" -ne 0 ]; then
        rm -f "$log"
        exit "$stop_status"
    fi
    # Keep job control off so setsid can use the tracked PID without forking.
    # Running in the background lets this shell handle signals while waiting.
    set +m
    PTM_PREVIEW_INNER=1 setsid dbus-run-session -- "$0" "${preview_args[@]}" 2>"$log" &
    session=$!
    if [ "$stop_status" -ne 0 ]; then
        stop_session "$stop_status"
    fi
    status=0
    wait "$session" || status=$?
    # dbus-run-session stops its bus daemon but not the services the bus
    # started (xdg-desktop-portal-kde, ksecretd): they stay behind on a dead
    # bus, counted against whatever app launched the preview. They are still
    # in the session's process group, so stop the group.
    kill -TERM -- "-$session" 2>/dev/null || true
    if [ "$status" -ne 0 ] && [ "$status" -ne 130 ]; then
        echo "Preview failed (exit $status). Log: $log" >&2
    else
        rm -f "$log"
    fi
    exit "$status"
fi

# Inner half: runs on the private bus.
tmp=$(mktemp -d "${XDG_RUNTIME_DIR:-/tmp}/ptm-preview.XXXXXX")
socket=ptm-preview-$$
kwin=
app=
cleanup() {
    # The outer half signals the group a second time to catch late bus
    # services (#27); that signal must not cut this cleanup short.
    trap '' INT TERM HUP
    [ -z "$app" ] || kill "$app" 2>/dev/null || true
    [ -z "$kwin" ] || kill "$kwin" 2>/dev/null || true
    wait 2>/dev/null || true
    rm -rf "$tmp"
}
trap cleanup EXIT
trap 'exit 130' INT TERM

if [ "$theme" != current ]; then
    mkdir -p "$tmp/config" "$tmp/cache"
    export XDG_CONFIG_HOME=$tmp/config XDG_CACHE_HOME=$tmp/cache
    # Plasma puts ~/.config/kdedefaults (your global theme's defaults) first
    # in XDG_CONFIG_DIRS; leaving it out gives upstream Plasma defaults.
    export XDG_CONFIG_DIRS=/etc/xdg
fi
if [ "$theme" = dark ]; then
    # Writes into the temporary XDG_CONFIG_HOME only (exported above).
    plasma-apply-colorscheme BreezeDark >"$tmp/colors.log" 2>&1 || {
        echo "Couldn't apply Breeze Dark:" >&2
        cat "$tmp/colors.log" >&2
        exit 1
    }
    kwriteconfig6 --file "$XDG_CONFIG_HOME/kdeglobals" --group Icons --key Theme breeze-dark
fi
unset QT_STYLE_OVERRIDE QT_QPA_PLATFORMTHEME

kwin_wayland --socket "$socket" --width "$width" --height "$height" --no-lockscreen >"$tmp/kwin.log" 2>&1 &
kwin=$!
for _ in $(seq 100); do
    [ -S "$XDG_RUNTIME_DIR/$socket" ] && break
    kill -0 "$kwin" 2>/dev/null || break
    sleep 0.05
done
if [ ! -S "$XDG_RUNTIME_DIR/$socket" ]; then
    echo "Nested KWin didn't start:" >&2
    tail -n 20 "$tmp/kwin.log" >&2
    exit 1
fi

WAYLAND_DISPLAY=$socket QT_QPA_PLATFORM=wayland QT_QPA_PLATFORMTHEME=kde "$binary" "${binary_args[@]}" >"$tmp/app.log" 2>&1 &
app=$!
echo "Platinum Task Manager ($theme Plasma theme) is open in a nested KWin window."
echo "Close that window or press Ctrl+C here to stop."

if [ -n "$shot" ]; then
    sleep 6
    if WAYLAND_DISPLAY=$socket QT_QPA_PLATFORM=wayland spectacle -b -n -f -o "$shot" >/dev/null 2>&1; then
        echo "Screenshot saved: $shot"
    else
        echo "Screenshot failed." >&2
    fi
fi

wait "$kwin" || true
