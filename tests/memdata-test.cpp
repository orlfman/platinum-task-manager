// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "memory/memdata.h"
#include "tools/allocation-counter_p.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include <cerrno>
#include <cstdarg>
#include <fcntl.h>
#include <limits>
#include <utility>
#include <vector>

using namespace About;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{
struct OpenProbe;
thread_local OpenProbe *openProbe = nullptr;

struct OpenProbe {
    explicit OpenProbe(const QString &file) : path(QFile::encodeName(file)), previous(std::exchange(openProbe, this)) {}
    ~OpenProbe() { openProbe = previous; }

    QByteArray path;
    OpenProbe *previous;
    int attempts = 0;
};

constexpr auto BaseMemory = "MemTotal: 1000 kB\nMemFree: 200 kB\nMemAvailable: 600 kB\n";
const QByteArray SwapHeader = "Filename\tType\tSize\tUsed\tPriority\n";

struct Fixture {
    QTemporaryDir dir;
    SystemPaths paths{.root = dir.path(), .dataDirs = {}, .desktops = {}, .plasmaShell = {}};
    MemoryReaders readers{paths};

    void file(const QString &path, QByteArrayView contents)
    {
        const auto absolute = paths.path(path);
        QVERIFY(QDir().mkpath(QFileInfo(absolute).absolutePath()));
        QFile file(absolute);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QCOMPARE(file.write(contents.data(), contents.size()), contents.size());
    }

    void memory(QByteArrayView contents = BaseMemory) { file(u"proc/meminfo"_s, contents); }
    void swaps(QByteArrayView rows) { file(u"proc/swaps"_s, SwapHeader + rows); }

    void dimm(const QString &hwmon, QByteArrayView name, QByteArrayView enable, QByteArrayView temperature)
    {
        const auto path = u"sys/class/hwmon/"_s + hwmon;
        file(path + u"/name"_s, name);
        if (!enable.isEmpty()) {
            file(path + u"/temp1_enable"_s, enable);
        }
        file(path + u"/temp1_input"_s, temperature);
    }
};

void prop(MemoryProperties &properties, int slot, const QString &name, const QString &value)
{
    properties.insert(u"MEMORY_DEVICE_%1_%2"_s.arg(slot).arg(name), value);
}

template <typename Change>
void checkNoAllocations(Change change)
{
    allocations = 0;
    countAllocations = true;
    change();
    countAllocations = false;
#ifdef PTM_COUNT_ALLOCATIONS
    QCOMPARE(allocations, 0U);
#endif
}
}

// Intercept only calls linked from this test's objects and the static data library.
extern "C" int __real_open(const char *path, int flags, ...);
extern "C" int __wrap_open(const char *path, int flags, ...)
{
    for (auto *probe = openProbe; probe; probe = probe->previous) {
        if (probe->path == path) {
            ++probe->attempts;
        }
    }
    if ((flags & O_CREAT) != 0 || (flags & O_TMPFILE) == O_TMPFILE) {
        va_list args;
        va_start(args, flags);
        const auto mode = va_arg(args, mode_t);
        va_end(args);
        return __real_open(path, flags, mode);
    }
    return __real_open(path, flags);
}

class MemoryDataTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void composition_data();
    void composition();
    void memoryValues();
    void applications();
    void swapAndCompression();
    void swapTopology();
    void optionalProcFiles_data();
    void optionalProcFiles();
    void overcommit_data();
    void overcommit();
    void modules();
    void placeholders_data();
    void placeholders();
    void dimmSensors();
    void dimmBackoff();
    void retainedDimmSnapshots_data();
    void retainedDimmSnapshots();
    void retainedSwapAndZramSnapshots_data();
    void retainedSwapAndZramSnapshots();
};

void MemoryDataTest::composition_data()
{
    QTest::addColumn<QByteArray>("extra");
    QTest::addColumn<quint64>("available");
    QTest::addColumn<quint64>("free");
    QTest::addColumn<quint64>("modified");
    QTest::newRow("missing") << QByteArray("MemFree: 300 kB\n") << 300ULL << 300ULL << 0ULL;
    QTest::newRow("above-total") << QByteArray("MemFree: 300 kB\nMemAvailable: 1100 kB\n") << 300ULL << 300ULL << 0ULL;
    QTest::newRow("fallback-clamped") << QByteArray("MemFree: 1200 kB\n") << 1000ULL << 1000ULL << 0ULL;
    QTest::newRow("free-above-available") << QByteArray("MemFree: 700 kB\nMemAvailable: 600 kB\nDirty: 20 kB\n")
                                         << 600ULL << 600ULL << 0ULL;
    QTest::newRow("zero") << QByteArray("MemFree: 200 kB\nMemAvailable: 0 kB\n") << 0ULL << 0ULL << 0ULL;
    QTest::newRow("dirty-writeback") << QByteArray("MemFree: 200 kB\nMemAvailable: 600 kB\nDirty: 200 kB\nWriteback: 10 kB\n")
                                     << 600ULL << 200ULL << 210ULL;
    QTest::newRow("dirty-clamped") << QByteArray("MemFree: 200 kB\nMemAvailable: 600 kB\nDirty: 18446744073709551615 kB\nWriteback: 10 kB\n")
                                   << 600ULL << 200ULL << 400ULL;
}

void MemoryDataTest::composition()
{
    QFETCH(QByteArray, extra);
    QFETCH(quint64, available);
    QFETCH(quint64, free);
    QFETCH(quint64, modified);
    Fixture fixture;
    fixture.memory("MemTotal: 1000 kB\n" + extra);
    MemoryPageCollector collector(fixture.readers);
    const auto &result = *collector.sample();
    QCOMPARE(result.available, available);
    QCOMPARE(result.free, free);
    QCOMPARE(result.modified, modified);
    QCOMPARE(result.standby, available - free - modified);
    QCOMPARE(result.inUse, 1000 - available);
    QCOMPARE(*result.inUse + result.free + result.modified + result.standby, *result.meminfo.summary.total);
}

void MemoryDataTest::memoryValues()
{
    Fixture fixture;
    fixture.memory(QByteArray(BaseMemory)
                   + "Buffers: 8 kB\nCached: 200 kB\nShmem: 61 kB\nSReclaimable: 15 kB\n"
                     "SUnreclaim: 5 kB\nPageTables: 2 kB\nPercpu: 4 kB\nVmallocUsed: 100 kB\n"
                     "HugePages_Total: 0\nHugepagesize: 2048 kB\nHugetlb: 1048576 kB\n"
                     "GPUActive: 303 kB\nGPUReclaim: 42 kB\n");
    fixture.file(u"proc/spl/kstat/zfs/arcstats"_s, "size 4 300000000\n");
    MemoryPageCollector collector(fixture.readers);
    const auto &result = *collector.sample();
    QCOMPARE(result.cached, 223);
    QCOMPARE(result.meminfo.shmem, 61);
    QCOMPARE(result.kernelReclaimable, 15);
    QCOMPARE(result.kernelUnreclaimable, 11);
    QCOMPARE(result.meminfo.vmallocUsed, 100);
    QVERIFY(!result.meminfo.kernelStack);
    QVERIFY(!result.meminfo.secPageTables);
    QCOMPARE(result.hugePagesKib, 1048576);
    QCOMPARE(result.meminfo.hugePagesTotal, 0);
    QCOMPARE(result.meminfo.gpuActive, 303);
    QCOMPARE(result.meminfo.gpuReclaim, 42);
    QCOMPARE(result.inUse, 400);
    QVERIFY(result.zfsArcPresent);
    QVERIFY(!result.pressure.some);
    QVERIFY(!result.pressure.full);
    QVERIFY(!result.overcommit);
    QVERIFY(result.modules.isEmpty());
    QVERIFY(!result.installedKib);
    QVERIFY(!result.reservedKib);
    QVERIFY(result.dimms.isEmpty());

    fixture.file(u"proc/pressure/memory"_s,
                 "some avg10=12.34 avg60=3.00 avg300=1.05 total=1\nfull avg10=4.21 avg60=2.10 avg300=0.90 total=2\n");
    fixture.memory(QByteArray(BaseMemory)
                   + "KReclaimable: 27 kB\nSReclaimable: 10 kB\nKernelStack: 2 kB\nSecPageTables: 3 kB\n"
                     "HugePages_Total: 2\nHugepagesize: 2048 kB\n");
    MemoryPageCollector withPressure(fixture.readers);
    const auto &updated = *withPressure.sample();
    QCOMPARE(updated.kernelReclaimable, 27);
    QVERIFY(!updated.kernelUnreclaimable);
    QCOMPARE(updated.hugePagesKib, 4096);
    QVERIFY(updated.pressure.some && updated.pressure.full);
    QCOMPARE(updated.pressure.some->avg10, 12.34);
    QCOMPARE(updated.pressure.some->avg60, 3.0);
    QCOMPARE(updated.pressure.some->avg300, 1.05);
    QCOMPARE(updated.pressure.full->avg10, 4.21);
    QCOMPARE(updated.pressure.full->avg60, 2.10);
    QCOMPARE(updated.pressure.full->avg300, 0.90);

    fixture.memory("HugePages_Total: 18446744073709551615\nHugepagesize: 2048 kB\n");
    withPressure.sample();
    QVERIFY(!updated.hugePagesKib);
    QVERIFY(!updated.inUse);
}

void MemoryDataTest::applications()
{
    Fixture fixture;
    fixture.memory("MemTotal: 1000 kB\nMemFree: 40 kB\n");
    fixture.swaps("/swap\\040file file 1000 35 -2\n");
    MemoryCollector applications(fixture.paths);
    MemoryPageCollector memory(applications.memoryReaders());
    const auto before = applications.read(u"Linux"_s);
    QCOMPARE(before.total, 1000);
    QVERIFY(!before.available);
    QVERIFY(before.swaps);
    QCOMPARE(before.swaps->first().path, u"/swap file"_s);
    QCOMPARE(before.swaps->first().usedKib, 35);
    QCOMPARE(memory.sample()->available, 40);

    fixture.memory("MemTotal: 1000 kB\nMemFree: 20 kB\nMemAvailable: 1200 kB\n");
    fixture.swaps("/swap\\040file file 1000 62 -2\n");
    const auto after = applications.read(u"Linux"_s);
    QCOMPARE(after.available, 1200); // Applications keeps its reported value.
    QCOMPARE(memory.sample()->available, 20);
    QCOMPARE(after.swaps->first().usedKib, 62);
    QCOMPARE(before.swaps->first().usedKib, 35);

    QByteArray longPath = "/" + QByteArray("swaps/").repeated(130);
    fixture.swaps(longPath + " file 700 5 -2\n");
    const auto longTable = applications.memoryReaders().readApplications();
    QCOMPARE(longTable.swaps->first().path, QFile::decodeName(longPath));
    QCOMPARE(longTable.swaps->first().kib, 700);

    fixture.swaps("/invalid\n");
    QVERIFY(!applications.memoryReaders().readApplications().swaps);
    fixture.swaps("/disk partition 1000 0 10\n");
    QCOMPARE(applications.memoryReaders().readApplications().swaps->first().usedKib, 0);
}

void MemoryDataTest::swapAndCompression()
{
    Fixture fixture;
    fixture.memory(QByteArray(BaseMemory) + "SwapTotal: 0 kB\nSwapFree: 0 kB\n");
    fixture.swaps("");
    MemoryPageCollector collector(fixture.readers);
    const auto &result = *collector.sample();
    QVERIFY(result.swaps && result.swaps->isEmpty());
    QCOMPARE(result.swapUsedKib, 0);
    QCOMPARE(result.compressed.ramBytes, 0);
    QVERIFY(!result.compressed.effectiveRatio());

    fixture.memory(QByteArray(BaseMemory) + "SwapTotal: 8000 kB\nSwapFree: 8100 kB\n");
    fixture.swaps("/dev/disk partition 8000 40 -2\n");
    collector.sample();
    QCOMPARE(result.swapUsedKib, 0);
    QCOMPARE(result.swaps->first().usedKib, 40);
    QVERIFY(result.zram.isEmpty());
    fixture.file(u"sys/block/zram0/mm_stat"_s, "0 0 4096 0 0 0 0 0\n");
    fixture.file(u"sys/block/zram1/mm_stat"_s, "8000000 3000000 5000000\n");
    collector.sample();
    QVERIFY(result.zram.isEmpty()); // Discovery waits for a swaps change.

    fixture.swaps("/dev/zram0 partition 6000 0 100\n/dev/disk partition 2000 0 -2\n");
    collector.sample();
    QCOMPARE(result.zram.size(), 2);
    QVERIFY(result.zram.at(0).swap);
    QVERIFY(!result.zram.at(1).swap);
    QCOMPARE(result.zram.at(1).stats->ramBytes, 5000000);
    QCOMPARE(result.compressed.ramBytes, 4096);
    QCOMPARE(result.compressed.storedBytes, 0);
    QVERIFY(!result.compressed.effectiveRatio());

    fixture.file(u"sys/block/zram0/mm_stat"_s, "1048576 524288 2097152\n");
    fixture.memory(QByteArray(BaseMemory) + "SwapTotal: 8000 kB\nSwapFree: 7000 kB\nZswap: 256 kB\nZswapped: 512 kB\n");
    fixture.swaps("/dev/zram0 partition 6000 512 100\n/dev/disk partition 2000 488 -2\n");
    collector.sample();
    QCOMPARE(result.swapUsedKib, 1000);
    QCOMPARE(result.swaps->first().usedKib, 512);
    QCOMPARE(result.compressed.storedBytes, 1572864);
    QCOMPARE(result.compressed.ramBytes, 2359296);
    QCOMPARE(result.compressed.compressedBytes, 524288);
    QCOMPARE(result.compressed.effectiveRatio(), 2.0 / 3);

    fixture.swaps("/dev/disk partition 8000 1000 -2\n");
    collector.sample();
    QVERIFY(!result.zram.at(0).swap);
    QCOMPARE(result.compressed.storedBytes, 524288);
    QCOMPARE(result.compressed.ramBytes, 262144);
    QVERIFY(!result.compressed.effectiveRatio());
}

void MemoryDataTest::swapTopology()
{
    Fixture fixture;
    fixture.memory();
    const QByteArray first = "/dev/zram0 partition 6000 ";
    // Start just below the stack read limit. A wider Used value still fits
    // the warmed buffers, even with a long swap path.
    const QByteArray prefix = "/dev/" + QByteArray("branch/").repeated(58);
    const QByteArray suffix = " partition 2000 0 -2\n";
    const QByteArray initialUsage = "0 100\n";
    const auto padding = 510 - SwapHeader.size() - first.size() - initialUsage.size() - prefix.size() - suffix.size();
    const QByteArray disk = prefix + QByteArray(padding, 'x') + suffix;
    const QByteArray secondDisk = "/dev/disk2 partition 1000 0 -3\n";
    fixture.swaps(first + initialUsage + disk);
    fixture.file(u"sys/block/zram0/mm_stat"_s, "0 0 4096\n");
    fixture.file(u"sys/block/zram1/mm_stat"_s, "0 0 4096\n");
    const OpenProbe zram0(fixture.paths.path(u"sys/block/zram0/mm_stat"_s));
    const OpenProbe zram1(fixture.paths.path(u"sys/block/zram1/mm_stat"_s));
    MemoryPageCollector collector(fixture.readers);
    const auto &result = *collector.sample();
    QCOMPARE(result.zram.size(), 2);
    QCOMPARE(zram0.attempts, 1);
    QCOMPARE(zram1.attempts, 1);

    for (const quint64 used : {1, 4321, 81}) {
        fixture.swaps(first + QByteArray::number(used) + " 100\n" + disk);
        allocations = 0;
        countAllocations = true;
        collector.sample();
        countAllocations = false;
#ifdef PTM_COUNT_ALLOCATIONS
        QCOMPARE(allocations, 0U);
#endif
        QCOMPARE(result.swaps->first().usedKib, used);
        QCOMPARE(zram0.attempts, 1);
        QCOMPARE(zram1.attempts, 1);
    }

    fixture.swaps(first + "81 111\n" + disk); // Priority only.
    collector.sample();
    QCOMPARE(zram0.attempts, 1);
    fixture.swaps("/dev/zram0 partition 7000 81 111\n" + disk); // Size only.
    collector.sample();
    QCOMPARE(zram0.attempts, 1);
    QCOMPARE(result.swaps->first().kib, 7000);

    fixture.swaps(first + "81 111\n" + disk + secondDisk);
    collector.sample();
    QCOMPARE(result.swaps->size(), 3);
    QCOMPARE(zram0.attempts, 2);
    fixture.swaps(first + "81 111\n" + disk);
    collector.sample();
    QCOMPARE(result.swaps->size(), 2);
    QCOMPARE(zram0.attempts, 3);

    fixture.swaps("/dev/zram0 file 6000 81 111\n" + disk);
    collector.sample();
    QCOMPARE(zram0.attempts, 4);
    QVERIFY(!result.zram.first().swap);
    fixture.swaps(first + "81 111\n" + disk);
    collector.sample();
    QCOMPARE(zram0.attempts, 5);
    QVERIFY(result.zram.first().swap);
    fixture.swaps(secondDisk + disk);
    collector.sample();
    QCOMPARE(zram0.attempts, 6);
    QVERIFY(!result.zram.first().swap);

    fixture.swaps("/invalid\n");
    collector.sample();
    QVERIFY(!result.swaps);
    QCOMPARE(zram0.attempts, 7);
    fixture.swaps("/also-invalid\n");
    collector.sample();
    QVERIFY(!result.swaps);
    QCOMPARE(zram0.attempts, 7);
    fixture.swaps(first + "81 111\n" + disk);
    collector.sample();
    QCOMPARE(zram0.attempts, 8);
    QCOMPARE(zram1.attempts, zram0.attempts);
    QVERIFY(result.zram.first().swap);
}

void MemoryDataTest::optionalProcFiles_data()
{
    QTest::addColumn<QString>("relativePath");
    QTest::addColumn<QByteArray>("text");
    QTest::addColumn<bool>("psi");
    QTest::addColumn<bool>("preadFails");
    for (const bool preadFails : {false, true}) {
        QTest::newRow(preadFails ? "pressure-pread" : "pressure-absent") << u"proc/pressure/memory"_s
            << QByteArray("some avg10=1.25 avg60=0.50 avg300=0.25 total=10\n") << true << preadFails;
        QTest::newRow(preadFails ? "overcommit-pread" : "overcommit-absent")
            << u"proc/sys/vm/overcommit_memory"_s << QByteArray("2\n") << false << preadFails;
    }
}

void MemoryDataTest::optionalProcFiles()
{
    QFETCH(QString, relativePath);
    QFETCH(QByteArray, text);
    QFETCH(bool, psi);
    QFETCH(bool, preadFails);
    Fixture fixture;
    fixture.memory();
    const auto path = fixture.paths.path(relativePath);
    const auto missing = [psi](const MemoryPageSnapshot &sample) {
        return psi ? !sample.pressure.some : !sample.overcommit;
    };
    OpenProbe opens(path);
    MemoryPageCollector collector(fixture.readers);
    if (preadFails) {
        QVERIFY(QDir().mkpath(path)); // The open succeeds; pread fails with EISDIR.
        QVERIFY(missing(*collector.sample()));
        QCOMPARE(opens.attempts, 1);
        QVERIFY(QDir().rmdir(path));
    } else {
        for (int i = 0; i < 12; ++i) {
            QVERIFY(missing(*collector.sample()));
        }
        QCOMPARE(opens.attempts, 1);
    }
    fixture.file(relativePath, text);

    const auto &result = *collector.sample();
    if (!preadFails) {
        QVERIFY(missing(result)); // ENOENT is cached for the collector's lifetime.
        QCOMPARE(opens.attempts, 1);
        return;
    }
    QCOMPARE(opens.attempts, 2);
    if (psi) {
        QVERIFY(result.pressure.some);
        QCOMPARE(result.pressure.some->avg10, 1.25);
    } else {
        QCOMPARE(result.overcommit, 2);
    }
    QVERIFY(!missing(*collector.sample()));
    QCOMPARE(opens.attempts, 2);
}

void MemoryDataTest::overcommit_data()
{
    QTest::addColumn<int>("mode");
    QTest::addColumn<int>("limit");
    for (const int mode : {0, 1, 2}) {
        for (const int limit : {-1, 0, 500}) {
            const auto tag = QByteArray::number(mode) + "/" + QByteArray::number(limit);
            QTest::newRow(tag) << mode << limit;
        }
    }
}

void MemoryDataTest::overcommit()
{
    QFETCH(int, mode);
    QFETCH(int, limit);
    Fixture fixture;
    QByteArray contents = QByteArray(BaseMemory) + "Committed_AS: 846 kB\n";
    if (limit >= 0) {
        contents += "CommitLimit: " + QByteArray::number(limit) + " kB\n";
    }
    fixture.memory(contents);
    fixture.file(u"proc/sys/vm/overcommit_memory"_s, QByteArray::number(mode) + "\n");
    MemoryPageCollector collector(fixture.readers);
    const auto &result = *collector.sample();
    QCOMPARE(result.overcommit, mode);
    QCOMPARE(result.meminfo.committed, 846);
    QCOMPARE(result.commitLimitEnforced, mode == 2 && limit > 0);
    if (limit < 0) {
        QVERIFY(!result.meminfo.commitLimit);
    } else {
        QCOMPARE(result.meminfo.commitLimit, quint64(limit));
    }
}

void MemoryDataTest::modules()
{
    Fixture fixture;
    fixture.memory();
    QVERIFY(parseMemoryModules({}).isEmpty());
    MemoryProperties properties{{u"MEMORY_ARRAY_NUM_DEVICES"_s, u"99"_s}};
    prop(properties, 2, u"SIZE"_s, u"1228800"_s);
    prop(properties, 2, u"TYPE"_s, u"DDR5"_s);
    prop(properties, 2, u"FORM_FACTOR"_s, u"DIMM"_s);
    prop(properties, 2, u"CONFIGURED_SPEED_MTS"_s, u"6000"_s);
    prop(properties, 2, u"SPEED_MTS"_s, u"6400"_s);
    prop(properties, 2, u"CONFIGURED_VOLTAGE"_s, u"1"_s);
    prop(properties, 2, u"LOCATOR"_s, u" channel 2 "_s);
    prop(properties, 2, u"MANUFACTURER"_s, u" example "_s);
    prop(properties, 2, u"PART_NUMBER"_s, u"p-42"_s);
    prop(properties, 2, u"RANK"_s, u"2"_s);
    prop(properties, 2, u"SERIAL_NUMBER"_s, u"should never be retained"_s);
    prop(properties, 2, u"ASSET_TAG"_s, u"should never be retained"_s);
    prop(properties, 4, u"PRESENT"_s, u"0"_s);
    prop(properties, 4, u"SIZE"_s, u"2048000"_s);
    prop(properties, 4, u"TYPE"_s, u" unKnoWN "_s);
    prop(properties, 4, u"MEMORY_TECHNOLOGY"_s, u" <Out Of Spec> "_s);
    prop(properties, 9, u"SIZE"_s, u"819200"_s);
    prop(properties, 9, u"TYPE"_s, u" DDR4 "_s);
    prop(properties, 9, u"MEMORY_TECHNOLOGY"_s, u" DRAM "_s);
    prop(properties, 9, u"FORM_FACTOR"_s, u"SODIMM"_s);
    prop(properties, 9, u"CONFIGURED_SPEED_MTS"_s, u"65535"_s);
    prop(properties, 9, u"SPEED_MTS"_s, u"3200"_s);
    prop(properties, 10, u"TYPE"_s, u" fLaSh "_s);
    prop(properties, 10, u"SIZE"_s, u"10240000"_s);
    prop(properties, 11, u"MEMORY_TECHNOLOGY"_s, u"NVDIMM-F"_s);
    prop(properties, 11, u"SIZE"_s, u"10240000"_s);
    prop(properties, 12, u"SERIAL_NUMBER"_s, u"ignored"_s);

    prop(properties, 14, u"TYPE"_s, u" ROM "_s);
    prop(properties, 14, u"SIZE"_s, u"10240000"_s);

    int reads = 0;
    const auto read = [&](const SystemPaths &paths) {
        ++reads;
        Q_ASSERT(paths.root == fixture.paths.root);
        Q_UNUSED(paths);
        return properties;
    };
    MemoryPageCollector collector(fixture.readers, read);
    const auto &result = *collector.sample();
    QCOMPARE(result.slotsUsed, 2);
    QCOMPARE(result.modules.size(), 3);
    QCOMPARE(result.slotsTotal, 3);
    QCOMPARE(result.modules.at(0).slot, 2);
    QVERIFY(result.modules.at(0).present);
    QCOMPARE(result.modules.at(0).sizeBytes, 1228800);
    QCOMPARE(result.modules.at(0).configuredVoltage, 1.0);
    QCOMPARE(result.modules.at(0).speedMts, 6400);
    QCOMPARE(result.modules.at(0).configuredSpeedMts, 6000);
    QCOMPARE(result.modules.at(0).locator, u"channel 2"_s);
    QCOMPARE(result.modules.at(0).manufacturer, u"example"_s);
    QCOMPARE(result.modules.at(0).partNumber, u"p-42"_s);
    QCOMPARE(result.modules.at(0).rank, 2);
    QVERIFY(result.modules.at(1).empty);
    QVERIFY(!result.modules.at(1).present);
    QVERIFY(!result.modules.at(1).sizeBytes);
    QVERIFY(!result.modules.at(2).configuredSpeedMts);
    QCOMPARE(result.speedMts, 3200);
    QVERIFY(result.moduleType.isEmpty());
    QCOMPARE(result.formFactors, (QStringList{u"DIMM"_s, u"SODIMM"_s}));
    QCOMPARE(result.installedKib, 2000);
    QCOMPARE(result.reservedKib, 1000);

    fixture.memory("MemTotal: 3000 kB\n");
    collector.reopen();
    collector.sample();
    QCOMPARE(reads, 1);
    QVERIFY(!result.installedKib);
    QVERIFY(!result.reservedKib);

    prop(properties, 9, u"SPEED_MTS"_s, u"0"_s);
    prop(properties, 13, u"TOTAL_WIDTH"_s, u"64"_s); // Unknown capacity, still a slot.
    prop(properties, 13, u"SPEED_MTS"_s, u"65535"_s);
    fixture.memory();
    MemoryPageCollector incomplete(fixture.readers, read);
    const auto &partial = *incomplete.sample();
    QCOMPARE(partial.slotsUsed, 2);
    QCOMPARE(partial.modules.size(), 4);
    QCOMPARE(partial.slotsTotal, 3);
    QVERIFY(!partial.modules.at(2).speedMts);
    QVERIFY(!partial.modules.at(3).speedMts);
    QVERIFY(!partial.modules.at(3).present);
    QVERIFY(!partial.modules.at(3).empty);
    QVERIFY(!partial.installedKib);
    QVERIFY(!partial.reservedKib);
}

void MemoryDataTest::placeholders_data()
{
    QTest::addColumn<QString>("placeholder");
    for (const auto &value : {u"nOt SpEcIfIeD"_s, u"unKNOWN"_s, u"nONE"_s, u"oTHEr"_s, u"<OUT OF speC>"_s,
                              u"<bad INDEX>"_s, u"TO be Filled BY O.e.M."_s, u"DEFAULT string"_s, u"no diMM"_s,
                              u"n/a"_s, u"0000"_s, QString()}) {
        const auto row = value.isEmpty() ? QByteArray("empty") : value.toUtf8();
        QTest::newRow(row) << (u" \t"_s + value + u"  "_s);
    }
}

void MemoryDataTest::placeholders()
{
    QFETCH(QString, placeholder);
    MemoryProperties properties;
    prop(properties, 1, u"SIZE"_s, u"1048576"_s);
    for (const auto &key : {u"LOCATOR"_s, u"FORM_FACTOR"_s, u"MANUFACTURER"_s, u"PART_NUMBER"_s, u"TYPE"_s, u"MEMORY_TECHNOLOGY"_s}) {
        prop(properties, 1, key, placeholder);
    }
    const auto modules = parseMemoryModules(properties);
    QCOMPARE(modules.size(), 1);
    QVERIFY(modules.first().present);
    QVERIFY(modules.first().type.isEmpty());
    QVERIFY(modules.first().locator.isEmpty());
    QVERIFY(modules.first().formFactor.isEmpty());
    QVERIFY(modules.first().manufacturer.isEmpty());
    QVERIFY(modules.first().partNumber.isEmpty());
}

void MemoryDataTest::dimmSensors()
{
    Fixture fixture;
    fixture.dimm(u"hwmon0"_s, "coretemp\n", "1\n", "95000\n");
    fixture.dimm(u"hwmon1"_s, "spd5118\n", "0\n", "75000\n");
    fixture.dimm(u"hwmon2"_s, "jc42\n", "", "34250\n");
    fixture.dimm(u"hwmon3"_s, "spd5118\n", "1\n", "35750\n");
    const auto bus = fixture.paths.path(u"sys/bus/i2c/devices/24-0051"_s);
    QVERIFY(QDir().mkpath(bus));
    QVERIFY(QFile::link(bus, fixture.paths.path(u"sys/class/hwmon/hwmon3/device"_s)));
    auto now = 1ms;
    MemoryPageCollector collector(fixture.readers, {}, [&] { return now; });
    const auto &result = *collector.sample();
    QVERIFY(result.dimmRead);
    QCOMPARE(result.dimms.size(), 2);
    QCOMPARE(result.dimms.at(0).hwmon, u"hwmon2"_s);
    QCOMPARE(result.dimms.at(0).quarterDegrees, 137);
    QCOMPARE(result.dimms.at(1).hwmon, u"hwmon3"_s);
    QCOMPARE(result.dimms.at(1).busAddress, u"24-0051"_s);
    QCOMPARE(result.dimms.at(1).quarterDegrees, 143);
    QCOMPARE(result.hottestDimmDegrees, 36);

    fixture.file(u"sys/class/hwmon/hwmon2/temp1_input"_s, "36500\n");
    collector.reopen();
    now += 9999ms;
    collector.sample();
    QVERIFY(!result.dimmRead);
    QCOMPARE(result.hottestDimmDegrees, 36);
    now += 1ms;
    collector.sample();
    QVERIFY(result.dimmRead);
    QCOMPARE(result.dimms.at(0).quarterDegrees, 146);
    QCOMPARE(result.hottestDimmDegrees, 37);
}

void MemoryDataTest::dimmBackoff()
{
    Fixture fixture;
    fixture.dimm(u"hwmon0"_s, "spd5118", "1", "50000");
    fixture.dimm(u"hwmon1"_s, "jc42", "1", "42000");
    int calls = 0;
    auto now = 0ms;
    const auto read = [&](const QString &path) -> MemoryPageCollector::DimmReading {
        if (path.contains(u"/hwmon1/"_s)) {
            return {42000, 0};
        }
        ++calls;
        switch (calls) {
        case 1: return {{}, EIO};
        case 2: return {{}, ENXIO};
        case 3: return {{}, ETIMEDOUT};
        default: return {41250, 0};
        }
    };
    MemoryPageCollector collector(fixture.readers, {}, [&] { return now; }, read);
    const auto &result = *collector.sample();
    QCOMPARE(result.hottestDimmDegrees, 42);
    for (const int expected : {EIO, ENXIO, ETIMEDOUT}) {
        collector.sample();
        QCOMPARE(result.dimms.at(0).error, expected);
        now += 10s;
    }
    collector.sample();
    QCOMPARE(result.dimms.at(0).consecutiveFailures, 3);
    QCOMPARE(result.dimms.at(0).error, ETIMEDOUT);
    QCOMPARE(calls, 3);
    collector.reopen();
    collector.sample();
    QCOMPARE(calls, 3); // Reopen leaves the 10 s rate limit intact.
    now += 10s;
    collector.sample();
    QCOMPARE(calls, 4);
    QCOMPARE(result.dimms.at(0).consecutiveFailures, 0);
    QCOMPARE(result.dimms.at(0).quarterDegrees, 165);
    QCOMPARE(result.dimms.at(1).quarterDegrees, 168);
}

void MemoryDataTest::retainedDimmSnapshots_data()
{
    QTest::addColumn<QString>("change");
    QTest::newRow("temperature") << u"temperature"_s;
    QTest::newRow("failures-and-backoff") << u"failure"_s;
    QTest::newRow("reopen") << u"reopen"_s;
}

void MemoryDataTest::retainedDimmSnapshots()
{
    QFETCH(QString, change);
    Fixture fixture;
    fixture.dimm(u"hwmon0"_s, "spd5118", "1", "36000");
    auto now = 0s;
    int temperature = 36000;
    int error = 0;
    int reads = 0;
    MemoryPageCollector collector(fixture.readers, {}, [&] { return now; },
        [&](const QString &) -> MemoryPageCollector::DimmReading {
            ++reads;
            return {error ? std::nullopt : std::optional(temperature), error};
        });
    const auto &current = *collector.sample();
    std::vector<MemoryPageSnapshot> published{current};
    published.reserve(6);
    QCOMPARE(reads, 1);

    if (change == u"temperature") {
        for (const int next : {37250, 39500, 38000}) {
            now += 10s;
            temperature = next;
            checkNoAllocations([&] { collector.sample(); });
            QCOMPARE(current.dimms.first().quarterDegrees, next / 250);
            published.push_back(current);
        }
        QCOMPARE(published.at(1).dimms.first().quarterDegrees, 149);
    } else {
        for (const int next : {EIO, ENXIO, ETIMEDOUT}) {
            now += 10s;
            error = next;
            if (change == u"failure") {
                checkNoAllocations([&] { collector.sample(); });
            } else {
                collector.sample(); // Set up back-off before measuring reopen.
            }
            QCOMPARE(current.dimms.first().error, next);
            published.push_back(current);
        }
        QCOMPARE(current.dimms.first().consecutiveFailures, 3);
        if (change == u"reopen") {
            checkNoAllocations([&] { collector.reopen(); });
            checkNoAllocations([&] { collector.sample(); });
            QCOMPARE(reads, 4); // Reopening does not bypass the rate limit.
            QCOMPARE(current.dimms.first().consecutiveFailures, 0);
            QCOMPARE(current.dimms.first().error, 0);
            error = 0;
            now += 10s;
            checkNoAllocations([&] { collector.sample(); });
            QCOMPARE(reads, 5);
            QCOMPARE(current.dimms.first().quarterDegrees, 144);
        } else {
            now += 10s;
            checkNoAllocations([&] { collector.sample(); });
            QCOMPARE(reads, 4);
            QCOMPARE(current.dimms.first().consecutiveFailures, 3);
        }
        QCOMPARE(published.at(1).dimms.first().error, EIO);
        QCOMPARE(published.at(3).dimms.first().consecutiveFailures, 3);
    }
    QCOMPARE(published.front().dimms.first().quarterDegrees, 144);
    QCOMPARE(published.front().dimms.first().error, 0);
}

void MemoryDataTest::retainedSwapAndZramSnapshots_data()
{
    QTest::addColumn<QString>("change");
    QTest::newRow("zram-stats") << u"zram"_s;
    QTest::newRow("memory-swap-used") << u"memory"_s;
    QTest::newRow("applications-swap-used") << u"applications"_s;
}

void MemoryDataTest::retainedSwapAndZramSnapshots()
{
    QFETCH(QString, change);
    Fixture fixture;
    fixture.memory();
    const auto zram = u"sys/block/zram0/mm_stat"_s;
    const auto writeSwap = [&](int used) {
        fixture.swaps("/dev/zram0 partition 8000 " + QByteArray::number(used) + " 100\n");
    };
    const auto writeZram = [&](int stored) {
        fixture.file(zram, QByteArray::number(stored) + " 400 4096\n");
    };
    writeSwap(5);
    writeZram(1000);
    if (change == u"applications") {
        MemoryCollector collector(fixture.paths);
        auto next = collector.memoryReaders().readApplications();
        std::vector<MemorySnapshot> published{next};
        published.reserve(4);
        for (const int used : {42, 999, 13}) {
            writeSwap(used);
            checkNoAllocations([&] { next = collector.memoryReaders().readApplications(); });
            QCOMPARE(next.swaps->first().usedKib, used);
            published.push_back(next);
        }
        QCOMPARE(published.at(0).swaps->first().usedKib, 5);
        QCOMPARE(published.at(1).swaps->first().usedKib, 42);
        QCOMPARE(published.at(0).swaps->first().path, u"/dev/zram0"_s);
        return;
    }

    MemoryPageCollector collector(fixture.readers);
    const auto &current = *collector.sample();
    std::vector<MemoryPageSnapshot> published{current};
    published.reserve(4);
    for (const int value : {2048, 3111, 4222}) {
        if (change == u"zram") {
            writeZram(value);
        } else {
            writeSwap(value);
        }
        checkNoAllocations([&] { collector.sample(); });
        QCOMPARE(current.swaps->first().usedKib, change == u"zram" ? 5 : value);
        QCOMPARE(current.zram.first().stats->storedBytes, change == u"zram" ? value : 1000);
        published.push_back(current);
    }
    QCOMPARE(published.at(0).zram.first().stats->storedBytes, 1000);
    QCOMPARE(published.at(0).swaps->first().usedKib, 5);
    QCOMPARE(published.at(1).zram.first().stats->storedBytes, change == u"zram" ? 2048 : 1000);
    QCOMPARE(published.at(1).swaps->first().usedKib, change == u"zram" ? 5 : 2048);
}

QTEST_GUILESS_MAIN(MemoryDataTest)
#include "memdata-test.moc"
