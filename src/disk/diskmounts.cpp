// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "diskmounts.h"
#include "diskpools.h"
#include "data/samplefile_p.h"

#include <QFileInfo>
#include <QHash>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <dirent.h>
#include <linux/openat2.h>
#include <poll.h>
#include <set>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <sys/sysmacros.h>
#include <sys/utsname.h>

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

// Which devices belong to one filesystem, from sysfs. The names of these
// folders are UUIDs. They only lead to the devices inside and are dropped with
// this object.
struct Members {
    std::vector<QStringList> filesystems; // Canonical device folders of each.

    Members(const SystemPaths &paths, const QByteArray &type)
    {
        const auto root = QFile::encodeName(paths.path(u"sys/fs/"_s)) + type + '/';
        for (const auto &entry : names(root).value_or(QByteArrayList())) {
            const auto members = type == "btrfs" ? btrfs(root + entry) : bcachefs(root + entry);
            if (!members.isEmpty())
                filesystems.push_back(members);
        }
    }

private:
    static QStringList btrfs(const QByteArray &filesystem)
    {
        QStringList members;
        const auto folder = filesystem + "/devices/";
        // A missing member keeps its place as an empty path.
        for (const auto &member : names(folder).value_or(QByteArrayList()))
            members << QFileInfo(QFile::decodeName(folder + member)).canonicalFilePath();
        // A device that is missing altogether has no link, only an entry
        // in devinfo (btrfs_sysfs_add_device, Linux 5.6 and newer).
        const auto info = filesystem + "/devinfo/";
        const auto devices = names(info).value_or(QByteArrayList());
        const bool all = devices.size() == members.size() && std::ranges::all_of(devices, [&](const QByteArray &device) {
            return contents(info + device + "/missing").value_or(QByteArray()).trimmed() == "0";
        });
        if (!all && !members.isEmpty())
            members << QString();
        return members;
    }

    // dev-0, dev-1, each with a link to its device, which goes when the device
    // does (bch2_dev_sysfs_online). One that was missing from the start has no
    // folder, and nothing else here tells.
    static QStringList bcachefs(const QByteArray &filesystem)
    {
        QStringList members;
        for (const auto &member : names(filesystem).value_or(QByteArrayList())) {
            if (member.startsWith("dev-"))
                members << QFileInfo(QFile::decodeName(filesystem + '/' + member + "/block")).canonicalFilePath();
        }
        return members;
    }
};

// bcachefs names all its devices in one word, /dev/sda1:/dev/sdb1. A single
// name can have colons too, as in by-path/pci-0000:00. Any of them will do.
std::optional<quint64> firstDevice(const QByteArray &source, const std::function<std::optional<quint64>(const QByteArray &)> &number)
{
    for (auto end = source.size(); end > 0; end = source.lastIndexOf(':', end - 1)) {
        if (const auto device = number(source.first(end)))
            return device;
    }
    return {};
}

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
        "devtmpfs", "squashfs", "erofs", "zfs", "bcachefs", "ntfs", "ntfs3", "overlay"};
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
                                      const SystemPaths &paths, const DiskSources &sources, bool *unplaced)
{
    if (unplaced)
        *unplaced = false;
    DeviceTree tree(inventory, paths);
    std::optional<Members> btrfs, bcachefs;
    struct Entry {
        QString key;
        DiskFilesystem filesystem;
        QList<DiskMount> places;
    };
    std::vector<Entry> entries;
    const auto deviceOf = [&](const QByteArray &path) -> std::optional<quint64> {
        if (!path.startsWith("/dev/"))
            return {};
        return sources.deviceNumber ? sources.deviceNumber(path) : blockDevice(path.sliced(5));
    };
    const auto lost = [unplaced] {
        if (unplaced)
            *unplaced = true;
    };
    for (const auto &mount : mounts) {
        QString key;
        QStringList members;
        bool moreDisks = false;
        const auto pool = diskPoolName(mount);
        const auto entryFor = [&] { return std::ranges::find(entries, key, &Entry::key); };
        if (!pool.isEmpty()) {
            // Every dataset has a device number of its own, but they share the
            // disks and the space, so the pool is one filesystem here.
            // There can be thousands of them, so its devices are looked up once.
            key = u"zfs "_s + QString::fromLatin1(pool);
            if (const auto same = entryFor(); same != entries.end()) {
                same->places.append(mount);
                continue;
            }
            const auto known = sources.pool ? sources.pool(pool) : std::nullopt;
            if (!known) {
                lost();
                continue;
            }
            moreDisks = !known->complete;
            if (moreDisks)
                lost(); // The missing one may well be here, only taken out of the pool.
            for (const auto &path : known->devices) {
                const auto device = deviceOf(path);
                members << (device ? tree.folder(*device) : QString());
                if (members.last().isEmpty() && path.startsWith("/dev/"))
                    lost();
            }
        } else {
            quint64 device = mount.device;
            if (major(device) == 0) {
                // Only a source below /dev names a device. Anything else is a
                // server or just a word.
                device = (mount.type == "bcachefs" ? firstDevice(mount.source, deviceOf) : deviceOf(mount.source)).value_or(0);
                if (!device) {
                    if (mount.type == "zfs" || mount.type == "bcachefs" || mount.type == "btrfs")
                        lost();
                    continue;
                }
            }
            const auto folder = tree.folder(device);
            if (folder.isEmpty())
                continue;
            members << folder;
            if (mount.type == "btrfs" || mount.type == "bcachefs") {
                // bcachefs up to Linux 6.17 has the number of its first device,
                // newer ones have none.
                auto &type = mount.type == "btrfs" ? btrfs : bcachefs;
                if (!type)
                    type.emplace(paths, mount.type);
                const auto &all = type->filesystems;
                const auto has = [&](const QStringList &list) { return list.contains(folder); };
                if (std::ranges::count_if(all, has) == 1) {
                    members = *std::ranges::find_if(all, has);
                    if (members.contains(QString()))
                        lost();
                } else {
                    moreDisks = true;
                    lost();
                }
            }
            members.sort();
            key = members.join(u'\n');
        }
        if (const auto same = entryFor(); same != entries.end()) {
            same->places.append(mount);
            continue;
        }
        DiskFilesystem filesystem;
        filesystem.moreDisks = moreDisks;
        filesystem.pool = pool;
        for (const auto &member : std::as_const(members)) {
            filesystem.complete &= tree.disks(member, filesystem.disks);
            filesystem.deviceBytes += tree.bytes(member);
        }
        if (filesystem.disks.isEmpty() && QFileInfo(members.first()).fileName().startsWith(u"zd"_s))
            lost(); // A volume in a ZFS pool. Its device doesn't tell which.
        entries.push_back({key, filesystem, {mount}});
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
        filesystem.way.clear();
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
        if (filesystem.disks.isEmpty())
            continue;
        // The best place that can be reached, else the best one.
        std::ranges::sort(entry.places, betterMount);
        filesystem.reachable = std::ranges::any_of(entry.places, [&](const DiskMount &place) {
            filesystem.mount = place;
            return findWay(filesystem);
        });
        if (!filesystem.reachable) {
            filesystem.mount = entry.places.front();
            filesystem.way.clear();
        }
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
        // udisks falls back to the UUID when there is no label, and adds a
        // number when the folder exists. Only the exact shapes, because labels
        // like 2026-12-22 consist of the same characters.
        const auto identifier = [](QStringView part) {
            static constexpr std::array shapes{
                QStringView(u"xxxx-xxxx"), // FAT and exFAT
                QStringView(u"xxxxxxxxxxxxxxxx"), // NTFS and UDF
                QStringView(u"xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx"),
                QStringView(u"xxxx-xx-xx-xx-xx-xx-xx")}; // ISO 9660, its date and time
            const auto digit = [](QChar c) { return c >= u'0' && c <= u'9'; };
            return std::ranges::any_of(shapes, [&](QStringView shape) {
                return part.size() >= shape.size() && part.size() <= shape.size() + 2
                    && std::ranges::equal(part.first(shape.size()), shape, [&](QChar c, QChar x) {
                        return x == u'-' ? c == x : digit(c) || (c.toLower() >= u'a' && c.toLower() <= u'f');
                    })
                    && std::ranges::all_of(part.sliced(shape.size()), digit);
            });
        };
        const auto parts = QStringView(whole).sliced(user + 1).split(u'/', Qt::SkipEmptyParts);
        const auto last = parts.isEmpty() ? QStringView() : parts.last();
        return {identifier(last) ? QString() : last.toString(), std::ranges::any_of(parts, identifier) ? QString() : whole};
    }
    return {whole, whole};
}

namespace
{
bool kernelFrom(int major, int minor)
{
    static const auto running = [] {
        utsname name{};
        std::pair release{0, 0};
        if (::uname(&name) == 0)
            std::sscanf(name.release, "%d.%d", &release.first, &release.second);
        return release;
    }();
    return running >= std::pair(major, minor);
}
}

DiskSpaceRule diskSpaceRule(const DiskFilesystem &filesystem, const DiskInventory &inventory)
{
    // With an unknown part it could be on a server or a disk that sleeps.
    const bool known = !filesystem.disks.isEmpty() && std::ranges::all_of(filesystem.disks, [&](const DiskId &id) {
        const auto disk = std::ranges::find(inventory.disks, id, &Disk::id);
        return disk != inventory.disks.end() && disk->available;
    });
    // ZFS knows which devices it misses and doesn't wait for those.
    if (!known || !filesystem.reachable || !filesystem.complete || (filesystem.moreDisks && filesystem.pool.isEmpty()))
        return DiskSpaceRule::Never;
    // These add up counters they keep in memory: ext4_statfs, xfs_fs_statfs,
    // btrfs_statfs, f2fs_statfs, exfat_statfs and ext2_statfs in Linux v7.3,
    // bch2_statfs in v6.7 to v6.17 and bcachefs 1.40, ntfs3's ntfs_statfs in
    // v5.15 to v7.3.
    static constexpr std::array memory{"ext2", "ext3", "ext4", "xfs", "btrfs", "f2fs", "exfat", "bcachefs", "ntfs3"};
    const auto &type = filesystem.mount.type;
    if (std::ranges::any_of(memory, [&](const char *known) { return type == known; }))
        return DiskSpaceRule::Always;
    // From Linux 6.9 on that's ntfs3 under another name, and from 7.1 on a new
    // driver that counts once, right after mounting.
    if (type == "ntfs" && kernelFrom(6, 9))
        return DiskSpaceRule::Always;
    if (type != "vfat" && type != "ntfs" && type != "fuseblk" && filesystem.pool.isEmpty())
        return DiskSpaceRule::Never;
    // fat_statfs() counts the free clusters on the disk once per mount, and so
    // does the old ntfs, whose bitmap then stays in the page cache. ZFS may
    // have to load what it knows about the pool's first dataset. fuseblk is
    // mostly ntfs-3g, which keeps the number, but it can be any program.
    const bool solid = std::ranges::all_of(filesystem.disks, [&](const DiskId &id) {
        return diskSolid(*std::ranges::find(inventory.disks, id, &Disk::id));
    });
    return solid ? DiskSpaceRule::Always : DiskSpaceRule::WhenAwake;
}

bool diskSolid(const Disk &disk)
{
    return disk.motor == false;
}

QByteArrayList diskPowerFiles(const Disk &disk, const SystemPaths &paths)
{
    const auto devices = QFile::encodeName(QFileInfo(paths.path(u"sys/devices"_s)).canonicalFilePath());
    if (disk.multipath || devices.isEmpty() || !below(disk.slot, devices))
        return {};
    QByteArrayList result;
    for (auto folder = disk.slot; folder.size() > devices.size(); folder.truncate(folder.lastIndexOf('/'))) {
        const auto file = folder + "/power/runtime_status";
        if (::access(file.constData(), F_OK) == 0 || errno != ENOENT)
            result << file;
    }
    return result;
}

bool diskAwake(const Disk &disk, const SystemPaths &paths)
{
    // The quick way: only the files that are there.
    bool complete = !disk.power.isEmpty();
    for (const auto &file : disk.power) {
        const Fd fd(::open(file.constData(), O_RDONLY | O_CLOEXEC));
        char text[16];
        const auto size = fd.value < 0 ? -1 : ::read(fd.value, text, sizeof(text));
        if (size <= 0) {
            complete = false; // Anything is possible, so look at all of it.
            break;
        }
        const auto status = QByteArrayView(text, size).trimmed();
        if (status != "active" && status != "unsupported")
            return false;
    }
    if (complete)
        return true;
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
                              const std::function<bool(quint64 identity)> &may, const DiskSources &sources)
{
    const auto mount = openMount(filesystem, watch);
    if (mount.fd.value < 0)
        return {{}, mount.replaced};
    const auto unique = identity(mount);
    if (may && !may(unique))
        return {};
    if (!filesystem.pool.isEmpty()) {
        // By its name, which can be another pool's after a change of mounts.
        const auto space = readDiskPoolSpace(filesystem.pool, sources, [&] { return !watch.changed() && (!may || may(unique)); });
        return watch.changed() ? DiskSpaceAnswer{{}, true} : DiskSpaceAnswer{space, false, unique};
    }
    const auto answer = [&](quint64 unit, quint64 blocks, quint64 free, quint64 usable) -> DiskSpaceAnswer {
        quint64 total, unused, available;
        if (free > blocks || __builtin_mul_overflow(blocks, unit, &total) || __builtin_mul_overflow(free, unit, &unused)
            || __builtin_mul_overflow(usable, unit, &available)) {
            return {};
        }
        return {DiskSpace{total, total - unused, available}, false, unique};
    };
    if (filesystem.mount.type == "fuseblk") {
        // Another program answers, and may never do so. So a third one asks,
        // which can be given up. It gets the mount itself, not its path.
        const QByteArrayList stat{"stat", "-f", "-c", "%S %b %f %a", "/proc/self/fd/0"};
        const auto text = sources.tool ? sources.tool(stat)
                                       : runDiskTool(stat, mount.fd.value, "stat " + QByteArray::number(filesystem.mount.device));
        if (watch.changed())
            return {{}, true};
        std::array<quint64, 4> values;
        const auto fields = text.value_or(QByteArray()).trimmed().split(' ');
        for (size_t i = 0; i < values.size(); ++i) {
            const auto value = fields.size() == 4 ? number<quint64>(fields[qsizetype(i)]) : std::nullopt;
            if (!value)
                return {};
            values[i] = *value;
        }
        // All zero: this user may not ask (fuse_statfs).
        return values[1] ? answer(values[0], values[1], values[2], values[3]) : DiskSpaceAnswer{};
    }
    struct statvfs space{};
    if (::fstatvfs(mount.fd.value, &space) != 0)
        return {};
    return answer(space.f_frsize, space.f_blocks, space.f_bfree, space.f_bavail);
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
    for (auto &limit : m_limits)
        limit.waits = false;
    const auto now = degrees("temp1_input", -40, 125);
    m_failures = now ? 0 : m_failures + 1;
    return now;
}

DiskThermometer::Limit DiskThermometer::readNextLimit() const
{
    Limit limit;
    if (needsLimit())
        limit.celsius = degrees(nextLimit() == 0 ? "temp1_max" : "temp1_crit", 40, 120, &limit.failed);
    return limit;
}

void DiskThermometer::keep(const Limit &limit)
{
    if (!needsLimit())
        return;
    auto &state = m_limits[nextLimit()];
    state.celsius = limit.celsius;
    state.waits = limit.failed && ++state.failures < 3;
    state.known = !state.waits;
}
}
