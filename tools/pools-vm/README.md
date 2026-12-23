# ZFS, bcachefs and NTFS test machine

Runs the Disk page's own code on real ZFS, bcachefs and NTFS, in a virtual machine
with five empty disks that are files. Nothing is installed, and no real disk is
touched. For use on this project's development machine.

```bash
tools/pools-vm/run.sh              # all tests, side by side
tools/pools-vm/run.sh zfs          # or by name: zfs, zfs-broken, zfs-changes, zfs-busy, bcachefs, ntfs, ntfs-hangs
```

Each title says what to expect. The numbers have to match those of `zfs list`
and `df` printed below them. The exit code only says whether every machine
got to its end: read the output.

The disks are in memory when `/tmp` is a tmpfs with 16 GB free and 32 GB of memory
are available. Otherwise a full run writes about 6 GB to a drive: the one with the
folder that `build/pools-vm/fallback` names, a file with one line, or else
the project's. `PTM_VM_MEMORY=no` skips the memory.

`probe.cpp` starts the app's disk thread as an ordinary user and prints what the
page would get. `*` is the disk that's selected first. It's built with `build/release`, or the folder in `PTM_BUILD`.
A new test is one more `.sh` file here. `common.sh` runs in front of it.

## What it needs

- KVM and `qemu-system-x86_64`, `zstd`, `cpio`, `g++`.
- The downloads in `build/pools-vm/packages` and what `prepare.sh` made of
  them, with the kernel, in `build/pools-vm/kernel` and `programs`. Git ignores
  `build/`, so they are only on the machine they were downloaded to. Don't
  commit them: they are other projects' packages, with licenses of their own.

`run.sh` uses its own copy of the kernel, so it keeps working after the
system's kernel is updated.

## Newer versions

Needed only to test another version, or when `build/` was deleted. **Ask the
user before downloading anything.** Put these in `build/pools-vm/packages`, one
version of each, and run `tools/pools-vm/prepare.sh` (two minutes):

| File | From | Tested |
| --- | --- | --- |
| `linux-cachyos-zfs`, the ZFS module | CachyOS mirror | 7.3.9-1 |
| `zfs-utils` | CachyOS mirror | 2.4.5-1 |
| `bcachefs-dkms`, the module's source | CachyOS mirror | 1.40.2-1.1 |
| `bcachefs-tools` | CachyOS mirror | 1.40.2-1.1 |
| `ntfs-3g` | CachyOS mirror | 2026.11.30-1.1 |
| `ntfsprogs`, makes NTFS disks | CachyOS mirror | 2026.11.30-1.1 |
| `libntfs-3g`, for both of them | CachyOS mirror | 2026.11.30-1.1 |
| `rust-bindgen` | CachyOS mirror | 0.73.2-1.1 |
| `rust-src-<version>.tar.xz` | `https://static.rust-lang.org/dist/` | 1.98.0 |

- `pacman -Sp <package>` prints the address of a package. Take the `.sig` next
  to it as well, and the `.sha256` for `rust-src`. `prepare.sh` checks them.
- The ZFS module fits one kernel only, and that one has to be installed with
  its headers. `rust-src` has to be the version of `rustc --version`.
- If bcachefs doesn't build, ZFS can still be tested.
