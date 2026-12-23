# SPDX-FileCopyrightText: 2026 orlfman
# SPDX-License-Identifier: GPL-3.0-or-later

zpool create -f tank mirror /dev/nvme0n1p1 /dev/nvme1n1p1 cache /dev/nvme2n1p1 spare /dev/nvme3n1p1
zfs create tank/home
dd if=/dev/urandom of=/tank/home/file bs=1M count=300 status=none
zfs snapshot tank/home@one; rm /tank/home/file # Only the snapshot holds it now.
mkfs.ext4 -q /dev/nvme4n1p1; mkdir -p /mnt/other; mount /dev/nvme4n1p1 /mnt/other; zpool sync
title "No permission: can't tell, except the ext4 disk"; user probe
chmod 666 /dev/zfs # As ZFS's udev rule does.
title "Mirror, cache and spare: three disks, the spare not mounted"; user probe
echo "zfs list, used and available:"; zfs list -Hpo used,available tank
zpool offline tank /dev/nvme1n1p1
title "One half offline: can't tell for that disk"; user probe
zpool online tank /dev/nvme1n1p1; zfs create tank/root; cp -a /bin /sbin /usr /lib /lib64 /tank/root/
mkdir -p /tank/root/{proc,sys,dev,tmp,home}
mount -t proc p /tank/root/proc; mount --rbind /sys /tank/root/sys; mount --rbind /dev /tank/root/dev
mount -t zfs -o zfsutil tank/home /tank/root/home
title "/ on ZFS: system=yes on its three disks"; chroot /tank/root /bin/setpriv --reuid 1000 --regid 1000 --clear-groups /bin/probe
