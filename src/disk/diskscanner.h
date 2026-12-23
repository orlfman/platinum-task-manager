// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "diskmounts.h"

#include <map>

namespace About
{
// What the page needs besides the counters.
struct DiskLook {
    quint64 visit = 0; // Changes with the page, its disk and a pause.
    quint64 mounts = 0; // Changes with every event from the mount list.
    quint64 list = 0; // Changes with the inventory. Unlike a visit, that keeps the temperature.
    DiskInventory inventory;
    QList<DiskId> shown; // Only their filesystems are asked for space.
    std::map<DiskId, qint64> finished; // DiskStore::finished().
    bool temperature = false; // Of the one disk that's shown.
};

struct DiskFindings {
    quint64 visit = 0, mounts = 0, list = 0; // Those of the look.
    std::map<DiskId, DiskDetails> details; // Every disk of the inventory.
    bool operator==(const DiskFindings &) const = default;
};

// Does everything that can wait for a disk, on a thread of its own: a disk
// that doesn't answer can block it for minutes. The destructor never waits.
class DiskScanner
{
public:
    // Both are called on the scan thread with a lock held, so they may only
    // post the result somewhere. Never called again once the destructor has
    // returned.
    // Every list has to be applied, in order: a disk that couldn't be read for
    // a moment shows only in the one in between.
    // The first list is always published, later ones only when they differ.
    // The queue/ values follow disk by disk, so one that hangs can't hold back
    // what is known about the others.
    using Publish = std::function<void(const DiskInventory &)>;
    // Always everything that's known, so only the newest one matters.
    using Found = std::function<void(const DiskFindings &)>;
    explicit DiskScanner(Publish publish, const SystemPaths &paths = {}, DiskSources sources = {});
    ~DiskScanner();
    DiskScanner(const DiskScanner &) = delete;
    DiskScanner &operator=(const DiskScanner &) = delete;
    void setFound(Found found);

    // Requests made during a scan lead to one more scan.
    void scan();
    // Ends one under way before its next disk or read that can wait, and
    // forgets what is still to be tried again. Doesn't wait either.
    void stopScanning();
    // The newest one replaces whatever is waiting or under way.
    void look(const DiskLook &look);
    void stopLooking();
    // From now on nothing found for an older mount list counts.
    void mountsChanged(quint64 mounts);

private:
    struct Shared;
    class Looker;
    void start();
    static void run(const std::shared_ptr<Shared> &shared);
    static void scanOnce(Shared &shared, bool &complete);
    std::shared_ptr<Shared> m_shared;
    bool m_started = false;
};
}
