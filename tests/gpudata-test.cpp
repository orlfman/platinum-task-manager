// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gpudata.h"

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

    GpuSnapshot tick(nanoseconds t = 0s, bool entering = false, int index = 0)
    {
        now = t;
        return *collector->sample(index, entering);
    }
    void rdna2(int revision = 2)
    {
        remove(video);
        put(gc + "major", "10");
        put(gc + "minor", "3");
        put(gc + "revision", QByteArray::number(revision));
    }
};
}

class GpuDataTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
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
        for (int i : {0, 1}) {
            f.put(statusPath, "suspended");
            QCOMPARE(f.tick(0s, true, i).state, S::Asleep);
            f.put(statusPath, "active");
            for (int j = 1; j < 70; ++j)
                QCOMPARE(f.tick(j * 2s, false, i).state, S::Active);
        }
        QCOMPARE(f.opens, QList<QByteArray>({statusPath, statusPath}));
        QCOMPARE(f.reads.count(statusPath), 140);
        QCOMPARE(f.reads.size(), 140);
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
