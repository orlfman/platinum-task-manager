# SPDX-FileCopyrightText: 2026 orlfman
# SPDX-License-Identifier: GPL-3.0-or-later

chmod 666 /dev/zfs
zpool create -f tank /dev/nvme0n1p1; dd if=/dev/urandom of=/tank/file bs=1M count=100 status=none; zpool sync
title "Another pool of the same name while the app runs: nvme0n1, then nvme1n1, then can't tell"
user probe 1 6 6 & app=$!
sleep 3
zpool destroy tank; zpool create -f tank /dev/nvme1n1p1; dd if=/dev/urandom of=/tank/file bs=1M count=400 status=none; zpool sync
sleep 6; chmod 600 /dev/zfs; mkdir -p /mnt/other; mount -t tmpfs t /mnt/other # Any mount makes it ask again, and now nobody can.
wait $app; chmod 666 /dev/zfs; zpool destroy tank

zpool create -f tank /dev/nvme0n1p1; mkdir -p /mnt/home; zfs create -o mountpoint=/mnt/home tank/home; zfs create -o mountpoint=none tank/free
dd if=/dev/urandom of=/mnt/home/file bs=1M count=250 status=none; zpool sync
line() { title "$*"; user probe | grep nvme0n1; zfs list -Hpo name,used,available,refquota,usedbyrefreservation -r tank; }
line "Without limits"
zfs set refquota=64M tank; zpool sync; line "refquota on the first dataset: no change"
zfs set reservation=1500M tank/home; zpool sync; line "And 1.5 GB reserved below it: used goes up, the sum stays"
zfs set reservation=none tank/home; zfs set quota=1G tank/home; zfs destroy tank/free; zpool sync; line "Nothing below without a limit: no numbers"
zfs set refquota=none tank; zfs set quota=none tank/home; zfs set refreservation=500M tank; zpool sync
line "500 MB reserved: used and available still add up to the same"
zpool destroy tank

zpool create -f tank /dev/nvme4n1p1; zfs create tank/root; cp -a /bin /sbin /usr /lib /lib64 /tank/root/; mkdir -p /tank/root/{proc,sys,dev,tmp}
mount -t proc p /tank/root/proc; mount --rbind /sys /tank/root/sys; mount --rbind /dev /tank/root/dev
title "/ on the last disk: it comes first and is selected (*)"; chroot /tank/root /bin/setpriv --reuid 1000 --regid 1000 --clear-groups /bin/probe
