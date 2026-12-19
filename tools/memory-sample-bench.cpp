// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "memory/memdata.h"
#include "sample-bench_p.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <array>
#include <iostream>
#include <thread>

using namespace About;
using namespace Qt::StringLiterals;
using namespace std::chrono;

namespace
{
struct Timings {
    std::vector<double> cpu, wall;
    size_t allocs = 0;

    void add(double cpuUs, double wallUs, size_t callAllocs)
    {
        cpu.push_back(cpuUs);
        wall.push_back(wallUs);
        allocs += callAllocs;
    }

    void print(const char *name)
    {
        if (cpu.empty()) {
            return;
        }
        std::cout << name << " n=" << cpu.size() << ": " << median(cpu) << " CPU us, "
                  << median(wall) << " wall us";
#ifdef PTM_COUNT_ALLOCATIONS
        std::cout << ", allocations=" << allocs;
#else
        std::cout << ", allocation count unavailable";
#endif
        std::cout << '\n';
    }
};

qsizetype fdCount()
{
    return QDir(u"/proc/self/fd"_s).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System).size();
}

template <typename Sample, typename Prepare = decltype([](int) {})>
void run(Sample sample, int count, milliseconds gap, Prepare prepare = {})
{
    Timings cold, ordinary, dimm;
    for (int i = 0; i < count; ++i) {
        if (i > 0 && gap.count() > 0) {
            std::this_thread::sleep_for(gap);
        }
        prepare(i);
        allocations = 0;
        const auto wallStart = wallMicros();
        const auto cpuStart = cpuMicros();
        countAllocations = true;
        const bool dimmRead = sample(i);
        countAllocations = false;
        const auto cpu = cpuMicros() - cpuStart;
        const auto wall = wallMicros() - wallStart;
        (i == 0 ? cold : dimmRead ? dimm : ordinary).add(cpu, wall, allocations);
    }
    cold.print("first sample");
    ordinary.print("steady");
    dimm.print("steady with DIMM");
}

template <typename T>
void print(const char *name, const std::optional<T> &value)
{
    std::cout << name << '=';
    if (value) {
        std::cout << *value;
    } else {
        std::cout << '-';
    }
    std::cout << '\n';
}

void printSwaps(const auto &swaps)
{
    print("swap_devices", swaps ? std::optional(swaps->size()) : std::nullopt);
    if (swaps) {
        for (const auto &swap : *swaps) {
            std::cout << "swap=" << qPrintable(swap.path) << '\t' << qPrintable(swap.type) << '\t' << swap.kib << '\t';
            if (swap.usedKib) {
                std::cout << *swap.usedKib;
            }
            std::cout << '\n';
        }
    }
}

void printPage(const MemoryPageSnapshot &sample)
{
    const auto &info = sample.meminfo;
    print("total_kib", info.summary.total);
    print("free_kib", info.summary.free);
    print("available_kib", sample.available);
    print("used_kib", sample.inUse);
    print("modified_kib", std::optional(sample.modified));
    print("standby_kib", std::optional(sample.standby));
    print("buffers_kib", info.buffers);
    print("cache_kib", sample.cached);
    print("raw_cache_kib", info.cached);
    print("shared_kib", info.shmem);
    print("committed_kib", info.committed);
    print("commit_limit_kib", info.commitLimit);
    print("enforce_limit", std::optional(sample.commitLimitEnforced));
    print("overcommit", sample.overcommit);
    print("reclaimable_kib", sample.kernelReclaimable);
    print("unreclaimable_kib", sample.kernelUnreclaimable);
    print("vmalloc_used_kib", info.vmallocUsed);
    print("huge_pages_kib", sample.hugePagesKib);
    print("gpu_active_kib", info.gpuActive);
    print("gpu_reclaim_kib", info.gpuReclaim);
    print("swap_total_kib", info.swapTotal);
    print("swap_used_kib", sample.swapUsedKib);
    print("compressed_payload_bytes", std::optional(sample.compressed.compressedBytes));
    print("compressed_ram_bytes", std::optional(sample.compressed.ramBytes));
    print("compressed_stored_bytes", std::optional(sample.compressed.storedBytes));
    print("compressed_effective_ratio", sample.compressed.effectiveRatio());
    printSwaps(sample.swaps);
    if (sample.pressure.some) {
        print("psi_some_avg10", std::optional(sample.pressure.some->avg10));
    }
    if (sample.pressure.full) {
        print("psi_full_avg10", std::optional(sample.pressure.full->avg10));
    }
    print("installed_kib", sample.installedKib);
    print("reserved_kib", sample.reservedKib);
    if (sample.slotsTotal > 0) {
        std::cout << "slots=" << sample.slotsUsed << '/' << sample.slotsTotal << '\n';
        std::cout << "module_type=" << qPrintable(sample.moduleType) << '\n';
        std::cout << "form_factors=" << qPrintable(sample.formFactors.join(u',')) << '\n';
    }
    print("speed_mts", sample.speedMts);
    for (const auto &dimm : sample.dimms) {
        if (dimm.quarterDegrees) {
            std::cout << "dimm_celsius=" << qPrintable(dimm.hwmon) << '/' << qPrintable(dimm.busAddress)
                      << '\t' << *dimm.quarterDegrees / 4.0 << '\n';
        } else {
            std::cout << "dimm_error=" << qPrintable(dimm.hwmon) << '\t' << dimm.error << '\n';
        }
    }
}

void writeFixture(QFile &file, QByteArrayView text)
{
    if (!file.seek(0) || file.write(text.data(), text.size()) != text.size()) {
        qFatal("Could not update %s", qPrintable(file.fileName()));
    }
}

void openFixture(QFile &file)
{
    if (!QDir().mkpath(QFileInfo(file).absolutePath())
        || !file.open(QIODevice::WriteOnly | QIODevice::Unbuffered)) {
        qFatal("Could not create %s", qPrintable(file.fileName()));
    }
}

int measureChanging(bool full, const QString &parent, int count, milliseconds gap)
{
    QTemporaryDir fixture(QDir(parent).filePath(u"ptm-memory-bench-XXXXXX"_s));
    if (!fixture.isValid()) {
        return 1;
    }
    SystemPaths paths;
    paths.root = fixture.path();

    QFile meminfo(paths.path(u"proc/meminfo"_s));
    openFixture(meminfo);
    writeFixture(meminfo, "MemTotal: 16000000 kB\nMemFree: 2000000 kB\nMemAvailable: 8000000 kB\n");
    QFile swaps(paths.path(u"proc/swaps"_s));
    openFixture(swaps);
    constexpr std::array<QByteArrayView, 2> swapText{
        "Filename\tType\tSize\tUsed\tPriority\n/dev/zram0 partition 8000 100 -2\n",
        "Filename\tType\tSize\tUsed\tPriority\n/dev/zram0 partition 8000 200 -2\n",
    };
    MemoryReaders readers(paths);
    std::cout << "snapshot sizes: MemoryPageSnapshot=" << sizeof(MemoryPageSnapshot)
              << ", MemorySnapshot=" << sizeof(MemorySnapshot) << " bytes\n";
    if (!full) {
        MemorySnapshot published;
        run([&](int) {
            published = readers.readApplications();
            return false;
        }, count, gap, [&](int tick) { writeFixture(swaps, swapText[tick % 2]); });
        printSwaps(published.swaps);
        return 0;
    }

    QFile zram(paths.path(u"sys/block/zram0/mm_stat"_s));
    QFile name(paths.path(u"sys/class/hwmon/hwmon0/name"_s));
    QFile input(paths.path(u"sys/class/hwmon/hwmon0/temp1_input"_s));
    openFixture(zram);
    openFixture(name);
    openFixture(input);
    writeFixture(name, "spd5118\n");
    writeFixture(input, "36000\n");
    constexpr std::array<QByteArrayView, 2> zramText{"1000 400 4096\n", "2000 800 8192\n"};
    seconds now{0};
    int temperature = 36000;
    MemoryPageCollector collector(readers, {}, [&] { return now; },
        [&](const QString &) -> MemoryPageCollector::DimmReading { return {temperature, 0}; });
    MemoryPageSnapshot published;
    run([&](int) {
        published = *collector.sample();
        return published.dimmRead;
    }, count, gap, [&](int tick) {
        writeFixture(swaps, swapText[tick % 2]);
        writeFixture(zram, zramText[tick % 2]);
        // Change the DIMM temperature on each simulated ten-second poll.
        now = seconds(10) * (tick / 3);
        temperature = (tick / 3) % 2 ? 38000 : 36000;
    });
    printPage(published);
    return 0;
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    const auto mode = args.value(1);
    const auto root = args.value(2);
    const int count = args.value(3, u"501"_s).toInt();
    const int gap = args.value(4, u"0"_s).toInt();
    const bool changing = mode == "short-changing"_L1 || mode == "full-changing"_L1;
    if ((!changing && mode != "short"_L1 && mode != "full"_L1 && mode != "worker"_L1) || !root.startsWith(u'/')
        || count < 1 || gap < 0 || args.size() > 5) {
        std::cerr << "Usage: ptm-memory-sample-bench short|full|worker /root [samples=501] [gap-ms=0]\n"
                     "       ptm-memory-sample-bench short-changing|full-changing /fixture-parent [samples=501] [gap-ms=0]\n"
                     "full / measures live hardware; use a fixture root for synthetic DIMM reads.\n";
        return 2;
    }
    if (changing) {
        return measureChanging(mode == "full-changing"_L1, root, count, milliseconds(gap));
    }

    auto paths = root == u"/"_s ? systemPaths() : SystemPaths{};
    paths.root = root;
    const auto start = fdCount();
    qsizetype active = start;
    if (mode == "worker"_L1) {
        MemoryCollector collector(paths);
        run([&](int i) {
            const auto sample = collector.read(u"Linux"_s, {}, i == 0 ? MemoryCollector::PssMode::Refresh : MemoryCollector::PssMode::Scheduled);
            return false;
        }, count, milliseconds(gap));
        active = fdCount();
    } else {
        MemoryReaders readers(paths);
        if (mode == "short"_L1) {
            MemorySnapshot sample;
            run([&](int) {
                sample = {};
                sample = readers.readApplications();
                return false;
            }, count, milliseconds(gap));
            active = fdCount();
            print("total_kib", sample.total);
            print("available_kib", sample.available);
            printSwaps(sample.swaps);
        } else {
            milliseconds fakeTime{0};
            MemoryPageCollector::ReadClock fixtureClock;
            if (root != u"/"_s) {
                fixtureClock = [&] { return fakeTime; };
            }
            MemoryPageCollector collector(readers, {}, fixtureClock);
            const MemoryPageSnapshot *sample = nullptr;
            run([&](int i) {
                // Keep two ordinary samples between due fixture reads.
                if (i % 3 == 0) {
                    fakeTime += seconds(10);
                }
                sample = collector.sample();
                return sample->dimmRead;
            }, count, milliseconds(gap));
            active = fdCount();
            printPage(*sample);
        }
    }
    std::cout << "fd baseline=" << start << ", active=" << active << ", closed=" << fdCount() << '\n';
}
