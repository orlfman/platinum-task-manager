// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later


#include "cpu/cpudata.h"
#include "sample-bench_p.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <fcntl.h>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sys/prctl.h>
#include <thread>
#include <unistd.h>

using namespace About;
using namespace Qt::StringLiterals;
using namespace std::chrono;

namespace
{
using Part = CpuSamplePart;
constexpr auto Seed = Part::UsageBaseline | Part::Clocks;
constexpr auto Tick = Part::Usage | Part::Clocks;
constexpr int Width = 24;

int fds()
{
    return QDir(u"/proc/self/fd"_s).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System).size();
}

struct Timing {
    std::vector<double> cpu, wall, alloc;
    template<typename Work> void run(Work work)
    {
        allocations = 0;
        const double w = wallMicros(), t = cpuMicros();
        countAllocations = true;
        work();
        countAllocations = false;
        const double dt = cpuMicros() - t, dw = wallMicros() - w;
        cpu.push_back(dt);
        wall.push_back(dw);
        alloc.push_back(allocations);
    }

    void show(const char *label)
    {
        std::cout << " " << label << "=" << median(cpu) << "/" << median(wall);
#ifdef PTM_COUNT_ALLOCATIONS
        std::cout << "/" << median(alloc) << "(" << *std::ranges::max_element(alloc) << ")";
#endif
    }
};

struct Fake final : ClockCounters {
    std::vector<Endpoint> data;
    explicit Fake(int n) : data(n, Endpoint{2, 0, 0, 0, 0}) {}
    int discover() override { return 0; }
    std::optional<int> liveValue() override { return 0; }
    unsigned localBaseMHz() override { return 3700; }
    std::optional<unsigned> baseMHz(int) override { return 3700; }
    int openEvent(int, int) override
    {
        const int fd = open("/dev/null", O_RDONLY | O_CLOEXEC);
        return fd < 0 ? -errno : fd;
    }
    ssize_t readGroup(int cpu, int, Endpoint &end) override
    {
        end = data.at(cpu);
        return sizeof(end);
    }
};

void bench(const QString &mode, milliseconds cadence, int count, int sleep)
{
    auto paths = systemPaths();
    const auto machine = readMachineInfo(paths);
    int n = 0;
    for (const auto &core : machine.cpuTopology)
        n = std::max(n, core.cpu + 1);
    auto events = std::make_unique<Fake>(n);
    auto &data = events->data;
    const bool off = mode == u"off", denied = mode == u"denied";
    const bool failed = mode == u"failed", broken = mode == u"broken";
    CpuCollector c(paths, machine, {}, CpuCollector::FixtureFiles::KeepOpen,
                   denied || off ? nullptr : std::move(events));
    c.sample(Seed);
    const int base = fds();
    Timing start, tick, stop;
    int held = 0, leftovers = 0, precise = 0;
    for (int visit = 1; visit <= 12; ++visit) {
        start.run([&] {
            if (!off)
                c.startCounters(visit);
            const auto &s = *c.sample(Seed);
            if (denied && s.counterAccess != CounterAccess::Denied) {
                std::cerr << "Expected denied access, got reason " << int(s.counterAttempt.reason) << '\n';
                std::exit(1);
            }
        });
        held = fds() - base;
        c.sample(Seed); // include the whole-set retry before steady sampling
        if (visit == 12) {
            for (int i = 0; i < count; ++i) {
                if (sleep)
                    std::this_thread::sleep_for(milliseconds(sleep));
                for (auto &end : data) {
                    end.enabled += cadence.count() * 1000000;
                    end.running = end.enabled;
                    end.aperf += failed ? 0 : 5000000;
                    end.mperf += 3700000;
                    end.count = broken && i % 3 == 0 ? 1 : 2;
                }
                tick.run([&] { precise += c.sample(Tick, {}, cadence)->speed.clock.precise; });
            }
        }
        stop.run([&] { c.stopCounters(); });
        leftovers = std::max(leftovers, fds() - base);
    }
    std::cout << mode.toStdString() << " " << cadence.count() << "ms precise=" << precise << "/" << count
              << " held=" << held << " left=" << leftovers;
    start.show("start");
    tick.show("tick");
    stop.show("stop");
    std::cout << std::endl;
}

// Replay real tick distributions and calibrated endpoints. Fixture writes
// and conversion of the CSV are outside the measured window.
void replay(const QString &csv)
{
    QTemporaryDir dir;
    SystemPaths paths;
    paths.root = dir.path();
    QFile file(csv), stat(paths.path(u"proc/stat"_s));
    if (!dir.isValid() || !file.open(QIODevice::ReadOnly) || !QDir().mkpath(paths.path(u"proc"_s))
        || !stat.open(QIODevice::ReadWrite | QIODevice::Unbuffered))
        std::exit(2);
    file.readLine();
    MachineInfo machine;
    std::array<int, Width> busy{}, idle{};
    std::array<QFile, Width> clocks;
    for (int i = 0; i < Width; ++i) {
        CpuTopology core;
        core.cpu = i;
        core.kind = i < 8 ? CpuKind::Performance : CpuKind::Efficiency;
        machine.cpuTopology.append(core);
        const auto base = paths.path(u"sys/devices/system/cpu/cpu%1/cpufreq"_s.arg(i));
        clocks[i].setFileName(base + u"/scaling_cur_freq"_s);
        if (!QDir().mkpath(base) || !clocks[i].open(QIODevice::ReadWrite | QIODevice::Unbuffered))
            std::exit(2);
    }
    auto events = std::make_unique<Fake>(Width);
    auto &data = events->data;
    nanoseconds time{};
    CpuCollector c(paths, machine, [&] { return CpuSampleTime{time, time}; },
                   CpuCollector::FixtureFiles::KeepOpen, std::move(events));
    c.startCounters(1);
    Timing timing;
    int precise = 0;
    for (int trial = -1; trial < 26; ++trial) {
        QByteArray lines("cpu 1 2 3 4\n");
        for (int i = 0; i < Width; ++i) {
            QByteArray freq("1000000");
            if (trial >= 0) {
                const auto row = file.readLine().split(',');
                if (row.size() != 10 || row[0].toInt() != trial || row[1].toInt() != i)
                    std::exit(2);
                freq = row[4];
                busy[i] += row[2].toInt();
                idle[i] += row[3].toInt() - row[2].toInt();
                auto &end = data[i];
                end.enabled += row[8].toULongLong();
                end.running += row[9].toULongLong();
                end.aperf += row[5].toULongLong();
                end.mperf += row[6].toULongLong();
            }
            freq = freq.rightJustified(12) + '\n';
            if (!clocks[i].seek(0) || clocks[i].write(freq) != freq.size())
                std::exit(2);
            lines += "cpu" + QByteArray::number(i) + ' ' + QByteArray::number(busy[i]) + " 0 0 "
                     + QByteArray::number(idle[i]) + '\n';
        }
        lines += "intr 1\n";
        if (!stat.seek(0) || stat.write(lines) != lines.size())
            std::exit(2);
        time += 2s;
        if (trial < 0)
            c.sample(Seed);
        else
            timing.run([&] { precise += c.sample(Tick)->speed.clock.precise; });
    }
    std::cout << "replay precise=" << precise << "/26";
    timing.show("tick");
    std::cout << std::endl;
}

// The live driver starts the observation window only after discovery,
// CPUID, the initial open and reporting have finished. Keep stdout quiet
// during the window. Record the exact weights used by the collector.
int window(bool live, milliseconds cadence, int count)
{
    const auto paths = systemPaths();
    CpuCollector c(paths, readMachineInfo(paths));
    c.sample(Seed);
    const int base = fds();
    Timing start, tick, stop;
    start.run([&] {
        if (live)
            c.startCounters(1);
        const auto &s = *c.sample(Seed);
        if (live && s.counterAccess != CounterAccess::Granted) {
            std::cerr << "Counter open failed, reason " << int(s.counterAttempt.reason)
                      << ", errno " << s.counterAttempt.error << '\n';
            std::exit(1);
        }
    });
    const int held = fds() - base;
    std::vector<CpuSnapshot> samples(count);
    for (auto &s : samples)
        s.cpus.reserve(size_t(sysconf(_SC_NPROCESSORS_CONF)));
    std::cout << "ready" << std::endl;
    if (std::cin.get() != 'g')
        return 2;
    const auto begin = steady_clock::now();
    c.sample(Seed);
    for (int i = 0; i < count; ++i) {
        std::this_thread::sleep_until(begin + cadence * (i + 1));
        const CpuSnapshot *out;
        tick.run([&] { out = c.sample(Tick, {}, cadence); });
        samples[i] = *out;
    }
    std::cout << "done" << std::endl;
    if (std::cin.get() != 'q')
        return 2;
    stop.run([&] { c.stopCounters(); });
    std::cout << "held=" << held << " left=" << fds() - base;
    start.show("start");
    tick.show("tick");
    stop.show("stop");
    std::cout << '\n' << std::setprecision(15);
    for (const auto &s : samples) {
        std::cout << "sample " << s.timeMs << ' ' << s.speed.clock.precise << ' '
                  << int(s.speed.clock.reason) << ' ' << s.speed.mhz.value_or(-1) << '\n';
        for (const auto &cpu : s.cpus) {
            if (cpu.online == true)
                std::cout << "cpu " << cpu.cpu << ' ' << cpu.busyTicks.value_or(-1) << ' '
                          << cpu.clockMHz.value_or(-1) << ' ' << (cpu.clockNote == CpuClockNote::Precise) << '\n';
        }
    }
    return 0;
}
}

int main(int argc, char **argv)
{
    if (prctl(PR_SET_NO_NEW_PRIVS, 1L, 0L, 0L, 0L) != 0 || geteuid() == 0)
        return 1;
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    const auto mode = args.value(1);
    if ((mode == u"--control" || mode == u"--live") && args.size() == 4) {
        const int interval = args[2].toInt(), n = args[3].toInt();
        if ((interval == 500 || interval == 2000) && n > 0 && n <= 120)
            return window(mode == u"--live", milliseconds(interval), n);
        return 2;
    }
    if (mode != u"--bench" || args.size() != 5) {
        std::cerr << "Usage: ptm-clock-bench --bench <cpus.csv> <samples> <sleep-ms|cadence>\n";
        return 2;
    }
    int policy;
    if (!(std::ifstream("/proc/sys/kernel/perf_event_paranoid") >> policy) || policy < 1)
        return 1;
    const int count = args[3].toInt(), sleep = args[4].toInt();
    if (count <= 0 || sleep < 0)
        return 2;
    std::cout << "Median worker CPU us/wall us/allocations(max)\n";
    for (auto cadence : {500ms, 2000ms})
        for (auto name : {u"off"_s, u"denied"_s, u"working"_s, u"failed"_s, u"broken"_s})
            bench(name, cadence, count, args[4] == u"cadence" ? int(cadence.count()) : sleep);
    replay(args[2]);
}
