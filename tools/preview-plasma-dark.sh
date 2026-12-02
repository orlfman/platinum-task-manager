#!/bin/bash
# Platinum Task Manager in a nested KWin window with stock KDE Plasma in dark
# mode. Same options as tools/preview-plasma.sh (--installed, --screenshot
# FILE, --size WxH, --binary PATH).
exec "$(dirname "$(readlink -f "$0")")/preview-plasma.sh" --theme dark "$@"
