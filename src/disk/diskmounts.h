// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "diskhistory.h"

#include <algorithm>
#include <array>

namespace About
{
// One line of /proc/self/mountinfo, unescaped.
struct DiskMount {
    int id = 0, parent = 0;
    quint64 device = 0; // makedev(). Major 0 for filesystems like Btrfs.
    QByteArray root, path, type, source;
    bool operator==(const DiskMount &) const = default;
};

// Knows whether anything was mounted or unmounted since the list was read.
class DiskMountWatch
{
public:
    DiskMountWatch() = default;
    explicit DiskMountWatch(int fd); // Takes it over.
    bool changed();

private:
    std::shared_ptr<const int> m_file;
    bool m_changed = false; // The kernel tells only once.
};

QList<DiskMount> parseMountInfo(QByteArrayView text);
std::optional<QList<DiskMount>> readDiskMounts(const SystemPaths &paths = {}, DiskMountWatch *watch = nullptr);

// A mounted filesystem with every listed disk under it.
struct DiskFilesystem {
    DiskMount mount; // Where to show it, of all the places it's mounted.
    QList<DiskId> disks;
    quint64 deviceBytes = 0;
    bool complete = true; // False when something under it isn't a listed disk.
    bool moreDisks = false; // It can't name its other disks, or misses some.
    QByteArray pool; // Of ZFS. The mount stands for all its datasets.
    // Nothing hides it, and nothing on the way can hang.
    bool reachable = true;
    QList<int> way; // The mounts its path may lead through, itself included.
};

// Reads only sysfs attributes that the kernel answers from memory. Unplaced
// tells whether a pool is mounted that can't be traced to its disks.
QList<DiskFilesystem> diskFilesystems(const QList<DiskMount> &mounts, const DiskInventory &inventory,
                                      const SystemPaths &paths = {}, const DiskSources &sources = {},
                                      bool *unplaced = nullptr);
// Sets Disk::system, or leaves it unset where that isn't certain.
void markSystemDisks(DiskInventory &inventory, const QList<DiskMount> &mounts, const SystemPaths &paths = {},
                     const DiskSources &sources = {});

// The name for the page: removable media lose the user's name, and a name that
// is the filesystem's UUID is replaced.
struct DiskMountName {
    QString shown, path; // The path is empty when it would give an identifier away.
};
DiskMountName diskMountName(const QByteArray &path);

enum class DiskSpaceRule {
    Never, // Another process, the network, or a type nobody has checked.
    Always, // Answered from memory.
    WhenAwake, // Reads the disk the first time.
};
// Without a motor as far as anybody can tell, so asking it starts nothing.
bool diskSolid(const Disk &disk);
DiskSpaceRule diskSpaceRule(const DiskFilesystem &filesystem, const DiskInventory &inventory);

// For Disk::power.
QByteArrayList diskPowerFiles(const Disk &disk, const SystemPaths &paths = {});
// False when the disk or anything it hangs from is suspended, or can't tell.
// A multipath disk needs all of its controllers awake.
bool diskAwake(const Disk &disk, const SystemPaths &paths = {});
// Every disk under it is the one in the inventory, readable and awake.
bool disksReady(const DiskFilesystem &filesystem, const DiskInventory &inventory, const SystemPaths &paths = {});

struct DiskSpaceAnswer {
    std::optional<DiskSpace> space;
    bool replaced = false; // The mount list is out of date.
    quint64 identity = 0; // See diskMountIdentity().
};
// Can wait for the disk. Opens the mount itself, one folder at a time, and
// stops at anything that wasn't in the list or when the list has changed since.
// May is asked with the mount's identity right before the call that can wait.
DiskSpaceAnswer readDiskSpace(const DiskFilesystem &filesystem, DiskMountWatch &watch,
                              const std::function<bool(quint64 identity)> &may = {}, const DiskSources &sources = {});
// A number that no other mount gets until the next start, unlike DiskMount::id.
// 0 when it can't tell, as before Linux 6.8. Never waits for a disk.
quint64 diskMountIdentity(const DiskFilesystem &filesystem, DiskMountWatch &watch);

// NVMe and SATA SSDs only. Each read sends a command to the drive.
class DiskThermometer
{
public:
    // Finds the sensor without reading it. False: this disk has none.
    bool open(const Disk &disk, const SystemPaths &paths = {});
    std::optional<int> readCelsius();
    // Three failures in a row, until the page is opened again.
    bool finished() const { return m_failures >= 3; }
    // One at a time, because on NVMe each can be a command to the drive. One
    // that failed waits for the next temperature, three times at most.
    bool needsLimit() const { return nextLimit() < m_limits.size(); }
    // Nothing is remembered until keep(), so an answer that came at the wrong
    // moment leaves the limit to be read again.
    struct Limit {
        std::optional<int> celsius;
        bool failed = false; // The drive has this limit and couldn't tell it.
    };
    Limit readNextLimit() const;
    void keep(const Limit &limit);
    std::optional<int> warning() const { return m_limits[0].celsius; }
    std::optional<int> critical() const { return m_limits[1].celsius; }

private:
    std::optional<int> degrees(const char *file, int least, int most, bool *failed = nullptr) const;
    struct LimitState {
        std::optional<int> celsius;
        bool known = false, waits = false;
        int failures = 0;
    };
    size_t nextLimit() const
    {
        return size_t(std::ranges::find_if(m_limits, [](const LimitState &l) { return !l.known && !l.waits; }) - m_limits.begin());
    }
    std::shared_ptr<const int> m_folder; // An open folder can't become another drive's.
    std::array<LimitState, 2> m_limits; // temp1_max, temp1_crit
    int m_failures = 0;
};
}
