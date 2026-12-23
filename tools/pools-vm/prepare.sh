#!/bin/bash
# SPDX-FileCopyrightText: 2026 orlfman
# SPDX-License-Identifier: GPL-3.0-or-later

# Unpacks the packages in build/pools-vm/packages and builds the bcachefs
# module. Needed once, and again for newer packages. See README.md.
set -eu
data=$(realpath "$(dirname "$0")/../..")/build/pools-vm
shopt -s nullglob
cd "$data/packages"
zfs=(./linux-cachyos-zfs-*.pkg.tar.zst)
[ ${#zfs[@]} = 1 ] || { echo "Expected one linux-cachyos-zfs package in $data/packages"; exit 1; }
work=$(mktemp -d "$data/prepare.XXXX")
trap 'rm -rf -- "$work"' EXIT
for file in ./*.pkg.tar.zst; do
    LC_ALL=C pacman-key --verify "$file.sig" "$file" 2>&1 | grep -q 'Good signature' || { echo "Bad signature: $file"; exit 1; }
    tar --force-local --zstd -xf "$file" -C "$work"
done
for sum in ./rust-src-*.sha256; do sha256sum --quiet -c "$sum"; tar -xJf "${sum%.sha256}" -C "$work"; done

modules=("$work"/usr/lib/modules/*)
release=$(basename "${modules[0]}")
host=/usr/lib/modules/$release
[ -f "$host/vmlinuz" ] || { echo "The ZFS package is for Linux $release, which isn't installed."; exit 1; }
mkdir -p "$data/kernel" "$data/programs/bin" "$data/programs/lib"
cp "$host/vmlinuz" "$data/kernel/vmlinuz"
echo "$release" > "$data/kernel/release"

order=()
add() { # A module of this kernel, after those it needs.
    local file dependency
    file=$(modinfo -k "$release" -n "$1" 2>/dev/null) && [ -f "$file" ] || return 0
    for dependency in $(modinfo -F depends "$file" | tr , ' '); do add "$dependency"; done
    [[ " ${order[*]} " == *" $1 "* ]] && return 0
    zstd -dqf "$file" -o "$data/kernel/$1.ko"
    order+=("$1")
}
add nvme
add ntfs
add ntfs3
for name in spl zfs; do
    zstd -dqf "${modules[0]}/extramodules/$name.ko.zst" -o "$data/kernel/$name.ko"
    order+=("$name")
done

echo "Building bcachefs for Linux $release, one to two minutes"
source=("$work"/usr/src/bcachefs-*)
library=("$work"/rust-src-*/rust-src/lib/rustlib/src/rust/library)
# Without a network: its Makefile would look for a ready-made module online.
if (cd "${source[0]}" && PATH="$work/usr/bin:$PATH" RUST_LIB_SRC="${library[0]}" \
        unshare -rn make -j"$(nproc)" -C "$host/build" M="${source[0]}" LLVM=1 modules) > "$data/bcachefs-build.log" 2>&1; then
    built="${source[0]}/src/fs/bcachefs/bcachefs.ko"
    for dependency in $(modinfo -F depends "$built" | tr , ' ') $(modinfo -F softdep "$built" | tr ' ' '\n' | grep -v :); do add "$dependency"; done
    cp "$built" "$data/kernel/bcachefs.ko"
    order+=(bcachefs)
else
    echo "bcachefs didn't build, see $data/bcachefs-build.log. ZFS works without it."
fi
printf '%s\n' "${order[@]}" > "$data/kernel/order"
cp "$work"/usr/bin/{zfs,zpool,mount.zfs,bcachefs,mkntfs,ntfs-3g} "$data/programs/bin/"
cp -a "$work"/usr/lib/*.so* "$data/programs/lib/"
echo "Ready: tools/pools-vm/run.sh"
