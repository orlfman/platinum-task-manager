// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "diskmounts.h"
#include "data/samplefile_p.h"

#include <QFileInfo>
#include <QHash>

#include <algorithm>
#include <array>
#include <cmath>
#include <dirent.h>
#include <linux/openat2.h>
#include <poll.h>
#include <set>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <sys/sysmacros.h>

namespace About
{
namespace
{
using namespace Qt::StringLiterals;
using Detail::Fd;
using Detail::number;

// Empty optional when it can't be read, or is longer than the limit: half a
// list would be worse than none.
std::optional<QByteArray> contents(int fd, qsizetype limit)
{
    QByteArray result;
    char buffer[4096];
    for (;;) {
        const auto size = ::read(fd, buffer, sizeof(buffer));
        if (size < 0 && errno == EINTR)
            continue;
        if (size < 0 || result.size() + size > limit)
            return {};
        if (size == 0)
            return result;
        result.append(buffer, size);
    }
}

std::optional<QByteArray> contents(int directory, const QByteArray &path)
{
    const Fd fd(::openat(directory, path.constData(), O_RDONLY | O_CLOEXEC));
    return fd.value < 0 ? std::nullopt : contents(fd.value, 4096);
}

std::optional<QByteArray> contents(const QByteArray &path)
{
    return contents(AT_FDCWD, path);
}

std::shared_ptr<const int> shared(int fd)
{
    return {new int(fd), [](const int *value) {
        ::close(*value);
        delete value;
    }};
}

// Every name in a folder, broken links included. Empty optional when it's
// there but can't be listed.
std::optional<QByteArrayList> names(const QByteArray &path)
{
    const std::unique_ptr<DIR, int (*)(DIR *)> folder(::opendir(path.constData()), ::closedir);
    if (!folder)
        return errno == ENOENT ? std::optional(QByteArrayList()) : std::nullopt;
    QByteArrayList result;
    for (;;) {
        errno = 0;
        const auto *entry = ::readdir(folder.get());
        if (!entry)
            return errno ? std::nullopt : std::optional(result);
        if (entry->d_name[0] != '.')
            result << entry->d_name;
    }
}

// Spaces, tabs, newlines and backslashes appear as \ooo.
QByteArray unescaped(QByteArrayView text)
{
    QByteArray result;
    result.reserve(text.size());
    const auto octal = [](char c) { return c >= '0' && c <= '7'; };
    for (qsizetype i = 0; i < text.size(); ++i) {
        if (text[i] == '\\' && i + 3 < text.size() && octal(text[i + 1]) && octal(text[i + 2]) && octal(text[i + 3])) {
            result.append(char((text[i + 1] - '0') * 64 + (text[i + 2] - '0') * 8 + (text[i + 3] - '0')));
            i += 3;
        } else {
            result.append(text[i]);
        }
    }
    return result;
}

std::optional<quint64> deviceNumber(QByteArrayView text)
{
    const auto colon = text.indexOf(':');
    if (colon < 0)
        return {};
    const auto major = number<unsigned>(text.first(colon)), minor = number<unsigned>(text.sliced(colon + 1));
    return major && minor ? std::optional<quint64>(makedev(*major, *minor)) : std::nullopt;
}

bool below(const QByteArray &path, const QByteArray &folder)
{
    return folder == "/" ? path != "/" : path.startsWith(folder) && path.size() > folder.size() && path[folder.size()] == '/';
}

// The number of a device below /dev. Never leaves that one filesystem, so a
// strange name can't lead to a server or start an automount.
std::optional<quint64> blockDevice(const QByteArray &name)
{
    const Fd dev(::open("/dev", O_PATH | O_DIRECTORY | O_CLOEXEC));
    open_how how{};
    how.flags = O_PATH | O_CLOEXEC;
    how.resolve = RESOLVE_BENEATH | RESOLVE_NO_XDEV | RESOLVE_NO_MAGICLINKS;
    // Linux 5.6. Without it there is no safe way, and no answer.
    const Fd fd(dev.value < 0 ? -1 : int(::syscall(SYS_openat2, dev.value, name.constData(), &how, sizeof(how))));
    struct stat info{};
    if (fd.value < 0 || ::fstat(fd.value, &info) != 0 || !S_ISBLK(info.st_mode))
        return {};
    return info.st_rdev;
}

// Block devices in sysfs, from a partition or a stack down to listed disks.
class DeviceTree
{
public:
    DeviceTree(const DiskInventory &inventory, const SystemPaths &paths) : m_inventory(inventory), m_paths(paths) {}

    QString folder(quint64 device) const
    {
        return QFileInfo(m_paths.path(u"sys/dev/block/%1:%2"_s.arg(major(device)).arg(minor(device)))).canonicalFilePath();
    }

    // False when some part isn't a listed disk.
    bool disks(const QString &device, QList<DiskId> &result)
    {
        m_visited.clear();
        return walk(device, result, 10);
    }

    quint64 bytes(const QString &device) const
    {
        if (device.isEmpty())
            return 0;
        const auto sectors = number<quint64>(contents(QFile::encodeName(device + u"/size"_s)).value_or(QByteArray()));
        return sectors && *sectors <= std::numeric_limits<quint64>::max() / 512 ? *sectors * 512 : 0;
    }

private:
    bool walk(const QString &device, QList<DiskId> &result, int depth)
    {
        if (device.isEmpty() || depth == 0)
            return false;
        if (!m_visited.insert(device).second)
            return true;
        if (QFileInfo::exists(device + u"/partition"_s))
            return walk(QFileInfo(device).path(), result, depth - 1);
        const auto parts = names(QFile::encodeName(device + u"/slaves"_s));
        if (!parts)
            return false;
        if (!parts->isEmpty()) {
            bool complete = true;
            for (const auto &part : *parts) // A link to nowhere gives an empty path, and that's incomplete.
                complete &= walk(QFileInfo(device + u"/slaves/"_s + QFile::decodeName(part)).canonicalFilePath(), result, depth - 1);
            return complete;
        }
        struct stat info{};
        if (::stat(QFile::encodeName(device).constData(), &info) != 0)
            return false;
        const auto disk = std::ranges::find(m_inventory.disks, quint64(info.st_ino), [](const Disk &d) { return d.id.node; });
        if (disk == m_inventory.disks.end())
            return false;
        if (!result.contains(disk->id))
            result.append(disk->id);
        return true;
    }

    const DiskInventory &m_inventory;
    const SystemPaths &m_paths;
    std::set<QString> m_visited;
};

// The names of these folders are UUIDs. They only lead to the devices folder
// inside and are dropped with this object.
struct BtrfsMembers {
    std::vector<QStringList> filesystems; // Canonical device folders of each.

    explicit BtrfsMembers(const SystemPaths &paths)
    {
        const auto root = QFile::encodeName(paths.path(u"sys/fs/btrfs/"_s));
        for (const auto &entry : names(root).value_or(QByteArrayList())) {
            QStringList members;
            const auto folder = root + entry + "/devices/";
            // A missing member keeps its place as an empty path.
            for (const auto &member : names(folder).value_or(QByteArrayList()))
                members << QFileInfo(QFile::decodeName(folder + member)).canonicalFilePath();
            // A device that is missing altogether has no link, only an entry
            // in devinfo (btrfs_sysfs_add_device, Linux 5.6 and newer).
            const auto info = root + entry + "/devinfo/";
            const auto devices = names(info).value_or(QByteArrayList());
            const bool all = devices.size() == members.size() && std::ranges::all_of(devices, [&](const QByteArray &device) {
                return contents(info + device + "/missing").value_or(QByteArray()).trimmed() == "0";
            });
            if (!all && !members.isEmpty())
                members << QString();
            if (!members.isEmpty())
                filesystems.push_back(members);
        }
    }
};

// Better places first: / and /home, a whole filesystem before a bind mount of
// one of its folders, then the shortest path.
bool betterMount(const DiskMount &a, const DiskMount &b)
{
    const auto key = [](const DiskMount &m) {
        return std::make_tuple(m.path != "/", m.path != "/home", m.type != "btrfs" && m.root != "/", m.path.size(), m.path);
    };
    return key(a) < key(b);
}

// Types that can't hang while a path is walked through them.
bool walkable(const QByteArray &type)
{
    static constexpr std::array types{"ext2", "ext3", "ext4", "xfs", "btrfs", "f2fs", "exfat", "vfat", "tmpfs", "ramfs",
        "devtmpfs", "squashfs", "erofs", "zfs", "bcachefs", "ntfs3", "overlay"};
    return std::ranges::any_of(types, [&](const char *known) { return type == known; });
}
}

QList<DiskMount> parseMountInfo(QByteArrayView text)
{
    QList<DiskMount> result;
    while (!text.isEmpty()) {
        const auto newline = text.indexOf('\n');
        auto line = newline < 0 ? text : text.first(newline);
        text = newline < 0 ? QByteArrayView() : text.sliced(newline + 1);
        // 36 35 98:0 /root /mount/point rw,noatime master:1 - ext3 /dev/root rw
        QList<QByteArrayView> fields;
        while (!line.isEmpty()) {
            const auto space = line.indexOf(' ');
            fields << (space < 0 ? line : line.first(space));
            line = space < 0 ? QByteArrayView() : line.sliced(space + 1);
        }
        const auto dash = fields.indexOf(QByteArrayView("-"), 6);
        if (dash < 0 || fields.size() < dash + 3)
            continue;
        const auto id = number<int>(fields[0]), parent = number<int>(fields[1]);
        const auto device = deviceNumber(fields[2]);
        if (!id || !parent || !device || !fields[4].startsWith('/'))
            continue;
        result.append({*id, *parent, *device, unescaped(fields[3]), unescaped(fields[4]), fields[dash + 1].toByteArray(),
                       unescaped(fields[dash + 2])});
    }
    return result;
}

DiskMountWatch::DiskMountWatch(int fd) : m_file(fd < 0 ? nullptr : shared(fd)) {}

bool DiskMountWatch::changed()
{
    // mounts_poll() compares with the moment the file was opened, and counts
    // every mount and unmount.
    pollfd file{m_file ? *m_file : -1, POLLPRI, 0};
    if (!m_changed)
        m_changed = !m_file || ::poll(&file, 1, 0) != 0;
    return m_changed;
}

std::optional<QList<DiskMount>> readDiskMounts(const SystemPaths &paths, DiskMountWatch *watch)
{
    const int fd = ::open(QFile::encodeName(paths.path(u"proc/self/mountinfo"_s)).constData(), O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return {};
    DiskMountWatch opened(fd);
    // Containers can add hundreds of lines, but not endlessly many.
    const auto text = contents(fd, 8 << 20);
    if (watch)
        *watch = std::move(opened);
    return text ? std::optional(parseMountInfo(*text)) : std::nullopt;
}

QList<DiskFilesystem> diskFilesystems(const QList<DiskMount> &mounts, const DiskInventory &inventory,
                                      const SystemPaths &paths, const DiskSources &sources)
{
    DeviceTree tree(inventory, paths);
    std::optional<BtrfsMembers> btrfs;
    struct Entry {
        QString key;
        DiskFilesystem filesystem;
    };
    std::vector<Entry> entries;
    for (const auto &mount : mounts) {
        quint64 device = mount.device;
        if (major(device) == 0) {
            // Only a source below /dev names a device. Anything else is a
            // server, a pool or just a word.
            if (!mount.source.startsWith("/dev/"))
                continue;
            if (sources.deviceNumber) {
                device = sources.deviceNumber(mount.source).value_or(0);
            } else {
                device = blockDevice(mount.source.sliced(5)).value_or(0);
            }
            if (!device)
                continue;
        }
        const auto folder = tree.folder(device);
        if (folder.isEmpty())
            continue;
        QStringList members{folder};
        bool moreDisks = false;
        if (mount.type == "btrfs") {
            if (!btrfs)
                btrfs.emplace(paths);
            const auto &all = btrfs->filesystems;
            const auto has = [&](const QStringList &list) { return list.contains(folder); };
            if (std::ranges::count_if(all, has) == 1)
                members = *std::ranges::find_if(all, has);
            else
                moreDisks = true;
        }
        members.sort();
        const auto key = members.join(u'\n');
        const auto known = std::ranges::find(entries, key, &Entry::key);
        if (known != entries.end()) {
            if (betterMount(mount, known->filesystem.mount))
                known->filesystem.mount = mount;
            continue;
        }
        DiskFilesystem filesystem;
        filesystem.mount = mount;
        filesystem.moreDisks = moreDisks;
        for (const auto &member : std::as_const(members)) {
            filesystem.complete &= tree.disks(member, filesystem.disks);
            filesystem.deviceBytes += tree.bytes(member);
        }
        if (!filesystem.disks.isEmpty())
            entries.push_back({key, filesystem});
    }
    QHash<int, qsizetype> byId;
    QMultiHash<int, qsizetype> children;
    for (qsizetype i = 0; i < mounts.size(); ++i) {
        byId[mounts[i].id] = i;
        children.insert(mounts[i].parent, i);
    }
    // Follows the parents up to /. A sibling mounted on the same folder or on
    // one above it takes this one's place in the path.
    const auto findWay = [&](DiskFilesystem &filesystem) {
        const auto *mount = &filesystem.mount;
        const auto covered = [&](const DiskMount &parent, const QByteArray &path, int except) {
            const auto [first, last] = children.equal_range(parent.id);
            return std::any_of(first, last, [&](qsizetype i) {
                const auto &other = mounts[i];
                return other.id != except && other.id != parent.id && (other.path == path || below(path, other.path));
            });
        };
        if (covered(*mount, mount->path, 0))
            return false;
        filesystem.way << mount->id;
        while (mount->path != "/") {
            const auto parent = byId.constFind(mount->parent);
            if (parent == byId.cend() || filesystem.way.contains(mount->parent))
                return false;
            const auto &above = mounts[*parent];
            if (covered(above, mount->path, mount->id))
                return false;
            // Right below this one, like systemd's automounts, it's never
            // walked through.
            if (above.path != mount->path) {
                if (!walkable(above.type))
                    return false;
                filesystem.way << above.id;
            }
            mount = &above;
        }
        return true;
    };
    QList<DiskFilesystem> result;
    for (auto &entry : entries) {
        auto &filesystem = entry.filesystem;
        filesystem.reachable = findWay(filesystem);
        result.append(filesystem);
    }
    std::ranges::sort(result, {}, [](const DiskFilesystem &f) {
        return std::make_tuple(f.mount.path != "/", f.mount.path != "/home", f.mount.path);
    });
    return result;
}

void markSystemDisks(DiskInventory &inventory, const QList<DiskMount> &mounts, const SystemPaths &paths,
                     const DiskSources &sources)
{
    for (auto &disk : inventory.disks)
        disk.system.reset();
    // What is seen at / now. A live system has an overlay or a memory disk there.
    const auto root = std::find_if(mounts.crbegin(), mounts.crend(), [](const DiskMount &m) { return m.path == "/"; });
    if (root == mounts.crend())
        return;
    const auto found = diskFilesystems({*root}, inventory, paths, sources);
    if (found.isEmpty())
        return;
    const bool certain = found.front().complete && !found.front().moreDisks;
    for (auto &disk : inventory.disks) {
        if (found.front().disks.contains(disk.id))
            disk.system = true;
        else if (certain)
            disk.system = false;
    }
}

DiskMountName diskMountName(const QByteArray &path)
{
    const auto whole = QFile::decodeName(path);
    for (const auto &media : {u"/run/media/"_s, u"/media/"_s}) {
        if (!whole.startsWith(media))
            continue;
        const auto user = whole.indexOf(u'/', media.size());
        if (user < 0 || user + 1 == whole.size())
            break;
        // udisks falls back to the UUID when there is no label: 4 or 8 hex
        // digits a part, or 16 in one for NTFS.
        const auto identifier = [](QStringView part) {
            return part.size() >= 8 && std::ranges::all_of(part, [](QChar c) {
                return c == u'-' || (c >= u'0' && c <= u'9') || (c.toLower() >= u'a' && c.toLower() <= u'f');
            });
        };
        const auto parts = QStringView(whole).sliced(user + 1).split(u'/', Qt::SkipEmptyParts);
        const auto last = parts.isEmpty() ? QStringView() : parts.last();
        return {identifier(last) ? QString() : last.toString(), std::ranges::any_of(parts, identifier) ? QString() : whole};
    }
    return {whole, whole};
}

DiskSpaceRule diskSpaceRule(const DiskFilesystem &filesystem, const DiskInventory &inventory)
{
    // With an unknown part it could be on a server or a disk that sleeps.
    const bool known = !filesystem.disks.isEmpty() && std::ranges::all_of(filesystem.disks, [&](const DiskId &id) {
        const auto disk = std::ranges::find(inventory.disks, id, &Disk::id);
        return disk != inventory.disks.end() && disk->available;
    });
    if (!known || !filesystem.reachable || !filesystem.complete || filesystem.moreDisks)
        return DiskSpaceRule::Never;
    // These add up counters they keep in memory: ext4_statfs, xfs_fs_statfs,
    // btrfs_statfs, f2fs_statfs, exfat_statfs and ext2_statfs in Linux v7.3.
    static constexpr std::array memory{"ext2", "ext3", "ext4", "xfs", "btrfs", "f2fs", "exfat"};
    const auto &type = filesystem.mount.type;
    if (std::ranges::any_of(memory, [&](const char *known) { return type == known; }))
        return DiskSpaceRule::Always;
    if (type != "vfat")
        return DiskSpaceRule::Never;
    // fat_statfs() counts the free clusters on the disk once per mount. An SSD
    // that is built in has nothing to spin up.
    const bool solid = std::ranges::all_of(filesystem.disks, [&](const DiskId &id) {
        const auto disk = std::ranges::find(inventory.disks, id, &Disk::id);
        return !disk->removable && (disk->type == DiskType::Nvme || disk->type == DiskType::Ssd);
    });
    return solid ? DiskSpaceRule::Always : DiskSpaceRule::WhenAwake;
}

bool diskAwake(const Disk &disk, const SystemPaths &paths)
{
    const auto devices = QFileInfo(paths.path(u"sys/devices"_s)).canonicalFilePath();
    // The block device and an NVMe controller say unsupported. The PCI or USB
    // device further up is the one that sleeps.
    const auto awake = [&](QString folder) {
        if (folder.isEmpty() || devices.isEmpty() || !folder.startsWith(devices + u'/'))
            return false;
        for (; folder.size() > devices.size(); folder.truncate(folder.lastIndexOf(u'/'))) {
            const auto path = QFile::encodeName(folder + u"/power/runtime_status"_s);
            const auto status = contents(path);
            if (!status) {
                if (::access(path.constData(), F_OK) == 0 || errno != ENOENT)
                    return false;
                continue;
            }
            if (status->trimmed() != "active" && status->trimmed() != "unsupported")
                return false;
        }
        return true;
    };
    const auto block = paths.path(u"sys/block/"_s) + QString::fromLatin1(disk.kernelName);
    if (!awake(QFileInfo(block).canonicalFilePath()))
        return false;
    if (!disk.multipath)
        return true;
    // Its own folder is virtual. The controllers behind it aren't.
    const auto subsystem = block + u"/device/"_s;
    const auto entries = names(QFile::encodeName(subsystem));
    if (!entries)
        return false;
    int controllers = 0;
    for (const auto &entry : *entries) {
        if (entry.size() < 5 || !entry.startsWith("nvme") || !std::all_of(entry.begin() + 4, entry.end(), [](char c) { return c >= '0' && c <= '9'; }))
            continue;
        ++controllers;
        if (!awake(QFileInfo(subsystem + QString::fromLatin1(entry)).canonicalFilePath()))
            return false;
    }
    return controllers > 0;
}

bool disksReady(const DiskFilesystem &filesystem, const DiskInventory &inventory, const SystemPaths &paths)
{
    return !filesystem.disks.isEmpty() && std::ranges::all_of(filesystem.disks, [&](const DiskId &id) {
        const auto disk = std::ranges::find(inventory.disks, id, &Disk::id);
        return disk != inventory.disks.end() && disk->available && diskPresent(*disk, paths) && diskAwake(*disk, paths);
    });
}

namespace
{
struct OpenMount {
    Fd fd;
    bool replaced = false;
};

OpenMount openMount(const DiskFilesystem &filesystem, DiskMountWatch &watch)
{
    // One folder at a time. The last step of a path neither starts an automount
    // without O_DIRECTORY (follow_automount) nor follows a link, so by going
    // step by step none of them does. The handles live only for this call and
    // never keep a disk busy.
    constexpr int flags = O_PATH | O_NOFOLLOW | O_CLOEXEC;
    const auto mountId = [](int fd) -> std::optional<int> {
        const auto info = contents("/proc/self/fdinfo/" + QByteArray::number(fd));
        const auto at = info ? info->indexOf("mnt_id:") : -1;
        if (at < 0)
            return {};
        const auto end = info->indexOf('\n', at);
        return number<int>(QByteArrayView(*info).sliced(at + 7, (end < 0 ? info->size() : end) - at - 7));
    };
    Fd fd(::open("/", flags));
    auto id = fd.value < 0 ? std::nullopt : mountId(fd.value);
    for (const auto &part : filesystem.mount.path.split('/')) {
        if (!id)
            return {};
        // The kernel gives a number out again soon after an unmount. Only while
        // the list hasn't changed is it still the mount that was meant, so this
        // comes before every step into it, with the handle holding on to it.
        if (!filesystem.way.contains(*id) || watch.changed())
            return {{}, true};
        if (part.isEmpty())
            continue;
        if (part == "." || part == "..")
            return {};
        Fd next(::openat(fd.value, part.constData(), flags));
        if (next.value < 0)
            return {{}, errno == ENOENT || errno == ENOTDIR};
        fd = std::move(next);
        id = mountId(fd.value);
    }
    if (!id)
        return {};
    if (*id != filesystem.mount.id || watch.changed())
        return {{}, true};
    return {std::move(fd), false};
}

quint64 identity(const OpenMount &mount)
{
#ifndef STATX_MNT_ID_UNIQUE
    constexpr unsigned STATX_MNT_ID_UNIQUE = 0x4000U;
#endif
    struct statx info{};
    const bool known = ::statx(mount.fd.value, "", AT_EMPTY_PATH | AT_STATX_DONT_SYNC, STATX_MNT_ID_UNIQUE, &info) == 0
        && (info.stx_mask & STATX_MNT_ID_UNIQUE);
    return known ? info.stx_mnt_id : 0;
}
}

quint64 diskMountIdentity(const DiskFilesystem &filesystem, DiskMountWatch &watch)
{
    const auto mount = openMount(filesystem, watch);
    return mount.fd.value < 0 ? 0 : identity(mount);
}

DiskSpaceAnswer readDiskSpace(const DiskFilesystem &filesystem, DiskMountWatch &watch,
                              const std::function<bool(quint64 identity)> &may)
{
    const auto mount = openMount(filesystem, watch);
    if (mount.fd.value < 0)
        return {{}, mount.replaced};
    const auto unique = identity(mount);
    if (may && !may(unique))
        return {};
    struct statvfs space{};
    if (::fstatvfs(mount.fd.value, &space) != 0)
        return {};
    const quint64 unit = space.f_frsize;
    quint64 total, unused, available;
    if (space.f_bfree > space.f_blocks || __builtin_mul_overflow(quint64(space.f_blocks), unit, &total)
        || __builtin_mul_overflow(quint64(space.f_bfree), unit, &unused)
        || __builtin_mul_overflow(quint64(space.f_bavail), unit, &available)) {
        return {};
    }
    return {DiskSpace{total, total - unused, available}, false, unique};
}

bool DiskThermometer::open(const Disk &disk, const SystemPaths &paths)
{
    *this = {};
    // Reading a hard disk's temperature can keep it from ever spinning down
    // (Documentation/hwmon/drivetemp.rst). A multipath disk has one per path.
    if (!disk.available || disk.multipath || disk.removable || (disk.type != DiskType::Nvme && disk.type != DiskType::Ssd))
        return false;
    const auto wanted = disk.type == DiskType::Nvme ? QByteArrayView("nvme") : QByteArrayView("drivetemp");
    const auto device = QFile::encodeName(paths.path(u"sys/block/"_s)) + disk.kernelName + "/device/";
    // Older kernels put the NVMe sensor next to the controller's files, newer
    // ones and drivetemp below hwmon/.
    for (const auto &folder : {device, device + "hwmon/"}) {
        for (const auto &entry : names(folder).value_or(QByteArrayList())) {
            if (!entry.startsWith("hwmon") || entry == "hwmon")
                continue;
            const int fd = ::open((folder + entry).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
            if (fd < 0)
                continue;
            m_folder = shared(fd);
            if (contents(fd, "name").value_or(QByteArray()).trimmed() == wanted && diskPresent(disk, paths))
                return true;
            m_folder.reset();
        }
    }
    return false;
}

std::optional<int> DiskThermometer::degrees(const char *file, int least, int most, bool *failed) const
{
    errno = 0;
    const auto text = m_folder ? contents(*m_folder, file) : std::nullopt;
    if (failed)
        *failed = !text && errno != ENOENT;
    const auto value = text ? number<int>(*text) : std::nullopt;
    if (!value || *value < least * 1000 || *value > most * 1000)
        return {};
    return int(std::lround(*value / 1000.));
}

std::optional<int> DiskThermometer::readCelsius()
{
    if (!m_folder || finished())
        return {};
    const auto now = degrees("temp1_input", -40, 125);
    m_failures = now ? 0 : m_failures + 1;
    return now;
}

DiskThermometer::Limit DiskThermometer::readNextLimit() const
{
    Limit limit;
    if (needsLimit())
        limit.celsius = degrees(m_limits == 0 ? "temp1_max" : "temp1_crit", 40, 120, &limit.failed);
    return limit;
}

void DiskThermometer::keep(const Limit &limit)
{
    if (needsLimit())
        (m_limits == 0 ? m_warning : m_critical) = limit.celsius;
    ++m_limits;
}
}
