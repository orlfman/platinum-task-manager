# SPDX-FileCopyrightText: 2026 orlfman
# SPDX-License-Identifier: GPL-3.0-or-later

mkdir -p /mnt/{a,b,c,d,z}
for i in 0 1 2 3; do mkntfs -Q -q /dev/nvme${i}n1p1; done
mkfs.ext4 -q /dev/nvme4n1p1; mount /dev/nvme4n1p1 /mnt/z
# This one can be made to hold back an answer that the kernel waits for.
LD_PRELOAD=/usr/lib/delay.so ntfs-3g /dev/nvme0n1p1 /mnt/a
n=1; for name in b c d; do ntfs-3g /dev/nvme${n}n1p1 /mnt/$name; n=$((n + 1)); done
tools() { ps -C stat -o pid=,ppid=,state=,wchan:30=; echo "$(ps -C stat -o pid= | grep -c .) stat processes"; }
servers=$(ps -C ntfs-3g -o pid=)

title "One can't even be killed: a, without a number. The others with one, and one stat process in D"
echo hold > /work/hold; user probe --steady 3 5 & app=$!
sleep 9; tools; rm /work/hold; sleep .7
title "Released: no stat process is left before the next look, and that has the number"; tools; wait $app

title "The same without a thread to be had: it goes on, and a has its number after the release"
echo hold > /work/hold; user bash -c 'ulimit -u 3; exec probe --steady 2 5' & app=$!
sleep 4.5; ps -T -C probe -o comm=; rm /work/hold; wait $app; echo "exit $?"

title "Four don't answer: the ext4 one has its number from the first look on"
kill -STOP $servers; user probe --steady 2

title "The app ends in the middle: no stat process is left, and it can be ejected"
user probe 1 | grep -c nvme; tools
kill -CONT $servers; sleep 1; umount /mnt/a && echo ejected
