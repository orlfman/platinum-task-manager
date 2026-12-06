#!/bin/bash
# SPDX-FileCopyrightText: 2026 orlfman
# SPDX-License-Identifier: GPL-3.0-or-later
# Platinum Task Manager in a nested KWin window with stock KDE Plasma in light
# mode. Same options as tools/preview-plasma.sh (--installed, --screenshot
# FILE, --size WxH, --binary PATH).
exec "$(dirname "$(readlink -f "$0")")/preview-plasma.sh" --theme light "$@"
