# SPDX-FileCopyrightText: 2026 orlfman
# SPDX-License-Identifier: GPL-3.0-or-later

chmod 666 /dev/zfs
zpool create -f tank /dev/nvme0n1p1; mkdir -p /mnt/home; zfs create -o mountpoint=/mnt/home tank/home; zfs create -o mountpoint=none tank/free
dd if=/dev/urandom of=/mnt/home/file bs=1M count=200 status=none
zfs set refquota=64M tank; zpool sync
title "At rest: one sum"; user probe --space tank 3
tail -3 /proc/spl/kstat/zfs/tank/txgs
for pause in 0 0.002 0.005 0.02; do
    (while :; do zfs set reservation=1500M tank/home; sleep $pause; zfs set reservation=none tank/home; sleep $pause; done) & loop=$!
    title "A reservation comes and goes, ${pause} s apart: the same sum, or no answer"; user probe --space tank 6
    kill $loop; wait $loop 2>/dev/null
done
(while :; do dd if=/dev/urandom of=/mnt/home/more bs=1M count=300 status=none; rm /mnt/home/more; done) & loop=$!
title "Written to all the time: the same sum, or no answer"; user probe --space tank 6
kill $loop; wait $loop 2>/dev/null
