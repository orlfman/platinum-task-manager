// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "disk/diskmounts.h"
#include "sample-bench_p.h"

#include <QCoreApplication>

#include <iostream>
#include <thread>

using namespace About;

namespace
{
struct Timings {
    std::vector<double> cpu, wall;
    size_t allocs = 0;
    int failures = 0;

    explicit Timings(int count)
    {
        cpu.reserve(count);
        wall.reserve(count);
    }

    void measure(auto sample)
    {
        const auto wallStart = wallMicros();
        const auto cpuStart = cpuMicros();
        allocations = 0;
        countAllocations = true;
        const bool success = sample();
        countAllocations = false;
        cpu.push_back(cpuMicros() - cpuStart);
        wall.push_back(wallMicros() - wallStart);
        allocs += allocations;
        failures += !success;
    }

    void print(const char *name)
    {
        if (cpu.empty()) {
            std::cout << name << ": not run\n";
            return;
        }
        std::cout << name << " n=" << cpu.size() << ": " << median(cpu) << " CPU us, " << median(wall)
                  << " wall us, max " << wall.back() << ", failures=" << failures;
#ifdef PTM_COUNT_ALLOCATIONS
        std::cout << ", allocations=" << allocs;
#endif
        std::cout << '\n';
    }
};
}

// Read-only, on the real disks. Prints no model or mount names.
int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    bool samplesOk, pauseOk;
    const int samples = app.arguments().value(1, QStringLiteral("101")).toInt(&samplesOk);
    const int pause = app.arguments().value(2, QStringLiteral("50")).toInt(&pauseOk);
    if (!samplesOk || !pauseOk || samples < 2 || samples > 10000 || pause < 0 || pause > 10000 || argc > 3) {
        std::cerr << "Usage: ptm-disk-sample-bench [samples=101] [pause ms=50]\n";
        return 2;
    }
    const auto rest = [pause] { std::this_thread::sleep_for(std::chrono::milliseconds(pause)); };

    std::optional<DiskInventory> inventory;
    Timings cold(1), list(samples), counting(samples), type(samples), openAll(samples);
    bool complete = false;
    cold.measure([&] { return (inventory = listDisks({}, {}, nullptr, &complete)).has_value() && complete; });
    cold.print("list cold");
    if (!inventory)
        return 1;
    const auto listed = inventory->disks; // As a scan gets them, before anything that can wait.
    for (int i = 0; i < samples; ++i) {
        // A scan has the list from before.
        list.measure([&] { return listDisks({}, {}, &*inventory, &complete).has_value() && complete; });
        counting.measure([&] {
            bool all = true;
            for (auto &disk : inventory->disks)
                all &= readDiskCounting(disk);
            return all;
        });
        // A scan does this once per disk, and only for those that need it.
        for (qsizetype n = 0; n < listed.size(); ++n) {
            inventory->disks[n].type = listed[n].type;
            inventory->disks[n].motor = listed[n].motor;
        }
        type.measure([&] {
            bool all = true;
            for (auto &disk : inventory->disks)
                all &= readDiskType(disk);
            return all && std::ranges::none_of(inventory->disks, [](const Disk &disk) {
                return disk.type == DiskType::Unknown || (!disk.motor && disk.type != DiskType::Virtual);
            });
        });
        // The first reading opens the files.
        openAll.measure([&] {
            DiskCollector fresh;
            std::vector<DiskReading> first;
            fresh.setDisks(*inventory);
            return !fresh.readCounters(first);
        });
    }
    list.print("list warm");
    counting.print("counting check");
    type.print("hard disk or SSD, motor");
    std::cout << "asked for that=" << std::ranges::count_if(listed, [](const Disk &disk) { return !disk.motor && disk.type != DiskType::Virtual; }) << '\n';
    openAll.print("open files and read");
    std::cout << "disks=" << inventory->disks.size() << ", omitted=" << inventory->omitted << '\n';
    if (cold.failures || list.failures || counting.failures || type.failures || openAll.failures) {
        std::cerr << "Some disks couldn't be read. Don't use these numbers.\n";
        return 1;
    }

    DiskCollector collector;
    collector.setDisks(*inventory);
    std::vector<DiskReading> readings;
    const auto allRead = [&] {
        return readings.size() == size_t(inventory->disks.size())
            && std::ranges::all_of(readings, [](const DiskReading &reading) { return reading.counters.has_value(); });
    };
    if (inventory->disks.isEmpty() || collector.readCounters(readings) || !allRead()) {
        std::cerr << "Not every disk could be read, so there is nothing to measure.\n";
        return 1;
    }
    DiskStore store;
    store.setInventory(*inventory);
    Timings tight(samples), spaced(samples), apply(samples);
    for (int i = 0; i < samples; ++i)
        tight.measure([&] { return !collector.readCounters(readings) && allRead(); });
    for (int i = 0; i < samples; ++i) {
        rest();
        spaced.measure([&] { return !collector.readCounters(readings) && allRead(); });
        apply.measure([&] {
            store.applySample(readings, std::chrono::milliseconds(std::max(pause, 1)), false, false, 0);
            return std::ranges::all_of(inventory->disks, [&](const Disk &disk) { return store.series(disk.id)->counters.has_value(); });
        });
    }
    tight.print("counters, back to back");
    spaced.print("counters, spaced");
    apply.print("history, spaced");
    // What a look does every ten seconds, on the scan thread, under the same
    // rules. What they don't allow is counted and left alone, and so are disks
    // that sleep, which only shows right before they'd be asked.
    int failed = 0;
    const auto first = readDiskMounts();
    if (!first) {
        std::cerr << "The mount list couldn't be read.\n";
        return 1;
    }
    const auto expected = diskFilesystems(*first, *inventory).size();
    Timings find(samples), rules(samples), space(samples);
    size_t asked = 0;
    int asleep = 0;
    // Rounds count together only for the same mounts on the same disks.
    struct Target {
        DiskMount mount;
        QList<DiskId> disks;
        bool operator==(const Target &) const = default;
    };
    std::vector<Target> asking;
    std::vector<quint64> identities, answered;
    answered.reserve(size_t(expected));
    for (int i = 0; i < samples; ++i) {
        // Each round uses its own list, or ends without one.
        DiskMountWatch watch;
        QList<DiskFilesystem> filesystems;
        find.measure([&] {
            const auto now = readDiskMounts({}, &watch);
            if (now)
                filesystems = diskFilesystems(*now, *inventory);
            return now && filesystems.size() == expected;
        });
        if (find.failures)
            break;
        std::vector<const DiskFilesystem *> allowed;
        rules.measure([&] {
            for (const auto &filesystem : std::as_const(filesystems)) {
                if (diskSpaceRule(filesystem, *inventory) == DiskSpaceRule::Always)
                    allowed.push_back(&filesystem);
            }
            return true;
        });
        std::vector<Target> targets;
        for (const auto *filesystem : allowed)
            targets.push_back({filesystem->mount, filesystem->disks});
        if (i > 0 && targets != asking) {
            ++failed;
            break;
        }
        asking = targets;
        asked = allowed.size();
        if (allowed.empty())
            break;
        answered.clear();
        int sleeping = 0;
        space.measure([&] {
            return std::ranges::all_of(allowed, [&](const DiskFilesystem *filesystem) {
                bool awake = true;
                const auto answer = readDiskSpace(*filesystem, watch, [&](quint64) { return awake = disksReady(*filesystem, *inventory); });
                sleeping += !awake;
                answered.push_back(answer.identity);
                return answer.space.has_value() || !awake;
            });
        });
        // One that fell asleep or woke up in between makes rounds of two kinds.
        failed += i > 0 && sleeping != asleep;
        asleep = sleeping;
        // Mounted again in between, it looks the same and isn't.
        failed += i > 0 && answered != identities;
        identities = answered;
        if (space.failures || failed)
            break;
    }
    find.print("find filesystems");
    rules.print("rules");
    if (asked)
        space.print("space, power state included");
    std::cout << "mounts=" << first->size() << ", filesystems=" << expected << ", asked for space=" << asked - size_t(asleep) << ", asleep=" << asleep
              << ", not allowed=" << size_t(expected) - asked << '\n';
    failed += find.failures + rules.failures + space.failures;
    int withoutSensor = 0;
    for (const auto &disk : inventory->disks) {
        DiskThermometer thermometer;
        const auto may = [&] { return diskPresent(disk) && diskAwake(disk); };
        if (!thermometer.open(disk) || !may()) {
            ++withoutSensor;
            continue;
        }
        Timings celsius(4), limits(2);
        while (thermometer.needsLimit() && may())
            limits.measure([&] {
                const auto limit = thermometer.readNextLimit();
                thermometer.keep(limit);
                return !limit.failed;
            });
        for (int i = 0; i < 4; ++i) {
            rest();
            if (!may())
                break;
            celsius.measure([&] { return thermometer.readCelsius().has_value(); });
        }
        if (limits.cpu.empty() || celsius.cpu.empty()) {
            ++failed;
            continue;
        }
        limits.print("temperature limit");
        celsius.print("temperature");
        failed += celsius.failures + limits.failures;
    }
    std::cout << "disks without a temperature=" << withoutSensor << '\n';
    std::cout << "bytes per graph=" << sizeof(DiskSeries) << '\n';
    if (failed || tight.failures || spaced.failures || apply.failures) {
        std::cerr << "Some readings failed. Don't use these numbers.\n";
        return 1;
    }
}
