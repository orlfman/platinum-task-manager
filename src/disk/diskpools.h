// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "diskmounts.h"

#include <map>

// ZFS mounts name a dataset, and nothing in /sys or /proc says which disks its
// pool is on or how full it is. The scripted output (-H, -p) of ZFS's own tools
// does. They ask the kernel's module through /dev/zfs, which every user may.
namespace About
{
// The pool of a mounted dataset. Empty for anything else.
QByteArray diskPoolName(const DiskMount &mount);

// zpool list -HvPLp <pool>
std::optional<DiskPool> parseDiskPool(QByteArrayView text, const QByteArray &pool);
// The last transaction group the pool has written. Empty while it's writing the
// next one, and when it doesn't tell. Its space only changes while it writes,
// so everything read between two equal answers belongs together.
std::optional<quint64> readDiskPoolState(const QByteArray &pool, const SystemPaths &paths = {});
// Space of the whole pool, its datasets and snapshots, after redundancy. Empty
// when limits of its first dataset hide how much is free. statvfs() knows only
// the one dataset it's asked for.
// It can take several questions. More is asked before each but the first.
std::optional<DiskSpace> readDiskPoolSpace(const QByteArray &pool, const DiskSources &sources = {}, const std::function<bool()> &more = {});

// Runs zpool, zfs or stat, the first argument, for three seconds at most: a
// pool that lost its disks or a FUSE server can keep them waiting for good.
// Input becomes its standard input. Empty optional: not installed, failed, too
// late, or one for the same purpose is still stuck.
std::optional<QByteArray> runDiskTool(const QByteArrayList &arguments, int input = -1, const QByteArray &purpose = "zfs");

// Which pool is on which devices, kept between looks. For one thread.
//
// Another pool can take over the name, and another disk the path. Neither can
// happen without a change of mounts or disks, so an answer counts only as long
// as there was none since before the question.
class DiskPools
{
public:
    // Before anything else, whenever the mounts or disks were read again.
    void check(const QList<DiskMount> &mounts, const DiskInventory &inventory, const SystemPaths &paths = {});
    // What is certain now.
    std::optional<DiskPool> known(const QByteArray &pool) const;
    // It was known until something changed.
    bool outdated(const QByteArray &pool) const;
    // When it was asked last, whatever has changed since. 0: never.
    qint64 asked(const QByteArray &pool) const;
    // Asks when it isn't known or half a minute old. True: known() has another
    // answer now. After a failure it isn't known any more.
    bool update(const QByteArray &pool, const DiskSources &sources, qint64 nowMs);

private:
    static constexpr qint64 LifetimeMs = 30000;
    struct Entry {
        std::optional<DiskPool> pool;
        bool certain = false;
        std::optional<qint64> askedMs;
        qint64 lastMs = 0;
        QList<DiskMount> mounts;
    };
    std::map<QByteArray, Entry> m_pools;
    QList<DiskId> m_disks;
    DiskMountWatch m_watch;
};
}
