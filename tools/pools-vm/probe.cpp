// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

// Runs the app's own disk thread once and prints what the Disk page would get.
// probe [seconds to wait [seconds until the next time ...]]
// probe --steady looks [pause]: every ten seconds or pause, as with the page
// open and nothing changing.
// probe --space pool seconds: asks for its space without a pause, and counts
// the different sums. The same pool has only one, give or take its bookkeeping.

#include "disk/diskpools.h"
#include "disk/diskscanner.h"

#include <QCoreApplication>

#include <chrono>
#include <cstdio>
#include <map>
#include <mutex>
#include <thread>

using namespace About;

static void print(const DiskStore &store, DiskFindings &found)
{
    for (const auto &disk : store.inventory().disks) {
        std::printf("%s%s system=%s:", store.selected() && store.selected()->id == disk.id ? "*" : " ", disk.kernelName.constData(),
                    !disk.system ? "?" : *disk.system ? "yes" : "no");
        const auto &details = found.details[disk.id];
        if (!details.volumes)
            std::printf(" unknown");
        else if (details.volumes->isEmpty())
            std::printf(details.unplaced ? " can't tell if it's mounted" : " not mounted");
        for (const auto &volume : details.volumes.value_or(QList<DiskVolume>())) {
            std::printf(" [%s %s, %d disks%s", qPrintable(volume.name), qPrintable(volume.type), int(volume.disks.size()),
                        volume.moreDisks ? " or more" : "");
            if (volume.space)
                std::printf(", used %llu, available %llu, %d%%", volume.space->used, volume.space->available, volume.percent().value_or(-1));
            std::printf("]");
        }
        std::puts("");
    }
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (argc == 4 && qstrcmp(argv[1], "--space") == 0) {
        std::map<quint64, int> sums; // In steps of 10 MB.
        int reads = 0, missing = 0;
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(std::atoi(argv[3]));
        for (; std::chrono::steady_clock::now() < end; ++reads) {
            const auto space = readDiskPoolSpace(argv[2]);
            if (space)
                ++sums[(space->used + space->available + 5000000) / 10000000];
            else
                ++missing;
        }
        std::printf("%d readings, %d without an answer\n", reads, missing);
        for (const auto &[sum, count] : sums)
            std::printf("used + available = %llu MB: %d\n", sum * 10, count);
        return 0;
    }
    const bool steady = argc > 2 && qstrcmp(argv[1], "--steady") == 0;
    const int looks = steady ? std::atoi(argv[2]) : std::max(argc, 2) - 1;
    std::mutex mutex;
    DiskStore store; // Decides what is selected first.
    DiskFindings found;
    DiskScanner scanner([&](const DiskInventory &list) { const std::scoped_lock lock(mutex); store.setInventory(list); });
    scanner.setFound([&](const DiskFindings &findings) { const std::scoped_lock lock(mutex); found = findings; });
    scanner.scan();
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    for (int round = 1; round <= looks; ++round) {
        // A new list of mounts each time, as after a mount. The disks stay.
        DiskLook look;
        look.visit = look.list = 1;
        look.mounts = steady ? 1 : quint64(round);
        {
            const std::scoped_lock lock(mutex);
            look.inventory = store.inventory();
        }
        for (const auto &disk : std::as_const(look.inventory.disks))
            look.shown << disk.id;
        scanner.mountsChanged(look.mounts);
        scanner.look(look);
        std::this_thread::sleep_for(std::chrono::seconds(steady ? (argc > 3 ? std::atoi(argv[3]) : 10) : argc > 1 && round == 1 ? std::atoi(argv[1]) : 1));
        {
            const std::scoped_lock lock(mutex);
            if (argc > 2)
                std::printf("Time %d\n", round);
            print(store, found);
            std::fflush(stdout);
        }
        if (!steady && round < looks)
            std::this_thread::sleep_for(std::chrono::seconds(std::atoi(argv[round + 1])));
    }
}
