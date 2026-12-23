# SPDX-FileCopyrightText: 2026 orlfman
# SPDX-License-Identifier: GPL-3.0-or-later

# In front of every test. One partition on each disk.
for disk in /dev/nvme?n1; do echo ',,' | sfdisk -q "$disk"; done
sleep 1
user() { setpriv --reuid 1000 --regid 1000 --clear-groups "$@"; }
title() { echo; echo "== $*"; }
