#!/bin/bash
# SPDX-FileCopyrightText: 2026 orlfman
# SPDX-License-Identifier: GPL-3.0-or-later

# Runs the app's disk code on real ZFS, bcachefs and NTFS in a throwaway virtual
# machine. See README.md. run.sh [test ...], all of them by default.
set -eu
here=$(realpath "$(dirname "$0")")
project=$(realpath "$here/../..")
data=$project/build/pools-vm
build=${PTM_BUILD:-$project/build/release}
[ -f "$data/kernel/order" ] || { echo "Run tools/pools-vm/prepare.sh first."; exit 1; }
[ -r /dev/kvm ] && [ -w /dev/kvm ] || { echo "No access to /dev/kvm"; exit 1; }
cmake --build "$build" --target about-system-data > /dev/null
# The disks are thrown away, and all tests together write more than 6 GB. So
# they go to memory if /tmp is there and both have plenty of room, for the
# machines as well. Otherwise to the folder named in build/pools-vm/fallback.
place=$data
if [ "${PTM_VM_MEMORY:-yes}" = yes ] && [ "$(findmnt -nro FSTYPE -T /tmp)" = tmpfs ] \
    && [ "$(df --output=avail -k /tmp | tail -1)" -gt $((16 * 1024 * 1024)) ] \
    && [ "$(awk '/^MemAvailable:/ {print $2}' /proc/meminfo)" -gt $((32 * 1024 * 1024)) ]; then
    place=/tmp
elif [ -f "$data/fallback" ]; then
    other=$(head -1 "$data/fallback")
    if [ -d "$other" ] && [ -w "$other" ] && [ "$(df --output=avail -k "$other" | tail -1)" -gt $((16 * 1024 * 1024)) ]; then
        place=$other
    fi
fi
echo "Disks in $place"
work=$(mktemp -d "$place/ptm-pools-vm.XXXX")
trap 'rm -rf -- "$work"' EXIT

# The machine's system: a few programs of this computer and what they load.
root=$work/root
mkdir -p "$root"/{proc,sys,dev,tmp,run,mnt,etc,work,modules,usr/bin,usr/lib/locale}
ln -s usr/bin "$root/bin"; ln -s usr/bin "$root/sbin"; ln -s usr/lib "$root/lib"; ln -s usr/lib "$root/lib64"; ln -s bin "$root/usr/sbin"
for name in bash seq chroot cat ls mount umount mkdir dd sleep timeout insmod sfdisk mkfs.ext4 kill stat chmod setpriv sync grep sed head tail ps df cp tr date rm; do
    cp -L "/usr/bin/$name" "$root/usr/bin/"
done
cp "$data"/programs/bin/* "$root/usr/bin/"
cp -a "$data"/programs/lib/* "$root/usr/lib/"
cp -rL /usr/lib/locale/C.utf8 "$root/usr/lib/locale/"
cp "$data"/kernel/*.ko "$data/kernel/order" "$root/modules/"
cp "$here/init" "$root/init"
cc -O2 -shared -fPIC "$here/delay.c" -o "$root/usr/lib/delay.so"
chmod +x "$root/init"
g++ -std=c++20 -fPIC -O2 -I"$project/src" "$here/probe.cpp" "$build"/lib{about-system-data,ptm-rapl,ptm-priv}.a \
    $(pkg-config --cflags --libs Qt6Core) -lKF6ConfigCore -lKF6CoreAddons -ludev -o "$root/usr/bin/probe"
for round in 1 2 3; do # Libraries need libraries.
    for library in $(LD_LIBRARY_PATH="$root/usr/lib" ldd "$root"/usr/bin/* "$root"/usr/lib/*.so* 2>/dev/null | grep -oE '/[^ :]+\.so[^ :]*' | sort -u); do
        [ -e "$root/usr/lib/$(basename "$library")" ] || cp -L "$library" "$root/usr/lib/"
    done
done
(cd "$root" && find . | cpio -o -H newc --quiet | zstd -1 -q) > "$work/system"

machine() { # One test with five empty 2 GB disks, for 90 seconds at most.
    local dir=$work/$1 disks=() i
    mkdir -p "$dir/files/work"
    cat "$here/common.sh" "$here/$1.sh" > "$dir/files/work/job.sh"
    (cat "$work/system"; cd "$dir/files" && find . | cpio -o -H newc --quiet | zstd -1 -q) > "$dir/image"
    for i in 1 2 3 4 5; do
        truncate -s 2G "$dir/disk$i"
        disks+=(-drive "file=$dir/disk$i,if=none,id=d$i,format=raw,cache=unsafe" -device "nvme,serial=t$i,drive=d$i")
    done
    timeout 90 qemu-system-x86_64 -enable-kvm -cpu host -smp 4 -m 4G -nographic -no-reboot -net none -kernel "$data/kernel/vmlinuz" \
        -initrd "$dir/image" -append "console=ttyS0 quiet loglevel=3 panic=-1" "${disks[@]}" < /dev/null 2>&1 | tr -d '\r' > "$dir/output" || true
}
tests=("$@")
[ $# -gt 0 ] || tests=(zfs zfs-broken zfs-changes zfs-busy bcachefs ntfs ntfs-hangs)
for name in "${tests[@]}"; do
    [ -f "$here/$name.sh" ] || { echo "No such test: $name"; exit 1; }
    machine "$name" &
done
wait
failed=0
for name in "${tests[@]}"; do
    echo "######## $name"
    sed -n '/^== /,/^VM-DONE/p' "$work/$name/output"
    grep -q '^VM-DONE' "$work/$name/output" || { echo "It didn't finish. The last lines:"; tail -20 "$work/$name/output"; failed=1; }
done
exit $failed
