# SPDX-FileCopyrightText: 2026 orlfman
# SPDX-License-Identifier: GPL-3.0-or-later

chmod 666 /dev/zfs
zpool create -f raid raidz1 /dev/nvme0n1p1 /dev/nvme1n1p1 /dev/nvme2n1p1
dd if=/dev/urandom of=/raid/file bs=1M count=500 status=none; zpool sync
zpool create -f big /dev/nvme3n1p1; zfs create -V 200M big/volume; sleep 1
mkfs.ext4 -q /dev/zd0; mkdir -p /mnt/volume; mount /dev/zd0 /mnt/volume; zfs unmount big
title "RAID-Z on three disks, and a pool with only a volume mounted: can't tell"; user probe
echo "zfs list, used and available:"; zfs list -Hpo used,available raid
umount /mnt/volume
zpool create -f hung /dev/nvme4n1p1
title "One more pool, on the last disk"; user probe
echo 1 > /sys/block/nvme4n1/device/device/remove; sleep 1
dd if=/dev/zero of=/hung/file bs=1M count=20 status=none & sleep 1; sync & sleep 5
title "Its disk pulled out while writing: gone, the others as before"; user probe 8
echo "Stuck in the kernel:"; ps -eo stat,comm | grep '^D'
