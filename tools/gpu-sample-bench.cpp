// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gpu/gpudata.h"
#include "sample-bench_p.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QRegularExpression>

#include <iostream>
#include <thread>

using namespace About;
using namespace Qt::StringLiterals;
using namespace std::chrono;

namespace
{
qsizetype fdCount()
{
    return QDir(u"/proc/self/fd"_s).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System).size();
}

// Optional separate instrumented pass. Keep strings and printing out of
// timed samples. Record only scalar data, never a binary metrics table.
struct Probe : GpuFiles {
    double reads = 0;
    bool trace = false;
    QHash<int, QByteArray> names;
    int open(const char *path) override
    {
        const int fd = GpuFiles::open(path);
        if (trace && fd >= 0)
            names[fd] = QByteArray(path).split('/').last();
        return fd;
    }
    int read(int fd, char *data, size_t size) override
    {
        const double start = cpuMicros();
        const int n = GpuFiles::read(fd, data, size);
        reads += cpuMicros() - start;
        if (trace && n > 0 && names.value(fd) != "gpu_metrics")
            std::cout << names.value(fd).constData() << '=' << QByteArray(data, n).trimmed().toStdString() << ' ';
        return n;
    }
};

struct Timing {
    std::vector<double> cpu, wall, extra, alloc;
    size_t maximum = 0;
    int quiet = 0, asleep = 0, failed = 0;
    void print(const char *name, qsizetype descriptors, bool timed)
    {
        auto pair = [](auto &v) {
            std::cout << median(v) << '/' << v[(v.size() * 95 - 1) / 100];
        };
        std::cout << name << " n=" << cpu.size() << " CPU us ";
        pair(cpu);
        std::cout << " wall us ";
        pair(wall);
        if (timed) {
            std::cout << " outside pread CPU us ";
            pair(extra);
        }
#ifdef PTM_COUNT_ALLOCATIONS
        std::cout << " allocations median/max " << median(alloc) << '/' << maximum;
#else
        std::cout << " allocations unavailable";
#endif
        std::cout << " fds +" << descriptors << " quiet=" << quiet << " asleep=" << asleep
                  << " failed=" << failed << '\n';
    }
};

void summary(const GpuSnapshot &s)
{
    const auto show = [](const char *label, const auto &v) {
        std::cout << ' ' << label << '=';
        switch (v.state) {
        case GpuValueState::Fresh: std::cout << v.value; break;
        case GpuValueState::Kept: std::cout << v.value << "(kept)"; break;
        case GpuValueState::Absent: std::cout << "absent"; break;
        case GpuValueState::NoReading: std::cout << '-'; break;
        case GpuValueState::Failed: std::cout << "failed(" << v.failure.error << ')'; break;
        }
    };
    std::cout << s.driver.toStdString();
    show("usage%", s.usagePercent);
    show("video%", s.videoPercent);
    show("VRAM_B", s.dedicatedUsed);
    show("total_B", s.dedicatedTotal);
    show("GTT_B", s.sharedUsed);
    show("edge_C", s.edge);
    show("junction_C", s.junction);
    show("memory_C", s.memory);
    show("power_uW", s.powerUw);
    show(s.defaultLimit ? "default_uW" : "limit_uW", s.limitUw);
    show("gpu_Hz", s.gpuHz);
    show("memory_Hz", s.memoryHz);
    show("fan_RPM", s.fanRpm);
    std::cout << '\n';
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    auto args = app.arguments().mid(1);
    SystemPaths paths;
    const bool timed = args.removeOne(u"--timed"_s);
    const bool raw = args.removeOne(u"--raw"_s);
    if (args.value(0) == u"--root") {
        if (args.value(1).isEmpty() || !QDir(args[1]).exists())
            return 2;
        paths.root = QDir(args[1]).absolutePath();
        args.remove(0, 2);
    }
    GpuInfo card;
    card.driver = u"amdgpu"_s;
    if (args.value(0) == u"--device") {
        card.driver = args.value(1);
        card.pciAddress = args.value(2);
        if (args.size() < 3)
            return 2;
        args.remove(0, 3);
    } else {
        const QDir dir(paths.path(u"sys/bus/pci/drivers/amdgpu"_s));
        const auto names = dir.entryList({u"????:??:??.?"_s}, QDir::Dirs);
        if (names.size() == 1)
            card.pciAddress = names.first();
    }
    const auto count = args.value(0, u"10"_s).toInt();
    bool ok;
    const auto gap = args.value(1, u"100"_s).toInt(&ok);
    if (!ok || count < 1 || gap < 0 || args.size() > 2
        || (card.driver != u"amdgpu" && card.driver != u"xe" && card.driver != u"i915")
        || !QRegularExpression(u"^[0-9a-f]{4}:[0-9a-f]{2}:[0-9a-f]{2}\\.[0-7]$"_s).match(card.pciAddress).hasMatch()) {
        std::cerr << "Usage: ptm-gpu-sample-bench [--timed] [--raw] [--root DIR] [--device DRIVER PCI] [samples] [gap-ms]\n"
                     "Default requires exactly one amdgpu device. Times are median/p95.\n";
        return 2;
    }
    const bool amd = card.driver == u"amdgpu";
    // Cold passes discard the collector and the due pass advances its clock.
    // Neither is appropriate on a live GPU which relies on quiet windows.
    if (amd && QDir(paths.root).canonicalPath() == u"/") {
        const auto base = paths.path(u"sys/bus/pci/devices/"_s + card.pciAddress);
        QFile status(base + u"/power/runtime_status"_s);
        QFile control(base + u"/power/control"_s);
        if (!status.open(QIODevice::ReadOnly) || status.read(64).trimmed() != "active"
            || !control.open(QIODevice::ReadOnly) || control.read(64).trimmed() != "on") {
            std::cerr << "Repeated live AMD runs require an already active card with runtime control on.\n";
            return 2;
        }
    }
    Probe probe;
    if (raw && amd) {
        probe.trace = true;
        GpuCollector rawCollector(paths, {card}, {}, &probe);
        const auto *out = rawCollector.sample(0);
        std::cout << '\n';
        summary(*out);
        probe.trace = false;
        std::this_thread::sleep_for(milliseconds(gap));
    }
    const auto before = fdCount();
    Timing first, steady, due;
    std::unique_ptr<GpuCollector> collector;
    GpuSnapshot last;
    // Advance the injected monotonic and boot clocks together for the
    // limit pass. No repeated entry/identity lookup in that measurement.
    nanoseconds offset{};
    auto clock = [&] {
        auto now = steady_clock::now().time_since_epoch() + offset;
        return CpuSampleTime{now, now};
    };
    auto run = [&](Timing &t, bool cold) {
        if (cold)
            collector.reset();
        allocations = 0;
        probe.reads = 0;
        const auto w = wallMicros(), c = cpuMicros();
        countAllocations = true;
        if (cold)
            collector = std::make_unique<GpuCollector>(paths, QList<GpuInfo>{card}, clock, timed ? &probe : nullptr);
        // This standalone collector has no GUI helper owner.
        const auto *s = collector->sample(0, false, {}, {IntelSource::Apps, {}});
        countAllocations = false;
        const auto cpu = cpuMicros() - c, wall = wallMicros() - w;
        t.cpu.push_back(cpu);
        t.wall.push_back(wall);
        t.extra.push_back(cpu - probe.reads);
        t.alloc.push_back(allocations);
        t.maximum = std::max(t.maximum, allocations);
        t.quiet += s->state == GpuState::Quiet;
        t.asleep += s->state == GpuState::Asleep;
        t.failed += s->state == GpuState::Gone || s->state == GpuState::Unavailable;
        last = *s;
    };
    if (!amd) {
        // Never restart the collector between Intel samples. This preserves
        // xe's sleep window even when the benchmark interval is short.
        run(first, true);
        first.print("first", fdCount() - before, timed);
        if (raw)
            summary(last);
        for (int i = 0; i < count; ++i) {
            std::this_thread::sleep_for(milliseconds(gap));
            run(steady, false);
            if (raw)
                summary(last); // Only aggregates, never client fdinfo.
        }
        steady.print("steady", fdCount() - before, timed);
        if (!raw)
            summary(last);
        return first.failed || steady.failed;
    }
    for (int i = 0; i < count; ++i) {
        if (i)
            std::this_thread::sleep_for(milliseconds(gap));
        run(first, true);
    }
    first.print("first", fdCount() - before, timed);
    for (int i = 0; i < count; ++i) {
        std::this_thread::sleep_for(milliseconds(gap));
        run(steady, false);
    }
    steady.print("steady", fdCount() - before, timed);
    if (amd) {
        for (int i = 0; i < count; ++i) {
            std::this_thread::sleep_for(milliseconds(gap));
            offset += 60s;
            run(due, false);
        }
        due.print("limit due", fdCount() - before, timed);
    }
    summary(last);
    return first.failed || steady.failed || due.failed;
}
