# SPDX-FileCopyrightText: 2026 orlfman
# SPDX-License-Identifier: GPL-3.0-or-later

mkdir -p /mnt/three /mnt/one
bcachefs format -f --replicas=2 /dev/nvme0n1p1 /dev/nvme1n1p1 /dev/nvme2n1p1 > /dev/null 2>&1
mount -t bcachefs /dev/nvme0n1p1:/dev/nvme1n1p1:/dev/nvme2n1p1 /mnt/three
bcachefs format -f /dev/nvme3n1p1 > /dev/null 2>&1; mount -t bcachefs /dev/nvme3n1p1 /mnt/one
dd if=/dev/urandom of=/mnt/three/file bs=1M count=300 status=none; sync
title "Three disks, and one alone"; user probe
df -B1 /mnt/three /mnt/one
bcachefs device offline -f /dev/nvme2n1p1
title "One offline: a row without numbers on two, can't tell for the rest"; user probe
umount /mnt/three; mount -t bcachefs -o degraded /dev/nvme0n1p1:/dev/nvme1n1p1 /mnt/three
title "Mounted without it: the same"; user probe
