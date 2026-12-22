// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "cpu/cpudata.h"
#include "cpu/clockcounters_p.h"

#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QtTest>

#include <fcntl.h>
#include <fstream>
#include <functional>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <numeric>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace About;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

// The error for the next read of an energy file, once.
static int nextPowerError = 0;
static bool failsPowerRead(int fd)
{
    if (!nextPowerError || !QFile::symLinkTarget(u"/proc/self/fd/%1"_s.arg(fd)).contains(u"/energy_uj"_s))
        return false;
    errno = std::exchange(nextPowerError, 0);
    return true;
}
extern "C" ssize_t __real_pread(int fd, void *buffer, size_t size, off_t offset);
extern "C" ssize_t __wrap_pread(int fd, void *buffer, size_t size, off_t offset)
{
    return failsPowerRead(fd) ? -1 : __real_pread(fd, buffer, size, offset);
}
extern "C" ssize_t __real_pread64(int fd, void *buffer, size_t size, off64_t offset);
extern "C" ssize_t __wrap_pread64(int fd, void *buffer, size_t size, off64_t offset)
{
    return failsPowerRead(fd) ? -1 : __real_pread64(fd, buffer, size, offset);
}

// Called before and after the permissions of an energy file are read.
static std::function<void()> aroundPowerStat;
static void powerStat(const char *name)
{
    if (aroundPowerStat && QByteArrayView(name).endsWith("energy_uj"))
        aroundPowerStat();
}
extern "C" int __real_fstatat(int dir, const char *name, struct stat *info, int flags);
extern "C" int __wrap_fstatat(int dir, const char *name, struct stat *info, int flags)
{
    powerStat(name);
    const int result = __real_fstatat(dir, name, info, flags);
    powerStat(name);
    return result;
}
extern "C" int __real_fstatat64(int dir, const char *name, struct stat64 *info, int flags);
extern "C" int __wrap_fstatat64(int dir, const char *name, struct stat64 *info, int flags)
{
    powerStat(name);
    const int result = __real_fstatat64(dir, name, info, flags);
    powerStat(name);
    return result;
}

namespace
{
using Part = CpuSamplePart;
using Power = CpuPowerState;

struct Fixture {
    QTemporaryDir dir;
    SystemPaths paths;
    MachineInfo machine;
    std::chrono::nanoseconds time = 0s, slept = 0s;

    explicit Fixture(std::initializer_list<CpuKind> kinds = {CpuKind::Plain})
    {
        paths.root = dir.path();
        int number = 0;
        for (const auto kind : kinds) {
            CpuTopology cpu;
            cpu.cpu = number;
            cpu.online = true;
            cpu.coreId = number;
            cpu.packageId = 0;
            cpu.kind = kind;
            machine.cpuTopology.append(cpu);
            ++number;
        }
    }

    void write(const QString &path, const QByteArray &bytes)
    {
        const auto full = paths.path(path);
        QVERIFY(QDir().mkpath(QFileInfo(full).absolutePath()));
        QSaveFile file(full);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(bytes), bytes.size());
        QVERIFY(file.commit());
    }

    void stat(const QByteArray &cpus)
    {
        write(u"proc/stat"_s, "cpu 1 2 3 4 5 6 7 8 99 99\n" + cpus + "intr 1\n");
    }

    void freq(int cpu, int khz)
    {
        write(u"sys/devices/system/cpu/cpu%1/cpufreq/scaling_cur_freq"_s.arg(cpu),
              QByteArray::number(khz) + '\n');
    }

    void temp(int hwmon, int index, const QByteArray &label, int milliC, const QByteArray &name = "coretemp")
    {
        const auto base = u"sys/class/hwmon/hwmon%1/"_s.arg(hwmon);
        const auto sensor = base + u"temp%1"_s.arg(index);
        write(base + u"name"_s, name + '\n');
        write(sensor + u"_label"_s, label + '\n');
        write(sensor + u"_input"_s, QByteArray::number(milliC) + '\n');
    }

    void zone(const QString &zone, const QByteArray &name, const QByteArray &energy, const QByteArray &range)
    {
        const auto base = u"sys/class/powercap/"_s + zone + u'/';
        write(base + u"name"_s, name + '\n');
        if (!energy.isEmpty()) {
            joules(zone, energy);
        }
        if (!range.isEmpty()) {
            write(base + u"max_energy_range_uj"_s, range + '\n');
        }
    }

    void joules(const QString &zone, const QByteArray &energy)
    {
        write(u"sys/class/powercap/"_s + zone + u"/energy_uj"_s, energy + '\n');
    }

    void setEnergy(const QString &zone, int joules) // In place, so a held file sees it.
    {
        QFile file(paths.path(u"sys/class/powercap/"_s + zone + u"/energy_uj"_s));
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QVERIFY(file.write(QByteArray::number(qint64(joules) * 1000000)) > 0);
    }

    CpuCollector collector(CpuCollector::FixtureFiles files = CpuCollector::FixtureFiles::Reopen)
    {
        return CpuCollector(paths, machine, [this] { return CpuSampleTime{time, time + slept}; }, files);
    }
};

using Reason = CpuClockReason;
using Note = CpuClockNote;
constexpr auto Both = Part::Usage | Part::Clocks;
constexpr auto Seed = Part::UsageBaseline | Part::Clocks;

struct FakeCounters final : ClockCounters {
    struct Event {
        Endpoint end{2, 0, 0, 0, 0};
        unsigned base = 3700;
        int leaderError = 0, memberError = 0, opens = 0;
        ssize_t bytes = sizeof(Endpoint);
    };
    std::array<Event, 24> cpu{};
    int error = 0, reads = 0, discoveries = 0;
    Qt::HANDLE caller = QThread::currentThreadId();
    std::function<void(int)> onRead;
    int discover() override { ++discoveries; return error; }
    std::optional<int> live = 0;
    int liveReads = 0;
    std::function<void()> onOpen;
    bool affinityFailed = false;
    std::optional<int> liveValue() override { ++liveReads; return live; }
    unsigned localBaseMHz() override { return 3700; }
    std::optional<unsigned> baseMHz(int id) override
    {
        if (affinityFailed)
            return {};
        return QThread::currentThreadId() == caller ? 0 : cpu[id].base;
    }
    int openEvent(int id, int leader) override
    {
        auto &event = cpu[id];
        ++event.opens;
        if (onOpen)
            onOpen();
        if (const int err = leader < 0 ? event.leaderError : event.memberError)
            return -err;
        const int fd = ::open("/dev/null", O_RDONLY | O_CLOEXEC);
        return fd < 0 ? -errno : fd;
    }
    ssize_t readGroup(int id, int, Endpoint &out) override
    {
        ++reads;
        if (onRead)
            onRead(id);
        out = cpu[id].end;
        return cpu[id].bytes;
    }
};

struct Rig : Fixture {
    std::unique_ptr<FakeCounters> source = std::make_unique<FakeCounters>();
    FakeCounters &fake = *source;
    int a = 0, b = 0, idle = 0;
    bool second = true;
    Rig() : Fixture({CpuKind::Performance, CpuKind::Efficiency})
    {
        freq(0, 1000000);
        freq(1, 2000000);
    }
    CpuCollector make()
    {
        return CpuCollector(paths, machine, [this] { return CpuSampleTime{time, time + slept}; },
                            CpuCollector::FixtureFiles::Reopen, std::move(source));
    }
    void advance(int busyA = 1, int busyB = 1)
    {
        time += 500ms;
        a += busyA;
        b += busyB;
        ++idle;
        QByteArray lines = "cpu0 " + QByteArray::number(a) + " 0 0 " + QByteArray::number(idle) + '\n';
        if (second)
            lines += "cpu1 " + QByteArray::number(b) + " 0 0 " + QByteArray::number(idle) + '\n';
        stat(lines);
        for (int id : {0, 1}) {
            auto &end = fake.cpu[id].end;
            end.enabled += 500000000;
            end.running += 500000000;
            end.aperf += id ? 4000000 : 5000000;
            end.mperf += 3700000;
        }
    }
    const CpuSnapshot &tick(CpuCollector &c, int busyA = 1, int busyB = 1)
    {
        advance(busyA, busyB);
        return *c.sample(Both, {}, 500ms);
    }
};

int descriptorCount()
{
    return QDir(u"/proc/self/fd"_s).entryList(QDir::AllEntries | QDir::System | QDir::NoDotAndDotDot).size();
}

const QString Primary = u"intel-rapl:0"_s, Secondary = u"intel-rapl:1"_s, Mmio = u"intel-rapl-mmio:0"_s;
}

class CpuDataTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void parse();
    void largeStat_data();
    void largeStat();
    void oversizedStat();
    void missingAndStop();
    void usageAndHotplug();
    void usageGaps();
    void cadenceLimits_data();
    void cadenceLimits();
    void stagedApplicationsUsage();
    void immediateUsageBaselineAfterSuspend();
    void smtCapacity();
    void speed();
    void speedStates();
    void speedGroupTies();
    void speedHotplug();
    void speedReplay();
    void counterDiscovery();
    void counterSources();
    void counterIdleGroupUnmeasured();
    void counterErrors();
    void counterAvailability();
    void counterRejection();
    void counterRecovery();
    void counterRecheck();
    void counterOfflineRetry();
    void counterBaselines();
    void counterPressure();
    void counterReplay();
    void speedBoundary();
    void unavailableSpeed();
    void temperatures();
    void temperatureFallback();
    void amdTemperatures_data();
    void amdTemperatures();
    void ignoresCcdInputs();
    void hotplugTemperature();
    void temperatureLimits_data();
    void temperatureLimits();
    void temperatureLimitOpens_data();
    void temperatureLimitOpens();
    void hottestCoreSeverity();
    void temperatureLimitsReload();
    void raplAccess();
    void raplAccessCoverage();
    void raplAccessDenied();
    void raplAccessReplaced_data();
    void raplAccessReplaced();
    void power();
    void powerZones();
    void powerPrefixCoverage();
    void powerCoverage_data();
    void powerCoverage();
    void powerHotplug();
    void powerRediscovery();
    void powerRetry();
    void powerWithdrawal();
    void powerMixedAccess();
    void powerAccessRecovery();
    void powerIdentity();
    void powerRecheckRetry();
    void powerSearches();
    void powerFallbackDenied();
    void powerReturns_data();
    void powerReturns();
    void powerReplacedUnseen();
    void powerReplacedDuringSearch();
    void powerErrors_data();
    void powerErrors();
    void powerClockAdvance();
    void invalidRange_data();
    void invalidRange();
    void powerUnavailable();
    void mmioOnly();
};

void CpuDataTest::parse()
{
    ProcStat stat;
    QVERIFY(parseProcStat("cpu  1 2 3 4 5 6 7 8 100 200\r\n"
                          "cpu17 1 2 3 4\ncpu0 10 20 30 40 50\n"
                          "cpu4 1 2 bad 4\nintr 23\ncpu18 1 2 3 4\n", stat));
    QCOMPARE(stat.aggregate, (CpuTicks{1, 2, 3, 4, 5, 6, 7, 8}));
    QCOMPARE(stat.cpus.size(), 3);
    QCOMPARE(stat.cpus[0].cpu, 0);
    QCOMPARE(stat.cpus[0].ticks, (CpuTicks{10, 20, 30, 40, 50, 0, 0, 0}));
    QCOMPARE(stat.cpus[1].cpu, 4);
    QVERIFY(!stat.cpus[1].ticks);
    QCOMPARE(stat.cpus[2].cpu, 17);
    QCOMPARE(stat.cpus[2].ticks, (CpuTicks{1, 2, 3, 4, 0, 0, 0, 0}));

    QVERIFY(!parseProcStat("cpu 1 2 3 4\ncpu0 1 2 3 4\ncpu0 1 2 3 4\ncp", stat));
    QCOMPARE(stat.cpus.size(), 1);
    QVERIFY(!stat.cpus.front().ticks);
    QVERIFY(parseProcStat("cpu 18446744073709551616 2 3 4\nintr 0\n", stat));
    QVERIFY(!stat.aggregate);
    QVERIFY(stat.cpus.empty());
}

void CpuDataTest::largeStat_data()
{
    QTest::addColumn<int>("count");
    QTest::newRow("128") << 128;
    QTest::newRow("256") << 256;
}

void CpuDataTest::largeStat()
{
    QFETCH(int, count);
    Fixture f({});
    auto collector = f.collector();
    const auto input = [&](int lastBusy) {
        QByteArray lines;
        for (int cpu = 0; cpu < count; ++cpu) {
            lines += "cpu" + QByteArray::number(cpu) + ' '
                + (cpu == count - 1 && lastBusy ? QByteArray("10000000000000000001")
                                                : QByteArray("10000000000000000000"))
                + QByteArray(" 10000000000000000000").repeated(7) + '\n';
        }
        QVERIFY(lines.size() > 16384);
        f.stat(lines);
    };
    input(0);
    auto out = collector.sample(Part::Usage);
    QCOMPARE(out->cpus.size(), size_t(count));
    QVERIFY(!out->cpus.back().usagePercent);
    input(1);
    f.time += 2s;
    out = collector.sample(Part::Usage);
    QCOMPARE(out->cpus.back().cpu, count - 1);
    QCOMPARE(out->cpus.back().usagePercent, 100.);
    QCOMPARE(out->totalPercent, 100.);
}

void CpuDataTest::oversizedStat()
{
    Fixture f;
    QByteArray stat = "cpu 1 2 3 4 5 6 7 8 99 99 ";
    stat.resize(8 * 1024 * 1024 + 1, '0');
    stat += "\nintr 0\n";
    f.write(u"proc/stat"_s, stat);

    auto collector = f.collector();
    const auto *out = collector.sample(Part::Usage);
    QVERIFY(out);
    QVERIFY(!out->aggregateTicks);
}

void CpuDataTest::missingAndStop()
{
    Fixture f;
    auto collector = f.collector();
    const auto parts = Part::Usage | Part::Clocks | Part::PackageTemperatures | Part::CoreTemperatures
        | Part::Power | Part::Load;
    const auto out = collector.sample(parts);
    QVERIFY(!out->aggregateTicks);
    QVERIFY(!out->cpus.front().online);
    QVERIFY(!out->totalPercent && !out->load && !out->temperatureCelsius && !out->hottestCoreCelsius);
    QVERIFY(!out->speed.plainMeanMHz);
    QCOMPARE(out->speed.state, CpuSpeedState::NoDelta);
    QCOMPARE(out->power->state, Power::Unavailable);
    QCOMPARE(out->power->reason, CpuPowerReason::NoInterface);
    QCOMPARE(out->powerPresence(), CpuPowerPresence::Absent);
    f.stat("cpu0 1 0 0 10\n");
    const auto withoutSensors = collector.sample(parts);
    QVERIFY(withoutSensors->temperatureSensorsKnown);
    QVERIFY(!withoutSensors->hasCoreTemperatureSensors && !withoutSensors->hasTemperatureSensors);
    f.zone(Primary, "package-0", "10000000", {});
    f.temp(71, 1, "Package id 0", 38000);
    const auto stillMissing = collector.sample(Part::Power | Part::PackageTemperatures);
    QCOMPARE(stillMissing->power->reason, CpuPowerReason::NoInterface);
    QVERIFY(!stillMissing->temperatureCelsius);

    std::stop_source source;
    source.request_stop();
    QVERIFY(!collector.sample(parts, source.get_token()));
    std::stop_source duringSample;
    CpuCollector cancelled(f.paths, f.machine, [&] {
        duringSample.request_stop();
        return CpuSampleTime{f.time, f.time};
    });
    QVERIFY(!cancelled.sample(parts, duringSample.get_token()));
}

void CpuDataTest::usageAndHotplug()
{
    Fixture f({CpuKind::Performance, CpuKind::Efficiency, CpuKind::Performance});
    auto collector = f.collector();
    f.freq(0, 3900000);
    f.freq(1, 4200000);
    f.stat("cpu0 10 0 0 20 10\ncpu1 10 0 0 20 10\ncpu2 20 0 0 20 10\n");
    auto out = collector.sample(Part::Usage | Part::Clocks);
    QVERIFY(!out->totalPercent && !out->speed.mhz);
    QCOMPARE(out->pCapacity, 2. / 3.);
    QVERIFY(!out->cpus[2].clockMHz);

    f.time += 200ms;
    f.stat("cpu0 15 0 0 20 10\ncpu1 15 0 0 20 10\ncpu2 20 0 0 20 10\n");
    out = collector.sample(Part::Online | Part::Clocks);
    QVERIFY(!out->speed.mhz && !out->totalPercent);
    QCOMPARE(out->timeMs, 200);

    f.time += 1800ms;
    f.stat("cpu0 20 0 0 25 15\ncpu1 15 0 0 35 20\ncpu2 40 0 0 20 9\n");
    out = collector.sample(Part::Usage);
    QCOMPARE(out->pPercent, 100. * 10 / 50);
    QCOMPARE(out->ePercent, 100. * 5 / 50);
    QCOMPARE(out->totalPercent, *out->pPercent + *out->ePercent);
    QVERIFY(!out->cpus[2].usagePercent); // iowait rollback drops the whole CPU.
    QVERIFY(!out->breakBefore);

    f.time += 4s;
    f.stat("cpu0 25 0 0 30 15\ncpu1 15 0 0 35 20\n");
    out = collector.sample(Part::Usage | Part::Clocks);
    // A 4 s interval only re-baselines (#70); the break goes on the next point.
    QVERIFY(!out->breakBefore && !out->totalPercent && !out->speed.mhz);
    QCOMPARE(out->pCapacity, 0.5);
    QCOMPARE(out->cpus[2].online, false);
    QVERIFY(!out->cpus[1].usagePercent); // No delta.
    QVERIFY(!out->cpus[2].usagePercent && !out->cpus[2].clockMHz);

    f.freq(2, 4500000);
    f.time += 2s;
    f.stat("cpu0 30 0 0 35 15\ncpu1 16 0 0 39 20\ncpu2 50 0 0 30 9\n");
    out = collector.sample(Part::Usage | Part::Clocks);
    QVERIFY(out->breakBefore);
    QCOMPARE(out->cpus[0].usagePercent, 50.);
    QCOMPARE(out->cpus[2].online, true);
    QCOMPARE(out->cpus[2].clockMHz, 4500.);
    QVERIFY(!out->cpus[2].usagePercent);

    f.time += 2s;
    f.stat("cpu0 35 0 0 40 15\ncpu1 18 0 0 47 20\ncpu2 60 0 0 40 9\n");
    out = collector.sample(Part::Usage);
    QVERIFY(!out->breakBefore);
    QCOMPARE(out->cpus[2].usagePercent, 50.);
    QCOMPARE(out->pCapacity, 2. / 3.);
}

void CpuDataTest::usageGaps()
{
    Fixture f({CpuKind::Performance, CpuKind::Efficiency});
    auto collector = f.collector();
    auto usage = [&](const QByteArray &cpus) {
        f.stat(cpus);
        return collector.sample(Part::Usage);
    };
    QVERIFY(!usage("cpu0 0 0 0 0\ncpu1 0 0 0 0\n")->totalPercent);
    f.time += 2s;
    auto out = usage("cpu0 10 0 0 10\ncpu1 0 0 0 20\n");
    QCOMPARE(out->totalPercent, 25.);
    QVERIFY(!out->breakBefore);

    // #69, #70: a suspend inside a normal 2 s monotonic interval only
    // re-baselines; the next point shows the last interval, not the
    // average since before the suspend, and carries the break.
    f.time += 2s;
    f.slept += 8s;
    out = usage("cpu0 1000 0 0 10\ncpu1 0 0 0 1020\n");
    QVERIFY(!out->totalPercent && !out->breakBefore);
    QCOMPARE(out->timeMs, 12000);
    f.time += 2s;
    out = usage("cpu0 1000 0 0 30\ncpu1 0 0 0 1040\n");
    QCOMPARE(out->totalPercent, 0.);
    QVERIFY(out->breakBefore);
    f.time += 2s;
    out = usage("cpu0 1010 0 0 40\ncpu1 0 0 0 1060\n");
    QCOMPARE(out->totalPercent, 25.);
    QVERIFY(!out->breakBefore);

    // #67: after a failed read, the first point with values breaks the line.
    f.time += 2s;
    QVERIFY(QFile::remove(f.paths.path(u"proc/stat"_s)));
    out = collector.sample(Part::Usage);
    QVERIFY(!out->totalPercent && !out->breakBefore);
    f.time += 2s;
    QVERIFY(!usage("cpu0 1020 0 0 50\ncpu1 0 0 0 1080\n")->totalPercent);
    f.time += 2s;
    out = usage("cpu0 1030 0 0 60\ncpu1 0 0 0 1100\n");
    QCOMPARE(out->totalPercent, 25.);
    QVERIFY(out->breakBefore);
}

void CpuDataTest::cadenceLimits_data()
{
    QTest::addColumn<int>("ms");
    for (const int ms : {500, 1000, 2000, 5000})
        QTest::newRow(qPrintable(QString::number(ms))) << ms;
}

void CpuDataTest::cadenceLimits()
{
    QFETCH(int, ms);
    const auto cadence = std::chrono::milliseconds(ms);
    const auto limit = 3 * cadence / 2;
    Fixture f({CpuKind::Plain});
    auto collector = f.collector();
    f.stat("cpu0 0 0 0 100\n");
    QVERIFY(!collector.sample(Part::UsageBaseline, {}, cadence)->totalPercent);

    f.time += limit;
    f.stat("cpu0 10 0 0 110\n");
    QCOMPARE(collector.sample(Part::Usage, {}, cadence)->totalPercent, 50.);
    f.time += limit + 1ms;
    f.stat("cpu0 100 0 0 120\n");
    const auto *point = collector.sample(Part::Usage, {}, cadence);
    QVERIFY(!point->totalPercent && point->usageInterrupted && !point->breakBefore);

    f.time += cadence;
    f.stat("cpu0 110 0 0 150\n");
    QVERIFY(collector.captureStat({}));
    point = collector.finishCapturedUsage({}, Part::Usage, cadence);
    QCOMPARE(point->totalPercent, 25.);
    QVERIFY(point->breakBefore);
    f.time += limit + 1ms;
    f.stat("cpu0 110 0 0 250\n");
    QVERIFY(collector.captureStat({}));
    QVERIFY(!collector.finishCapturedUsage({}, Part::Usage, cadence)->totalPercent);
    f.time += limit;
    f.stat("cpu0 190 0 0 270\n");
    QVERIFY(collector.captureStat({}));
    point = collector.finishCapturedUsage({}, Part::Usage, cadence);
    QCOMPARE(point->totalPercent, 80.);
    QVERIFY(point->breakBefore);

    f.zone(Primary, "package-0", "1000000", "100000000");
    const auto power = [&] { return *collector.sample(Part::Power, {}, cadence)->power; };
    QCOMPARE(power().state, Power::Baseline);
    f.time += 3 * cadence;
    f.joules(Primary, QByteArray::number(1000000 + 3000 * ms));
    QCOMPARE(power().watts, 1.);
    f.time += 3 * cadence + 1ms;
    QCOMPARE(power().state, Power::Baseline);
}

void CpuDataTest::stagedApplicationsUsage()
{
    Fixture f;
    auto collector = f.collector();
    f.stat("cpu0 100 0 0 900\n");
    QCOMPARE(collector.captureStat({}), (CpuTicks{1, 2, 3, 4, 5, 6, 7, 8}));
    QVERIFY(!collector.finishCapturedUsage({})->totalPercent);

    f.time += 1700ms;
    f.stat("cpu0 650 0 0 1350\n");
    std::stop_source cancelled;
    QVERIFY(collector.captureStat(cancelled.get_token()));
    cancelled.request_stop(); // The later PSS walk was interrupted.
    QVERIFY(!collector.finishCapturedUsage(cancelled.get_token()));

    f.time += 100ms;
    QVERIFY(collector.sample(Part::Online));
    f.time += 200ms;
    f.stat("cpu0 300 0 0 1700\n");
    QVERIFY(collector.captureStat({}));
    const auto *usage = collector.finishCapturedUsage({});
    QCOMPARE(usage->totalPercent, 20.);
    QVERIFY(!usage->breakBefore);

    collector.resetUsageBaseline(); // A hide/expose gap shorter than 3 s.
    f.time += 2s;
    f.stat("cpu0 500 0 0 2500\n");
    QVERIFY(collector.captureStat({}));
    QVERIFY(!collector.finishCapturedUsage({})->totalPercent);
    f.time += 2s;
    f.stat("cpu0 800 0 0 3200\n");
    QVERIFY(collector.captureStat({}));
    usage = collector.finishCapturedUsage({});
    QCOMPARE(usage->totalPercent, 30.);
    QVERIFY(usage->breakBefore);
}

void CpuDataTest::immediateUsageBaselineAfterSuspend()
{
    Fixture f;
    auto collector = f.collector();
    f.stat("cpu0 100 0 0 900\n");
    QVERIFY(!collector.sample(Part::UsageBaseline)->totalPercent);
    f.time += 2s;
    f.stat("cpu0 120 0 0 980\n");
    QCOMPARE(collector.sample(Part::Usage)->totalPercent, 20.);

    f.slept += 1min;
    f.time += 100ms;
    f.stat("cpu0 400 0 0 1600\n");
    const auto *immediate = collector.sample(Part::UsageBaseline);
    QVERIFY(immediate->usageInterrupted);
    QVERIFY(!immediate->totalPercent && !immediate->breakBefore);
    f.time += 2s;
    f.stat("cpu0 475 0 0 1625\n");
    const auto *regular = collector.sample(Part::Usage);
    QCOMPARE(regular->totalPercent, 75.);
    QVERIFY(regular->breakBefore);
    QVERIFY(!regular->usageInterrupted);
}

void CpuDataTest::smtCapacity()
{
    Fixture f({});
    QByteArray lines;
    for (int cpu = 0; cpu < 32; ++cpu) {
        CpuTopology entry;
        entry.cpu = cpu;
        entry.kind = cpu < 16 ? CpuKind::Performance : CpuKind::Efficiency;
        entry.coreId = cpu < 16 ? cpu / 2 : cpu - 8;
        entry.siblingIndex = cpu < 16 ? cpu % 2 : 0;
        f.machine.cpuTopology.append(entry);
        lines += "cpu" + QByteArray::number(cpu) + " 0 0 0 10\n";
    }
    f.stat(lines);
    auto collector = f.collector();
    QCOMPARE(collector.sample(Part::Usage)->pCapacity, 0.5);
}

void CpuDataTest::speed()
{
    Fixture f({CpuKind::Plain, CpuKind::Plain, CpuKind::Plain});
    f.freq(0, 4000700);
    f.freq(1, 2000800);
    f.freq(2, 4000999);
    f.write(u"proc/loadavg"_s, "1.21 0.98 0.87 1/500 44\n");
    auto collector = f.collector();
    auto out = collector.sample(Part::Clocks | Part::Load);
    QVERIFY(!out->speed.mhz && out->speed.plainMeanMHz);
    QCOMPARE(out->speed.highest->cpu, 0); // Both 4,001 MHz readings tie.
    QCOMPARE(out->speed.highest->mhz, 4001.);
    QCOMPARE(out->load, (std::array<double, 3>{1.21, 0.98, 0.87}));

    const auto sample = [&](const QByteArray &bytes) {
        f.stat(bytes);
        f.time += 2s;
        return collector.sample(Part::Usage | Part::Clocks);
    };
    sample("cpu0 10 0 0 10\ncpu1 10 0 0 10\ncpu2 10 0 0 10\n");
    out = sample("cpu0 40 0 0 20\ncpu1 20 0 0 20\ncpu2 40 0 0 20\n");
    QCOMPARE(out->speed.mhz, (60 * 4001. + 10 * 2001.) / 70.);
    QCOMPARE(out->speed.busiest->cpu, 0);
    QCOMPARE(out->speed.busiest->mhz, 4001.);
    QVERIFY(out->speed.state == CpuSpeedState::Busy && !out->pCapacity && !out->pPercent);
    out = sample("cpu0 40 0 0 40\ncpu1 20 0 0 40\ncpu2 40 0 0 40\n");
    QCOMPARE(out->speed.state, CpuSpeedState::Idle);
    QVERIFY(!out->speed.busiest);
    QCOMPARE(out->speed.mhz, 10003. / 3.);
    QCOMPARE(out->speed.mhz, out->speed.plainMeanMHz);

    // The busiest CPU is still identifiable when its clock is unavailable.
    QVERIFY(QFile::remove(f.paths.path(u"sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq"_s)));
    out = sample("cpu0 60 0 0 40\ncpu1 30 0 0 40\ncpu2 40 0 0 50\n");
    QCOMPARE(out->speed.busiest->cpu, 0);
    QVERIFY(!out->speed.busiest->mhz);
    QCOMPARE(out->speed.mhz, 2001.);
}

void CpuDataTest::speedStates()
{
    using State = CpuSpeedState;
    constexpr std::array states = {State::NoDelta, State::BusyWithoutClocks, State::Partial, State::Busy,
                                   State::Idle, State::NoClocks, State::IdleWithoutMeasuredClocks};
    // Rows and columns: rollback, idle, busy, each without then with a clock.
    // Entries are the numbered rows of PLAN-CPU-CLOCKS §2.
    constexpr int expected[6][6] = {
        {1, 1, 6, 5, 2, 4},
        {1, 1, 7, 5, 2, 4},
        {6, 7, 6, 5, 2, 4},
        {5, 5, 5, 5, 2, 4},
        {2, 2, 2, 2, 2, 3},
        {4, 4, 4, 4, 3, 4},
    };
    const std::array<QByteArray, 3> counters = {" 0 0 0 10\n", " 1 0 0 11\n", " 2 0 0 10\n"};
    const auto check = [&](const CpuSpeed &speed, int first, int a, int b) {
        const int row = expected[a][b];
        QCOMPARE(speed.state, states[row - 1]);
        QCOMPARE(speed.busyCpus, (a >= 4) + (b >= 4));
        QCOMPARE(speed.missingBusyClocks, (a == 4) + (b == 4));
        QCOMPARE(bool(speed.busiest), a >= 4 || b >= 4);
        if (speed.busiest)
            QCOMPARE(speed.busiest->cpu, first + (a >= 4 ? 0 : 1));
        QCOMPARE(bool(speed.highest), a % 2 || b % 2);
        if (speed.highest) {
            QCOMPARE(speed.highest->cpu, first + (a % 2 ? 0 : 1));
            QCOMPARE(speed.plainMeanMHz, a % 2 && b % 2 ? 3000. : a % 2 ? 4000. : 2000.);
        } else {
            QVERIFY(!speed.plainMeanMHz);
        }
        if (row == 3 || row == 4)
            QCOMPARE(speed.mhz, a == 5 && b == 5 ? 3000. : a == 5 ? 4000. : 2000.);
        else if (row == 5)
            QCOMPARE(speed.mhz, a % 2 && b % 2 ? 3000. : a % 2 ? 4000. : 2000.);
        else
            QVERIFY(!speed.mhz);
    };
    std::array<int, 7> counts{};
    for (int a = 0; a < 6; ++a) {
        for (int b = 0; b < 6; ++b) {
            Fixture f({CpuKind::Performance, CpuKind::Efficiency});
            auto collector = f.collector();
            f.stat("cpu0 1 0 0 10\ncpu1 1 0 0 10\n");
            collector.sample(Part::UsageBaseline);
            f.time += 2s;
            f.stat("cpu0" + counters[a / 2] + "cpu1" + counters[b / 2]);
            if (a % 2)
                f.freq(0, 4000000);
            if (b % 2)
                f.freq(1, 2000000);
            const auto *sample = collector.sample(Part::Usage | Part::Clocks);
            check(sample->speed, 0, a, b);
            ++counts[expected[a][b] - 1];

            // Run the same table for both groups, in opposite orders. The other
            // group can have valid deltas when every CPU in this one rolled back.
            Fixture groups({CpuKind::Performance, CpuKind::Performance, CpuKind::Efficiency, CpuKind::Efficiency});
            auto split = groups.collector();
            groups.stat("cpu0 1 0 0 10\ncpu1 1 0 0 10\ncpu2 1 0 0 10\ncpu3 1 0 0 10\n");
            split.sample(Part::UsageBaseline);
            groups.time += 2s;
            const std::array inputs = {a, b, 5 - a, 5 - b};
            QByteArray lines;
            for (int cpu = 0; cpu < 4; ++cpu) {
                lines += "cpu" + QByteArray::number(cpu) + counters[inputs[cpu] / 2];
                if (inputs[cpu] % 2)
                    groups.freq(cpu, cpu % 2 ? 2000000 : 4000000);
            }
            groups.stat(lines);
            const auto *out = split.sample(Part::Usage | Part::Clocks);
            QVERIFY(out->pSpeed && out->eSpeed);
            check(*out->pSpeed, 0, a, b);
            check(*out->eSpeed, 2, 5 - a, 5 - b);
        }
    }
    QCOMPARE(counts, (std::array{4, 9, 2, 9, 7, 3, 2}));
}

void CpuDataTest::speedGroupTies()
{
    Fixture f({CpuKind::Efficiency, CpuKind::Performance, CpuKind::Performance, CpuKind::Efficiency});
    for (int i = 0; i < 4; ++i)
        f.freq(i, 3999500);
    auto collector = f.collector();
    f.stat("cpu0 1 0 0 10\ncpu1 1 0 0 10\ncpu2 1 0 0 10\ncpu3 1 0 0 10\n");
    const auto *seed = collector.sample(Part::UsageBaseline | Part::Clocks);
    QVERIFY(seed->pSpeed && seed->eSpeed);
    QCOMPARE(seed->pSpeed->state, CpuSpeedState::NoDelta);
    QCOMPARE(seed->eSpeed->state, CpuSpeedState::NoDelta);
    f.time += 2s;
    f.stat("cpu0 2 0 0 10\ncpu1 3 0 0 10\ncpu2 3 0 0 10\ncpu3 2 0 0 10\n");
    const auto *out = collector.sample(Part::Usage | Part::Clocks);
    QVERIFY(out->pSpeed && out->eSpeed);
    const CpuClockReading p{1, 4000., CpuKind::Performance}, e{0, 4000., CpuKind::Efficiency};
    QCOMPARE(out->speed.highest, e);
    QCOMPARE(out->speed.busiest, p);
    QCOMPARE(out->pSpeed->highest, p);
    QCOMPARE(out->pSpeed->busiest, p);
    QCOMPARE(out->eSpeed->highest, e);
    QCOMPARE(out->eSpeed->busiest, e);
}

void CpuDataTest::speedHotplug()
{
    Fixture f({CpuKind::Performance, CpuKind::Efficiency});
    f.freq(0, 4000000);
    f.freq(1, 3000000);
    f.freq(2, 5000000);
    auto collector = f.collector();
    const auto sample = [&](const QByteArray &cpus) {
        f.stat(cpus);
        f.time += 2s;
        return collector.sample(Part::Usage | Part::Clocks);
    };
    sample("cpu0 1 0 0 10\ncpu1 1 0 0 10\n");
    const auto *out = sample("cpu1 2 0 0 10\n"); // All P-cores offline.
    QCOMPARE(out->speed.state, CpuSpeedState::Busy);
    QCOMPARE(out->speed.mhz, 3000.);
    QCOMPARE(out->speed.highest->cpu, 1);
    QVERIFY(out->pSpeed && out->eSpeed);
    QCOMPARE(*out->pSpeed, CpuSpeed{});
    QCOMPARE(*out->eSpeed, out->speed);

    out = sample("cpu0 3 0 0 10\ncpu1 3 0 0 10\ncpu2 1 0 0 10\n");
    QVERIFY(!out->pSpeed && !out->eSpeed);
    QVERIFY(!out->pCapacity); // Previously unknown CPU 2 is Plain.
    QCOMPARE(out->speed.mhz, 3000.); // Only CPU 1 has a valid delta.
    QCOMPARE(out->speed.highest->cpu, 2);
    out = sample("cpu0 4 0 0 10\ncpu1 2 0 0 10\ncpu2 2 0 0 10\n");
    QCOMPARE(out->speed.mhz, 4500.); // CPU 1 rolled back.
    QCOMPARE(out->speed.busyCpus, 2);
    QCOMPARE(out->speed.busiest->cpu, 0);
    out = sample("cpu0 5 0 0 10\ncpu1 1 0 0 10\n");
    QVERIFY(out->pSpeed && out->eSpeed);
    QCOMPARE(out->pSpeed->mhz, 4000.);
    QCOMPARE(out->eSpeed->state, CpuSpeedState::NoDelta);
    QCOMPARE(out->eSpeed->plainMeanMHz, 3000.);
    out = sample("");
    QVERIFY(!out->pSpeed && !out->eSpeed);
}

void CpuDataTest::speedReplay()
{
    QFile cpus(QFINDTESTDATA("fixtures/clock-replay/cpus.csv"));
    QFile results(QFINDTESTDATA("fixtures/clock-replay/results.csv"));
    QVERIFY(cpus.open(QIODevice::ReadOnly));
    QVERIFY(results.open(QIODevice::ReadOnly));
    QVERIFY(cpus.readLine().startsWith("trial,cpu,busy,total,khz,"));
    QVERIFY(results.readLine().startsWith("trial,mode,target,sys,"));

    Fixture f({});
    QByteArray baseline;
    for (int cpu = 0; cpu < 24; ++cpu) {
        CpuTopology entry;
        entry.cpu = cpu;
        entry.kind = cpu < 8 ? CpuKind::Performance : CpuKind::Efficiency;
        f.machine.cpuTopology.append(entry);
        baseline += "cpu" + QByteArray::number(cpu) + " 0 0 0 0\n";
    }

    for (int trial = 0; trial < 26; ++trial) {
        const auto result = results.readLine().split(',');
        QCOMPARE(result.size(), 19);
        QCOMPARE(result[0], QByteArray::number(trial));
        const double expected = result[3].toDouble();
        QVERIFY(expected > 0);
        QByteArray current;
        std::array<int, 24> ticks{}, clocks{};
        for (int cpu = 0; cpu < 24; ++cpu) {
            const auto row = cpus.readLine().split(',');
            QCOMPARE(row.size(), 10);
            QCOMPARE(row[0], result[0]);
            QCOMPARE(row[1], QByteArray::number(cpu));
            bool ok = false;
            const int busy = row[2].toInt(&ok);
            QVERIFY(ok && busy >= 0);
            const int total = row[3].toInt(&ok);
            QVERIFY(ok && total > 0 && total >= busy);
            const int khz = row[4].toInt(&ok);
            QVERIFY(ok && khz > 0);
            ticks[cpu] = busy;
            clocks[cpu] = (khz + 500) / 1000;
            f.freq(cpu, khz);
            current += "cpu" + row[1] + ' ' + row[2] + " 0 0 " + QByteArray::number(total - busy) + '\n';
        }
        auto collector = f.collector();
        f.stat(baseline);
        collector.sample(Part::UsageBaseline);
        f.time += 2s;
        f.stat(current);
        const auto *out = collector.sample(Part::Usage | Part::Clocks);
        QCOMPARE(out->cpus.size(), 24u);
        const auto checkGroup = [&](int first, int end, const std::optional<CpuSpeed> &speed) {
            QVERIFY(speed);
            const auto start = ticks.begin() + first, last = ticks.begin() + end;
            const auto busy = std::accumulate(start, last, 0);
            const auto sum = std::accumulate(clocks.begin() + first, clocks.begin() + end, 0);
            const double mean = double(sum) / (end - first);
            const double weighted = std::inner_product(start, last, clocks.begin() + first, 0.);
            QCOMPARE(speed->state, busy ? CpuSpeedState::Busy : CpuSpeedState::Idle);
            QCOMPARE(speed->mhz, busy ? weighted / busy : mean);
            QCOMPARE(speed->plainMeanMHz, mean);
            QVERIFY(speed->highest);
            QCOMPARE(speed->highest->cpu, std::max_element(clocks.begin() + first, clocks.begin() + end) - clocks.begin());
            QCOMPARE(bool(speed->busiest), busy > 0);
            if (busy)
                QCOMPARE(speed->busiest->cpu, std::max_element(start, last) - ticks.begin());
        };
        checkGroup(0, 8, out->pSpeed);
        checkGroup(8, 24, out->eSpeed);
        QCOMPARE(out->speed.state, CpuSpeedState::Busy);
        QVERIFY(out->speed.mhz);
        QVERIFY2(qAbs(*out->speed.mhz - expected) <= 0.001,
                 qPrintable(u"trial %1, got %2 MHz, expected %3 MHz"_s.arg(trial).arg(*out->speed.mhz, 0, 'f', 6).arg(result[3])));
    }
    QVERIFY(cpus.atEnd() && results.atEnd());
}

void CpuDataTest::speedBoundary()
{
    Fixture f({CpuKind::Plain, CpuKind::Plain});
    f.freq(0, 4000499);
    f.freq(1, 4000500);
    auto collector = f.collector();
    const auto *out = collector.sample(Part::Clocks);
    QCOMPARE(out->cpus[0].clockMHz, 4000.);
    QCOMPARE(out->cpus[1].clockMHz, 4001.);
    QCOMPARE(out->speed.highest->cpu, 1);
    QCOMPARE(out->speed.plainMeanMHz, 4000.5);
    f.stat("cpu0 0 0 0 0\ncpu1 0 0 0 0\n");
    collector.sample(Part::UsageBaseline);
    f.time += 2s;
    f.stat("cpu0 3 0 0 1\ncpu1 1 0 0 3\n");
    out = collector.sample(Part::Usage | Part::Clocks);
    QCOMPARE(out->speed.mhz, 4000.25); // Weight the rounded MHz, keep the fraction.
}

void CpuDataTest::unavailableSpeed()
{
    Fixture f;
    f.stat("cpu0 1 0 0 1\n");
    auto collector = f.collector();
    collector.sample(Part::Usage);
    f.stat("cpu0 2 0 0 2\n");
    f.time += 2s;
    auto out = collector.sample(Part::Usage | Part::Clocks);
    QVERIFY(!out->speed.plainMeanMHz);
    QCOMPARE(out->speed.state, CpuSpeedState::BusyWithoutClocks);
    QVERIFY(!out->speed.mhz);
    QCOMPARE(out->totalPercent, 50.);
    f.freq(0, 2200000);
    QVERIFY(!collector.sample(Part::Clocks)->speed.plainMeanMHz); // No steady re-probe.
}

void CpuDataTest::temperatures()
{
    Fixture f({CpuKind::Plain, CpuKind::Plain, CpuKind::Plain});
    f.machine.cpuTopology[1].coreId = 0; // SMT shares the first sensor.
    f.machine.cpuTopology[2].coreId = 0;
    f.machine.cpuTopology[2].packageId = 1;
    f.temp(19, 1, "Core 0", 33200);
    f.temp(19, 3, "Package id 0", 39000);
    f.temp(4, 3, "Core 0", 47000);
    f.temp(4, 1, "Package id 1", 51000);
    f.temp(8, 1, "Package id 9", 90000, "k10temp");
    auto collector = f.collector();
    auto out = collector.sample(Part::PackageTemperatures);
    QVERIFY(!out->hottestCoreCelsius && !out->cpus[0].coreCelsius);
    QCOMPARE(out->temperatureCelsius, 51);
    QCOMPARE(out->packageTemperatures.size(), 2);
    QVERIFY(out->hasCoreTemperatureSensors && out->hasTemperatureSensors);
    QCOMPARE(out->packageTemperatures[0].packageId, 0);
    QCOMPARE(out->packageTemperatures[0].celsius, 39);
    QCOMPARE(out->packageTemperatures[1].packageId, 1);
    QCOMPARE(out->packageTemperatures[1].celsius, 51);
    out = collector.sample(Part::CoreTemperatures);
    QVERIFY(!out->temperatureCelsius && out->packageTemperatures.empty() && !out->aggregateTicks);
    QCOMPARE(out->hottestCoreCelsius, 47);
    QCOMPARE(out->cpus[0].coreCelsius, 33);
    QCOMPARE(out->cpus[1].coreCelsius, 33);
    QCOMPARE(out->cpus[2].coreCelsius, 47);
    QCOMPARE(out->cpus[2].coreTemperatureReason, CpuCoreTemperatureReason::None);
    f.write(u"sys/class/hwmon/hwmon4/temp3_input"_s, "bad sensor value\n");
    out = collector.sample(Part::CoreTemperatures);
    QCOMPARE(out->cpus[0].coreCelsius, 33);
    QVERIFY(!out->cpus[2].coreCelsius);
    QCOMPARE(out->cpus[2].coreTemperatureReason, CpuCoreTemperatureReason::ReadFailed);
}

void CpuDataTest::temperatureFallback()
{
    Fixture f;
    f.temp(19, 1, "Core 0", 49500);
    auto collector = f.collector();
    auto out = collector.sample(Part::PackageTemperatures);
    QVERIFY(out->temperatureFromCore && out->packageTemperatures.empty());
    QCOMPARE(out->temperatureCelsius, 50);
    QVERIFY(!out->cpus[0].coreCelsius);
    out = collector.sample(Part::CoreTemperatures);
    QCOMPARE(out->cpus[0].coreCelsius, 50);

    // On two sockets an unlabeled hwmon has no safe per-core association.
    CpuTopology other;
    other.cpu = 2;
    other.packageId = 1;
    other.coreId = 0;
    other.online = true;
    f.machine.cpuTopology.append(other);
    auto ambiguous = f.collector();
    out = ambiguous.sample(Part::PackageTemperatures | Part::CoreTemperatures);
    QCOMPARE(out->temperatureCelsius, 50);
    QVERIFY(!out->cpus[0].coreCelsius && !out->cpus[1].coreCelsius);
    QCOMPARE(out->cpus[0].coreTemperatureReason, CpuCoreTemperatureReason::NoCoreSensor);
    QVERIFY(out->hasCoreTemperatureSensors);
}

namespace
{
struct FixtureTemperature {
    int hwmon;
    int channel;
    QByteArray label;
    int milliC;
    QByteArray driver = "k10temp";
};
struct FixturePciAddress {
    int hwmon;
    QByteArray address;
    bool uevent = false;
};
}

void CpuDataTest::amdTemperatures_data()
{
    using Sensors = QList<FixtureTemperature>;
    using Pci = QList<FixturePciAddress>;
    using Readings = QList<int>;
    QTest::addColumn<Sensors>("sensors");
    QTest::addColumn<Pci>("pci");
    QTest::addColumn<Readings>("nodesAndCelsius");
    QTest::addColumn<bool>("readFailed");

    QTest::newRow("zen-desktop") << Sensors{{2, 1, "Tctl", 41000}, {2, 3, "Tccd1", 89000}, {2, 4, "Tccd2", 99000}}
                                << Pci{} << Readings{0, 41} << false;
    QTest::newRow("offset") << Sensors{{0, 1, "Tctl", 70000}, {0, 2, "Tdie", 50000}}
                           << Pci{} << Readings{0, 50} << false;
    QTest::newRow("linux-5.4-to-5.6") << Sensors{{0, 1, "Tdie", 50000}, {0, 2, "Tctl", 70000}}
                                    << Pci{} << Readings{0, 50} << false;
    QTest::newRow("zenpower-alone") << Sensors{{0, 1, "Tdie", 43000, "zenpower"}, {0, 2, "Tctl", 70000, "zenpower"}}
                                   << Pci{} << Readings{0, 43} << false;
    QTest::newRow("zenpower-sockets") << Sensors{{2, 1, "cpu0 Tdie", 52000, "zenpower"},
                                                 {2, 2, "cpu0 Tctl", 79000, "zenpower"},
                                                 {19, 1, "cpu1 Tdie", 49000, "zenpower"},
                                                 {19, 2, "cpu1 Tctl", 76000, "zenpower"}}
                                     << Pci{{2, "0000:00:18.3"}, {19, "0000:80:19.3"}}
                                     << Readings{0, 52, 1, 49} << false;
    QTest::newRow("zenpower-prefixed-tctl") << Sensors{{0, 9, "cpu12 Tctl", 45000, "zenpower"}}
                                           << Pci{} << Readings{0, 45} << false;
    QTest::newRow("invalid-zenpower-prefix") << Sensors{{0, 1, "cpu-1 Tdie", 81000, "zenpower"},
                                                       {0, 2, "cpuX Tdie", 80000, "zenpower"},
                                                       {0, 6, "Tctl", 42000, "zenpower"}}
                                            << Pci{} << Readings{0, 42} << false;
    QTest::newRow("priority-k10temp") << Sensors{{3, 1, "Tdie", 52000, "zenpower"}, {9, 4, "Tctl", 44000}}
                                     << Pci{} << Readings{0, 44} << false;
    QTest::newRow("priority-coretemp") << Sensors{{1, 1, "Tdie", 81000}, {2, 1, "Package id 9", 48000, "coretemp"}}
                                      << Pci{} << Readings{9, 48} << false;
    QTest::newRow("empty-preferred-driver") << Sensors{{1, 1, "Tdie", 81000}, {2, 1, "Tctl", 48000, "coretemp"}}
                                           << Pci{} << Readings{} << false;
    QTest::newRow("pre-zen") << Sensors{{5, 1, {}, 47000}} << Pci{} << Readings{0, 47} << false;
    QTest::newRow("labelled-ccd-only") << Sensors{{5, 1, "Tccd1", 99000}} << Pci{} << Readings{} << false;
    QTest::newRow("unlabelled-zenpower") << Sensors{{5, 1, {}, 47000, "zenpower"}} << Pci{} << Readings{} << false;
    QTest::newRow("package-only-coretemp") << Sensors{{4, 1, "Package id 0", 41000, "coretemp"}}
                                          << Pci{} << Readings{0, 41} << false;
    QTest::newRow("four-nodes-out-of-order") << Sensors{{1, 7, "Tctl", 56000}, {3, 9, "Tdie", 47000},
                                                        {12, 8, "Tctl", 41000}, {7, 2, "Tdie", 51000}}
                                            << Pci{{1, "0000:00:1b.3"}, {3, "0000:00:19.3"},
                                                   {12, "0000:00:18.3"}, {7, "0000:00:1a.3"}}
                                            << Readings{0, 41, 1, 47, 2, 51, 3, 56} << false;
    QTest::newRow("pci-fallbacks") << Sensors{{10, 1, "Tctl", 51000}, {2, 1, "Tctl", 49000}, {1, 1, "Tctl", 41000},
                                              {3, 1, "Tctl", 46000}, {12, 1, "Tctl", 53000}, {24, 1, "Tctl", 55000}}
                                    << Pci{{1, "0000:00:1F.3", true}, {3, "0000:01:1f.7"},
                                           {10, "0000:00:17.3"}, {24, "zzzz:00:18.3"}}
                                    << Readings{7, 41, 8, 49, 9, 46, 10, 51, 11, 53, 12, 55} << false;
    QTest::newRow("negative") << Sensors{{5, 7, "Tctl", -5000}} << Pci{} << Readings{0, -5} << false;
    QTest::newRow("read-failed") << Sensors{{4, 1, "Tctl", 71000}, {4, 2, "Tdie", 44000}}
                                << Pci{} << Readings{} << true;
}

void CpuDataTest::amdTemperatures()
{
    QFETCH(QList<FixtureTemperature>, sensors);
    QFETCH(QList<FixturePciAddress>, pci);
    QFETCH(QList<int>, nodesAndCelsius);
    QFETCH(bool, readFailed);
    Fixture f;
    const auto base = [](int hwmon) { return u"sys/class/hwmon/hwmon%1/"_s.arg(hwmon); };
    for (const auto &sensor : sensors) {
        f.temp(sensor.hwmon, sensor.channel, sensor.label, sensor.milliC, sensor.driver);
        if (sensor.label.isEmpty())
            QVERIFY(QFile::remove(f.paths.path(base(sensor.hwmon) + u"temp%1_label"_s.arg(sensor.channel))));
    }
    for (const auto &entry : pci) {
        if (entry.uevent) {
            f.write(base(entry.hwmon) + u"device/uevent"_s,
                    "DRIVER=k10temp\nMODALIAS=" + QByteArray(130, 'x') + "\nPCI_SLOT_NAME=" + entry.address + '\n');
        } else {
            const auto target = f.paths.path(u"sys/devices/"_s + QString::fromLatin1(entry.address));
            QVERIFY(QDir().mkpath(target));
            QVERIFY(QFile::link(target, f.paths.path(base(entry.hwmon) + u"device"_s)));
        }
    }
    if (readFailed)
        f.write(base(4) + u"temp2_input"_s, "bad sensor value\n");

    auto collector = f.collector();
    const auto *out = collector.sample(Part::PackageTemperatures | Part::CoreTemperatures);
    QVERIFY(out->temperatureSensorsKnown);
    QCOMPARE(out->hasTemperatureSensors, !nodesAndCelsius.isEmpty() || readFailed);
    QVERIFY(!out->hasCoreTemperatureSensors && !out->hottestCoreCelsius && !out->cpus.front().coreCelsius);
    QCOMPARE(out->temperatureReason, readFailed ? CpuTemperatureReason::ReadFailed : CpuTemperatureReason::None);
    QCOMPARE(out->packageTemperatures.size(), size_t(nodesAndCelsius.size() / 2));
    std::optional<int> hottest;
    const auto kind = sensors.last().driver == "coretemp" ? CpuTemperatureKind::Package : CpuTemperatureKind::Node;
    for (size_t i = 0; i < out->packageTemperatures.size(); ++i) {
        const auto &reading = out->packageTemperatures[i];
        QCOMPARE(reading.kind, kind);
        QCOMPARE(reading.packageId, nodesAndCelsius[2 * i]);
        QCOMPARE(reading.celsius, nodesAndCelsius[2 * i + 1]);
        hottest = std::max(hottest, std::optional(reading.celsius));
    }
    QCOMPARE(out->temperatureCelsius, hottest);
}

void CpuDataTest::ignoresCcdInputs()
{
    Fixture f;
    f.temp(2, 1, "Tctl", 41000, "k10temp");
    f.temp(2, 3, "Tccd1", 89000, "k10temp");
    f.temp(2, 4, "Tccd2", 99000, "k10temp");
    const int notify = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    QVERIFY(notify >= 0);
    const auto closeNotify = qScopeGuard([&] { ::close(notify); });
    const auto watch = [&](int channel) {
        const auto path = f.paths.path(u"sys/class/hwmon/hwmon2/temp%1_input"_s.arg(channel));
        return inotify_add_watch(notify, QFile::encodeName(path).constData(), IN_OPEN);
    };
    const int ctl = watch(1), ccd1 = watch(3), ccd2 = watch(4);
    QVERIFY(ctl >= 0 && ccd1 >= 0 && ccd2 >= 0);
    auto collector = f.collector();
    const auto parts = Part::PackageTemperatures | Part::CoreTemperatures;
    for (int i = 0; i < 2; ++i) {
        QCOMPARE(collector.sample(parts)->temperatureCelsius, 41);
        QHash<int, int> opened;
        alignas(inotify_event) char events[512];
        const auto length = ::read(notify, events, sizeof events);
        QVERIFY(length > 0);
        for (ssize_t offset = 0; offset < length;) {
            const auto *event = reinterpret_cast<const inotify_event *>(events + offset);
            if (event->mask & IN_OPEN)
                ++opened[event->wd];
            offset += sizeof(inotify_event) + event->len;
        }
        QCOMPARE(opened.value(ctl), 1);
        QCOMPARE(opened.value(ccd1), 0);
        QCOMPARE(opened.value(ccd2), 0);
    }
}

void CpuDataTest::hotplugTemperature()
{
    Fixture f({CpuKind::Plain, CpuKind::Plain});
    f.stat("cpu0 1 0 0 10\ncpu1 1 0 0 10\n");
    f.temp(4, 1, "Package id 0", 41000);
    f.temp(4, 2, "Core 1", 39000);
    auto collector = f.collector();
    const auto parts = Part::Usage | Part::CoreTemperatures;
    QCOMPARE(collector.sample(parts)->cpus[1].coreCelsius, 39);
    QVERIFY(QDir(f.paths.path(u"sys/class/hwmon/hwmon4"_s)).removeRecursively());
    f.stat("cpu0 1 0 0 20\n");
    QVERIFY(!collector.sample(parts)->cpus[1].coreCelsius);
    f.temp(9, 1, "Package id 0", 51000);
    f.temp(9, 2, "Core 1", 49000);
    f.stat("cpu0 1 0 0 30\ncpu1 1 0 0 40\n");
    const auto out = collector.sample(parts);
    QCOMPARE(out->cpus[1].coreCelsius, 49);
    QVERIFY(!out->cpus[1].usagePercent);
}

void CpuDataTest::temperatureLimits_data()
{
    using State = CpuTemperatureState;
    using Source = CpuTemperatureLimitSource;
    QTest::addColumn<QByteArray>("max");
    QTest::addColumn<QByteArray>("crit");
    QTest::addColumn<int>("input");
    QTest::addColumn<int>("celsius");
    QTest::addColumn<CpuTemperatureLimits>("limits");
    QTest::addColumn<State>("state");
    const CpuTemperatureLimits chip{85, 105, Source::Chip};
    const CpuTemperatureLimits derived{85, 100, Source::Derived};
    const CpuTemperatureLimits nominal{};
    QTest::newRow("below-high") << QByteArray("85000") << QByteArray("105000") << 84499 << 84 << chip << State::Normal;
    QTest::newRow("high-boundary") << QByteArray("85000") << QByteArray("105000") << 85000 << 85 << chip << State::High;
    QTest::newRow("critical-boundary") << QByteArray("85000") << QByteArray("105000") << 105000 << 105 << chip << State::Critical;
    QTest::newRow("rounded-high") << QByteArray("85000") << QByteArray("105000") << 84500 << 85 << chip << State::High;
    QTest::newRow("rounded-critical-and-limits") << QByteArray("84500") << QByteArray("104500") << 104500 << 105 << chip << State::Critical;
    QTest::newRow("negative") << QByteArray("85000") << QByteArray("105000") << -1500 << -2 << chip << State::Normal;
    QTest::newRow("equal") << QByteArray("100000") << QByteArray("100000") << 99000 << 99 << derived << State::High;
    QTest::newRow("missing-max") << QByteArray() << QByteArray("100000") << 100000 << 100 << derived << State::Critical;
    QTest::newRow("malformed-max") << QByteArray("junk") << QByteArray("100000") << 85000 << 85 << derived << State::High;
    QTest::newRow("negative-max") << QByteArray("-85000") << QByteArray("100000") << 85000 << 85 << derived << State::High;
    QTest::newRow("above-critical-max") << QByteArray("107000") << QByteArray("100000") << 85000 << 85 << derived << State::High;
    QTest::newRow("missing-crit") << QByteArray("85000") << QByteArray() << 80000 << 80 << nominal << State::High;
    QTest::newRow("low-crit") << QByteArray("85000") << QByteArray("15000") << 95000 << 95 << nominal << State::Critical;
    QTest::newRow("negative-crit") << QByteArray("85000") << QByteArray("-105000") << 80000 << 80 << nominal << State::High;
}

void CpuDataTest::temperatureLimits()
{
    QFETCH(QByteArray, max);
    QFETCH(QByteArray, crit);
    QFETCH(int, input);
    QFETCH(int, celsius);
    QFETCH(CpuTemperatureLimits, limits);
    QFETCH(CpuTemperatureState, state);
    Fixture f;
    f.temp(0, 1, "Package id 0", input);
    f.temp(0, 2, "Core 0", input);
    for (int channel : {1, 2}) {
        const auto path = u"sys/class/hwmon/hwmon0/temp%1_"_s.arg(channel);
        if (!max.isNull())
            f.write(path + u"max", max + '\n');
        if (!crit.isNull())
            f.write(path + u"crit", crit + '\n');
    }
    auto collector = f.collector();
    const auto out = collector.sample(Part::PackageTemperatures | Part::CoreTemperatures);
    QCOMPARE(out->packageTemperatures.size(), size_t(1));
    const auto &package = out->packageTemperatures.front();
    QCOMPARE(package.limits, limits);
    QCOMPARE(package.celsius, celsius);
    QCOMPARE(package.state, state);
    QCOMPARE(out->cpus.front().coreCelsius, celsius);
    QCOMPARE(out->cpus.front().coreTemperatureState, state);
}

void CpuDataTest::temperatureLimitOpens_data()
{
    QTest::addColumn<QByteArray>("driver");
    QTest::addColumn<QByteArray>("label");
    QTest::newRow("intel") << QByteArray("coretemp") << QByteArray("Package id 0");
    QTest::newRow("k10temp") << QByteArray("k10temp") << QByteArray("Tdie");
    QTest::newRow("zenpower") << QByteArray("zenpower") << QByteArray("Tctl");
    QTest::newRow("pre-zen") << QByteArray("k10temp") << QByteArray();
}

void CpuDataTest::temperatureLimitOpens()
{
    QFETCH(QByteArray, driver);
    QFETCH(QByteArray, label);
    Fixture f;
    f.temp(0, 1, label, 79000, driver);
    const QString prefix = u"sys/class/hwmon/hwmon0/temp1_"_s;
    if (label.isNull())
        QVERIFY(QFile::remove(f.paths.path(prefix + u"label")));
    f.write(prefix + u"max", "70000\n");
    f.write(prefix + u"crit", "78000\n");

    const int notify = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    QVERIFY(notify >= 0);
    const auto closeNotify = qScopeGuard([notify] { ::close(notify); });
    const auto watch = [&](const QString &suffix) {
        const auto path = QFile::encodeName(f.paths.path(prefix + suffix));
        return inotify_add_watch(notify, path.constData(), IN_OPEN);
    };
    const int high = watch(u"max"_s), critical = watch(u"crit"_s);
    QVERIFY(high >= 0 && critical >= 0);
    auto collector = f.collector();
    const bool intel = driver == "coretemp";
    for (int i = 0; i < 3; ++i) {
        const auto out = collector.sample(Part::PackageTemperatures);
        QCOMPARE(out->packageTemperatures.size(), size_t(1));
        const auto &package = out->packageTemperatures.front();
        if (!intel) {
            QCOMPARE(package.limits, CpuTemperatureLimits{});
            QCOMPARE(package.state, CpuTemperatureState::Normal);
        }
        QHash<int, int> opened;
        alignas(inotify_event) char events[512];
        const auto length = ::read(notify, events, sizeof events);
        QVERIFY(length > 0 || (length == -1 && errno == EAGAIN));
        for (ssize_t offset = 0; offset < length;) {
            const auto *event = reinterpret_cast<const inotify_event *>(events + offset);
            if (event->mask & IN_OPEN)
                ++opened[event->wd];
            offset += sizeof(inotify_event) + event->len;
        }
        QCOMPARE(opened.value(high), int(intel && i == 0));
        QCOMPARE(opened.value(critical), int(intel && i == 0));
    }
}

void CpuDataTest::hottestCoreSeverity()
{
    Fixture f({CpuKind::Plain, CpuKind::Plain, CpuKind::Plain});
    f.machine.cpuTopology[2].online = false;
    f.temp(0, 1, "Core 0", 94000);
    f.temp(0, 2, "Core 1", 86000);
    f.temp(0, 3, "Core 2", 115000); // Mapped to an offline CPU.
    f.temp(0, 4, "Core 9", 91000); // Unmapped but readable.
    f.write(u"sys/class/hwmon/hwmon0/temp1_max"_s, "95000\n");
    f.write(u"sys/class/hwmon/hwmon0/temp1_crit"_s, "105000\n");
    f.write(u"sys/class/hwmon/hwmon0/temp2_max"_s, "70000\n");
    f.write(u"sys/class/hwmon/hwmon0/temp2_crit"_s, "85000\n");
    auto collector = f.collector();
    const auto out = collector.sample(Part::PackageTemperatures | Part::CoreTemperatures);
    QCOMPARE(out->temperatureCelsius, 94);
    QVERIFY(out->coreTemperatureFallback.has_value());
    const auto &fallback = *out->coreTemperatureFallback;
    QCOMPARE(fallback.hottest.core, 0);
    QCOMPARE(fallback.hottest.state, CpuTemperatureState::Normal);
    QVERIFY(fallback.moreSevere.has_value());
    QCOMPARE(fallback.moreSevere->core, 1);
    QCOMPARE(fallback.moreSevere->state, CpuTemperatureState::Critical);
    QCOMPARE(fallback.moreSevere->limits.highCelsius, 70);
    QVERIFY(!out->cpus[2].coreCelsius);
}

void CpuDataTest::temperatureLimitsReload()
{
    Fixture f({CpuKind::Plain, CpuKind::Plain});
    f.stat("cpu0 1 0 0 10\ncpu1 1 0 0 10\n");
    f.temp(0, 1, "Package id 0", 85000);
    f.temp(0, 2, "Core 0", 85000);
    const auto max = u"sys/class/hwmon/hwmon0/temp1_max"_s;
    f.write(max, "85000\n");
    f.write(u"sys/class/hwmon/hwmon0/temp1_crit"_s, "105000\n");
    auto collector = f.collector();
    const auto parts = Part::Usage | Part::PackageTemperatures;
    QCOMPARE(collector.sample(parts)->packageTemperatures.front().state, CpuTemperatureState::High);
    f.write(max, "90000\n");
    QCOMPARE(collector.sample(parts)->packageTemperatures.front().state, CpuTemperatureState::High);
    f.stat("cpu0 1 0 0 20\n");
    collector.sample(parts);
    f.stat("cpu0 1 0 0 30\ncpu1 1 0 0 20\n");
    const auto &reading = collector.sample(parts)->packageTemperatures.front();
    QCOMPARE(reading.celsius, 85);
    QCOMPARE(reading.limits.highCelsius, 90);
    QCOMPARE(reading.state, CpuTemperatureState::Normal);
}

void CpuDataTest::raplAccess()
{
    Fixture f;
    const auto read = [&] { return readRaplAccess(f.paths); };
    const auto zone = [&](const QString &name, const QByteArray &label, mode_t mode) {
        const auto path = f.paths.path(u"sys/class/powercap/%1/energy_uj"_s.arg(name));
        if (QFile::exists(path))
            QVERIFY(QFile::remove(path));
        f.zone(name, label, "1", {});
        QCOMPARE(::chmod(QFile::encodeName(path).constData(), mode), 0);
    };
    QCOMPARE(read().policy, RaplPolicy::Unavailable);
    QVERIFY(!read().readable.has_value());
    zone(u"intel-rapl:0:1"_s, "package-0", 0444);
    zone(Primary, "core", 0444);
    QCOMPARE(read().policy, RaplPolicy::Unavailable);
    zone(Mmio, "package-0", 0444);
    QCOMPARE(read().prefix, u"intel-rapl-mmio"_s);
    QCOMPARE(read().policy, RaplPolicy::On);

    zone(Primary, "package-0", 0400);
    const auto owner = read();
    QCOMPARE(owner.prefix, u"intel-rapl"_s);
    QCOMPARE(owner.policy, RaplPolicy::Off);
    QCOMPARE(owner.readable, true);
    QCOMPARE(owner.zones.size(), 1);
    QCOMPARE(owner.zones.front().mode, 0400u);
    QCOMPARE(owner.worldReadableAliases.size(), 1);
    QCOMPARE(owner.worldReadableAliases.front().name, Mmio);
    QCOMPARE(owner.worldReadableAliases.front().mode, 0444u);

    zone(Mmio, "package-0", 0440);
    zone(Secondary, "package-1", 0440);
    QCOMPARE(read().policy, RaplPolicy::Off);
    QVERIFY(read().worldReadableAliases.isEmpty());
    zone(Primary, "package-0", 0444);
    const auto mixed = read();
    QCOMPARE(mixed.policy, RaplPolicy::Partial);
    QCOMPARE(mixed.readable, true);
    QCOMPARE(mixed.zones.size(), 2);
    QCOMPARE(mixed.zones.back().mode, 0440u);
    QVERIFY(QFile::remove(f.paths.path(u"sys/class/powercap/intel-rapl:1/energy_uj"_s)));
    const auto missing = read();
    QCOMPARE(missing.policy, RaplPolicy::Unknown);
    QCOMPARE(missing.readable, false);
    QVERIFY(!missing.zones.back().mode);
}

void CpuDataTest::raplAccessCoverage()
{
    Fixture f;
    const auto read = [&] { return readRaplAccess(f.paths); };
    f.write(u"sys/devices/system/cpu/online"_s, "0-1");
    f.write(u"sys/devices/system/cpu/cpu0/topology/physical_package_id"_s, "0");
    f.write(u"sys/devices/system/cpu/cpu1/topology/physical_package_id"_s, "1");
    const auto a = u"intel-rapl:a"_s;
    const auto b = u"intel-rapl:10"_s;
    f.zone(u"intel-rapl:9"_s, "package-0-die-0", "1", {});
    f.zone(a, "package-0-die-1", "1", {});
    f.zone(Mmio, "package-1", "1", {});
    QCOMPARE(read().policy, RaplPolicy::Unknown); // No primary zone for CPU 1.
    QVERIFY(QFile::remove(f.paths.path(u"sys/devices/system/cpu/online"_s)));
    f.stat("cpu0 1 0 0 1\ncpu1 1 0 0 1\n");
    QCOMPARE(read().policy, RaplPolicy::Unknown);
    f.stat("cpu0 1 0 0 1\n");
    QCOMPARE(read().zones.size(), 2);
    f.write(u"sys/devices/system/cpu/online"_s, "0");
    QCOMPARE(read().zones.size(), 2);
    f.write(u"sys/devices/system/cpu/online"_s, "0-1");
    f.joules(b, "1");
    QCOMPARE(read().policy, RaplPolicy::Unknown);
    f.zone(b, "package-1", "1", {});
    for (const auto &name : {a, b, u"intel-rapl:9"_s}) {
        const auto path = f.paths.path(u"sys/class/powercap/%1/energy_uj"_s.arg(name));
        QCOMPARE(::chmod(QFile::encodeName(path).constData(), 0444), 0);
    }
    const auto all = read();
    QCOMPARE(all.policy, RaplPolicy::On);
    QCOMPARE(all.zones.size(), 3);
    QCOMPARE(all.readable, true);
    f.zone(Primary, "package-1", "1", {});
    QCOMPARE(read().policy, RaplPolicy::Unknown);
    QVERIFY(!read().readable.has_value());
}

void CpuDataTest::raplAccessDenied()
{
    if (::geteuid() == 0)
        QSKIP("Root can bypass the fixture modes");
    Fixture f;
    f.zone(Primary, "package-0", "1", {});
    f.zone(Mmio, "package-0", "1", {});
    const auto root = QFile::encodeName(f.paths.path(u"sys/class/powercap"_s));
    QCOMPARE(::chmod((root + "/intel-rapl:0/energy_uj").constData(), 0000), 0);
    QCOMPARE(::chmod((root + "/intel-rapl-mmio:0/energy_uj").constData(), 0444), 0);
    const auto locked = readRaplAccess(f.paths);
    QCOMPARE(locked.policy, RaplPolicy::Off);
    QCOMPARE(locked.readable, false);
    QCOMPARE(locked.worldReadableAliases.size(), 1);
    QCOMPARE(::chmod(root.constData(), 0000), 0);
    const auto denied = readRaplAccess(f.paths);
    const auto reason = f.collector().sample(Part::Power)->power->reason;
    QCOMPARE(::chmod(root.constData(), 0700), 0);
    QCOMPARE(denied.policy, RaplPolicy::Unknown);
    QCOMPARE(reason, CpuPowerReason::NoInterface);
}

void CpuDataTest::raplAccessReplaced_data()
{
    QTest::addColumn<int>("first"); // Two calls per permission read, before and after it.
    QTest::addColumn<int>("times");
    QTest::addColumn<RaplPolicy>("policy");
    QTest::addColumn<QStringList>("zones");
    const auto last = u"intel-rapl:2"_s;
    QTest::newRow("not") << 0 << 0 << RaplPolicy::On << QStringList{Primary, Secondary};
    QTest::newRow("first-zone") << 1 << 1 << RaplPolicy::On << QStringList{Primary, last};
    QTest::newRow("first-zone-before-the-open") << 2 << 1 << RaplPolicy::On << QStringList{Primary, last};
    QTest::newRow("second-zone-before-the-open") << 4 << 1 << RaplPolicy::On << QStringList{Primary, last};
    QTest::newRow("second-zone") << 3 << 1 << RaplPolicy::On << QStringList{Primary, last};
    QTest::newRow("mmio-alias") << 5 << 1 << RaplPolicy::On << QStringList{Primary, Secondary};
    // Never what a mix of two sets would give, which is Partial.
    QTest::newRow("again-and-again") << 1 << 100 << RaplPolicy::Unknown << QStringList{Primary, last};
}

void CpuDataTest::raplAccessReplaced()
{
    QFETCH(int, first);
    QFETCH(int, times);
    QFETCH(RaplPolicy, policy);
    QFETCH(QStringList, zones);
    Fixture f;
    f.write(u"sys/devices/system/cpu/online"_s, "0-1");
    f.write(u"sys/devices/system/cpu/cpu0/topology/physical_package_id"_s, "0");
    f.write(u"sys/devices/system/cpu/cpu1/topology/physical_package_id"_s, "1");
    const auto zone = [&](const QString &name, const QByteArray &label, mode_t mode) {
        f.zone(name, label, "1", {});
        const auto path = f.paths.path(u"sys/class/powercap/%1/energy_uj"_s.arg(name));
        QCOMPARE(::chmod(QFile::encodeName(path).constData(), mode), 0);
    };
    zone(Primary, "package-0", 0444);
    zone(Secondary, "package-1", 0444);
    zone(Mmio, "package-0", 0444);
    int calls = 0;
    aroundPowerStat = [&] {
        if (++calls < first || calls >= first + times)
            return;
        [&] { QVERIFY(QDir(f.paths.path(u"sys/class/powercap"_s)).removeRecursively()); }();
        zone(Primary, "package-0", 0444);
        zone(Secondary, "psys", 0000); // The old name of package 1.
        zone(u"intel-rapl:2"_s, "package-1", 0444);
        zone(Mmio, "psys", 0444);
    };
    const auto clear = qScopeGuard([] { aroundPowerStat = {}; });
    const auto access = readRaplAccess(f.paths);
    QVERIFY(calls >= 5 || times > 1);
    QCOMPARE(access.policy, policy);
    QCOMPARE(access.readable, policy == RaplPolicy::On);
    QStringList names;
    for (const auto &entry : access.zones)
        names.append(entry.name);
    QCOMPARE(names, zones);
    // The world-readable MMIO zone is an alias only while it is a package.
    QCOMPARE(access.worldReadableAliases.size(), times == 0 ? 1 : 0);
}

void CpuDataTest::power()
{
    Fixture f({CpuKind::Plain, CpuKind::Plain});
    f.machine.cpuTopology[1].packageId = 1;
    f.zone(Primary, "package-0", "9000000", "10000000");
    f.zone(Secondary, "package-1", "20000000", "100000000");
    f.zone(Mmio, "package-0", "10000000", "90000000");
    f.zone(u"intel-rapl:0:1"_s, "package-not-top-level", "100000000", {});
    auto collector = f.collector();
    auto power = [&] { return *collector.sample(Part::Power)->power; };
    QCOMPARE(power().state, Power::Baseline);

    f.time += 2500ms;
    f.joules(Primary, "1500000"); // wraps: +2.5 J
    f.joules(Secondary, "25000000"); // +5 J
    f.joules(Mmio, "50000000");
    QCOMPARE(power().watts, 3.);
    f.time += 2s;
    f.slept += 8s;
    f.joules(Primary, "100000");
    QCOMPARE(power().state, Power::Baseline);
    f.time += 2s;
    f.joules(Primary, "2100000");
    QCOMPARE(power().watts, 1.);

    f.time += 6s + 1ms;
    QCOMPARE(power().state, Power::Baseline);
    f.time += 6s;
    f.joules(Primary, "8100000");
    QCOMPARE(power().watts, 1.);

    collector.resetPowerBaseline();
    f.time += 2s;
    QCOMPARE(power().state, Power::Baseline);

    f.time += 2s;
    QVERIFY(QFile::remove(f.paths.path(u"sys/class/powercap/intel-rapl:1/energy_uj"_s)));
    const auto missing = power();
    QCOMPARE(missing.state, Power::Unavailable);
    QCOMPARE(missing.reason, CpuPowerReason::NoInterface);
    QVERIFY(!missing.watts);
    f.joules(Secondary, "50000000");
    f.time += 2s;
    QCOMPARE(power().state, Power::Baseline);
}

void CpuDataTest::powerZones()
{
    Fixture f({CpuKind::Plain, CpuKind::Plain, CpuKind::Plain});
    f.machine.cpuTopology[1].packageId = 1;
    f.machine.cpuTopology[2].packageId = 2;
    f.zone(u"intel-rapl:9"_s, "package-0", "0", {});
    f.zone(u"intel-rapl:a"_s, "package-1", "0", {});
    f.zone(u"intel-rapl:10"_s, "package-2", "0", {});
    // Neither subzones nor malformed IDs participate in coverage or the sum.
    for (const auto &suffix : {u"a:1"_s, u""_s, u"A"_s, u"1g"_s, u"0xa"_s, u" 9"_s})
        f.zone(u"intel-rapl:"_s + suffix, "package-0", "0", {});
    auto collector = f.collector();
    QCOMPARE(collector.sample(Part::Power)->power->state, Power::Baseline);
    f.time += 2s;
    f.joules(u"intel-rapl:9"_s, "2000000");
    f.joules(u"intel-rapl:a"_s, "4000000");
    f.joules(u"intel-rapl:10"_s, "8000000");
    QCOMPARE(collector.sample(Part::Power)->power->watts, 7.);
}

void CpuDataTest::powerPrefixCoverage()
{
    Fixture f;
    const auto power = [&] { return *f.collector().sample(Part::Power)->power; };
    // A primary zone with an unreadable name makes the primary prefix
    // incomplete and must not fall through to MMIO, with or without MMIO.
    f.joules(Primary, "0");
    QCOMPARE(power().reason, CpuPowerReason::IncompleteZones);
    f.zone(Mmio, "package-0", "0", {});
    QCOMPARE(power().reason, CpuPowerReason::IncompleteZones);
    // A readable non-package primary zone still allows MMIO, which then checks
    // its own top-level names for completeness.
    f.zone(Primary, "core", "0", {});
    QCOMPARE(power().state, Power::Baseline);
    f.joules(u"intel-rapl-mmio:f"_s, "0");
    QCOMPARE(power().reason, CpuPowerReason::IncompleteZones);
    // Once primary has a valid package set, unselected MMIO no longer matters.
    f.zone(Primary, "package-0", "0", {});
    QCOMPARE(power().state, Power::Baseline);
}

void CpuDataTest::powerCoverage_data()
{
    QTest::addColumn<int>("package");
    QTest::addColumn<QByteArray>("first");
    QTest::addColumn<QByteArray>("second");
    QTest::addColumn<bool>("complete");
    QTest::newRow("missing-name") << 0 << QByteArray("package-0") << QByteArray() << false;
    QTest::newRow("duplicate") << 0 << QByteArray("package-0") << QByteArray("package-0") << false;
    QTest::newRow("absent-package") << 1 << QByteArray("package-0") << QByteArray("core") << false;
    QTest::newRow("two-dies") << 0 << QByteArray("package-0-die-0") << QByteArray("package-0-die-1") << true;
    QTest::newRow("duplicate-die") << 0 << QByteArray("package-0-die-1") << QByteArray("package-0-die-1") << false;
    QTest::newRow("unknown-topology") << -1 << QByteArray("package-2") << QByteArray("package-7") << true;
}

void CpuDataTest::powerCoverage()
{
    QFETCH(int, package);
    QFETCH(QByteArray, first);
    QFETCH(QByteArray, second);
    QFETCH(bool, complete);
    Fixture f({CpuKind::Plain, CpuKind::Plain});
    if (package < 0) {
        for (auto &cpu : f.machine.cpuTopology)
            cpu.packageId.reset();
    } else {
        // The missing-package case covers CPU 0 but leaves CPU 1 uncovered.
        f.machine.cpuTopology[1].packageId = package;
    }
    f.zone(Primary, first, "0", {});
    if (second.isEmpty())
        f.joules(Secondary, "0");
    else
        f.zone(Secondary, second, "0", {});
    f.zone(Mmio, "package-0", "0", {});
    f.zone(u"intel-rapl-mmio:1"_s, "package-1", "0", {});
    auto collector = f.collector();
    const auto start = *collector.sample(Part::Power)->power;
    f.time += 2s;
    f.joules(Primary, "2000000");
    f.joules(Secondary, "4000000");
    const auto next = *collector.sample(Part::Power)->power;
    if (complete) {
        QCOMPARE(start.state, Power::Baseline);
        QCOMPARE(next.watts, 3.);
    } else {
        for (const auto &power : {start, next}) {
            QCOMPARE(power.state, Power::Unavailable);
            QCOMPARE(power.reason, CpuPowerReason::IncompleteZones);
            QCOMPARE(cpuPowerReasonText(power.reason), u"incomplete RAPL zones"_s);
            QVERIFY(!power.watts);
        }
    }
}

void CpuDataTest::powerHotplug()
{
    Fixture f;
    f.stat("cpu0 1 0 0 10\n");
    f.zone(Primary, "package-0", "0", {});
    auto collector = f.collector();
    const auto power = [&] { return *collector.sample(Part::Usage | Part::Power)->power; };
    QCOMPARE(power().state, Power::Baseline);

    // A new CPU, seen first on another page. Its package has no zone yet.
    f.stat("cpu0 2 0 0 10\ncpu1 1 0 0 10\n");
    f.write(u"sys/devices/system/cpu/cpu1/topology/physical_package_id"_s, "1\n");
    QVERIFY(collector.captureStat({}));
    QVERIFY(collector.finishCapturedUsage({}, Part::UsageBaseline));
    f.time += 2s;
    QCOMPARE(collector.sample(Part::Power)->power->reason, CpuPowerReason::IncompleteZones);

    // Offline and back online within the retry interval, with both zones.
    f.stat("cpu0 3 0 0 10\n");
    f.time += 2s;
    QCOMPARE(power().state, Power::Baseline);
    f.stat("cpu0 4 0 0 10\ncpu1 2 0 0 10\n");
    f.zone(u"intel-rapl:a"_s, "package-1", "10000000", {});
    f.time += 2s;
    QCOMPARE(power().state, Power::Baseline);
    f.time += 2s;
    f.joules(Primary, "2000000");
    f.joules(u"intel-rapl:a"_s, "14000000");
    QCOMPARE(power().watts, 3.);

    // Both packages were present at startup. CPUs 1 and 2 share package 1.
    Fixture startup({CpuKind::Plain, CpuKind::Plain, CpuKind::Plain});
    startup.machine.cpuTopology[1].packageId = 1;
    startup.machine.cpuTopology[2].packageId = 1;
    startup.stat("cpu0 1 0 0 10\ncpu1 1 0 0 10\ncpu2 1 0 0 10\n");
    startup.zone(Primary, "package-0", "0", {});
    startup.zone(Secondary, "package-1", "0", {});
    auto reused = startup.collector();
    const auto sample = [&] { return *reused.sample(Part::Usage | Part::Power)->power; };
    QCOMPARE(sample().state, Power::Baseline);
    startup.time += 2s;
    startup.joules(Primary, "2000000");
    startup.joules(Secondary, "4000000");
    QCOMPARE(sample().watts, 3.);

    // One CPU still online makes the missing zone a real coverage failure.
    QVERIFY(QDir(startup.paths.path(u"sys/class/powercap/intel-rapl:1"_s)).removeRecursively());
    startup.stat("cpu0 2 0 0 10\ncpu2 2 0 0 10\n");
    startup.time += 2s;
    QCOMPARE(sample().reason, CpuPowerReason::IncompleteZones);

    // Once the last CPU leaves, only package 0 needs a zone.
    startup.stat("cpu0 3 0 0 10\n");
    startup.time += 2s;
    QCOMPARE(sample().state, Power::Baseline);
    startup.time += 2s;
    startup.joules(Primary, "4000000");
    QCOMPARE(sample().watts, 1.);

    // An unknown online state must not exempt a known package.
    startup.machine.cpuTopology[1].online = false;
    startup.machine.cpuTopology[2].online.reset();
    QCOMPARE(startup.collector().sample(Part::Power)->power->reason, CpuPowerReason::IncompleteZones);
}

void CpuDataTest::powerRediscovery()
{
    Fixture f;
    f.zone(Mmio, "package-0", "0", {});
    auto collector = f.collector();
    const auto power = [&] { return *collector.sample(Part::Power)->power; };
    QCOMPARE(power().state, Power::Baseline);

    // Page re-entry replaces even a working set. Never mix prefixes.
    f.zone(Primary, "package-0-die-0", "0", {});
    f.joules(Secondary, "0");
    collector.resetPowerBaseline();
    f.time += 2s;
    QCOMPARE(power().reason, CpuPowerReason::IncompleteZones);
    f.zone(Secondary, "package-0-die-1", "0", {});
    collector.resetPowerBaseline();
    f.time += 2s;
    QCOMPARE(power().state, Power::Baseline);
    f.joules(Primary, "2000000");
    f.joules(Secondary, "4000000");
    f.joules(Mmio, "8000000");
    f.time += 2s;
    QCOMPARE(power().watts, 3.);

    // Same CPU list, another die added while sampling was paused.
    f.zone(u"intel-rapl:a"_s, "package-0-die-2", "0", {});
    collector.resetPowerBaseline();
    f.time += 2s;
    QCOMPARE(power().state, Power::Baseline);
    f.joules(u"intel-rapl:a"_s, "10000000");
    f.time += 2s;
    QCOMPARE(power().watts, 5.);
}

void CpuDataTest::powerRetry()
{
    Fixture f;
    f.zone(Primary, "package-0", "0", {});
    f.joules(Secondary, "0");
    auto collector = f.collector();
    const auto power = [&] { return *collector.sample(Part::Power)->power; };
    QCOMPARE(power().reason, CpuPowerReason::IncompleteZones);
    QVERIFY(QDir(f.paths.path(u"sys/class/powercap"_s)).removeRecursively());
    f.time += 59s;
    QCOMPARE(power().reason, CpuPowerReason::IncompleteZones);
    f.time += 1s;
    QCOMPARE(power().reason, CpuPowerReason::NoInterface);
    f.zone(Primary, "package-0", "0", {});
    f.time += 59s;
    QCOMPARE(power().reason, CpuPowerReason::NoInterface);
    f.time += 1s;
    QCOMPARE(power().state, Power::Baseline);
    f.time += 2s;
    f.joules(Primary, "2000000");
    QCOMPARE(power().watts, 1.);
}

void CpuDataTest::powerWithdrawal()
{
    if (::geteuid() == 0)
        QSKIP("Root can open mode 000 files");
    Fixture f;
    f.zone(Primary, "package-0", "0", {});
    f.zone(Secondary, "package-1", "0", {});
    const auto first = f.paths.path(u"sys/class/powercap/intel-rapl:0/energy_uj"_s);
    const auto second = QFile::encodeName(f.paths.path(u"sys/class/powercap/intel-rapl:1/energy_uj"_s));
    auto active = f.collector(CpuCollector::FixtureFiles::KeepOpen);
    auto idle = f.collector(CpuCollector::FixtureFiles::KeepOpen);
    const auto power = [&] { return *active.sample(Part::Power)->power; };
    f.time = 10s;
    QCOMPARE(power().state, Power::Baseline);
    QCOMPARE(idle.sample(Part::Power)->power->state, Power::Baseline);
    const int notify = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    QVERIFY(notify >= 0);
    const auto cleanup = qScopeGuard([&] { ::close(notify); });
    QVERIFY(inotify_add_watch(notify, QFile::encodeName(first).constData(), IN_OPEN | IN_CLOSE_NOWRITE) >= 0);
    // Count opens and closes separately so consecutive opens cannot coalesce.
    const auto events = [&] {
        inotify_event event{};
        QList<unsigned> masks;
        while (::read(notify, &event, sizeof(event)) == sizeof(event))
            masks.append(event.mask);
        return masks;
    };
    QCOMPARE(::chmod(second.constData(), 0000), 0);
    for (int i = 1; i < 60; ++i) {
        f.time += 1s;
        QCOMPARE(power().watts, 0.);
    }
    QVERIFY(events().isEmpty());
    f.time += 1s;
    const auto denied = power();
    QCOMPARE(denied.reason, CpuPowerReason::Access);
    QVERIFY(!denied.watts);
    // Adjacent closes coalesce. The reopen below proves the held file also closed.
    QCOMPARE(events(), QList<unsigned>({IN_OPEN, IN_CLOSE_NOWRITE}));
    QCOMPARE(::chmod(second.constData(), 0444), 0);
    f.time += 1s;
    QCOMPARE(power().state, Power::Baseline);
    QCOMPARE(events(), QList<unsigned>({IN_OPEN}));
    f.time += 1s;
    QCOMPARE(power().watts, 0.);
    QVERIFY(events().isEmpty());

    // A matching check keeps the baseline and opens once, even with a second
    // collector. The minute counts from the fresh opens at recovery (#321).
    for (int i = 0; i < 58; ++i) {
        f.time += 1s;
        QCOMPARE(power().watts, 0.);
    }
    QVERIFY(events().isEmpty());
    f.time += 1s;
    QCOMPARE(power().watts, 0.);
    QCOMPARE(events(), QList<unsigned>({IN_OPEN, IN_CLOSE_NOWRITE}));

    // An earlier replacement must not mask a later denial.
    f.joules(Primary, "100");
    QCOMPARE(::chmod(second.constData(), 0000), 0);
    f.slept += 60s;
    QCOMPARE(power().reason, CpuPowerReason::Access);
    QCOMPARE(::chmod(second.constData(), 0444), 0);
}

void CpuDataTest::powerMixedAccess()
{
    if (::geteuid() == 0)
        QSKIP("Root can open mode 000 files");
    Fixture f;
    f.zone(Primary, "package-0", "0", {});
    f.zone(Secondary, "package-1", "0", {});
    const auto first = QFile::encodeName(f.paths.path(u"sys/class/powercap/intel-rapl:0/energy_uj"_s));
    const auto second = QFile::encodeName(f.paths.path(u"sys/class/powercap/intel-rapl:1/energy_uj"_s));
    const auto restore = qScopeGuard([&] {
        ::chmod(first.constData(), 0644);
        ::chmod(second.constData(), 0644);
    });
    auto collector = f.collector(CpuCollector::FixtureFiles::KeepOpen);
    const auto power = [&] { return *collector.sample(Part::Power)->power; };
    f.time = 10s;
    QCOMPARE(power().state, Power::Baseline);
    const int notify = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    QVERIFY(notify >= 0);
    const auto cleanup = qScopeGuard([&] { ::close(notify); });
    QVERIFY(inotify_add_watch(notify, first.constData(), IN_OPEN | IN_CLOSE_NOWRITE) >= 0);
    const auto events = [&] {
        inotify_event event{};
        QList<unsigned> masks;
        while (::read(notify, &event, sizeof(event)) == sizeof(event))
            masks.append(event.mask);
        return masks;
    };

    // Only the later package is denied. The recheck closes the set, and a
    // failing sample must not leave the earlier package held (#320).
    QCOMPARE(::chmod(second.constData(), 0000), 0);
    f.time = 70s;
    QCOMPARE(power().reason, CpuPowerReason::Access);
    events();
    f.time += 2s;
    QCOMPARE(power().reason, CpuPowerReason::Access);
    QCOMPARE(events(), QList<unsigned>({IN_OPEN, IN_CLOSE_NOWRITE}));

    // Swap the denial. A held first package would read on and report watts.
    QCOMPARE(::chmod(first.constData(), 0000), 0);
    QCOMPARE(::chmod(second.constData(), 0444), 0);
    for (int i = 0; i < 3; ++i) {
        f.time += 2s;
        const auto denied = power();
        QCOMPARE(denied.reason, CpuPowerReason::Access);
        QVERIFY(!denied.watts);
    }
    QVERIFY(events().isEmpty());

    QCOMPARE(::chmod(first.constData(), 0444), 0);
    f.time += 2s;
    QCOMPARE(power().state, Power::Baseline);
    f.time += 2s;
    QCOMPARE(power().watts, 0.);
}

void CpuDataTest::powerAccessRecovery()
{
    if (::geteuid() == 0)
        QSKIP("Root can open mode 000 files");
    Fixture f;
    f.zone(Primary, "package-0", "0", {});
    const auto path = QFile::encodeName(f.paths.path(u"sys/class/powercap/intel-rapl:0/energy_uj"_s));
    const auto restore = qScopeGuard([&] { ::chmod(path.constData(), 0644); });
    auto collector = f.collector(CpuCollector::FixtureFiles::KeepOpen);
    const auto power = [&] { return *collector.sample(Part::Power)->power; };
    f.time = 10s;
    QCOMPARE(power().state, Power::Baseline);
    const int notify = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    QVERIFY(notify >= 0);
    const auto cleanup = qScopeGuard([&] { ::close(notify); });
    QVERIFY(inotify_add_watch(notify, path.constData(), IN_OPEN | IN_CLOSE_NOWRITE) >= 0);
    const auto events = [&] {
        inotify_event event{};
        QList<unsigned> masks;
        while (::read(notify, &event, sizeof(event)) == sizeof(event))
            masks.append(event.mask);
        return masks;
    };

    QCOMPARE(::chmod(path.constData(), 0000), 0);
    f.time = 70s;
    QCOMPARE(power().reason, CpuPowerReason::Access);
    // Denied for well over a minute: the recheck is overdue by recovery.
    for (int i = 0; i < 50; ++i) {
        f.time += 2s;
        QCOMPARE(power().reason, CpuPowerReason::Access);
    }
    events();

    // Recovery opens fresh once. No second open and close on the same
    // sample, and the next check comes a minute after those opens (#321).
    QCOMPARE(::chmod(path.constData(), 0444), 0);
    f.time = 171s;
    QCOMPARE(power().state, Power::Baseline);
    QCOMPARE(events(), QList<unsigned>({IN_OPEN}));
    for (int i = 0; i < 59; ++i) {
        f.time += 1s;
        QCOMPARE(power().watts, 0.);
    }
    QVERIFY(events().isEmpty());
    f.time += 1s;
    QCOMPARE(power().watts, 0.);
    QCOMPARE(events(), QList<unsigned>({IN_OPEN, IN_CLOSE_NOWRITE}));
}

void CpuDataTest::powerIdentity()
{
    Fixture f;
    f.zone(Primary, "package-0", "0", {});
    auto collector = f.collector(CpuCollector::FixtureFiles::KeepOpen);
    const auto power = [&] { return *collector.sample(Part::Power)->power; };
    QCOMPARE(power().state, Power::Baseline);
    f.time = 59s;
    QCOMPARE(power().state, Power::Baseline);
    f.joules(Primary, "1000000"); // QSaveFile replaces the inode.
    f.time += 1s;
    QCOMPARE(power().state, Power::Baseline);
    f.time += 1s;
    QCOMPARE(power().state, Power::Baseline);
    f.time += 1s;
    QCOMPARE(power().watts, 0.);
    QVERIFY(QDir(f.paths.path(u"sys/class/powercap/intel-rapl:0"_s)).removeRecursively());
    f.time = 120s;
    QCOMPARE(power().state, Power::Baseline);
    f.time += 1s;
    QCOMPARE(power().reason, CpuPowerReason::NoInterface);
    f.zone(Mmio, "package-0", "4000000", {});
    f.time += 1s;
    QCOMPARE(power().state, Power::Baseline);
    f.time += 1s;
    QCOMPARE(power().watts, 0.);
}

void CpuDataTest::powerRecheckRetry()
{
    Fixture f;
    f.zone(Primary, "package-0", "0", {});
    const auto path = f.paths.path(u"sys/class/powercap/intel-rapl:0/energy_uj"_s);
    auto collector = f.collector(CpuCollector::FixtureFiles::KeepOpen);
    const auto power = [&] { return *collector.sample(Part::Power)->power; };
    QCOMPARE(power().state, Power::Baseline);
    // A self-link forces ELOOP on fresh open. The held file still works.
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QVERIFY(QFile::remove(path));
    QVERIFY(QFile::link(path, path));
    for (int i = 1; i <= 120; ++i) {
        f.time += 1s;
        QVERIFY(file.seek(0));
        QVERIFY(file.write(QByteArray::number(i * 1000000)) > 0);
        QVERIFY(file.flush());
        if (i == 61)
            QVERIFY(QFile::remove(path));
        if (i < 120)
            QCOMPARE(power().watts, 1.);
        else
            QCOMPARE(power().reason, CpuPowerReason::NoInterface);
    }
}

void CpuDataTest::powerSearches()
{
    if (::geteuid() == 0)
        QSKIP("Root can open mode 000 files");
    Fixture f;
    f.zone(Primary, "package-0", "0", {});
    auto collector = f.collector(CpuCollector::FixtureFiles::KeepOpen);
    const auto power = [&] { return *collector.sample(Part::Power)->power; };
    f.time = 10s;
    QCOMPARE(power().state, Power::Baseline);
    const int notify = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    QVERIFY(notify >= 0);
    const auto cleanup = qScopeGuard([&] { ::close(notify); });
    const auto powercap = QFile::encodeName(f.paths.path(u"sys/class/powercap"_s));
    QVERIFY(inotify_add_watch(notify, powercap.constData(), IN_OPEN | IN_ONLYDIR) >= 0);
    const auto listed = [&] { // Whether the zones were listed since the last call.
        alignas(inotify_event) char buffer[4096];
        bool found = false;
        for (ssize_t n; (n = ::read(notify, buffer, sizeof(buffer))) > 0;) {
            for (ssize_t at = 0; at < n;) {
                const auto *event = reinterpret_cast<const inotify_event *>(buffer + at);
                found |= event->len == 0; // Named events are for its entries.
                at += ssize_t(sizeof(*event) + event->len);
            }
        }
        return found;
    };
    // The samples, two seconds apart, that listed the zones.
    const auto searches = [&](int samples, CpuPowerReason reason) {
        QList<int> result;
        listed();
        for (int i = 0; i < samples; ++i) {
            f.time += 2s;
            if (const auto now = power().reason; now != reason)
                return QList<int>{-1, i, int(now)};
            if (listed())
                result.append(i);
        }
        return result;
    };
    const auto path = QFile::encodeName(f.paths.path(u"sys/class/powercap/intel-rapl:0/energy_uj"_s));
    const QDir zone(f.paths.path(u"sys/class/powercap/intel-rapl:0"_s));

    // The zone is still there, so a search can't help, however long it fails.
    f.joules(Primary, "broken");
    collector.resetPowerBaseline();
    QCOMPARE(searches(75, CpuPowerReason::ReadFailed), QList<int>{0}); // The reset's own.
    f.joules(Primary, "0");
    QCOMPARE(::chmod(path.constData(), 0000), 0);
    QCOMPARE(searches(75, CpuPowerReason::Access), QList<int>{});
    QCOMPARE(::chmod(path.constData(), 0644), 0);
    QCOMPARE(searches(2, CpuPowerReason::None), QList<int>{});

    // The zone went away. Five searches in a row, then one a minute.
    QVERIFY(QDir(zone).removeRecursively());
    nextPowerError = ENODEV;
    const auto clear = qScopeGuard([] { nextPowerError = 0; });
    QCOMPARE(searches(70, CpuPowerReason::NoInterface), QList<int>({1, 2, 3, 4, 5, 35, 65}));
    // Back under another name, and found by the next one.
    f.zone(Secondary, "package-0", "0", {});
    QCOMPARE(searches(25, CpuPowerReason::NoInterface), QList<int>{});
    QCOMPARE(searches(3, CpuPowerReason::None), QList<int>{0});

    // Without its file a zone is no use, and finding it doesn't start over.
    QVERIFY(QFile::remove(f.paths.path(u"sys/class/powercap/intel-rapl:1/energy_uj"_s)));
    nextPowerError = ENODEV;
    QCOMPARE(searches(40, CpuPowerReason::NoInterface), QList<int>({1, 2, 3, 4, 5, 35}));

    // A page re-entry looks once, and doesn't add searches in a row, even if
    // the zone worked until then.
    f.joules(Secondary, "0");
    collector.resetPowerBaseline();
    QCOMPARE(searches(2, CpuPowerReason::None), QList<int>{0});
    QVERIFY(QFile::remove(f.paths.path(u"sys/class/powercap/intel-rapl:1/energy_uj"_s)));
    collector.resetPowerBaseline();
    QCOMPARE(searches(40, CpuPowerReason::NoInterface), QList<int>({0, 30}));

    // The same in the middle of the searches in a row.
    f.joules(Secondary, "0");
    collector.resetPowerBaseline();
    QCOMPARE(searches(2, CpuPowerReason::None), QList<int>{0});
    QVERIFY(QFile::remove(f.paths.path(u"sys/class/powercap/intel-rapl:1/energy_uj"_s)));
    nextPowerError = ENODEV;
    QCOMPARE(searches(3, CpuPowerReason::NoInterface), QList<int>({1, 2}));
    collector.resetPowerBaseline();
    QCOMPARE(searches(10, CpuPowerReason::NoInterface), QList<int>{0});

    // An earlier reason doesn't come back between searches.
    f.joules(Primary, "0"); // No name.
    collector.resetPowerBaseline();
    QCOMPARE(searches(3, CpuPowerReason::IncompleteZones), QList<int>{0});
    QVERIFY(QDir(zone).removeRecursively());
    f.time += 1min;
    QCOMPARE(searches(5, CpuPowerReason::NoInterface), QList<int>{0});
}

void CpuDataTest::powerFallbackDenied()
{
    if (::geteuid() == 0)
        QSKIP("Root can open mode 000 files");
    Fixture f;
    f.zone(Primary, "package-0", "0", {});
    f.zone(Mmio, "package-0", "0", {});
    const auto mmio = QFile::encodeName(f.paths.path(u"sys/class/powercap/intel-rapl-mmio:0/energy_uj"_s));
    QCOMPARE(::chmod(mmio.constData(), 0000), 0);
    const auto restore = qScopeGuard([&] { ::chmod(mmio.constData(), 0644); });
    auto collector = f.collector();
    const auto power = [&] { return *collector.sample(Part::Power)->power; };
    const QDir primary(f.paths.path(u"sys/class/powercap/intel-rapl:0"_s));
    f.time = 10s;
    QCOMPARE(power().state, Power::Baseline);

    // While the primary zone is away a search falls back to the locked MMIO
    // zone. That must not hide the primary zone for good.
    for (const int away : {3, 20}) {
        QVERIFY(QDir(primary).removeRecursively());
        f.time += 2s;
        QCOMPARE(power().reason, CpuPowerReason::NoInterface);
        for (int i = 0; i < away; ++i) {
            f.time += 2s;
            QCOMPARE(power().reason, CpuPowerReason::Access);
        }
        f.zone(Primary, "package-0", "0", {});
        // Five searches in a row, then a minute after the fifth.
        for (int i = away; i >= 5 && i < 34; ++i) {
            f.time += 2s;
            QCOMPARE(power().reason, CpuPowerReason::Access);
        }
        f.time += 2s;
        QCOMPARE(power().state, Power::Baseline);
        f.joules(Primary, "2000000");
        f.time += 2s;
        QCOMPARE(power().watts, 1.);
    }
}

namespace
{
struct FixtureZone {
    QString zone;
    QByteArray label; // Empty writes no name file.
    int joulesPerSecond;
    bool locked = false;
};
using FixtureZones = QList<FixtureZone>;
}

void CpuDataTest::powerReturns_data()
{
    // Zones that are back on the third and on the fourth sample after they
    // went away, then the first sample with a baseline and the watts.
    QTest::addColumn<int>("packages");
    QTest::addColumn<FixtureZones>("third");
    QTest::addColumn<FixtureZones>("fourth");
    QTest::addColumn<int>("incompleteUntil");
    QTest::addColumn<int>("baseline");
    QTest::addColumn<double>("watts");
    const auto psys = u"intel-rapl:1"_s, last = u"intel-rapl:2"_s;
    const FixtureZones all{{Primary, "package-0", 1}, {psys, "psys", 9}, {last, "package-1", 2}};
    QTest::newRow("complete") << 2 << all << FixtureZones{} << 0 << 16 << 3.;
    QTest::newRow("in-stages") << 2 << all.first(2) << all.last(1) << 18 << 18 << 3.;
    QTest::newRow("half-under-new-numbers") << 2 << FixtureZones{{last, "package-0", 1}}
                                            << FixtureZones{{u"intel-rapl:3"_s, "package-1", 2}} << 18 << 18 << 3.;
    QTest::newRow("after-an-empty-search") << 2 << FixtureZones{} << all << 0 << 18 << 3.;
    QTest::newRow("locked-other-zone") << 2 << FixtureZones{{Primary, "package-0", 1}, {psys, "psys", 9, true}, {last, "package-1", 2}}
                                       << FixtureZones{} << 0 << 16 << 3.;
    QTest::newRow("swapped") << 2 << FixtureZones{{Primary, "package-1", 1}, {Secondary, "package-0", 2}}
                             << FixtureZones{} << 0 << 16 << 3.;
    QTest::newRow("reused-number") << 1 << FixtureZones{}
                                   << FixtureZones{{Primary, "psys", 9}, {Secondary, "package-0", 2}} << 0 << 18 << 2.;
    QTest::newRow("duplicate") << 1 << FixtureZones{{Primary, "package-0", 9}, {Secondary, "package-0", 2}}
                               << FixtureZones{} << 200 << 0 << 0.;
    QTest::newRow("no-name") << 1 << FixtureZones{{Primary, {}, 9}, {Secondary, "package-0", 2}}
                             << FixtureZones{} << 200 << 0 << 0.;
    QTest::newRow("duplicate-after-an-empty-search")
        << 1 << FixtureZones{} << FixtureZones{{Primary, "package-0", 9}, {Secondary, "package-0", 2}} << 200 << 0 << 0.;
}

void CpuDataTest::powerReturns()
{
    QFETCH(int, packages);
    QFETCH(FixtureZones, third);
    QFETCH(FixtureZones, fourth);
    QFETCH(int, incompleteUntil);
    QFETCH(int, baseline);
    QFETCH(double, watts);
    Fixture f({CpuKind::Plain, CpuKind::Plain});
    f.machine.cpuTopology[1].packageId = packages - 1;
    f.zone(Primary, "package-0", "0", {});
    if (packages > 1)
        f.zone(Secondary, "package-1", "0", {});
    auto collector = f.collector(CpuCollector::FixtureFiles::KeepOpen);
    const auto power = [&] { return *collector.sample(Part::Power)->power; };
    f.time = 10s;
    QCOMPARE(power().state, Power::Baseline);

    // sysfs answers a held file of a removed zone with ENODEV.
    QVERIFY(QDir(f.paths.path(u"sys/class/powercap"_s)).removeRecursively());
    nextPowerError = ENODEV;
    const auto clear = qScopeGuard([] { nextPowerError = 0; });
    f.time = 12s;
    QCOMPARE(power().reason, CpuPowerReason::NoInterface);
    QCOMPARE(nextPowerError, 0);
    f.time = 14s;
    QCOMPARE(power().reason, CpuPowerReason::NoInterface);

    FixtureZones present;
    const auto add = [&](const FixtureZones &zones) {
        for (const auto &zone : zones) {
            if (zone.label.isEmpty())
                f.joules(zone.zone, "0");
            else
                f.zone(zone.zone, zone.label, "0", {});
            if (zone.locked)
                QCOMPARE(::chmod(QFile::encodeName(f.paths.path(u"sys/class/powercap/"_s + zone.zone + u"/energy_uj"_s)).constData(), 0000), 0);
        }
        present += zones;
    };
    for (int t = 16; t <= 150; t += 2) {
        if (t == 16)
            add(third);
        if (t == 18)
            add(fourth);
        for (const auto &zone : present) {
            if (zone.locked)
                continue;
            f.setEnergy(zone.zone, t * zone.joulesPerSecond);
        }
        f.time = std::chrono::seconds(t);
        const auto now = power();
        const auto when = QByteArray::number(t) + " s";
        if (present.isEmpty()) {
            QVERIFY2(now.reason == CpuPowerReason::NoInterface && !now.watts, when.constData());
        } else if (t < incompleteUntil) {
            QVERIFY2(now.reason == CpuPowerReason::IncompleteZones && !now.watts, when.constData());
        } else if (t == baseline) {
            QVERIFY2(now.state == Power::Baseline, when.constData());
        } else {
            QVERIFY2(now.watts && qFuzzyCompare(*now.watts, watts),
                     (when + ' ' + QByteArray::number(now.watts.value_or(-1))).constData());
        }
    }
}

void CpuDataTest::powerReplacedUnseen()
{
    if (::geteuid() == 0)
        QSKIP("Root can open mode 000 files");
    // Everything happens between two samples. The old name now belongs to
    // another locked zone, but the held directory shows that ours is gone.
    Fixture f;
    f.zone(Primary, "package-0", "0", {});
    const auto lock = [&] {
        const auto path = f.paths.path(u"sys/class/powercap/intel-rapl:0/energy_uj"_s);
        QCOMPARE(::chmod(QFile::encodeName(path).constData(), 0000), 0);
    };
    lock();
    auto collector = f.collector(CpuCollector::FixtureFiles::KeepOpen);
    const auto power = [&] { return *collector.sample(Part::Power)->power; };
    f.time = 10s;
    QCOMPARE(power().reason, CpuPowerReason::Access);
    QVERIFY(QDir(f.paths.path(u"sys/class/powercap/intel-rapl:0"_s)).removeRecursively());
    f.zone(Primary, "psys", "0", {});
    lock();
    f.zone(Secondary, "package-0", "0", {});
    f.time = 12s;
    QCOMPARE(power().reason, CpuPowerReason::NoInterface);
    f.time = 14s;
    QCOMPARE(power().state, Power::Baseline);
    f.setEnergy(Secondary, 4);
    f.time = 16s;
    QCOMPARE(power().watts, 2.);
}

void CpuDataTest::powerReplacedDuringSearch()
{
    // The zones change after their labels were checked and before the first
    // energy read, as if the worker had been held up there (#437).
    Fixture f({CpuKind::Plain, CpuKind::Plain});
    f.machine.cpuTopology[1].packageId = 1;
    const auto third = u"intel-rapl:2"_s;
    const QDir powercap(f.paths.path(u"sys/class/powercap"_s));
    f.zone(Primary, "package-0", "0", {});
    f.zone(Secondary, "package-1", "0", {});
    int calls = 0;
    CpuCollector collector(f.paths, f.machine, [&] {
        if (++calls == 2) {
            [&] { QVERIFY(QDir(powercap).removeRecursively()); }();
            f.zone(Primary, "package-0", "0", {});
            f.zone(Secondary, "psys", "0", {});
            f.zone(third, "package-1", "0", {});
        }
        return CpuSampleTime{f.time, f.time};
    }, CpuCollector::FixtureFiles::KeepOpen);
    const auto power = [&] { return *collector.sample(Part::Power)->power; };
    f.time = 10s;
    QCOMPARE(power().reason, CpuPowerReason::NoInterface);
    QVERIFY(calls >= 2);
    f.time = 70s;
    QCOMPARE(power().state, Power::Baseline);
    f.setEnergy(Primary, 2);
    f.setEnergy(Secondary, 18);
    f.setEnergy(third, 4);
    f.time = 72s;
    QCOMPARE(power().watts, 3.);
}

void CpuDataTest::powerErrors_data()
{
    QTest::addColumn<int>("error");
    QTest::addColumn<CpuPowerReason>("reason");
    QTest::newRow("ENOENT") << ENOENT << CpuPowerReason::NoInterface;
    QTest::newRow("ENODEV") << ENODEV << CpuPowerReason::NoInterface;
    QTest::newRow("EOPNOTSUPP") << EOPNOTSUPP << CpuPowerReason::NoInterface;
    QTest::newRow("EACCES") << EACCES << CpuPowerReason::Access;
    QTest::newRow("EPERM") << EPERM << CpuPowerReason::Access;
    QTest::newRow("EIO") << EIO << CpuPowerReason::ReadFailed;
    QTest::newRow("EBUSY") << EBUSY << CpuPowerReason::ReadFailed;
}

void CpuDataTest::powerErrors()
{
    QFETCH(int, error);
    QFETCH(CpuPowerReason, reason);
    Fixture f;
    f.zone(Primary, "package-0", "0", {});
    auto collector = f.collector(CpuCollector::FixtureFiles::KeepOpen);
    const auto power = [&] { return *collector.sample(Part::Power)->power; };
    QCOMPARE(power().state, Power::Baseline);
    nextPowerError = error;
    const auto clear = qScopeGuard([] { nextPowerError = 0; });
    f.time += 2s;
    QCOMPARE(power().reason, reason);
    f.time += 2s;
    QCOMPARE(power().state, Power::Baseline);
    f.time += 2s;
    QCOMPARE(power().watts, 0.);
}

void CpuDataTest::powerClockAdvance()
{
    Fixture f;
    f.zone(Primary, "package-0", "1000000", "100000000");
    f.stat("cpu0 0 0 0 100\n");
    f.time = 1s;
    f.slept = 10s;
    CpuCollector collector(f.paths, f.machine, [&] {
        const CpuSampleTime now{f.time, f.time + f.slept};
        if (f.time == 1s)
            f.time += 500ms; // Reads between the tick start and the RAPL baseline.
        return now;
    });
    const auto parts = Part::Usage | Part::Power;
    const auto *out = collector.sample(parts);
    QCOMPARE(out->power->state, Power::Baseline);
    QCOMPARE(out->sampleTime.monotonic, 1s);
    QCOMPARE(out->sampleTime.boottime, 11s);
    QCOMPARE(out->timeMs, 11000);

    f.time = 4s;
    f.stat("cpu0 10 0 0 110\n");
    f.joules(Primary, "6000000");
    out = collector.sample(parts);
    QCOMPARE(out->power->watts, 2.); // 5 J over 2.5 s.
    QCOMPARE(out->sampleTime.monotonic, 4s);
    QCOMPARE(out->sampleTime.boottime, 14s);
    QCOMPARE(out->timeMs, 14000);
    QCOMPARE(out->totalPercent, 50.);
}

void CpuDataTest::invalidRange_data()
{
    QTest::addColumn<QByteArray>("range");
    QTest::newRow("absent") << QByteArray();
    QTest::newRow("malformed") << QByteArray("something");
    QTest::newRow("zero") << QByteArray("0");
    QTest::newRow("same-as-previous") << QByteArray("2000000");
    QTest::newRow("below-previous") << QByteArray("1999999");
}

void CpuDataTest::invalidRange()
{
    QFETCH(QByteArray, range);
    Fixture f;
    f.zone(Primary, "package-0", "2000000", range);
    auto collector = f.collector();
    QCOMPARE(collector.sample(Part::Power)->power->state, Power::Baseline);
    f.joules(Primary, "1000000");
    f.time += 2s;
    QCOMPARE(collector.sample(Part::Power)->power->state, Power::Baseline);
    f.joules(Primary, "3000000");
    f.time += 2s;
    QCOMPARE(collector.sample(Part::Power)->power->watts, 1.);
}

void CpuDataTest::powerUnavailable()
{
    Fixture f;
    f.zone(Primary, "package-0", "25000000", {});
    f.zone(Mmio, "package-0", "28000000", {});
    const auto path = QFile::encodeName(f.paths.path(u"sys/class/powercap/intel-rapl:0/energy_uj"_s));
    QCOMPARE(::chmod(path.constData(), 0), 0);
    if (::access(path.constData(), R_OK) == 0) {
        QSKIP("This test requires a user who cannot read a mode-000 file");
    }
    auto collector = f.collector();
    auto out = collector.sample(Part::Power);
    QCOMPARE(out->power->state, Power::Unavailable);
    QCOMPARE(out->power->reason, CpuPowerReason::Access);
    QCOMPARE(cpuPowerReasonText(out->power->reason), u"needs read access to RAPL energy counters"_s);
    QVERIFY(!out->power->watts);
    QCOMPARE(out->powerPresence(), CpuPowerPresence::Absent);
    QCOMPARE(::chmod(path.constData(), 0600), 0);
    f.time += 2s;
    out = collector.sample(Part::Power);
    QCOMPARE(out->powerPresence(), CpuPowerPresence::Present);
    QCOMPARE(out->power->state, Power::Baseline);
    QCOMPARE(collector.sample(Part::Usage)->powerPresence(), CpuPowerPresence::Unknown);
}

void CpuDataTest::mmioOnly()
{
    Fixture f;
    f.zone(Primary, "core", "10000000", "100000000");
    f.zone(Mmio, "package-0", "1000000", "100000000");
    auto collector = f.collector();
    QCOMPARE(collector.sample(Part::Power)->power->state, Power::Baseline);
    f.joules(Mmio, "5000000");
    f.time += 2s;
    QCOMPARE(collector.sample(Part::Power)->power->watts, 2.);
}

void CpuDataTest::counterDiscovery()
{
    Fixture f;
    const auto base = u"sys/bus/event_source/devices/msr/"_s;
    auto backend = Detail::perfCounters(f.paths);
    QCOMPARE(backend->discover(), ENOENT);
    f.write(base + u"type"_s, "12\n");
    f.write(base + u"events/aperf"_s, "event=0x00\n");
    QCOMPARE(backend->discover(), ENOENT);
    for (auto bad : {"", "event=0x", "event=-1", "event=0x1x", "event=0x10000000000000000"}) {
        f.write(base + u"events/mperf"_s, bad);
        QCOMPARE(backend->discover(), EINVAL);
    }
    f.write(base + u"events/mperf"_s, "event=0x02\n");
    QCOMPARE(backend->discover(), 0);
    QCOMPARE(backend->openEvent(0, -1), -EOPNOTSUPP); // Never use a fixture to open host events.
}

void CpuDataTest::counterSources()
{
    Rig f;
    auto c = f.make();
    f.tick(c);
    QCOMPARE(f.fake.discoveries, 0);
    c.startCounters(9);
    f.advance();
    auto out = c.sample(Seed);
    QCOMPARE(out->speed.clock.reason, Reason::Starting);
    QCOMPARE(out->clockGeneration, 9u);
    QCOMPARE(out->counterAccess, CounterAccess::Granted);
    c.startCounters(9);
    const auto &s = f.tick(c, 3, 1);
    QVERIFY(s.speed.clock.precise);
    QCOMPARE(s.speed.mhz, 4750.);
    QCOMPARE(s.speed.plainMeanMHz, 4500.);
    QCOMPARE(s.speed.busiest->mhz, 5000.);
    QCOMPARE(s.speed.preciseCpus, 2);
    QCOMPARE(s.pSpeed->preciseCpus, 1);
    QCOMPARE(s.eSpeed->onlineCpus, 1);
    QCOMPARE(s.cpus[0].clockNote, Note::Precise);
    f.advance();
    f.fake.cpu[1].end.aperf -= 4000000;
    c.sample(Both);
    QCOMPARE(s.speed.clock.reason, Reason::Read);
    QCOMPARE(s.speed.mhz, 1500.);
    QCOMPARE(s.speed.highest->mhz, 2000.);
    QCOMPARE(s.speed.busiest->mhz, 1000.);
    QCOMPARE(s.pSpeed->mhz, 1000.);
    QCOMPARE(s.eSpeed->clock, s.speed.clock);
    QCOMPARE(s.cpus[0].clockMHz, 5000.);
    QCOMPARE(s.cpus[1].clockMHz, 2000.);
    QCOMPARE(s.cpus[1].clockNote, Note::Failed);
    QVERIFY(f.tick(c).speed.clock.precise);
    QCOMPARE(f.fake.cpu[1].opens, 2);
    f.advance();
    f.fake.cpu[0].end.mperf--;
    c.sample(Both);
    QCOMPARE(s.speed.clock.reason, Reason::PartialActivity);
    QCOMPARE(s.speed.clock.affected, 1);
    QCOMPARE(s.cpus[0].clockNote, Note::TooIdle);
    f.advance();
    for (int id : {0, 1})
        f.fake.cpu[id].end.mperf--;
    QCOMPARE(c.sample(Both)->speed.clock.reason, Reason::LowActivity);
    f.tick(c, 0, 0);
    QCOMPARE(s.speed.clock.reason, Reason::LowActivity);
    QCOMPARE(s.speed.state, CpuSpeedState::Idle);
    QCOMPARE(s.speed.mhz, 1500.);
    QCOMPARE(s.cpus[0].clockMHz, 5000.);
    f.tick(c, 1, 0);
    QCOMPARE(s.eSpeed->mhz, 4000.);
    QCOMPARE(s.eSpeed->state, CpuSpeedState::Idle);
    f.advance(1, 0);
    auto &end = f.fake.cpu[1].end;
    end.aperf -= 4000000;
    end.mperf -= 3700000;
    c.sample(Both);
    QVERIFY(s.speed.clock.precise);
    QCOMPARE(s.speed.preciseCpus, 1);
    QCOMPARE(s.speed.onlineCpus, 2);
    QCOMPARE(s.speed.plainMeanMHz, 5000.);
    QCOMPARE(s.eSpeed->state, CpuSpeedState::IdleWithoutMeasuredClocks);
    QCOMPARE(s.eSpeed->idleCause, Note::TooIdle);
    QVERIFY(!s.eSpeed->mhz);
    f.fake.cpu[1].bytes = 32;
    f.tick(c, 1, 0);
    QCOMPARE(s.eSpeed->idleCause, Note::Failed);
    f.fake.cpu[1].bytes = 40;
    f.tick(c, 1, 0);
    QVERIFY(s.speed.clock.precise);
    QCOMPARE(s.eSpeed->idleCause, Note::Restarting);
    f.fake.cpu[1].bytes = 0;
    f.tick(c, 1, 0);
    f.fake.cpu[1].bytes = 40;
    f.tick(c);
    QCOMPARE(s.speed.clock.reason, Reason::Starting);
    QCOMPARE(s.speed.clock.affected, 1);
    QCOMPARE(s.speed.mhz, 1500.);
    QVERIFY(f.tick(c).speed.clock.precise);
    c.stopCounters();
    int reads = f.fake.reads;
    f.tick(c);
    QCOMPARE(s.counterAccess, CounterAccess::Untested);
    QCOMPARE(s.cpus[0].clockNote, Note::Sysfs);
    QCOMPARE(f.fake.reads, reads);
    c.startCounters(11);
    QCOMPARE(f.tick(c).speed.clock.reason, Reason::Starting);
    QCOMPARE(s.clockGeneration, 11u);
    c.privilegesChanged();
    QCOMPARE(f.tick(c).counterAccess, CounterAccess::Untested);
}

void CpuDataTest::counterIdleGroupUnmeasured()
{
    // #359: in a precise sample, an idle group whose only interval clock
    // belongs to a CPU without a usage delta shows "—" (§2 row 7), with the
    // measured CPU's cause, never that unmeasured CPU's clock.
    Fixture f({CpuKind::Performance, CpuKind::Efficiency, CpuKind::Efficiency});
    for (int id : {0, 1, 2})
        f.freq(id, 2000000);
    auto owned = std::make_unique<FakeCounters>();
    auto &fake = *owned;
    CpuCollector c(f.paths, f.machine, [&f] { return CpuSampleTime{f.time, f.time + f.slept}; },
                   CpuCollector::FixtureFiles::Reopen, std::move(owned));
    long long busy = 0, idle[3] = {100, 100, 100};
    const auto advance = [&](bool rollback, unsigned long long tooIdleMperf) {
        f.time += 500ms;
        ++busy;
        for (auto &value : idle)
            ++value;
        if (rollback)
            idle[2] -= 5; // cpu2's counters go backwards: no usage delta this sample
        f.stat("cpu0 " + QByteArray::number(busy) + " 0 0 " + QByteArray::number(idle[0]) + '\n'
               + "cpu1 0 0 0 " + QByteArray::number(idle[1]) + '\n'
               + "cpu2 0 0 0 " + QByteArray::number(idle[2]) + '\n');
        for (int id : {0, 1, 2}) {
            auto &end = fake.cpu[id].end;
            end.enabled += 500000000;
            end.running += 500000000;
        }
        fake.cpu[0].end.aperf += 5000000; // 5000 MHz
        fake.cpu[0].end.mperf += 3700000;
        fake.cpu[1].end.aperf += tooIdleMperf;
        fake.cpu[1].end.mperf += tooIdleMperf;
        fake.cpu[2].end.aperf += 3000000; // 3000 MHz
        fake.cpu[2].end.mperf += 3700000;
    };
    advance(false, 3700000);
    c.sample(Both, {}, 500ms);
    c.startCounters(5);
    advance(false, 3700000);
    c.sample(Seed);
    c.startCounters(5);
    advance(false, 3700000);
    QVERIFY(c.sample(Both, {}, 500ms)->speed.clock.precise);

    advance(true, 3699999);
    const auto &s = *c.sample(Both, {}, 500ms);
    QVERIFY(s.speed.clock.precise);
    QVERIFY(!s.cpus[2].busyTicks);
    QCOMPARE(s.cpus[2].clockNote, Note::Precise);
    QCOMPARE(s.cpus[1].clockNote, Note::TooIdle);
    QVERIFY(s.eSpeed);
    QCOMPARE(s.eSpeed->state, CpuSpeedState::IdleWithoutMeasuredClocks);
    QVERIFY(!s.eSpeed->mhz);
    QCOMPARE(s.eSpeed->idleCause, Note::TooIdle);
    QCOMPARE(s.eSpeed->plainMeanMHz, 3000.);
}

void CpuDataTest::counterErrors()
{
    for (const auto &[error, reason] : {
             std::pair{EPERM, Reason::Permission}, {EACCES, Reason::Permission}, {ENOENT, Reason::Unsupported},
             {EINVAL, Reason::Unsupported}, {EOPNOTSUPP, Reason::Unsupported}, {ENFILE, Reason::Files},
             {EMFILE, Reason::Files}, {ENODEV, Reason::Offline}, {EIO, Reason::Open}}) {
        Rig f;
        auto c = f.make();
        const int before = descriptorCount();
        f.fake.cpu[1].memberError = error;
        c.startCounters(1);
        for (int i = 0; i < 4; ++i) {
            const auto &s = f.tick(c);
            QCOMPARE(s.speed.clock.reason, i && reason == Reason::Permission ? Reason::Refused : reason);
            QCOMPARE(s.counterAttempt.error, error);
            QCOMPARE(s.cpus[1].clockNote, Note::Sysfs);
            QCOMPARE(descriptorCount(), before);
        }
        QCOMPARE(f.fake.cpu[1].opens, 4);
    }
    Rig f;
    auto c = f.make();
    c.startCounters(1);
    f.fake.error = ENOENT;
    QCOMPARE(f.tick(c).speed.clock.reason, Reason::MissingPmu);
    f.fake.error = 0;
    f.time += 60s;
    c.startCounters(10);
    f.fake.cpu[1].base = 0;
    QCOMPARE(f.tick(c).speed.clock.reason, Reason::Reference);
    f.fake.cpu[1].base = 3800;
    c.startCounters(2);
    QCOMPARE(f.tick(c).speed.clock.reason, Reason::Reference);
    QCOMPARE(f.fake.cpu[0].opens, 0);
    f.fake.cpu[1].base = 3700 | (1u << 30);
    c.startCounters(3);
    f.tick(c);
    f.advance();
    f.fake.cpu[1].end.mperf += 1868500000 - 3700000;
    QVERIFY(c.sample(Both)->speed.clock.precise);
    f.advance(1, 0);
    f.fake.cpu[1].end.mperf += 1868500001 - 3700000;
    auto s = c.sample(Both);
    QCOMPARE(s->speed.clock.reason, Reason::Reference);
    QCOMPARE(s->speed.mhz, 1000.);
    QCOMPARE(s->cpus[0].clockMHz, 1000.);
    QCOMPARE(s->cpus[0].clockNote, Note::Sysfs);
    f.time += 2min;
    f.second = false;
    QCOMPARE(f.tick(c).speed.clock.reason, Reason::Starting);
    c.startCounters(4);
    f.tick(c);
    QVERIFY(f.tick(c).speed.clock.precise);
    f.second = true;
    f.fake.cpu[1].base = 0;
    QCOMPARE(f.tick(c).speed.clock.reason, Reason::Reference);
}

void CpuDataTest::counterAvailability()
{
    // An inconclusive PMU read precedes either reference failure, but
    // cannot undo an actual unsupported event open (#374, #376).
    ClockPolicy unknown;
    unknown.observe(ClockSupport::Unknown, 0);
    unknown.referencePending = true;
    QCOMPARE(unknown.unavailable(), Reason::Open);
    unknown.referencePending = false;
    unknown.rejection = Reason::Reference;
    QCOMPARE(unknown.unavailable(), Reason::Open);
    unknown.observe(ClockSupport::Supported, 0);
    QCOMPARE(unknown.unavailable(), Reason::Reference);
    unknown.rejection = Reason::Unsupported;
    unknown.observe(ClockSupport::Unknown, 0);
    QCOMPARE(unknown.unavailable(), Reason::Unsupported);

    Rig f;
    auto c = f.make();
    auto &a = f.fake.cpu[0];
    f.fake.live = 2;
    c.startCounters(1);
    for (int minute = 0; minute < 4; ++minute) {
        if (minute)
            f.time += 60s;
        for (int sample = 0; sample < 3; ++sample) {
            QCOMPARE(f.tick(c).counterAttempt.reason, Reason::Permission);
            QCOMPARE(f.fake.liveReads, minute + 1);
            QCOMPARE(a.opens, 0);
        }
    }
    f.fake.live.reset();
    f.time += 60s;
    QCOMPARE(f.tick(c).counterAttempt.reason, Reason::AccessUnknown);
    QCOMPARE(a.opens, 0);
    f.fake.live = 0;
    f.time += 60s;
    QCOMPARE(f.tick(c).counterAccess, CounterAccess::Granted);
    QCOMPARE(a.opens, 2);
    QVERIFY(f.tick(c).speed.clock.precise);

    // The policy changes between the scheduled pread and the probe.
    f.fake.onOpen = [&] { f.fake.live = 2; };
    a.leaderError = EPERM;
    f.time += 60s;
    for (int path = 0; path < 3; ++path) {
        if (path) {
            c.startCounters(1 + path);
            f.fake.live = 0;
            if (path == 2) {
                f.fake.onOpen = {};
                a.leaderError = 0;
                a.bytes = 32;
                f.tick(c);
                a.bytes = 40;
                a.leaderError = EACCES;
                f.fake.onOpen = [&] { f.fake.live = 2; };
            }
        }
        const auto &denied = f.tick(c);
        QCOMPARE(denied.counterAttempt.reason, Reason::Permission);
        QVERIFY(!denied.clockPolicy.refused);
        QCOMPARE(denied.clockPolicy.live, 2);
        const int before = a.opens;
        f.tick(c);
        QCOMPARE(a.opens, before);
    }

    f.fake.onOpen = {};
    f.fake.live = 0;
    c.startCounters(4);
    QCOMPARE(f.tick(c).counterAttempt.reason, Reason::Permission);
    auto state = f.tick(c).clockPolicy;
    QCOMPARE(state.refused, 0);
    const int stopped = a.opens;
    for (int visit = 5; visit <= 7; ++visit) {
        c.stopCounters();
        c.startCounters(visit, state);
        QCOMPARE(f.tick(c).counterAttempt.reason, Reason::Refused);
        QCOMPARE(a.opens, stopped);
    }
    f.fake.live = -1;
    a.leaderError = 0;
    f.time += 60s;
    QCOMPARE(f.tick(c).counterAccess, CounterAccess::Granted);
    QVERIFY(!f.tick(c).clockPolicy.refused);

    for (auto live : {std::optional<int>(2), std::optional<int>()}) {
        f.fake.live = live;
        ClockPolicy policy;
        policy.capable = true;
        c.stopCounters();
        c.startCounters(8, policy);
        QCOMPARE(f.tick(c).counterAccess, CounterAccess::Granted);
        a.leaderError = EPERM;
        f.time += 60s;
        QCOMPARE(f.tick(c).counterAttempt.reason, Reason::Permission);
        state = f.tick(c).clockPolicy;
        QVERIFY(!state.capable && !state.refused);
        QCOMPARE(state.unavailable(), live ? Reason::Permission : Reason::AccessUnknown);
        a.leaderError = 0;
    }
}

void CpuDataTest::counterRejection()
{
    for (const bool member : {false, true}) {
        Rig f;
        auto c = f.make();
        auto &event = f.fake.cpu[1];
        int &error = member ? event.memberError : event.leaderError;
        const int before = descriptorCount();
        c.startCounters(1);
        error = EOPNOTSUPP;
        QCOMPARE(f.tick(c).counterAttempt.reason, Reason::Unsupported);
        QCOMPARE(descriptorCount(), before);
        error = 0;
        QCOMPARE(f.tick(c).counterAccess, CounterAccess::Granted);
        QVERIFY(f.tick(c).speed.clock.precise);
        c.stopCounters();
        c.startCounters(2);
        error = EINVAL;
        QCOMPARE(f.tick(c).clockPolicy.rejection, Reason::None);
        const auto state = f.tick(c).clockPolicy;
        QCOMPARE(state.rejection, Reason::Unsupported);
        QCOMPARE(state.rejectedOnline, QList<int>({0, 1}));
        QCOMPARE(descriptorCount(), before);
        const int attempts = event.opens;
        error = 0;
        f.time += 2min;
        QCOMPARE(f.tick(c).counterAttempt.reason, Reason::Unsupported);
        c.stopCounters();
        c.startCounters(3, state);
        QCOMPARE(f.tick(c).counterAttempt.reason, Reason::Unsupported);
        QCOMPARE(event.opens, attempts);
        f.second = false;
        QCOMPARE(f.tick(c).counterAccess, CounterAccess::Granted);
        QVERIFY(f.tick(c).speed.clock.precise);
    }

    Rig f;
    auto c = f.make();
    f.fake.affinityFailed = true;
    c.startCounters(1);
    QVERIFY(f.tick(c).clockPolicy.referencePending);
    f.fake.affinityFailed = false;
    QCOMPARE(f.tick(c).counterAttempt.reason, Reason::Reference);
    f.time += 60s;
    QCOMPARE(f.tick(c).counterAccess, CounterAccess::Granted);
    f.fake.cpu[1].base = 3600;
    c.startCounters(2);
    const auto state = f.tick(c).clockPolicy;
    QCOMPARE(state.rejection, Reason::Reference);
    f.fake.cpu[1].base = 3700;
    c.startCounters(3, state);
    QCOMPARE(f.tick(c).counterAttempt.reason, Reason::Reference);
    f.second = false;
    QCOMPARE(f.tick(c).counterAccess, CounterAccess::Granted);
}

void CpuDataTest::counterRecovery()
{
    for (int failure = 0; failure < 10; ++failure) {
        Rig f;
        auto c = f.make();
        auto &e = f.fake.cpu[0];
        c.startCounters(1);
        f.tick(c);
        f.advance();
        switch (failure) {
        case 0: e.bytes = -EIO; break;
        case 1: e.bytes = 0; break;
        case 2: e.bytes = 32; break;
        case 3: e.end.count = 1; break;
        case 4: e.end.enabled -= 500000000; break;
        case 5: --e.end.running; break;
        case 6: e.end.aperf = 1; break;
        case 7: e.end.mperf = 1; break;
        case 8: e.end.running = 1; break;
        case 9: e.end.mperf -= 3700000; break;
        }
        QCOMPARE(c.sample(Both)->speed.clock.reason, Reason::Read);
        e.bytes = 40;
        e.end.count = 2;
        if (failure != 9)
            QCOMPARE(f.tick(c).speed.clock.affected, 1);
        QVERIFY(f.tick(c).speed.clock.precise);
        QCOMPARE(e.opens, failure == 9 ? 2 : 4);
    }
    Rig f;
    auto c = f.make();
    c.startCounters(1);
    f.tick(c);
    auto &e = f.fake.cpu[0];
    for (int i = 0; i < 3; ++i) {
        f.advance();
        e.end.enabled -= 500000000;
        QCOMPARE(c.sample(Both)->speed.clock.reason, Reason::Read);
        if (i < 2)
            QCOMPARE(f.tick(c).speed.clock.affected, 1);
    }
    QCOMPARE(f.tick(c).speed.clock.reason, Reason::Read);
    QCOMPARE(e.opens, 6);
    f.second = false;
    QCOMPARE(f.tick(c).speed.clock.affected, 1);
    QVERIFY(f.tick(c).speed.clock.precise);
    e.bytes = 32;
    f.tick(c);
    e.bytes = 40;
    e.memberError = ENODEV;
    f.tick(c);
    f.advance();
    c.sample(Seed);
    QCOMPARE(e.opens, 10); // The one retry needs a valid usage interval.
    f.tick(c);
    e.memberError = 0;
    QCOMPARE(f.tick(c).speed.clock.reason, Reason::Read);
    QCOMPARE(e.opens, 12);
    f.second = true;
    f.tick(c);
    QVERIFY(f.tick(c).speed.clock.precise);
    for (int i = 0; i < 2; ++i) {
        e.bytes = 0;
        f.tick(c);
        e.bytes = 40;
        e.memberError = EIO;
        f.tick(c);
        e.memberError = 0;
        QCOMPARE(f.tick(c).speed.clock.affected, 1);
        QVERIFY(f.tick(c).speed.clock.precise);
    }
    e.bytes = 0;
    f.tick(c);
    e.leaderError = EACCES;
    QCOMPARE(f.tick(c).counterAccess, CounterAccess::Denied);
    e.leaderError = 0;
    QCOMPARE(f.tick(c).speed.clock.reason, Reason::Starting);
}

void CpuDataTest::counterOfflineRetry()
{
    Rig f;
    auto c = f.make();
    auto &cpu = f.fake.cpu[0];
    c.startCounters(1);
    f.tick(c);
    cpu.bytes = 32;
    f.tick(c);
    cpu.bytes = 40;
    cpu.leaderError = ENODEV;
    f.tick(c);
    const int opens = cpu.opens;
    // CPU 0 has a well-formed line but no usable delta. CPU 1 is busy.
    f.advance();
    f.stat("cpu0 0 0 0 0\ncpu1 4 0 0 4\n");
    const auto &s = *c.sample(Both, {}, 500ms);
    QVERIFY(!s.cpus[0].usagePercent);
    QVERIFY(s.cpus[1].usagePercent);
    QCOMPARE(cpu.opens, opens);
    cpu.leaderError = 0;
    QCOMPARE(f.tick(c).cpus[0].clockNote, Note::Restarting);
    QVERIFY(f.tick(c).speed.clock.precise);
}

void CpuDataTest::counterRecheck()
{
    Rig f;
    auto c = f.make();
    auto &a = f.fake.cpu[0], &b = f.fake.cpu[1];
    a.leaderError = EPERM;
    c.startCounters(1);
    f.tick(c);
    f.tick(c);
    f.time += 59s;
    f.tick(c);
    QCOMPARE(a.opens, 2);
    f.fake.live = -1; // Clear the confirmed refusal.
    for (int err : {EMFILE, ENOMEM, ENFILE, ENODEV, 0}) {
        a.leaderError = err;
        f.time += 60s;
        const auto &s = f.tick(c);
        QCOMPARE(s.counterAttempt.error, err);
    }
    QVERIFY(f.tick(c).speed.clock.precise);
    const int before = descriptorCount();
    a.leaderError = ENODEV;
    b.leaderError = EMFILE;
    const int opens = b.opens;
    for (int i = 0; i < 2; ++i) {
        f.time += 60s;
        f.tick(c);
        QVERIFY(f.tick(c).speed.clock.precise);
        QCOMPARE(descriptorCount(), before);
    }
    QCOMPARE(b.opens, opens + 1);
    a.leaderError = EPERM;
    f.time += 60s;
    QCOMPARE(f.tick(c).counterAccess, CounterAccess::Denied);
    QCOMPARE(descriptorCount(), before - 4);
    QCOMPARE(f.tick(c).speed.clock.reason, Reason::Refused);
    a.leaderError = b.leaderError = 0;
    f.fake.live = 0;
    f.time += 60s;
    QCOMPARE(f.tick(c).counterAccess, CounterAccess::Granted);
    QVERIFY(f.tick(c).speed.clock.precise);
    c.stopCounters();
    QCOMPARE(descriptorCount(), before - 4);
}

void CpuDataTest::counterBaselines()
{
    Rig f;
    auto c = f.make();
    c.startCounters(1);
    f.tick(c);
    f.advance();
    f.fake.cpu[0].end.aperf += 2000000;
    f.fake.cpu[1].end.mperf += 1900000000; // Would reject a committed single interval.
    std::stop_source cancel;
    f.fake.onRead = [&](int id) { if (id == 1) cancel.request_stop(); };
    QVERIFY(!c.sample(Both, cancel.get_token()));
    f.fake.onRead = {};
    f.advance();
    auto s = c.sample(Both);
    QVERIFY(s->speed.clock.precise);
    QCOMPARE(s->cpus[0].clockMHz, 6000.);
    QCOMPARE(s->cpus[0].busyTicks, 2.);
    f.time += 1s;
    QCOMPARE(f.tick(c).speed.clock.reason, Reason::Starting);
    QVERIFY(f.tick(c).speed.clock.precise);
    f.slept += 1s;
    QCOMPARE(f.tick(c).speed.clock.reason, Reason::Starting);
    QVERIFY(f.tick(c).speed.clock.precise);
    f.advance();
    QCOMPARE(c.sample(Seed)->speed.clock.reason, Reason::Starting);
    QVERIFY(f.tick(c).speed.clock.precise);
    f.stat("cpu0 x\ncpu1 123 0 0 123\n");
    c.sample(Both);
    QCOMPARE(f.tick(c).cpus[0].clockNote, Note::Restarting);
    QVERIFY(QFile::remove(f.paths.path(u"proc/stat"_s)));
    QCOMPARE(c.sample(Both)->speed.clock.reason, Reason::Starting);
    QCOMPARE(f.tick(c).speed.clock.reason, Reason::Starting);
    QVERIFY(f.tick(c).speed.clock.precise);
    c.sample(Part::Usage);
    QCOMPARE(f.tick(c).speed.clock.reason, Reason::Starting);
}

void CpuDataTest::counterPressure()
{
    Rig f;
    auto c = f.make();
    c.startCounters(1);
    f.tick(c);
    rlimit saved{};
    QVERIFY(!getrlimit(RLIMIT_NOFILE, &saved));
    QVERIFY(saved.rlim_cur >= 64);
    std::vector<int> held;
    int failure = 0;
    f.fake.onRead = [&](int id) {
        if (!id)
            return;
        rlimit limited{64, saved.rlim_max};
        if (setrlimit(RLIMIT_NOFILE, &limited))
            return;
        for (;;) {
            int fd = ::open("/dev/null", O_RDONLY | O_CLOEXEC);
            if (fd < 0) {
                failure = errno;
                break;
            }
            held.push_back(fd);
        }
    };
    f.advance();
    const auto s = c.sample(Both);
    const auto restored = setrlimit(RLIMIT_NOFILE, &saved);
    for (int fd : held)
        ::close(fd);
    f.fake.onRead = {};
    QCOMPARE(restored, 0);
    QCOMPARE(failure, EMFILE);
    QCOMPARE(s->speed.clock.reason, Reason::Files);
    QCOMPARE(s->speed.mhz, 1500.);
    QCOMPARE(s->cpus[0].clockMHz, 1000.);
    QCOMPARE(f.tick(c).cpus[1].clockMHz, 2000.);
    f.time += 1min;
    f.tick(c);
    QVERIFY(f.tick(c).speed.clock.precise);
}

void CpuDataTest::counterReplay()
{
    QFile file(QFINDTESTDATA("fixtures/clock-replay/cpus.csv"));
    QVERIFY(file.open(QIODevice::ReadOnly));
    file.readLine();
    Fixture f({});
    QByteArray baseline;
    for (int i = 0; i < 24; ++i) {
        CpuTopology cpu;
        cpu.cpu = i;
        cpu.kind = i < 8 ? CpuKind::Performance : CpuKind::Efficiency;
        f.machine.cpuTopology.append(cpu);
        baseline += "cpu" + QByteArray::number(i) + " 0 0 0 0\n";
    }
    for (int trial = 0; trial < 26; ++trial) {
        auto source = std::make_unique<FakeCounters>();
        auto &events = source->cpu;
        f.stat(baseline);
        CpuCollector c(f.paths, f.machine, [&] { return CpuSampleTime{f.time, f.time}; },
                       CpuCollector::FixtureFiles::Reopen, std::move(source));
        QByteArray lines;
        std::array<int, 24> ticks{}, mhz{}, sysfs{};
        bool precise = true;
        int coverage = 0;
        for (int i = 0; i < 24; ++i) {
            const auto row = file.readLine().split(',');
            QCOMPARE(row.size(), 10);
            ticks[i] = row[2].toInt();
            f.freq(i, row[4].toInt());
            sysfs[i] = (row[4].toInt() + 500) / 1000;
            lines += "cpu" + row[1] + " " + row[2] + " 0 0 " + QByteArray::number(row[3].toInt() - ticks[i]) + '\n';
            auto &end = events[i].end;
            end = {2, row[8].toULongLong(), row[9].toULongLong(), row[5].toULongLong(), row[6].toULongLong()};
            if (end.mperf >= 3700000 && end.aperf) {
                mhz[i] = qRound(3700. * end.aperf / end.mperf);
                ++coverage;
            } else if (ticks[i])
                precise = false;
        }
        const auto deltas = events;
        for (auto &event : events)
            event.end = {2, 0, 0, 0, 0};
        c.startCounters(1);
        c.sample(Seed);
        events = deltas;
        f.time += 2s;
        f.stat(lines);
        const auto &s = *c.sample(Both);
        QCOMPARE(s.speed.clock.precise, precise);
        QCOMPARE(s.speed.preciseCpus, coverage);
        for (int i = 0; i < 24; ++i)
            QCOMPARE(s.cpus[i].clockMHz, double(mhz[i] ? mhz[i] : sysfs[i]));
        const auto check = [&](const CpuSpeed &speed, int begin, int end) {
            double weighted = 0, sum = 0;
            int busy = 0, count = 0;
            for (int i = begin; i < end; ++i) {
                const int value = precise ? mhz[i] : sysfs[i];
                busy += ticks[i];
                weighted += ticks[i] * value;
                count += value != 0;
                sum += value;
            }
            if (busy || count)
                QCOMPARE(speed.mhz, busy ? weighted / busy : sum / count);
            else
                QVERIFY(!speed.mhz);
        };
        check(s.speed, 0, 24);
        check(*s.pSpeed, 0, 8);
        check(*s.eSpeed, 8, 24);
    }
    QVERIFY(file.atEnd());
}

bool enforceIsolation()
{
    if (::prctl(PR_SET_NO_NEW_PRIVS, 1L, 0L, 0L, 0L) != 0 || ::geteuid() == 0)
        return false;
    std::ifstream status("/proc/self/status");
    unsigned fields = 0;
    for (std::string line; std::getline(status, line);) {
        if (line.starts_with("CapEff:") || line.starts_with("CapPrm:") || line.starts_with("CapAmb:")) {
            if (line.substr(7).find_first_not_of("0\t ") != std::string::npos)
                return false;
            ++fields;
        }
    }
    return fields == 3;
}

int main(int argc, char **argv)
{
    if (!enforceIsolation())
        return 1;
    QCoreApplication app(argc, argv);
    CpuDataTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "cpudata-test.moc"
