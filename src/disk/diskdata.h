// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "data/systemdata.h"

#include <chrono>
#include <compare>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace About
{
// Used counts what root reserved neither as used nor as available, like df.
struct DiskSpace {
    quint64 bytes = 0, used = 0, available = 0;
    bool operator==(const DiskSpace &) const = default;
};

enum class DiskType { Unknown, Nvme, SdCard, Emmc, Virtual, Usb, HardDisk, Ssd };

// The inode of the disk's sysfs folder, which the kernel never reuses while
// it runs (kernfs_new_node), and diskseq, which also changes with the medium.
struct DiskId {
    quint64 node = 0;
    quint64 sequence = 0; // Zero before Linux 5.15.
    auto operator<=>(const DiskId &) const = default;
};

struct Disk {
    DiskId id;
    QByteArray kernelName; // Changes between boots. For tooltips and paths only.
    QByteArray slot; // Sysfs path of the disk, for sorting only.
    QString model; // Untrusted text, may be empty.
    DiskType type = DiskType::Unknown;
    quint64 bytes = 0;
    // Whether it has one that a request can start. For some disks unset until
    // readDiskType() has run, or for good.
    std::optional<bool> motor;
    // The power/runtime_status of everything it hangs from, itself included.
    // They don't change as long as it's there. Empty for multipath disks.
    QByteArrayList power;
    bool removable = false;
    bool exchangeableMedia = false;
    bool multipath = false;
    // False when this row was kept from an earlier list because the disk is
    // there but can't be read. Its graph has a gap then.
    bool available = true;
    std::optional<bool> counting; // Unset until readDiskCounting() has run.
    std::optional<bool> system; // Whether / is on it. Unset when that isn't certain.
    bool operator==(const Disk &) const = default;
};

struct DiskInventory {
    static constexpr int MaxDisks = 32;
    QList<Disk> disks; // System disks, other fixed ones by slot, then removable ones as connected.
    int omitted = 0;
    bool operator==(const DiskInventory &) const = default;
};

// Replaceable for tests. Empty members read the running system.
// A ZFS pool. See diskpools.h.
struct DiskPool {
    QByteArrayList devices; // The working ones, as /dev/sda1 or a file.
    bool complete = true; // False when it misses a device.
    bool operator==(const DiskPool &) const = default;
};

struct DiskSources {
    std::function<QString(const QString &sysfsPath)> model;
    std::function<std::optional<QByteArray>(const QByteArray &kernelName, const char *field)> queue;
    // How full the filesystem at a mount point is.
    std::function<std::optional<DiskSpace>(const QByteArray &mountPoint)> space;
    // With space only: diskMountIdentity() of that place.
    std::function<quint64(const QByteArray &mountPoint)> mountIdentity;
    // The device number of a path like /dev/sda1.
    std::function<std::optional<quint64>(const QByteArray &path)> deviceNumber;
    // What is known about a ZFS pool, without waiting.
    std::function<std::optional<DiskPool>(const QByteArray &name)> pool;
    // Instead of readDiskPoolState().
    std::function<std::optional<quint64>(const QByteArray &pool)> poolState;
    // Waits that long, or until the answer isn't wanted any more.
    std::function<void(std::chrono::milliseconds)> pause;
    // The output of a command such as zpool list.
    std::function<std::optional<QByteArray>(const QByteArrayList &arguments)> tool;
    // Asked before every disk and every read that can wait. True ends the work.
    std::function<bool()> stopped;
};

// Lists local disks from attributes the kernel answers from memory. Empty
// optional: /sys/block couldn't be read or the work was stopped, so keep the
// previous list. A disk that is there but can't be read for a moment keeps its
// row from the previous list, and complete becomes false: try again later.
std::optional<DiskInventory> listDisks(const SystemPaths &paths = {}, const DiskSources &sources = {},
                                       const DiskInventory *previous = nullptr, bool *complete = nullptr);
// These two can wait for the disk: for iostats and rotational,
// queue_attr_show() takes limits_lock, and sd_revalidate_disk() holds that
// while it sends commands. Never call them on the GUI thread or the sampling
// worker. False: it couldn't be read.
bool readDiskCounting(Disk &disk, const SystemPaths &paths = {}, const DiskSources &sources = {});
// Tells hard disks from SSDs, and whether there's a motor in a USB disk. Does
// nothing when that is known already.
bool readDiskType(Disk &disk, const SystemPaths &paths = {}, const DiskSources &sources = {});
QString shortDiskModel(const QString &model);
// Whether this very disk, with the same medium, is still there.
bool diskPresent(const Disk &disk, const SystemPaths &paths = {});

struct DiskCounters {
    DiskId id;
    quint64 reads = 0, readSectors = 0, writes = 0, writtenSectors = 0;
    quint32 readMs = 0, writeMs = 0, busyMs = 0; // Printed as 32 bits, and they wrap.
    std::chrono::nanoseconds sampledAt{};

    // Always 512 bytes, whatever the disk uses (Documentation/block/stat.rst).
    quint64 readBytes() const { return readSectors * 512; }
    quint64 writtenBytes() const { return writtenSectors * 512; }
};

// Fields 1 to 10 of /sys/block/<disk>/stat. Id and time stay empty.
std::optional<DiskCounters> parseDiskStat(QByteArrayView text);

struct DiskResponse {
    double ms = 0;
    quint64 requests = 0; // Decides how many digits the average is good for.
    bool operator==(const DiskResponse &) const = default;
};

struct DiskRates {
    std::optional<double> activePercent; // Unset when the kernel's value is impossible.
    double readBytesPerSecond = 0, writtenBytesPerSecond = 0;
    std::optional<DiskResponse> response; // Unset when nothing finished.
    bool operator==(const DiskRates &) const = default;
};

// Empty when the two readings don't belong to one running count.
std::optional<DiskRates> diskRates(const DiskCounters &previous, const DiskCounters &current);

struct DiskReading {
    DiskId id;
    std::optional<DiskCounters> counters; // Empty when the disk couldn't be read.
};

// Worker-owned. Reads only stat and diskseq, which never wait for a disk.
class DiskCollector
{
public:
    using Clock = std::function<std::chrono::nanoseconds()>;
    explicit DiskCollector(const SystemPaths &paths = {}, Clock clock = {});
    ~DiskCollector();

    // Keeps the open files of disks that are still there, and how long a
    // failed one still has to wait.
    void setDisks(const DiskInventory &inventory);
    // One reading per disk in inventory order. Reuses the storage. A failed
    // disk is opened again on later calls, at growing distances. Returns true
    // after each failed attempt, because the list may be out of date.
    bool readCounters(std::vector<DiskReading> &output);

private:
    struct State;
    std::unique_ptr<State> m_state;
};

// Disks coming, going and changing media, through libudev. Without it open()
// fails and the caller scans on its own schedule.
class DiskWatcher
{
public:
    DiskWatcher();
    ~DiskWatcher();
    bool open();
    void close();
    int descriptor() const;
    // True when a scan is needed, also after lost events.
    bool drain();

private:
    struct State;
    std::unique_ptr<State> m_state;
};
}
