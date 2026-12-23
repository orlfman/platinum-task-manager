# SPDX-FileCopyrightText: 2026 orlfman
# SPDX-License-Identifier: GPL-3.0-or-later

# Three drivers: ntfs3, the kernel's ntfs (new since 7.1) and ntfs-3g (FUSE).
title "Setup, three ntfs mounts"
for i in 0 1 2; do mkntfs -Q -q /dev/nvme${i}n1p1; done
mkfs.ext4 -q /dev/nvme3n1p1; mkdir -p /mnt/{ntfs3,ntfs,ntfs-3g,ext4}
mount -t ntfs3 /dev/nvme0n1p1 /mnt/ntfs3; mount -t ntfs /dev/nvme1n1p1 /mnt/ntfs; ntfs-3g /dev/nvme2n1p1 /mnt/ntfs-3g; mount /dev/nvme3n1p1 /mnt/ext4
grep -E " /mnt/" /proc/self/mountinfo
for name in ntfs3 ntfs ntfs-3g; do dd if=/dev/urandom of=/mnt/$name/file bs=1M count=300 status=none; done; sync
title "All three with numbers, as in df"; user probe; df -B1 /mnt/*
kill -STOP $(ps -C ntfs-3g -o pid=)
title "ntfs-3g doesn't answer: a row without numbers, the others as before"; user probe 5
kill -CONT $(ps -C ntfs-3g -o pid=); sleep 1
title "And it answers again"; user probe | grep ntfs-3g
kill -KILL $(ps -C ntfs-3g -o pid=); sleep 1
title "ntfs-3g has crashed: a row without numbers"; user probe
