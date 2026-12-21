// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gpu/gpudata.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtEndian>
#include <QtTest>

#include <sys/stat.h>
#include <unistd.h>

using namespace About;
using namespace Qt::StringLiterals;
using namespace std::chrono;
using S = GpuState;
using V = GpuValueState;

namespace
{
GpuInfo card(QString driver = u"amdgpu"_s, QString address = u"0000:01:00.0"_s)
{
    GpuInfo info;
    info.driver = driver;
    info.pciAddress = address;
    info.drmCard = u"card7"_s;
    return info;
}

const QByteArray statusPath = "power/runtime_status";
const QByteArray hw = "hwmon/hwmon8/";
const QByteArray cap = hw + "power1_cap";
const QByteArray fan = hw + "fan1_input";
const QByteArray busy = "gpu_busy_percent";
const QByteArray video = "vcn_busy_percent";
const QByteArray gc = "ip_discovery/die/0/GC/0/";
const QByteArray drm = "drm/card7/";
const QByteArray display = drm + "card7-DP-1/status";

QByteArray table(quint16 value)
{
    QByteArray bytes(120, '\0');
    qToUnaligned<quint16>(120, bytes.data());
    bytes[2] = 1;
    bytes[3] = 3;
    qToUnaligned(value, bytes.data() + 20);
    return bytes;
}

struct Fixture : GpuFiles {
    QTemporaryDir root;
    SystemPaths paths;
    QByteArray dir;
    nanoseconds now{}, suspend{};
    QHash<int, QByteArray> handles;
    QList<QByteArray> opens, reads;
    QHash<QByteArray, int> denied, errors;
    std::function<void(QByteArray)> onOpen, onRead;
    std::function<void()> onClock;
    std::unique_ptr<GpuCollector> collector;

    Fixture()
    {
        if (!root.isValid())
            qFatal("Fixture root unavailable");
        paths.root = root.path();
        dir = QFile::encodeName(paths.path(u"sys/bus/pci/devices/0000:01:00.0/"_s));
        populate();
        reset();
    }

    void put(const QByteArray &path, const QByteArray &data)
    {
        QFile f(QFile::decodeName(dir + path));
        QVERIFY(QDir().mkpath(QFileInfo(f).absolutePath()));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QCOMPARE(f.write(data), data.size());
    }

    void remove(const QByteArray &path) { QVERIFY(QFile::remove(QFile::decodeName(dir + path))); }

    void populate()
    {
        put(statusPath, "active\n");
        put("power/control", "auto");
        put("power/autosuspend_delay_ms", "5000");
        put(display, "disconnected");
        QCOMPARE(::symlink("../../drivers/amdgpu", (dir + "driver").constData()), 0);
        put(busy, "5");
        put(video, "0");
        put("mem_info_vram_total", "17095983104");
        put("mem_info_vram_used", "123456789");
        put("mem_info_gtt_used", "7654321");
        put("gpu_metrics", table(77));
        put(gc + "major", "12");
        put(gc + "minor", "0");
        put(gc + "revision", "1");
        put("hwmon/hwmon1/name", "other");
        put("hwmon/hwmon1/fan1_input", "999");
        put(hw + "name", "amdgpu\n");
        put(hw + "temp3_label", "edge");
        put(hw + "temp3_input", "94499");
        put(hw + "temp3_crit", "110000");
        put(hw + "temp5_label", "junction");
        put(hw + "temp5_input", "94500");
        put(hw + "temp5_crit", "110000");
        put(hw + "temp1_label", "mem");
        put(hw + "temp1_input", "107500");
        put(hw + "temp1_crit", "108000");
        put(hw + "freq2_label", "sclk");
        put(hw + "freq2_input", "2975000000");
        put(hw + "freq8_label", "mclk");
        put(hw + "freq8_input", "1234500000");
        put(hw + "power1_average", "17000000");
        put(cap, "304000000");
        put(fan, "0");
    }

    void reset(QList<GpuInfo> cards = {card()})
    {
        collector.reset();
        QVERIFY(handles.isEmpty());
        reads.clear();
        opens.clear();
        collector = std::make_unique<GpuCollector>(paths, cards, [this] {
            if (onClock)
                onClock();
            return CpuSampleTime{now, now + suspend};
        }, this);
        QVERIFY(opens.isEmpty());
    }

    int open(const char *path) override
    {
        if (!QByteArrayView(path).startsWith(dir))
            qFatal("Unexpected path outside fixture device");
        const auto name = QByteArray(path).mid(dir.size());
        opens.append(name);
        if (onOpen)
            onOpen(name);
        if (denied.contains(name))
            return -denied.value(name);
        const int fd = GpuFiles::open(path);
        if (fd >= 0)
            handles[fd] = name;
        return fd;
    }
    int read(int fd, char *data, size_t size) override
    {
        const auto name = handles.value(fd);
        reads.append(name);
        const int n = errors.contains(name) ? -errors.value(name) : GpuFiles::read(fd, data, size);
        if (onRead)
            onRead(name);
        return n;
    }
    void close(int fd) override
    {
        if (!handles.remove(fd))
            qFatal("Descriptor closed twice");
        GpuFiles::close(fd);
    }

    IntelRequest request;
    GpuSnapshot tick(nanoseconds t = 0s, bool entering = false, int index = 0)
    {
        now = t;
        return *collector->sample(index, entering, {}, request);
    }
    GpuSnapshot record(nanoseconds t = 0s)
    {
        now = t;
        return *collector->sample(0, false, {}, request, true);
    }
    void rdna2(int revision = 2)
    {
        remove(video);
        put(gc + "major", "10");
        put(gc + "minor", "3");
        put(gc + "revision", QByteArray::number(revision));
    }
};

struct IntelFixture : Fixture {
    QByteArray driver, proc;
    std::function<void()> onLink;
    int links = 0;
    const QByteArray active = "power/runtime_active_time";
    const QByteArray delay = "power/autosuspend_delay_ms";
    const QByteArray freq = drm + "gt/gt0/rps_act_freq_mhz";

    explicit IntelFixture(QByteArray name = "i915") : driver(name)
    {
        proc = QFile::encodeName(paths.path(u"proc/"_s));
        remove("driver");
        if (::symlink(driver, dir + "driver") || !QDir().mkpath(QFile::decodeName(proc)))
            qFatal("GPU fixture setup failed");
        put(drm + "dev", "1:5");
        put("drm/renderD128/dev", "1:3");
        put(active, "1000");
        put(delay, "1000");
        put(freq, "0");
        put(drm + "engine/vcs0/test", "");
        put("tile0/gt0/engines/vcs/test", "");
        put("tile0/gt0/freq0/act_freq", "900");
        put("tile0/gt1/engines/ccs/test", "");
        put("tile0/gt1/freq0/act_freq", "1250");
        reset({card(QString::fromLatin1(driver))});
    }

    void installHelper()
    {
        const auto name = driver == "xe" ? u"xe"_s : u"intel"_s;
        const auto path = paths.path(u"usr/lib/ksystemstats_"_s + name + u"_helper"_s);
        QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
        QVERIFY(QFile::link(u"/bin/true"_s, path));
    }

    int readLink(int directory, const char *name, char *data, size_t n) override
    {
        ++links;
        if (onLink)
            onLink();
        return GpuFiles::readLink(directory, name, data, n);
    }

    int openInfo(int process, const char *name) override
    {
        opens << name;
        if (denied.contains(name))
            return -denied.value(name);
        const int fd = GpuFiles::openInfo(process, name);
        if (fd >= 0)
            handles[fd] = name;
        return fd;
    }

    QByteArray header(int id = 10) const
    {
        return "drm-driver: " + driver + "\ndrm-pdev: 0000:01:00.0\ndrm-client-id: " + QByteArray::number(id) + "\n";
    }

    QByteArray data(qint64 busyMs = 0, int id = 10, qint64 videoMs = 0, int capacity = 2) const
    {
        return header(id) + "drm-engine-render: " + QByteArray::number(busyMs * 1000000) + " ns\n"
            + "drm-engine-video: " + QByteArray::number(videoMs * 1000000) + " ns\n"
            + "drm-engine-capacity-video: " + QByteArray::number(capacity) + "\ndrm-total-system0: 2 KiB\n";
    }

    QByteArray cycles(int busy, int total, int id = 10) const
    {
        const auto t = QByteArray::number(total);
        return header(id) + "drm-cycles-ccs: " + QByteArray::number(busy) + "\ndrm-total-cycles-ccs: " + t
            + "\ndrm-cycles-vcs: " + t + "\ndrm-total-cycles-vcs: " + t + "\ndrm-engine-capacity-vcs: 2\n"
            + "drm-total-system: 1 MiB\ndrm-total-gtt: 2 B\n";
    }

    void link(QByteArray pid, QByteArray fd, QByteArray node = "renderD128", QByteArray dev = "/dev/null")
    {
        const auto path = proc + pid + "/fd/";
        QVERIFY(QDir().mkpath(QFile::decodeName(path)));
        if (!dev.isEmpty() && !QFile::exists(QFile::decodeName(proc + node)))
            QCOMPARE(::symlink(dev, proc + node), 0);
        ::unlink(path + fd);
        QCOMPARE(::symlink(proc + node, path + fd), 0);
    }

    void add(QByteArray text, QByteArray pid = "42", QByteArray fd = "3")
    {
        link(pid, fd);
        QFile file(QFile::decodeName(proc + pid + "/fdinfo/" + fd));
        QVERIFY(QDir().mkpath(QFileInfo(file).absolutePath()));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(text), text.size());
    }

    void drop(QByteArray pid = "42", QByteArray fd = "3")
    {
        QCOMPARE(::unlink(proc + pid + "/fd/" + fd), 0);
    }
};
}

class GpuDataTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void historyAmd()
    {
        for (bool binary : {false, true}) {
            Fixture f;
            if (binary)
                f.rdna2();
            f.put("power/control", "on");
            auto s = f.record(0s);
            QCOMPARE(s.state, S::Active);
            QCOMPARE(s.videoPercent.value, binary ? 77 : 0);
            QCOMPARE(s.dedicatedUsed.value, 123456789);
            QCOMPARE(s.dedicatedTotal.value, 17095983104ULL);
            QCOMPARE(s.sharedUsed.state, V::NoReading);
            QCOMPARE(s.edge.state, V::NoReading);
            QCOMPARE(s.limitUw.state, V::NoReading);
            f.reads.clear();
            f.opens.clear();
            s = f.record(2s);
            QList<QByteArray> expected{statusPath, "power/control"};
            if (binary)
                expected << "gpu_metrics";
            expected << "mem_info_vram_used" << busy;
            if (!binary)
                expected << video;
            QCOMPARE(f.reads, expected);
            QVERIFY(f.opens.isEmpty());
            f.suspend = 3s;
            QVERIFY(f.record(3s).crossedSuspend);
            QCOMPARE(f.tick(4s, true).limitUw.value, 304000000);
        }
        Fixture f;
        for (auto state : {"suspended", "resuming", "suspending", "error"}) {
            f.put(statusPath, state);
            f.reads.clear();
            QCOMPARE(f.record().state, S::Unavailable);
            QCOMPARE(f.reads, QList<QByteArray>{statusPath});
        }
        f.put(statusPath, "active");
        f.reads.clear();
        QCOMPARE(f.record().state, S::Unavailable);
        QCOMPARE(f.reads, (QList<QByteArray>{statusPath, "power/control", display}));
        f.put(display, "connected");
        QCOMPARE(f.record().state, S::Active);
        f.put(display, "disconnected");
        f.put(drm + "card7-DP-2/status", "connected"); // No off-page dock search.
        QCOMPARE(f.record().state, S::Unavailable);
        f.put(statusPath, "unsupported");
        QCOMPARE(f.record().state, S::Active);
        f.remove(statusPath);
        f.reset();
        QCOMPARE(f.record().state, S::Active);
    }

    void historyQuiet()
    {
        Fixture f;
        for (int i = 0; i < 3; ++i)
            QCOMPARE(f.tick(i * 1s).state, S::Active);
        QCOMPARE(f.tick(3s).state, S::Quiet);
        f.put(display, "connected");
        QCOMPARE(f.record(4s).state, S::Active);
        f.put(fan, "901");
        QCOMPARE(f.tick(5s, true).fanRpm.value, 901);
        f.put(display, "disconnected");
        QCOMPARE(f.tick(6s).state, S::Active);
        QCOMPARE(f.tick(7s).state, S::Quiet); // Low streak was preserved.

        Fixture limit;
        limit.put("power/control", "on");
        QCOMPARE(limit.tick().limitUw.value, 304000000);
        limit.put(cap, "222000000");
        limit.put("mem_info_gtt_used", "9876");
        limit.record(58s);
        QCOMPARE(limit.tick(59s).limitUw.value, 304000000);
        limit.record(60s);
        auto s = limit.tick(61s);
        QCOMPARE(s.limitUw.value, 222000000);
        QCOMPARE(s.sharedUsed.value, 9876);
        limit.errors[busy] = EBUSY;
        limit.onRead = [&](const QByteArray &path) {
            if (path == busy)
                limit.put(statusPath, "suspended");
        };
        QCOMPARE(limit.record(62s).state, S::Unavailable);
    }

    void historyIntelReturn_data()
    {
        QTest::addColumn<int>("ms");
        QTest::addColumn<int>("count");
        QTest::addColumn<bool>("asleep");
        QTest::addColumn<bool>("quiet");
        for (int ms : {500, 1000, 2000, 5000}) {
            QTest::addRow("awake-%d", ms) << ms << 1 << false << false;
            QTest::addRow("sleep-%d", ms) << ms << 1 << true << false;
            QTest::addRow("several-%d", ms) << ms << 5 << false << false;
            QTest::addRow("quiet-%d", ms) << ms << 1 << false << true;
        }
    }

    void historyIntelReturn()
    {
        QFETCH(int, ms);
        QFETCH(int, count);
        QFETCH(bool, asleep);
        QFETCH(bool, quiet);
        IntelFixture f;
        f.installHelper();
        f.add(f.data());
        f.put(f.freq, "900");
        f.request.source = IntelSource::Whole;
        auto &t = f.request.totals;
        t = {1, true, {}, {{80, 100}, {60, 100}}};
        const auto initial = f.tick(0s, true);
        QCOMPARE(initial.usagePercent.value, 80);
        QCOMPARE(initial.videoPercent.value, 60);
        QCOMPARE(initial.gpuHz.value, 900000000);
        QCOMPARE(initial.sharedUsed.value, 2048);
        QCOMPARE(f.links, 1);

        f.put(f.freq, "750");
        if (asleep)
            f.put(statusPath, "suspended");
        f.reads.clear();
        const auto interval = milliseconds(ms);
        for (int i = 1; i <= count; ++i) {
            t.latest.render.base += 100;
            t.latest.video.base += 100;
            t.latest.render.value += 10 + i;
            t.latest.video.value += 30 - i;
            const auto s = f.record(i * interval);
            QCOMPARE(s.state, asleep ? S::Asleep : S::Active);
            QCOMPARE(s.usagePercent.value, asleep ? 0 : 10 + i);
            QCOMPARE(s.videoPercent.value, asleep ? 0 : 30 - i);
        }
        const auto latest = count * interval;
        if (quiet)
            QCOMPARE(f.record(latest + interval).state, S::Quiet);
        QCOMPARE(f.reads.count(f.freq), 0);
        QCOMPARE(f.links, 1);

        // Return awake before any new helper line. The normal clock read
        // and memory deadline (including the wake rule) still apply.
        f.put(statusPath, "active");
        const auto back = latest + (quiet ? interval : 0ms) + 400ms;
        const auto s = f.tick(back, true);
        QCOMPARE(s.state, S::Quiet);
        QCOMPARE(s.gpuHz.state, V::Fresh);
        QCOMPARE(s.gpuHz.value, 750000000);
        QCOMPARE(f.reads.count(f.freq), 1);
        const auto deadline = asleep ? 1700ms : 9700ms;
        const bool due = back >= deadline;
        QCOMPARE(f.links, due ? 2 : 1);
        QCOMPARE(s.sharedUsed.state, due ? V::Fresh : V::Kept);
        QCOMPARE(s.sharedUsed.value, 2048);
        QCOMPARE(s.sharedUsed.at, due ? back : 0ms);
        if (!due) {
            QCOMPARE(f.tick(deadline - 1ms).sharedUsed.state, V::Kept);
            QCOMPARE(f.links, 1);
            QCOMPARE(f.tick(deadline).sharedUsed.state, V::Fresh);
            QCOMPARE(f.links, 2);
        }
        QCOMPARE(s.usagePercent.state, V::Kept);
        QCOMPARE(s.videoPercent.state, V::Kept);
        QCOMPARE(s.usagePercent.value, asleep ? 0 : 10 + count);
        QCOMPARE(s.videoPercent.value, asleep ? 0 : 30 - count);
        QCOMPARE(s.usagePercent.at, latest);
        QCOMPARE(s.videoPercent.at, latest);
    }

    void intelDetailsBetweenPoints()
    {
        IntelFixture f;
        f.installHelper();
        f.request.source = IntelSource::Whole;
        f.request.totals = {1, true, {}, {{20, 100}, {10, 100}}};
        QCOMPARE(f.record(2s).usagePercent.value, 20);
        f.request.keepBaseline = true;
        f.request.totals.latest.render = {100, 200};
        QCOMPARE(f.tick(3s, true).usagePercent.value, 20);
        f.request.keepBaseline = false;
        f.request.totals.latest.render = {110, 300};
        QCOMPARE(f.record(4s).usagePercent.value, 45);
    }

    void historyIntel()
    {
        for (auto driver : {"i915", "xe"}) {
            IntelFixture f(driver);
            f.add(f.data());
            f.request.source = IntelSource::Apps;
            QVERIFY(!f.collector->sample(0, false, {}, f.request, true));
            f.request.source = IntelSource::Whole;
            if (f.driver == "xe") {
                f.installHelper();
                QVERIFY(!f.collector->sample(0, false, {}, f.request, true));
            } else {
                const auto s = f.record();
                QVERIFY(s.helperPath.isEmpty());
                QCOMPARE(s.source, IntelSource::Apps);
            }
            QCOMPARE(f.links, 0);
            QVERIFY(f.opens.isEmpty());
        }
        for (bool engine : {false, true}) {
            IntelFixture f;
            f.installHelper();
            if (!engine)
                QVERIFY(QDir(QFile::decodeName(f.dir + drm + "engine/vcs0")).removeRecursively());
            f.request.source = IntelSource::Whole;
            f.put(statusPath, "suspended");
            QCOMPARE(f.tick().state, S::Asleep);
            f.put(statusPath, "active");
            f.reads.clear();
            QVERIFY(f.record(1s).mayStart);
            QCOMPARE(f.reads, (QList<QByteArray>{statusPath, drm + "dev", "drm/renderD128/dev", statusPath}));
            f.reads.clear();
            f.opens.clear();
            f.request.totals = {1, true, {}, {{20, 100}, {10, 100}}};
            const auto s = f.record(2s);
            QCOMPARE(s.usagePercent.value, 20);
            QCOMPARE(s.videoPercent.state, engine ? V::Fresh : V::Absent);
            QCOMPARE(f.reads, QList<QByteArray>{statusPath});
            QVERIFY(f.opens.isEmpty());
            f.put(statusPath, "suspended");
            auto sleep = f.record(3s);
            QCOMPARE(sleep.state, S::Asleep);
            QCOMPARE(sleep.videoPercent.state, engine ? V::Fresh : V::Absent);
            QCOMPARE(sleep.usagePercent.value, 0);
            f.put(statusPath, "active");
            f.request.totals.latest.render = {50, 200};
            QCOMPARE(f.record(4s).usagePercent.value, 30);
            QCOMPARE(f.links, 0);
        }
        IntelFixture f;
        f.installHelper();
        f.add(f.data());
        f.request.source = IntelSource::Whole;
        QCOMPARE(f.record().state, S::Active); // First visit cancelled.
        QCOMPARE(f.links, 0);
        f.request.totals = {1, true, {}, {}};
        QCOMPARE(f.tick(1s, true).sharedUsed.value, 2048);
        f.record(3s);
        auto s = f.tick(4s, true);
        QCOMPARE(s.sharedUsed.state, V::Kept);
        QCOMPARE(s.sharedUsed.value, 2048);
        QCOMPARE(f.links, 1);
        f.record(12s);
        QCOMPARE(f.links, 1);
        QCOMPARE(f.tick(13s, true).sharedUsed.state, V::Fresh);
        QCOMPARE(f.links, 2);
    }

    void desktop()
    {
        Fixture f;
        QVERIFY(!f.collector->sample(-1));
        QVERIFY(!f.collector->sample(1));
        QVERIFY(f.opens.isEmpty());
        auto s = f.tick(1s);
        QCOMPARE(s.state, S::Active);
        QCOMPARE(s.driver, u"amdgpu"_s);
        QCOMPARE(s.time.boottime, 1s);
        QCOMPARE(s.usagePercent.value, 5);
        QCOMPARE(s.videoPercent.state, V::Fresh);
        QCOMPARE(s.videoPercent.value, 0);
        QCOMPARE(s.dedicatedTotal.value, 17095983104ULL);
        QCOMPARE(s.dedicatedUsed.value, 123456789);
        QCOMPARE(s.sharedUsed.value, 7654321);
        QCOMPARE(s.edge.value, 94);
        QCOMPARE(s.edge.severity, CpuTemperatureState::Normal);
        QCOMPARE(s.junction.value, 95);
        QCOMPARE(s.junction.severity, CpuTemperatureState::High);
        QCOMPARE(s.memory.value, 108);
        QCOMPARE(s.memory.severity, CpuTemperatureState::Critical);
        QCOMPARE(s.memory.limits.highCelsius, 93);
        QCOMPARE(s.memory.limits.source, CpuTemperatureLimitSource::Derived);
        QCOMPARE(s.powerUw.value, 17000000);
        QCOMPARE(s.limitUw.value, 304000000);
        QVERIFY(!s.defaultLimit);
        QCOMPARE(s.gpuHz.value, 2975000000ULL);
        QCOMPARE(s.memoryHz.value, 1234500000);
        QCOMPARE(s.fanRpm.state, V::Fresh);
        QCOMPARE(s.fanRpm.value, 0);
        QVERIFY(!f.opens.contains("gpu_metrics"));
        QCOMPARE(f.reads.first(), statusPath);
        QCOMPARE(f.reads.last(), cap);
        f.reads.clear();
        f.opens.clear();
        f.tick(3s);
        QCOMPARE(f.reads.size(), 12);
        QVERIFY(f.opens.isEmpty());
    }

    void binaryVideo_data()
    {
        QTest::addColumn<QByteArray>("data");
        QTest::addColumn<int>("expected");
        for (int v : {0, 50, 100, 101, 10000, 65535})
            QTest::newRow(qPrintable(QString::number(v))) << table(v) << (v > 100 ? -1 : v);
        auto bytes = table(50);
        QTest::newRow("short") << bytes.left(119) << -1;
        QTest::newRow("long") << (bytes + "x") << -1;
        for (int i : {0, 2, 3}) {
            auto bad = bytes;
            bad[i] = 9;
            QTest::newRow(qPrintable(QString::number(i) + u"-header"_s)) << bad << -1;
        }
    }
    void binaryVideo()
    {
        QFETCH(QByteArray, data);
        QFETCH(int, expected);
        Fixture f;
        f.rdna2();
        f.put("gpu_metrics", data);
        const auto s = f.tick();
        QCOMPARE(s.videoPercent.state, expected >= 0 ? V::Fresh : V::Failed);
        if (expected >= 0)
            QCOMPARE(s.videoPercent.value, quint64(expected));
        QVERIFY(f.reads.indexOf("gpu_metrics") >= 0);
        QVERIFY(f.reads.indexOf("gpu_metrics") < f.reads.indexOf(busy));
    }

    void whitelist()
    {
        Fixture f;
        f.remove(video);
        QCOMPARE(f.tick().videoPercent.state, V::Absent);
        QVERIFY(!f.opens.contains("gpu_metrics"));
        f.put(gc + "major", "10");
        f.put(gc + "minor", "3");
        for (int r : {0, 1, 2, 3, 4, 5, 6, 7}) {
            f.put(gc + "revision", QByteArray::number(r));
            f.reset();
            const bool known = r == 0 || r == 2 || r == 4 || r == 5;
            QCOMPARE(f.tick().videoPercent.state, known ? V::Fresh : V::Absent);
            QCOMPARE(f.opens.contains("gpu_metrics"), known);
        }
        f.put(video, "3");
        f.put(gc + "revision", "2");
        f.denied[video] = EACCES;
        f.reset();
        QCOMPARE(f.tick().videoPercent.failure.reason, GpuError::Denied);
        QVERIFY(!f.opens.contains("gpu_metrics"));
        f.denied.clear();
        QCOMPARE(f.tick().videoPercent.value, 3);
    }

    void integrated()
    {
        Fixture f;
        for (auto name : {"fan1_input", "freq8_input", "freq8_label", "temp5_label", "temp5_input",
                          "power1_average", "temp3_crit"})
            f.remove(hw + name);
        f.put(hw + "power1_input", "23000000");
        f.put(hw + "temp1_crit", "15000");
        const auto s = f.tick();
        QCOMPARE(s.fanRpm.state, V::Absent);
        QCOMPARE(s.memoryHz.state, V::Absent);
        QCOMPARE(s.junction.state, V::Absent);
        QCOMPARE(s.powerUw.value, 23000000);
        QCOMPARE(s.edge.limits, CpuTemperatureLimits{});
        QCOMPARE(s.memory.limits, CpuTemperatureLimits{});
        QCOMPARE(s.edge.severity, CpuTemperatureState::High);
        QCOMPARE(s.sharedUsed.value, 7654321);
        QCOMPARE(s.dedicatedUsed.value, 123456789);
    }

    void legacy()
    {
        Fixture f;
        f.remove("gpu_metrics");
        for (int i = 0; i < 5; ++i) {
            const auto s = f.tick(i * 60s, true);
            QCOMPARE(s.powerUw.state, V::Absent);
            QCOMPARE(s.limitUw.state, V::Absent);
            QCOMPARE(s.edge.value, 94);
        }
        for (const auto &name : f.opens)
            QVERIFY(!name.contains("power1_"));
    }

    void signedTemperatures()
    {
        Fixture f;
        f.put(hw + "temp3_input", "-5000");
        f.put(hw + "temp5_input", "-500");
        f.put(hw + "temp1_input", "-499");
        f.put(hw + "temp3_crit", "-1000");
        const auto s = f.tick();
        QCOMPARE(s.edge.state, V::Fresh);
        QCOMPARE(s.edge.value, -5);
        QCOMPARE(s.edge.limits, CpuTemperatureLimits{});
        QCOMPARE(s.junction.state, V::Fresh);
        QCOMPARE(s.junction.value, -1);
        QCOMPARE(s.memory.state, V::Fresh);
        QCOMPARE(s.memory.value, 0);
        for (auto bad : {"-2147483649", "2147483648", "-1x"}) {
            f.put(hw + "temp3_input", bad);
            QCOMPARE(f.tick().edge.failure.reason, GpuError::Invalid);
        }
        QCOMPARE(f.reads.count(hw + "temp3_crit"), 1);
    }

    void invalid()
    {
        Fixture f;
        for (auto bad : {"", " ", "-1", "2x", "101", "18446744073709551616"}) {
            f.put(video, bad);
            f.put(busy, bad);
            const auto s = f.tick();
            QCOMPARE(s.videoPercent.state, V::Failed);
            QCOMPARE(s.usagePercent.state, V::Failed);
        }
        f.put(busy, QByteArray(100, '1'));
        QCOMPARE(f.tick().usagePercent.failure.reason, GpuError::TooLong);
        f.put(busy, "100");
        QCOMPARE(f.tick().usagePercent.value, 100);
        f.errors[fan] = EOPNOTSUPP;
        QCOMPARE(f.tick().fanRpm.state, V::Absent);
        f.denied[hw + "temp5_crit"] = EACCES;
        f.reset();
        const auto s = f.tick();
        QCOMPARE(s.junction.limits, CpuTemperatureLimits{});
        QCOMPARE(s.edge.limits.criticalCelsius, 110);
        QCOMPARE(s.memory.limits.criticalCelsius, 108);
    }

    void persistentFailure()
    {
        Fixture f;
        f.put(busy, "40");
        f.put("power/control", "on"); // Isolate retries from the forced 120 s window.
        f.errors[fan] = EIO;
        for (int i = 0; i < 90; ++i) {
            f.put(busy, QByteArray::number(i + 10));
            const auto s = f.tick(i * 2s);
            QCOMPARE(s.fanRpm.failure.error, EIO);
            QCOMPARE(s.usagePercent.value, quint64(i + 10));
            QCOMPARE(s.usagePercent.at, i * 2s);
            QCOMPARE(s.generation, 1);
            QCOMPARE(s.memory.state, V::Fresh);
        }
        QCOMPARE(f.opens.count(fan), 90);
        QCOMPARE(f.opens.count(busy), 1);
        QCOMPARE(f.reads.count(hw + "name"), 1);
        QCOMPARE(f.reads.count("mem_info_vram_total"), 1);
        f.errors.clear();
        f.put(fan, "1234");
        QCOMPARE(f.tick(180s).fanRpm.value, 1234);
        f.errors[fan] = ENODEV;
        QCOMPARE(f.tick(182s).fanRpm.state, V::Failed);
        f.errors.clear();
        QCOMPARE(f.tick(184s).fanRpm.value, 1234);
        QCOMPARE(f.opens.count(busy), 1);
    }

    void powerLimit()
    {
        Fixture f;
        f.put(busy, "60");
        f.tick();
        f.put(cap, "210000000");
        QCOMPARE(f.tick(59999ms).limitUw.value, 304000000);
        QCOMPARE(f.reads.count(cap), 1);
        QCOMPARE(f.tick(60s).limitUw.value, 210000000);
        QCOMPARE(f.reads.count(cap), 2);
        f.put(hw + "power1_cap_default", "300000000");
        for (auto bad : {"\n", "0", "oops"}) {
            f.put(cap, bad);
            const auto s = f.tick(61s, true);
            QVERIFY(s.defaultLimit);
            QCOMPARE(s.limitUw.value, 300000000);
        }
        f.errors[cap] = EIO;
        f.put(hw + "power1_cap_default", "0");
        QCOMPARE(f.tick(121s).limitUw.state, V::Failed);
        f.errors.clear();
        f.put(cap, "99");
        QCOMPARE(f.tick(122s, true).limitUw.value, 99);
        f.remove(cap);
        f.remove(hw + "power1_cap_default");
        f.reset();
        QCOMPARE(f.tick().limitUw.state, V::Absent);
    }

    void metadataRecovery()
    {
        Fixture f;
        f.rdna2();
        f.denied[hw + "name"] = EACCES;
        f.errors[gc + "revision"] = EIO;
        auto s = f.tick();
        QCOMPARE(s.edge.failure.reason, GpuError::Denied);
        QCOMPARE(s.limitUw.failure.reason, GpuError::Denied);
        QCOMPARE(s.videoPercent.failure.error, EIO);
        QVERIFY(!f.opens.contains("gpu_metrics"));
        f.denied.clear();
        f.errors.clear();
        f.errors[hw + "temp3_label"] = EIO;
        s = f.tick(1s);
        QCOMPARE(s.videoPercent.value, 77);
        QCOMPARE(s.edge.failure.error, EIO);
        QCOMPARE(s.limitUw.value, 304000000);
        QCOMPARE(s.junction.value, 95);
        f.errors.clear();
        QCOMPARE(f.tick(2s).edge.value, 94);
        QCOMPARE(f.reads.count(hw + "temp5_label"), 1);
        QCOMPARE(f.reads.count(hw + "temp3_label"), 2);
        QCOMPARE(f.opens.count(hw + "name"), 2);
        QCOMPARE(f.reads.count(hw + "name"), 1); // First open denied.
    }

    void limitRetry()
    {
        Fixture f;
        const auto denied = hw + "temp3_crit", invalid = hw + "temp5_crit", transient = hw + "temp1_crit";
        f.denied[denied] = EACCES;
        f.put(invalid, "bad");
        f.errors[transient] = EIO;
        f.put(busy, "80");
        QCOMPARE(f.tick().memory.limits, CpuTemperatureLimits{});
        f.denied.clear();
        f.errors.clear();
        f.put(invalid, "105000");
        const auto next = f.tick(2s);
        QCOMPARE(next.memory.limits.criticalCelsius, 108);
        QCOMPARE(next.edge.limits, CpuTemperatureLimits{});
        QCOMPARE(next.junction.limits, CpuTemperatureLimits{});
        QCOMPARE(f.opens.count(denied), 1);
        QCOMPARE(f.opens.count(invalid), 1);
        const auto retry = f.tick(4s, true);
        QCOMPARE(retry.edge.limits.criticalCelsius, 110);
        QCOMPARE(retry.junction.limits.criticalCelsius, 105);
        QCOMPARE(f.opens.count(transient), 2);
    }

    void deniedMetrics()
    {
        Fixture f;
        f.remove("gpu_metrics");
        f.put("blocked/table", table(87));
        QCOMPARE(::symlink("blocked/table", (f.dir + "gpu_metrics").constData()), 0);
        const auto dir = f.dir + "blocked";
        QCOMPARE(::chmod(dir.constData(), 0), 0);
        const auto s = f.tick();
        QCOMPARE(::chmod(dir.constData(), 0700), 0);
        if (s.powerUw.state == V::Fresh && ::geteuid() == 0)
            QSKIP("Root bypasses directory search permissions");
        QCOMPARE(s.powerUw.failure.reason, GpuError::Denied);
        QCOMPARE(s.limitUw.failure.error, EACCES);
        QCOMPARE(s.videoPercent.state, V::Fresh);
        QCOMPARE(f.tick(2s).limitUw.value, 304000000);
    }

    void unresolvedVideo()
    {
        Fixture f;
        f.rdna2();
        f.remove("gpu_metrics");
        QCOMPARE(::symlink("gpu_metrics", (f.dir + "gpu_metrics").constData()), 0);
        for (auto t : {0s, 2s, 4s, 6s}) {
            const auto s = f.tick(t);
            QCOMPARE(s.state, S::Active);
            QCOMPARE(s.videoPercent.state, V::Failed);
            QCOMPARE(s.videoPercent.failure.error, ELOOP);
            QCOMPARE(s.videoPercent.failure.reason, s.powerUw.failure.reason);
        }
        QVERIFY(!f.opens.contains(cap));
        f.put(statusPath, "suspended");
        QCOMPARE(f.tick(8s).videoPercent.state, V::NoReading);
        f.remove("gpu_metrics");
        f.put("gpu_metrics", table(87));
        f.put(statusPath, "active");
        QCOMPARE(f.tick(10s).videoPercent.value, 87);
    }

    void replacedStatus()
    {
        for (bool asleep : {false, true}) {
            Fixture f;
            const auto first = f.tick();
            QVERIFY(QDir().rename(f.dir.chopped(1), f.dir.chopped(1) + ".old"));
            f.populate();
            f.put(statusPath, asleep ? "suspended" : "active");
            f.put(busy, "77");
            f.errors[statusPath] = ENODEV;
            f.onRead = [&](auto) { f.errors.clear(); };
            f.reads.clear();
            const auto s = f.tick(2s);
            QVERIFY(s.generation > first.generation);
            QCOMPARE(s.state, asleep ? S::Asleep : S::Active);
            QCOMPARE(s.failure.reason, GpuError::None);
            QCOMPARE(s.usagePercent.value, asleep ? 0 : 77);
            QCOMPARE(f.reads.count(statusPath), 2);
            if (asleep)
                QCOMPARE(f.reads.size(), 2);
        }
    }

    void unchangedSleepStatus()
    {
        Fixture f;
        f.put(statusPath, "suspended");
        QCOMPARE(f.tick().state, S::Asleep);
        f.remove("driver");
        QCOMPARE(f.tick(2s).state, S::Gone);
        QCOMPARE(f.reads.count(statusPath), 2);
        QCOMPARE(f.reads.size(), 2);
    }

    void hwmonOnly()
    {
        Fixture f;
        const auto first = f.tick();
        QVERIFY(QDir().rename(f.dir + "hwmon/hwmon8", f.dir + "hwmon/hwmon9"));
        f.put("hwmon/hwmon9/fan1_input", "222");
        const auto s = f.tick(1s, true);
        QCOMPARE(s.generation, first.generation);
        QCOMPARE(s.fanRpm.value, 222);
        QCOMPARE(f.opens.count(busy), 1);
    }

    void powerRefreshInQuiet()
    {
        Fixture f;
        f.put(busy, "80");
        for (int t = 0; t < 54; t += 2)
            f.tick(t * 1s);
        f.put(busy, "3");
        for (int t : {54, 56, 58})
            f.tick(t * 1s);
        f.put(cap, "0");
        const auto held = f.tick(60s);
        QCOMPARE(held.state, S::Quiet);
        QCOMPARE(held.limitUw.state, V::Kept);
        QCOMPARE(held.limitUw.at, 0s);
        QCOMPARE(f.reads.count(cap), 1);
        const auto renewed = f.tick(66s);
        QCOMPARE(renewed.limitUw.state, V::Failed);
        QCOMPARE(renewed.usagePercent.state, V::Fresh);
        QCOMPARE(f.reads.count(cap), 2);
    }

    void cancelRecheck()
    {
        Fixture f;
        const auto *previous = f.collector->sample(0);
        f.reads.clear();
        std::stop_source stop;
        f.errors[busy] = EBUSY;
        f.onRead = [&](auto name) {
            if (name == statusPath && f.reads.count(statusPath) == 2)
                stop.request_stop();
        };
        f.now = 60s;
        QVERIFY(!f.collector->sample(0, false, stop.get_token()));
        QCOMPARE(previous->usagePercent.value, 5);
        f.errors.clear();
        f.onRead = {};
        f.tick(61s);
        QCOMPARE(f.reads.count(cap), 2);
    }

    void slowRead()
    {
        Fixture f;
        f.remove("gpu_metrics");
        std::stop_source stop;
        f.onRead = [&](auto name) {
            if (name == busy) {
                stop.request_stop();
                f.now += 5s; // Model time in a non-interruptible driver read.
            }
        };
        QVERIFY(!f.collector->sample(0, false, stop.get_token()));
        QCOMPARE(f.now, 5s);
        QVERIFY(f.reads.contains(fan));
        QVERIFY(!f.opens.contains(cap));
    }

    void identity()
    {
        Fixture f;
        auto first = f.tick();
        QVERIFY(QDir().rename(f.dir + "drm/card7", f.dir + "drm/card9"));
        QVERIFY(QDir().rename(f.dir + "hwmon/hwmon8", f.dir + "hwmon/hwmon2"));
        f.put("hwmon/hwmon2/fan1_input", "99");
        const auto renumbered = f.tick(1s, true);
        QCOMPARE(renumbered.fanRpm.value, 99);
        QVERIFY(renumbered.generation > first.generation);
        // Keep the old directories alive while creating both replacements.
        QVERIFY(QDir().rename(f.dir.chopped(1), f.dir.chopped(1) + ".old"));
        f.populate();
        f.put(busy, "79");
        const auto replacement = f.tick(2s, true);
        QCOMPARE(replacement.usagePercent.value, 79);
        QVERIFY(replacement.generation > renumbered.generation);
        QVERIFY(QDir().rename(f.dir + "drm/card7", f.dir + "oldcard"));
        f.put(display, "connected");
        const auto node = f.tick(3s, true);
        QVERIFY(node.generation > replacement.generation);
        f.remove("driver");
        f.put(statusPath, "suspended");
        QCOMPARE(f.tick(4s).state, S::Gone);
        QCOMPARE(::symlink("../../drivers/nouveau", (f.dir + "driver").constData()), 0);
        f.put(statusPath, "active");
        QCOMPARE(f.tick(5s).state, S::Gone);
        f.remove("driver");
        QCOMPARE(::symlink("../../drivers/amdgpu", (f.dir + "driver").constData()), 0);
        QCOMPARE(f.tick(6s).state, S::Active);
        f.errors[busy] = ENODEV;
        QCOMPARE(f.tick(7s).usagePercent.state, V::Failed);
        QVERIFY(QDir().rename(f.dir.chopped(1), f.dir.chopped(1) + ".gone"));
        QCOMPARE(f.tick(8s).state, S::Gone);
        QVERIFY(f.handles.isEmpty());
    }

    void otherDrivers()
    {
        Fixture f;
        f.reset({card(u"i915"_s), card(u"xe"_s), card(u"nvidia"_s), card(u"nouveau"_s),
                 card(u"amdgpu"_s, {}), card(u"xe"_s, {})});
        for (int i = 2; i < 6; ++i) {
            auto s = f.tick(0s, true, i);
            QCOMPARE(s.index, i);
            QCOMPARE(s.state, S::Unsupported);
        }
        QVERIFY(f.opens.isEmpty());
        // Step 4a verifies the binding. This fixture is bound to amdgpu.
        for (int i : {0, 1}) {
            f.put(statusPath, "suspended");
            QCOMPARE(f.tick(0s, true, i).state, S::Gone);
            f.put(statusPath, "active");
            for (int j = 1; j < 70; ++j)
                QCOMPARE(f.tick(j * 2s, false, i).state, S::Gone);
        }
        QCOMPARE(f.opens, QList<QByteArray>(140, statusPath));
        QCOMPARE(f.reads, f.opens);
    }

    void intelScan()
    {
        IntelFixture f;
        f.add(f.data());
        for (auto fd : {"4", "5", "6", "7", "8"})
            f.add(f.data(0, atoi(fd)), "42", fd);
        f.link("42", "4", "card8", "/dev/full");
        f.link("42", "5", "renderD12x");
        QFile regular(QFile::decodeName(f.proc + "renderD9"));
        QVERIFY(regular.open(QIODevice::WriteOnly));
        f.link("42", "6", "renderD9", {});
        f.link("42", "7", "card7", "/dev/zero");
        f.link("42", "8", "other");
        f.add(f.data().replace("i915", "amdgpu"), "42", "9");
        f.add(f.data().replace("01:00", "02:00"), "42", "10");
        auto s = f.tick();
        QCOMPARE(s.sharedUsed.value, 4096);
        QCOMPARE(s.usagePercent.state, V::NoReading);
        QCOMPARE(s.videoPercent.state, V::NoReading);
        QCOMPARE(s.videoEngines, 2);
        QCOMPARE(s.gpuHz.state, V::Fresh);
        QCOMPARE(s.gpuHz.value, 0);
        for (auto fd : {"4", "5", "6", "8"})
            QVERIFY(!f.opens.contains(QByteArray("fdinfo/") + fd));
        f.link("42", "8");
        QCOMPARE(f.tick(2s).sharedUsed.value, 6144);
        f.errors["fdinfo/8"] = ENOENT;
        QCOMPARE(f.tick(4s).sharedUsed.value, 4096);
        f.denied["fdinfo/3"] = EACCES;
        s = f.tick(6s);
        QCOMPARE(s.usagePercent.state, V::NoReading);
        QCOMPARE(s.sharedUsed.state, V::NoReading);
        f.add(f.data(100), "88");
        f.add(f.data(100), "99", "11");
        QCOMPARE(f.tick(8s).sharedUsed.value, 4096);
        f.denied.clear();
        f.errors.clear();
        f.add(f.data().chopped(1), "42", "7");
        QCOMPARE(f.tick(10s).usagePercent.state, V::NoReading);
        f.add(f.data() + QByteArray(20000, 'x') + "\n", "42", "7");
        QCOMPARE(f.tick(12s).sharedUsed.state, V::NoReading);
    }

    void intelIdleVideo()
    {
        IntelFixture f;
        f.put(drm + "engine/vcs1/test", "");
        f.put(drm + "engine/vcs1-extra/test", "");
        f.put(drm + "engine/vcs2", "not a directory");
        auto s = f.tick();
        QCOMPARE(s.state, S::Active);
        QCOMPARE(s.videoPercent.state, V::Fresh);
        QCOMPARE(s.videoPercent.value, 0);
        QCOMPARE(s.videoEngines, 2);
        f.put(statusPath, "suspended");
        for (auto t : {2s, 4s}) {
            s = f.tick(t);
            QCOMPARE(s.state, S::Asleep);
            QCOMPARE(s.videoPercent.state, V::Fresh);
            QCOMPARE(s.videoPercent.value, 0);
            QCOMPARE(s.videoPercent.at, t);
            QCOMPARE(s.videoEngines, 2);
        }
        QCOMPARE(f.links, 0);
    }

    void intelLostOwner()
    {
        IntelFixture f;
        f.add(f.data());
        f.add(f.data(100, 11), "43", "4");
        QCOMPARE(f.tick().sharedUsed.value, 4096);
        f.denied["fdinfo/4"] = EACCES;
        f.add(f.data(200, 10, 400));
        auto s = f.tick(2s);
        for (const auto &value : {s.usagePercent, s.videoPercent, s.sharedUsed})
            QCOMPARE(value.state, V::NoReading);
        for (int i : {2, 3, 4}) {
            f.add(f.data(200 + (i - 1) * 600, 10, i * 400));
            s = f.tick(i * 2s);
            for (const auto &value : {s.usagePercent, s.videoPercent, s.sharedUsed})
                QCOMPARE(value.state, V::Fresh);
            QCOMPARE(s.usagePercent.value, 30);
            QCOMPARE(s.videoPercent.value, 10);
            QCOMPARE(s.sharedUsed.value, 2048);
        }
        // Same ID is below the new-client threshold. Only count its memory
        // on return, then measure its next delta normally.
        f.denied.clear();
        f.add(f.data(1200, 11, 2000), "43", "4");
        s = f.tick(10s);
        QCOMPARE(s.usagePercent.state, V::Fresh);
        QCOMPARE(s.usagePercent.value, 0);
        QCOMPARE(s.videoPercent.state, V::Fresh);
        QCOMPARE(s.videoPercent.value, 0);
        QCOMPARE(s.sharedUsed.value, 4096);
        f.add(f.data(2000, 11, 3000), "43", "4");
        s = f.tick(12s);
        QCOMPARE(s.usagePercent.value, 40);
        QCOMPARE(s.videoPercent.value, 25);

        // Another readable owner prevents even the initial gap.
        f.add(f.data(2000, 11, 3000), "44", "5");
        f.tick(14s);
        f.denied["fdinfo/4"] = EACCES;
        f.add(f.data(2400, 11, 3000), "44", "5");
        s = f.tick(16s);
        QCOMPARE(s.usagePercent.value, 20);
        QCOMPARE(s.sharedUsed.value, 4096);
    }

    void intelBackwardWithPeer()
    {
        IntelFixture f;
        f.add(f.data(1000, 10, 1000));
        f.add(f.data(0, 11), "43");
        f.tick();
        f.add(f.data(900, 10, 800));
        f.add(f.data(600, 11, 1000), "43");
        auto s = f.tick(2s);
        QCOMPARE(s.usagePercent.state, V::Fresh);
        QCOMPARE(s.usagePercent.value, 30);
        QCOMPARE(s.videoPercent.state, V::Fresh);
        QCOMPARE(s.videoPercent.value, 25);
        QCOMPARE(s.sharedUsed.value, 4096);
        // Recover over four seconds for client 10, two for client 11.
        f.add(f.data(1800, 10, 2600));
        f.add(f.data(800, 11, 1400), "43");
        s = f.tick(4s);
        QCOMPARE(s.usagePercent.value, 30);
        QCOMPARE(s.videoPercent.value, 30);
    }

    void intelStalledXeWithPeer()
    {
        IntelFixture f("xe");
        f.add(f.cycles(10, 100));
        f.add(f.cycles(0, 100, 11), "43");
        f.tick();
        f.add(f.cycles(25, 100));
        f.add(f.cycles(30, 200, 11), "43");
        auto s = f.tick(2s);
        QCOMPARE(s.usagePercent.state, V::Fresh);
        QCOMPARE(s.usagePercent.value, 30);
        QCOMPARE(s.videoPercent.state, V::Fresh);
        QCOMPARE(s.videoPercent.value, 50);
        f.add(f.cycles(50, 300));
        f.add(f.cycles(40, 300, 11), "43");
        s = f.tick(4s);
        QCOMPARE(s.usagePercent.value, 30); // 40/200 plus 10/100
        QCOMPARE(s.videoPercent.value, 100);
    }

    void intelShared()
    {
        IntelFixture f;
        f.add(f.data());
        f.add(f.data(), "55");
        f.add(f.data(), "55", "4");
        QCOMPARE(f.tick().sharedUsed.value, 2048);
        f.drop();
        f.add(f.data(800), "55");
        f.add(f.data(800), "55", "4");
        QCOMPARE(f.tick(2s).usagePercent.value, 40);
        f.drop("55");
        f.drop("55","4");
        f.add(f.data(1200), "66");
        QCOMPARE(f.tick(4s).usagePercent.value, 20);
        f.drop("66");
        auto s = f.tick(6s);
        QCOMPARE(s.usagePercent.state, V::Fresh);
        QCOMPARE(s.usagePercent.value, 0);
        QCOMPARE(s.videoPercent.state, V::Fresh);
        QCOMPARE(s.sharedUsed.state, V::Fresh);
        f.add(f.data(1000));
        f.drop(); // Entire lifetime between walks.
        QCOMPARE(f.tick(8s).usagePercent.value, 0);
    }

    void intelNew()
    {
        IntelFixture f;
        f.add(f.data());
        f.tick();
        f.add(f.data(1400, 11), "43");
        QCOMPARE(f.tick(2s).usagePercent.value, 70);
        f.drop("43");
        f.tick(4s);
        f.add(f.data(1000, 11), "44");
        f.add(f.data(700, 9), "45");
        f.add(f.data(99999, 12), "46");
        auto s = f.tick(6s);
        QCOMPARE(s.usagePercent.state, V::Fresh);
        QCOMPARE(s.usagePercent.value, 0);
        f.add(f.data(100999, 12), "46");
        QCOMPARE(f.tick(8s).usagePercent.value, 50);
    }

    void intelDeltas()
    {
        IntelFixture f;
        f.add(f.data(100));
        f.tick();
        auto s = f.tick(2s);
        QCOMPARE(s.usagePercent.state, V::Fresh);
        QCOMPARE(s.usagePercent.value, 0);
        f.add(f.data(1100, 10, 2000));
        s = f.tick(4s);
        QCOMPARE(s.usagePercent.value, 50);
        QCOMPARE(s.videoPercent.value, 50);
        f.add(f.data(900, 10, 6000));
        s = f.tick(6s);
        QCOMPARE(s.usagePercent.state, V::NoReading);
        QCOMPARE(s.videoPercent.value, 100);
        f.add(f.data(2100));
        QCOMPARE(f.tick(8s).usagePercent.value, 25);
        f.add(f.data(6000));
        QCOMPARE(f.tick(10s).usagePercent.state, V::NoReading);
        QCOMPARE(f.tick(12s).usagePercent.state, V::NoReading);
        f.add(f.data(6200));
        QCOMPARE(f.tick(14s).usagePercent.value, 10);
        f.add(f.data(0, 15, 0, 1), "88");
        QCOMPARE(f.tick(16s).videoPercent.state, V::NoReading);
    }

    void intelFields()
    {
        IntelFixture f;
        f.add(f.data() + "drm-engine-compute: 0 ns\ndrm-engine-capacity-compute: 2\n");
        f.tick();
        f.add(f.data(1200) + "drm-engine-compute: 3000000000 ns\ndrm-engine-capacity-compute: 2\n");
        QCOMPARE(f.tick(2s).usagePercent.value, 100);
        f.add(f.data().replace("0 ns", "12 us"));
        QCOMPARE(f.tick(4s).usagePercent.state, V::NoReading);
        auto t = 4s;
        for (auto value : {"18446744073709551615 MiB", "18446744073709551616", "12 GB", "-1", ""}) {
            f.add(f.data().replace("2 KiB", value));
            QCOMPARE(f.tick(t += 2s).sharedUsed.state, V::NoReading);
        }
        f.add(f.data().replace("2 KiB", "18446744073709551615"));
        f.add(f.data(0, 11), "43");
        QCOMPARE(f.tick(t += 2s).sharedUsed.state, V::NoReading);
        f.drop("43");
        f.add(f.header() + "drm-engine-render: 0 ns\n");
        const auto s = f.tick(t += 2s);
        QCOMPARE(s.sharedUsed.state, V::NoReading);
        QCOMPARE(s.videoPercent.state, V::NoReading);
    }

    void clockFallback()
    {
        for (bool legacy : {false, true}) {
            IntelFixture f;
            if (legacy)
                QVERIFY(QDir(QFile::decodeName(f.dir + drm + "gt")).removeRecursively());
            auto actual = legacy ? drm + "gt_act_freq_mhz" : f.freq;
            auto requested = legacy ? drm + "gt_cur_freq_mhz" : drm + "gt/gt0/rps_cur_freq_mhz";
            f.put(actual, "900");
            f.put(drm + "gt_cur_freq_mhz", "1400");
            f.put(requested, "550");
            QCOMPARE(f.tick().gpuHz.value, 900000000);
            QVERIFY(!f.opens.contains(requested));
            f.put(actual, "0");
            auto s = f.tick(500ms);
            QCOMPARE(s.state, S::Quiet);
            QCOMPARE(s.gpuHz.state, V::Fresh);
            QCOMPARE(s.gpuHz.value, 550000000);
            f.put(requested, "0");
            QCOMPARE(f.tick(1s).gpuHz.value, 0);
            f.errors[requested] = EACCES;
            QCOMPARE(f.tick(1500ms).gpuHz.state, V::Fresh);
            f.denied[requested] = EACCES;
            QCOMPARE(f.tick(2s).gpuHz.value, 0);
            f.errors[actual] = EIO;
            QCOMPARE(f.tick(2500ms).gpuHz.state, V::Failed);
        }
        IntelFixture x("xe");
        const QByteArray actual = "tile0/gt1/freq0/act_freq";
        const QByteArray requested = "tile0/gt1/freq0/cur_freq";
        x.put(actual, "0");
        x.put(requested, "550");
        QCOMPARE(x.tick().gpuHz.value, 550000000);
        x.onRead = [&](const QByteArray &name) {
            if (name == actual)
                x.put(statusPath, "suspended");
        };
        QCOMPARE(x.tick(2s).state, S::Asleep);
        QCOMPARE(x.reads.count(requested), 1);
    }

    void delayedFirstLine()
    {
        IntelFixture f;
        f.installHelper();
        QVERIFY(f.tick().mayStart);
        auto &t = f.request.totals;
        t.start = 1;
        QCOMPARE(f.tick(500ms).state, S::Active);
        f.put(statusPath, "suspended");
        QCOMPARE(f.tick(1s).state, S::Asleep);
        f.put(statusPath, "active");
        QCOMPARE(f.tick(1500ms).usagePercent.state, V::NoReading);
        t.received = true;
        t.latest = t.first = {{850, 1000}, {200, 1000}};
        QCOMPARE(f.tick(2s).state, S::Quiet);
        t.latest.render = {860, 1100};
        QCOMPARE(f.tick(2500ms).usagePercent.value, 10);
    }

    void wholeTiming()
    {
        for (int ms : {500, 1000, 2000, 5000}) {
            IntelFixture f;
            f.installHelper();
            auto s = f.tick();
            QCOMPARE(s.source, IntelSource::Whole);
            QVERIFY(s.mayStart);
            QCOMPARE(s.usagePercent.state, V::NoReading);
            auto &t = f.request.totals;
            t.start = 1;
            t.received = true;
            t.first = {{100, 900}, {200, 900}};
            for (int i = 1; i <= 10; ++i) {
                const quint64 delta = i * ms / 1000 * 1000;
                t.latest = {{100 + delta * 3 / 10, 900 + delta}, {200 + delta / 2, 900 + delta}};
                s = f.tick(milliseconds(ms * i));
                QCOMPARE(s.spacingMs, 1000);
                QCOMPARE(s.state, ms == 500 && i % 2 ? S::Quiet : S::Active);
                if (s.state == S::Active) {
                    QCOMPARE(s.usagePercent.value, 30);
                    QCOMPARE(s.videoPercent.value, 50);
                }
            }
            const auto end = milliseconds(10 * ms);
            f.put(statusPath, "suspended");
            t.latest.render.value += 999;
            t.latest.render.base += 1000;
            QCOMPARE(f.tick(end + 1s).state, S::Asleep);
            f.put(statusPath, "active");
            t.latest.render.value += 100;
            t.latest.render.base += 1000;
            QCOMPARE(f.tick(end + 2s).usagePercent.value, 10);
            t = {2, true, {}, {{50, 100}, {4, 100}}};
            QCOMPARE(f.tick(end + 2500ms).usagePercent.value, 50);
            f.suspend += 60s;
            t.latest.render = {100, 200};
            s = f.tick(end + 3s);
            QVERIFY(s.crossedSuspend);
            QCOMPARE(s.state, S::Quiet);
            t.latest.render = {125, 300};
            QCOMPARE(f.tick(end + 8s).usagePercent.value, 25);
            t = {3, true, {}, {{UINT64_MAX / 2, UINT64_MAX}, {UINT64_MAX, 10}}};
            s = f.tick(end + 9s);
            QCOMPARE(s.usagePercent.value, 50);
            QCOMPARE(s.videoPercent.value, 100);
        }
    }

    void wholeMemory()
    {
        for (bool memory : {false, true}) {
            IntelFixture f;
            f.installHelper();
            f.add(memory ? f.data() : f.header());
            QCOMPARE(f.tick().state, S::Active);
            auto &t = f.request.totals;
            t = {1, true, {}, {}};
            for (int i = 1; i < 20; ++i)
                QCOMPARE(f.tick(500ms * i, i == 7).state, S::Quiet); // Interval change.
            QCOMPARE(f.links, 1);
            f.tick(10s);
            QCOMPARE(f.links, 2);
            t = {}; // Returning to this card after stopping the previous run.
            f.tick(11s, true);
            QCOMPARE(f.links, 2);
            f.tick(11700ms);
            t = {2, true, {}, {}};
            QCOMPARE(f.links, 3);
            f.put(statusPath, "suspended");
            f.tick(14s);
            QCOMPARE(f.links, 3);
            f.put(statusPath, "active");
            auto s = f.tick(14500ms);
            QCOMPARE(s.state, S::Quiet);
            QCOMPARE(f.links, 4);
            t.latest.render = {5, 10};
            s = f.tick(15s);
            QCOMPARE(s.usagePercent.value, 50);
            QCOMPARE(s.sharedUsed.state, memory ? V::Kept : V::NoReading);
            if (memory)
                QCOMPARE(s.sharedUsed.value, 2048);
            f.request.source = IntelSource::Apps;
            s = f.tick(17s);
            QCOMPARE(s.state, memory ? S::Active : S::Unsupported);
            QCOMPARE(s.usagePercent.state, V::NoReading);
            if (memory) {
                f.add(f.data(1000));
                QCOMPARE(f.tick(19s).usagePercent.value, 50);
            }
        }
    }

    void wholeXe()
    {
        IntelFixture f("xe");
        f.installHelper();
        f.put(f.delay, "5000");
        f.add(f.cycles(1, 100));
        QCOMPARE(f.tick().source, IntelSource::Apps);
        f.request.source = IntelSource::Whole;
        auto s = f.tick(1s);
        QVERIFY(s.mayStart);
        QCOMPARE(s.state, S::Quiet);
        auto &t = f.request.totals;
        t = {1, true, {}, {}};
        s = f.tick(1500ms);
        QCOMPARE(s.gpuHz.state, V::Fresh);
        QCOMPARE(f.links, 1);
        t.latest = {{20,100},{50,100}};
        QCOMPARE(f.tick(2s).usagePercent.value, 20);
        t.latest.render = {120,300};
        s = f.tick(4s);
        QCOMPARE(s.usagePercent.value, 50);
        QCOMPARE(s.videoPercent.state, V::NoReading);
        t.latest.render = {220,800};
        QCOMPARE(f.tick(9s).usagePercent.value, 20);
        f.request = {IntelSource::Apps, {}};
        QCOMPARE(f.tick(15s).state, S::Quiet);
        QCOMPARE(f.tick(15300ms).state, S::Active);
    }

    void startStatus()
    {
        IntelFixture f;
        f.installHelper();
        f.onRead = [&](QByteArray name) {
            if (name == f.freq)
                f.put(statusPath, "suspended");
        };
        QVERIFY(!f.tick().mayStart);
        QVERIFY(!f.tick(1s).mayStart);
        f.onRead = {};
        f.put(statusPath, "unsupported");
        QVERIFY(f.tick(2s).mayStart);
        f.remove(statusPath);
        f.reset({card(u"i915"_s)});
        QVERIFY(f.tick(3s).mayStart);
    }

    void intelTiming()
    {
        for (int ms : {500, 1000, 2000, 5000}) {
            IntelFixture f;
            f.add(f.data());
            f.tick();
            auto last = 0ms;
            for (int i = 1; i <= 12; ++i) {
                const auto time = milliseconds(i * ms + (i % 2 ? -50 : 50));
                const bool due = i % std::max(1, 2000 / ms) == 0;
                f.add(f.data(time.count() / 2));
                const auto s = f.tick(time, i == 3);
                QCOMPARE(s.spacingMs, 2000);
                QCOMPARE(s.state, due ? S::Active : S::Quiet);
                if (due) {
                    QCOMPARE(s.usagePercent.value, 50);
                    last = time;
                } else {
                    QCOMPARE(s.sharedUsed.at, last);
                    QCOMPARE(s.sharedUsed.state, V::Kept);
                }
            }
            QCOMPARE(f.tick(last + 3s, true).usagePercent.state, V::Fresh);
            QCOMPARE(f.tick(last + 33s, true).usagePercent.state, V::NoReading);
            f.suspend += 30s;
            auto s = f.tick(last + 35s);
            QVERIFY(s.crossedSuspend);
            QCOMPARE(s.usagePercent.state, V::NoReading);
        }
    }

    void intelSleep()
    {
        for (int delay : {200, 1000, 10000}) {
            IntelFixture f;
            f.put(f.delay, QByteArray::number(delay));
            f.add(f.data());
            f.tick();
            const auto sleep = 2s + milliseconds(delay);
            f.put(statusPath, "suspended");
            f.put(f.active, "1800");
            f.add(f.data(800));
            auto s = f.tick(sleep);
            QCOMPARE(s.state, S::Asleep);
            QCOMPARE(s.usagePercent.value, 0);
            QCOMPARE(s.gpuHz.state, V::NoReading);
            QCOMPARE(f.reads.count("fdinfo/3"), 2);
            f.tick(sleep + 2s);
            QCOMPARE(f.reads.count("fdinfo/3"), 2);
            f.put(statusPath, "active");
            s = f.tick(sleep + 2010ms, true);
            QCOMPARE(s.state, S::Quiet);
            QCOMPARE(s.usagePercent.state, V::Kept);
            QCOMPARE(s.usagePercent.value, 0);
            f.add(f.data(900));
            QCOMPARE(f.tick(sleep + 2500ms).usagePercent.value, 20);
            f.put(statusPath, "suspended");
            f.add(f.data(1200));
            f.put(f.active, "2200");
            f.tick(sleep + 3s); // Changed and not yet due.
            f.put(statusPath, "active");
            f.add(f.data(1400));
            QCOMPARE(f.tick(sleep + 4500ms).usagePercent.value, 25);
            for (auto status : {"suspending", "resuming"}) {
                f.put(statusPath, status);
                f.reads.clear();
                QCOMPARE(f.tick(sleep + 5s).state, S::Asleep);
                QCOMPARE(f.reads, QList<QByteArray>{statusPath});
            }
            f.put(statusPath, "suspended");
            f.errors[f.active] = EIO;
            f.tick(sleep + 6s);
            f.put(statusPath, "active");
            QCOMPARE(f.tick(sleep + 7s).usagePercent.state, V::NoReading);
        }
    }

    void intelXe()
    {
        IntelFixture f("xe");
        f.add(f.cycles(0, 100));
        auto s = f.tick();
        QCOMPARE(s.sharedUsed.value, 1048578);
        QCOMPARE(s.gpuHz.value, 1250000000);
        QCOMPARE(s.usagePercent.state, V::NoReading);
        f.add(f.cycles(10, 100));
        QCOMPARE(f.tick(2s).usagePercent.state, V::NoReading);
        f.add(f.cycles(50, 200));
        f.add(f.cycles(25, 200, 11).replace("drm-cycles-vcs: 200", "drm-cycles-vcs: 0"), "43");
        s = f.tick(4s);
        QCOMPARE(s.usagePercent.value, 75);
        QCOMPARE(s.videoPercent.value, 50);
        f.drop();
        f.drop("43");
        QCOMPARE(f.tick(6s).usagePercent.value, 0);
        f.add(f.cycles(0, 400, 12));
        QCOMPARE(f.tick(8s).usagePercent.state, V::NoReading);
        f.add(f.cycles(20, 500, 12));
        QCOMPARE(f.tick(10s).usagePercent.value, 20);
        f.put(statusPath, "suspended");
        QCOMPARE(f.tick(11s).state, S::Asleep);
        f.put(statusPath, "active");
        QCOMPARE(f.tick(12s).usagePercent.state, V::NoReading);
    }

    void intelWindows()
    {
        for (int delay : {1000, 5000, 10000, -1, -2, -3, -4, -5}) {
            IntelFixture f("xe");
            f.put(f.delay, QByteArray::number(delay < -1 ? 5000 : delay));
            if (delay == -2) f.put("power/control", "on");
            if (delay == -3) f.errors[f.delay] = EACCES;
            if (delay == -4) f.put(statusPath, "unsupported");
            if (delay == -5) f.remove(statusPath);
            f.add(f.cycles(0, 0));
            auto s = f.tick();
            const auto spacing = milliseconds(delay == 5000 ? 6300 : delay == 10000 ? 12550 : 2000);
            QCOMPARE(s.spacingMs, spacing.count());
            f.reads.clear();
            const auto due = spacing == 2000ms ? 1700ms : spacing;
            QCOMPARE(f.tick(due - 1ms, true).state, S::Quiet);
            if (delay != -5)
                QCOMPARE(f.reads, QList<QByteArray>{statusPath});
            f.add(f.cycles(25, 100));
            QCOMPARE(f.tick(due, true).usagePercent.value, 25);
        }
    }

    void intelInterruptedXe()
    {
        for (int mode : {0, 1, 2}) {
            IntelFixture f("xe");
            f.put(f.delay, "5000");
            f.add(f.cycles(0, 0));
            f.add(f.cycles(0, 0, 11), "43");
            std::stop_source source;
            int reads = 0;
            f.onRead = [&](const auto &name) {
                if (name == "fdinfo/3" && ++reads == (mode == 2 ? 2 : 1)) {
                    f.now += 100ms;
                    if (!mode)
                        source.request_stop();
                    else
                        f.put(statusPath, "suspended");
                }
            };
            auto s = f.collector->sample(0, true, source.get_token());
            if (!mode)
                QVERIFY(!s);
            else
                QCOMPARE(s->state, S::Asleep);
            QCOMPARE(reads, mode == 2 ? 2 : 1);
            QVERIFY(!f.reads.contains("tile0/gt1/freq0/act_freq"));
            f.put(statusPath, "active");
            f.onRead = {};
            QCOMPARE(f.tick(6399ms, true).state, S::Quiet);
            QCOMPARE(f.tick(6400ms).usagePercent.state, V::NoReading);
        }
    }

    void intelCancel()
    {
        IntelFixture f;
        f.add(f.data());
        for (int i = 4; i < 2052; ++i)
            f.link("42", QByteArray::number(i), "other");
        f.tick();
        QCOMPARE(f.links, 2049);
        f.add(f.data(750));
        f.now = 2s;
        for (int n : {1, 2, 3, 511, 1024, 2049}) {
            f.links = 0;
            std::stop_source source;
            f.onLink = [&] { if (f.links == n) source.request_stop(); };
            QVERIFY(!f.collector->sample(0, false, source.get_token()));
            QCOMPARE(f.links, n);
        }
        f.onLink = {};
        f.add(f.data(1000));
        QCOMPARE(f.tick(4s).usagePercent.value, 25);
    }

    void intelUnsupported()
    {
        for (auto name : {"i915", "xe"}) {
            IntelFixture f(name);
            f.add(f.header());
            QCOMPARE(f.tick().state, S::Unsupported);
            QCOMPARE(f.tick(500ms).state, S::Unsupported);
            f.put(statusPath, "suspended");
            QCOMPARE(f.tick(1s).state, S::Unsupported);
            f.put(statusPath, "active");
            f.drop();
            QCOMPARE(f.tick(2s).state, S::Unsupported);
            f.add(f.driver == "xe" ? f.cycles(0, 0) : f.data());
            QCOMPARE(f.tick(4s).state, S::Active);
            f.put(statusPath, "error");
            QCOMPARE(f.tick(5s).state, S::Unavailable);
            f.put(statusPath, "active");
            QCOMPARE(f.tick(6s).usagePercent.state, V::NoReading);
            f.put(statusPath, "suspended");
            auto s = f.tick(7s);
            QCOMPARE(s.state, S::Asleep);
            f.remove("driver");
            auto gone = f.tick(8s);
            QCOMPARE(gone.state, S::Gone);
            QVERIFY(gone.generation > s.generation);
        }
    }

    void intelCards()
    {
        IntelFixture a, b;
        QVERIFY(QFile::link(QFile::decodeName(b.dir),a.paths.path(u"sys/bus/pci/devices/0000:02:00.0"_s)));
        b.put("drm/renderD128/dev", "1:7");
        auto other = [&](int busy) {
            a.add(a.data(busy).replace("01:00", "02:00"), "43");
            a.link("43","3","renderD129","/dev/full");
        };
        GpuCollector cards(a.paths,{card(u"i915"_s),card(u"i915"_s,u"0000:02:00.0"_s)},
                           [&] { return CpuSampleTime{a.now,a.now}; });
        a.add(a.data(100));
        other(1000);
        for (int i : {0, 1})
            QCOMPARE(cards.sample(i, true)->usagePercent.state,V::NoReading);
        a.now = 2s;
        a.add(a.data(500));
        other(2000);
        QCOMPARE(cards.sample(0,true)->usagePercent.value,20);
        QCOMPARE(cards.sample(1,true)->usagePercent.value,50);
        a.now = 4s;
        QVERIFY(QDir().rename(QFile::decodeName(a.dir + "drm/renderD128"),QFile::decodeName(a.dir + "old")));
        a.put("drm/renderD128/dev","1:3");
        auto s = *cards.sample(0,true);
        QCOMPARE(s.generation,2);
        QCOMPARE(s.usagePercent.state,V::NoReading);
        QCOMPARE(cards.sample(1,true)->generation,1);
    }

    void intelMissingVideo()
    {
        IntelFixture f;
        QVERIFY(QDir(QFile::decodeName(f.dir + drm + "engine")).removeRecursively());
        f.add(f.header() + "drm-engine-render: 0 ns\n");
        QCOMPARE(f.tick().videoPercent.state,V::Absent);
        f.put(statusPath, "suspended");
        QCOMPARE(f.tick(2s).videoPercent.state,V::Absent);
    }

    void intelTopology()
    {
        IntelFixture f;
        QVERIFY(QDir(QFile::decodeName(f.dir + drm + "engine/vcs0")).removeRecursively());
        QVERIFY(QDir(QFile::decodeName(f.dir + drm + "gt")).removeRecursively());
        f.put(drm + "gt_act_freq_mhz", "350");
        f.add(f.header() + "drm-engine-render: 0 ns\n");
        auto s = f.tick();
        QCOMPARE(s.gpuHz.value, 350000000);
        QCOMPARE(s.videoPercent.state, V::Absent);
        QVERIFY(QDir(QFile::decodeName(f.dir + drm + "engine")).removeRecursively());
        f.reset({card(u"i915"_s)});
        f.add(f.data());
        f.tick();
        QCOMPARE(f.tick(2s).videoPercent.state, V::Fresh);
        QVERIFY(QDir(QFile::decodeName(f.proc)).removeRecursively());
        s = f.tick(4s);
        QCOMPARE(s.state, S::Active);
        QCOMPARE(s.gpuHz.state, V::Fresh);
        for (const auto &v : {s.usagePercent,s.videoPercent,s.sharedUsed}) {
            QCOMPARE(v.state, V::Failed);
            QCOMPARE(v.failure.error, ENOENT);
        }
    }



    void status()
    {
        Fixture f;
        for (auto value : {"suspended", "suspending", "resuming", "error", "", "activ", "idle"}) {
            f.reset();
            f.put(statusPath, value);
            const auto s = f.tick();
            const bool asleep = sleepingStatus(value);
            QCOMPARE(s.state, asleep ? S::Asleep : S::Unavailable);
            if (!asleep)
                QVERIFY(s.failure.reason != GpuError::None);
            QCOMPARE(f.opens, QList<QByteArray>{statusPath});
            QCOMPARE(f.reads, f.opens);
        }
        f.put(statusPath, "active" + QByteArray(80, ' '));
        QCOMPARE(f.tick().failure.reason, GpuError::TooLong);
        f.denied[statusPath] = EACCES;
        QCOMPARE(f.tick().failure.reason, GpuError::Denied);
        f.denied.clear();
        f.put(statusPath, "active");
        f.tick();
        for (int error : {ENODEV, EIO, ENOENT, EOPNOTSUPP}) {
            f.reads.clear();
            f.errors[statusPath] = error;
            QCOMPARE(f.tick().state, S::Unavailable);
            QCOMPARE(f.reads, QList<QByteArray>{statusPath});
            f.errors.clear();
            QCOMPARE(f.tick().state, S::Active);
        }
        f.put(statusPath, "unsupported");
        for (int i = 0; i < 6; ++i)
            QCOMPARE(f.tick(i * 2s).state, S::Active);
        f.remove(statusPath);
        f.reset();
        for (int i = 0; i < 6; ++i)
            QCOMPARE(f.tick(i * 2s).state, S::Active);
        QVERIFY(!f.opens.contains("power/control"));
    }

    void sleepingVideo()
    {
        Fixture f;
        f.remove(video);
        QCOMPARE(f.tick().videoPercent.state, V::Absent);
        f.put(statusPath, "suspended");
        f.reads.clear();
        for (auto t : {2s, 4s})
            QCOMPARE(f.tick(t).videoPercent.state, V::Absent);
        QCOMPARE(f.reads, QList<QByteArray>({statusPath, statusPath}));

        // A replacement first seen asleep has no known capability.
        QVERIFY(QDir().rename(f.dir.chopped(1), f.dir.chopped(1) + ".old"));
        f.populate();
        f.rdna2();
        f.put(statusPath, "suspended");
        QCOMPARE(f.tick(6s).videoPercent.state, V::NoReading);
        f.put(statusPath, "active");
        f.errors["gpu_metrics"] = EIO;
        QCOMPARE(f.tick(8s).videoPercent.state, V::Failed);
        f.put(statusPath, "suspended");
        QCOMPARE(f.tick(10s).videoPercent.state, V::NoReading);
        f.put(statusPath, "active");
        f.errors.clear();
        QCOMPARE(f.tick(12s).videoPercent.value, 77);
        f.errors["gpu_metrics"] = EIO;
        QCOMPARE(f.tick(14s).videoPercent.state, V::Failed);
        f.put(statusPath, "resuming");
        checkSleep(f.tick(16s));
    }

    void sleep_data()
    {
        QTest::addColumn<QByteArray>("status");
        QTest::newRow("suspended") << QByteArray("suspended");
        QTest::newRow("resuming") << QByteArray("resuming");
    }

    void sleep()
    {
        QFETCH(QByteArray, status);
        Fixture f;
        f.tick();
        f.tick(2s);
        f.tick(4s);
        f.put(statusPath, status);
        f.reads.clear();
        const auto s = f.tick(6s);
        QCOMPARE(f.reads, QList<QByteArray>{statusPath});
        checkSleep(s);
        f.put(statusPath, "active");
        // Confirmed sleep ends the window before its 10.3 s deadline.
        const auto awake = f.tick(8s);
        QCOMPARE(awake.state, S::Active);
        QCOMPARE(awake.edge.state, V::Fresh);
        QCOMPARE(f.reads.count(cap), 1);
        QCOMPARE(f.tick(10s).state, S::Active);
        QCOMPARE(f.tick(12s).state, S::Active);
        QCOMPARE(f.tick(14s).state, S::Quiet);
    }

    void unconfirmedSleep()
    {
        for (bool unreadable : {false, true}) {
            Fixture f;
            f.tick();
            f.tick(2s);
            const auto last = f.tick(4s);
            if (unreadable)
                f.errors[statusPath] = EIO;
            else
                f.put(statusPath, "suspending");
            f.reads.clear();
            QCOMPARE(f.tick(6s).state, unreadable ? S::Unavailable : S::Asleep);
            f.errors.clear();
            f.put(statusPath, "active");
            const auto waiting = f.tick(8s);
            QCOMPARE(waiting.state, S::Quiet);
            QCOMPARE(waiting.edge.state, V::Kept);
            QCOMPARE(waiting.edge.value, last.edge.value);
            QCOMPARE(waiting.edge.at, last.edge.at);
            QCOMPARE(f.reads, QList<QByteArray>({statusPath, statusPath}));
            QCOMPARE(f.tick(12s).state, S::Active);
        }
    }

    void sleepRestartsForcedWindow()
    {
        Fixture f;
        f.put(busy, "90");
        for (int t = 0; t <= 116; t += 2)
            f.tick(t * 1s);
        f.put(statusPath, "suspended");
        f.tick(118s);
        f.put(statusPath, "active");
        for (int t = 120; t <= 240; t += 2)
            QCOMPARE(f.tick(t * 1s).state, S::Active);
        QCOMPARE(f.tick(242s).state, S::Quiet);
    }

    void midRead_data()
    {
        QTest::addColumn<int>("error");
        QTest::addColumn<QByteArray>("status");
        for (int error : {EBUSY, EPERM}) {
            for (auto status : {"suspended", "suspending", "resuming", "active", "error", "unknown"})
                QTest::newRow(qPrintable(QString::number(error) + QString::fromLatin1(status))) << error << QByteArray(status);
        }
    }
    void midRead()
    {
        QFETCH(int, error);
        QFETCH(QByteArray, status);
        Fixture f;
        f.tick();
        f.errors[video] = error;
        f.errors[fan] = error;
        f.onRead = [&](const auto &name) {
            if (name == video)
                f.put(statusPath, status);
        };
        f.reads.clear();
        auto s = f.tick(2s);
        QCOMPARE(f.reads.count(statusPath), 2);
        if (sleepingStatus(status)) {
            checkSleep(s);
        } else if (status == "active") {
            QCOMPARE(s.state, S::Active);
            QCOMPARE(s.usagePercent.value, 5);
            QCOMPARE(s.videoPercent.failure.error, error);
            QCOMPARE(s.fanRpm.state, V::Failed);
        } else {
            QCOMPARE(s.state, S::Unavailable);
            QCOMPARE(s.edge.state, V::NoReading);
        }
        f.onRead = {};
        f.errors.clear();
        f.put(statusPath, "active");
        QCOMPARE(f.tick(4s).videoPercent.state, V::Fresh);
        if (sleepingStatus(status))
            QCOMPARE(f.reads.count(cap), 1);
    }

    void windows()
    {
        Fixture f;
        f.put(video, "5");
        f.tick();
        f.tick(2s);
        const auto last = f.tick(4s);
        f.reads.clear();
        for (int t : {6, 8, 10}) {
            auto s = f.tick(t * 1s);
            QCOMPARE(s.state, S::Quiet);
            QCOMPARE(s.videoPercent.state, V::Kept);
            QCOMPARE(s.videoPercent.at, last.time.boottime);
            QCOMPARE(s.edge.state, V::Kept);
        }
        QCOMPARE(f.reads.size(), 3);
        QCOMPARE(f.reads.count(statusPath), 3);
        QCOMPARE(f.tick(12s).state, S::Active);
        QCOMPARE(f.tick(14s).state, S::Quiet);
        QCOMPARE(f.tick(18300ms).state, S::Active);
    }

    void thresholds()
    {
        Fixture f;
        for (auto high : {"6", "100", "bad"}) {
            f.reset();
            f.put(video, high);
            for (int i = 0; i < 8; ++i)
                QCOMPARE(f.tick(i * 2s).state, S::Active);
        }
        f.put(video, "5");
        f.reset();
        f.tick();
        f.tick(2s);
        f.put(busy, "6");
        f.tick(4s);
        f.put(busy, "5");
        for (int t : {6, 8, 10})
            QCOMPARE(f.tick(t * 1s).state, S::Active);
        QCOMPARE(f.tick(12s).state, S::Quiet);
        f.remove(video);
        f.reset();
        for (int t : {0, 2, 4})
            f.tick(t * 1s);
        QCOMPARE(f.tick(6s).state, S::Quiet);
    }

    void delays_data()
    {
        QTest::addColumn<QByteArray>("delay");
        QTest::addColumn<qint64>("window");
        for (auto n : {0, 250, 1000, 5000, 10000, INT_MAX})
            QTest::newRow(qPrintable(QString::number(n))) << QByteArray::number(n) << qint64(qint64(n) + n / 4 + 50);
        for (auto bad : {"missing", "denied", "empty", "999999999999999999999999999999"})
            QTest::newRow(bad) << QByteArray(bad) << qint64(6300);
        QTest::newRow("negative") << QByteArray("-1") << qint64(0);
    }
    void delays()
    {
        QFETCH(QByteArray, delay);
        QFETCH(qint64, window);
        Fixture f;
        const QByteArray path = "power/autosuspend_delay_ms";
        if (delay == "missing")
            f.remove(path);
        else if (delay == "denied")
            f.denied[path] = EACCES;
        else
            f.put(path, delay == "empty" ? QByteArray{} : delay);
        f.tick();
        f.tick(1ms);
        f.onRead = [&](auto name) { if (name == fan) f.now += 120ms; };
        f.tick(2ms);
        f.onRead = {};
        if (window)
            QCOMPARE(f.tick(121ms + milliseconds(window)).state, S::Quiet);
        QCOMPARE(f.tick(122ms + milliseconds(window)).state, S::Active);
    }

    void forced()
    {
        Fixture f;
        f.put(busy, "100");
        f.reset({card(), card(u"nouveau"_s)});
        for (int i = 0; i <= 60; ++i) {
            if (i == 20)
                f.errors[busy] = EIO;
            if (i == 40)
                f.errors.clear();
            f.tick(i * 2s, true, 1);
            QCOMPARE(f.tick(i * 2s, true).state, S::Active);
        }
        QCOMPARE(f.tick(122s, true).state, S::Quiet);
        QCOMPARE(f.tick(127s).state, S::Active);
    }

    void negativeDelay()
    {
        Fixture f;
        f.put("power/autosuspend_delay_ms", "-1");
        for (int i = 0; i < 10; ++i)
            QCOMPARE(f.tick(i * 2s).state, S::Active);
        QCOMPARE(f.opens.count(display), 1);
        QCOMPARE(f.reads.count(display), 8);
        f.put("power/autosuspend_delay_ms", "5000");
        f.tick(20s);
        QCOMPARE(f.tick(22s).state, S::Quiet);
    }

    void displays()
    {
        Fixture f;
        f.put(display, "connected\n");
        for (int i = 0; i <= 66; ++i)
            QCOMPARE(f.tick(i * 2s).state, S::Active);
        QVERIFY(!f.reads.contains("power/autosuspend_delay_ms"));
        f.put(display, "disconnected");
        f.tick(134s);
        QCOMPARE(f.tick(136s).state, S::Quiet);
        f.put(display, "connected");
        QCOMPARE(f.tick(142s).state, S::Active);
        QCOMPARE(f.tick(144s).state, S::Active);
        f.put(display, "disconnected");
        f.put(drm + "card7-DP-2/status", "connected");
        f.tick(146s);
        QCOMPARE(f.tick(148s).state, S::Active);
        f.put("power/control", "on");
        f.reset();
        for (int i = 0; i < 6; ++i)
            QCOMPARE(f.tick(i * 2s).state, S::Active);
        QVERIFY(!f.reads.contains(display));
        f.reset();
        f.denied["power/control"] = EACCES;
        f.put(drm + "card7-DP-2/status", "unknown");
        for (int t : {0, 2, 4})
            f.tick(t * 1s);
        QCOMPARE(f.tick(6s).state, S::Quiet);
    }

    void visits()
    {
        Fixture f;
        for (auto gap : {60s, 300s}) {
            f.reset();
            f.tick();
            f.tick(2s);
            QCOMPARE(f.tick(2s + gap, true).state, S::Active);
            QCOMPARE(f.tick(4s + gap).state, S::Active);
        }
        f.reset({card(), card(u"i915"_s)});
        f.put(busy, "80");
        for (int t = 0; t < 54; t += 2)
            f.tick(t * 1s);
        f.put(busy, "2");
        f.tick(54s);
        f.tick(56s);
        f.tick(58s);
        f.tick(59s, true, 1);
        QCOMPARE(f.tick(60s, true).state, S::Quiet);
        QCOMPARE(f.reads.count(cap), 1);
        QCOMPARE(f.tick(64s).state, S::Quiet);
        QCOMPARE(f.tick(66s).state, S::Active);
        QCOMPARE(f.reads.count(cap), 2);
    }

    void returnAfterWindow()
    {
        Fixture f;
        f.tick();
        f.tick(2s);
        f.tick(4s);
        QCOMPARE(f.tick(12s, true).state, S::Active);
        QCOMPARE(f.tick(14s).state, S::Active);
        QCOMPARE(f.tick(16s).state, S::Active);
        QCOMPARE(f.tick(18s).state, S::Quiet);
    }

    void suspendDuringWindow()
    {
        Fixture f;
        for (auto t : {0s, 2s, 4s})
            f.tick(t);
        f.suspend = 2h;
        f.put(busy, "85");
        const auto wake = f.tick(6s);
        QVERIFY(wake.crossedSuspend);
        QCOMPARE(wake.state, S::Active);
        QCOMPARE(wake.usagePercent.value, 85);
        QCOMPARE(f.reads.count(cap), 2);
    }

    void suspendUnderLoad()
    {
        Fixture f;
        f.put(busy, "85");
        for (int t = 0; t <= 118; t += 2)
            f.tick(t * 1s);
        f.suspend = 2h;
        f.tick(120s);
        QCOMPARE(f.tick(122s).state, S::Active);
    }

    void cancelledWindowExit_data()
    {
        QTest::addColumn<int>("gap");
        QTest::newRow("low count") << 30;
        QTest::newRow("forced window") << 200;
    }

    void cancelledWindowExit()
    {
        QFETCH(int, gap);
        Fixture f;
        const auto path = hw + "temp3_crit";
        f.denied[path] = EIO;
        for (auto t : {0s, 2s, 4s})
            f.tick(t);
        // Cancel after window expiry on a metadata open, before any sensor read.
        std::stop_source stop;
        f.onOpen = [&](auto name) { if (name == path) stop.request_stop(); };
        f.now = 12s;
        f.reads.clear();
        QVERIFY(!f.collector->sample(0, false, stop.get_token()));
        QCOMPARE(f.reads, QList<QByteArray>{statusPath});
        f.onOpen = {};
        f.denied.clear();
        QCOMPARE(f.tick(gap * 1s, true).state, S::Active);
        QCOMPARE(f.tick(gap * 1s + 2s).state, S::Active);
    }

    void systemSuspend()
    {
        Fixture f;
        f.tick();
        f.tick(2s);
        f.suspend = 2h;
        auto s = f.tick(4s);
        QVERIFY(s.crossedSuspend);
        QCOMPARE(s.time.boottime, 2h + 4s);
        QCOMPARE(f.reads.count(cap), 2);
        s = f.tick(6s);
        QVERIFY(!s.crossedSuspend);
        QCOMPARE(s.state, S::Active);
    }

    void cancellation()
    {
        for (const QByteArray &path : QList<QByteArray>{"", statusPath, hw + "name", "gpu_metrics", busy, fan,
                                                       cap, "power/control", "power/autosuspend_delay_ms"}) {
            Fixture f;
            f.rdna2();
            f.put("gpu_metrics", table(0));
            std::stop_source stop;
            if (path.isEmpty())
                stop.request_stop();
            if (path.startsWith("power/") && path != statusPath) {
                f.tick();
                f.tick(2s);
            }
            f.now = 4s;
            f.onRead = [&](auto name) { if (name == path) stop.request_stop(); };
            QVERIFY2(!f.collector->sample(0, true, stop.get_token()), path.constData());
            if (path.isEmpty())
                QVERIFY(f.opens.isEmpty());
            if (path == busy)
                QVERIFY(f.reads.contains(fan)); // Live files stay together.
            f.onRead = {};
            const auto count = f.reads.count(cap);
            auto s = f.tick(5s);
            if (path.startsWith("power/") && path != statusPath) {
                QCOMPARE(s.state, S::Quiet);
                s = f.tick(11s);
            }
            QCOMPARE(s.state, S::Active);
            QCOMPARE(f.reads.count(cap), count + 1);
        }
    }

    void cancelledPublication()
    {
        Fixture f;
        const auto *s = f.collector->sample(0);
        f.tick(2s);
        f.put(busy, "3");
        f.now = 4s;
        std::stop_source stop;
        f.onRead = [&](auto name) { if (name == fan) stop.request_stop(); };
        QVERIFY(!f.collector->sample(0, true, stop.get_token()));
        QCOMPARE(s->usagePercent.value, 5);
        QCOMPARE(s->time.monotonic, 2s);
        f.onRead = {};
        QCOMPARE(f.tick(6s).state, S::Quiet);
        f.now = 8s;
        std::stop_source second;
        f.onRead = [&](auto) { second.request_stop(); };
        QVERIFY(!f.collector->sample(0, false, second.get_token()));
        QCOMPARE(s->time.monotonic, 6s);
        f.onRead = {};
        QCOMPARE(f.tick(10300ms).state, S::Active);
        QCOMPARE(f.reads.count(cap), 2);
    }

private:
    static bool sleepingStatus(QByteArrayView v)
    {
        return v == "suspended" || v == "suspending" || v == "resuming";
    }
    static void checkSleep(const GpuSnapshot &s)
    {
        QCOMPARE(s.state, S::Asleep);
        QCOMPARE(s.usagePercent.state, V::Fresh);
        QCOMPARE(s.videoPercent.state, V::Fresh);
        QCOMPARE(s.usagePercent.value, 0);
        QCOMPARE(s.videoPercent.value, 0);
        for (auto state : {s.dedicatedUsed.state, s.dedicatedTotal.state, s.sharedUsed.state,
                           s.edge.state, s.junction.state, s.memory.state, s.powerUw.state,
                           s.limitUw.state, s.gpuHz.state, s.memoryHz.state, s.fanRpm.state})
            QCOMPARE(state, V::NoReading);
    }
};

QTEST_GUILESS_MAIN(GpuDataTest)
#include "gpudata-test.moc"
