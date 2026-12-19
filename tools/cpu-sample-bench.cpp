// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "cpu/cpudata.h"
#include "sample-bench_p.h"

#include <QCoreApplication>
#include <QDir>

#include <cstdlib>
#include <iostream>
#include <thread>

using namespace About;
using namespace Qt::StringLiterals;
using namespace std::chrono;

namespace
{
using Part = CpuSamplePart;

qsizetype fdCount()
{
    return QDir(u"/proc/self/fd"_s).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System).size();
}

void machineBench(const SystemPaths &paths, int iterations)
{
    std::vector<double> cpu, wall;
    MachineInfo machine = readMachineInfo(paths);
    for (int i = 0; i < iterations; ++i) {
        const auto startWall = wallMicros(), startCpu = cpuMicros();
        auto info = readMachineInfo(paths);
        const auto endCpu = cpuMicros(), endWall = wallMicros();
        machine = std::move(info);
        cpu.push_back(endCpu - startCpu);
        wall.push_back(endWall - startWall);
    }
    std::cout << "readMachineInfo (" << iterations << " runs, " << machine.cpuThreads.value_or(0) << " CPUs)"
              << ": median " << median(cpu) << " CPU us, " << median(wall) << " wall us\n";
}

void parserBench()
{
    for (const int count : {24, 128, 256}) {
        QByteArray fixture = "cpu 1000 0 200 4000 30 0 400 0 0 0\n";
        for (int cpu = 0; cpu < count; ++cpu) {
            fixture += "cpu" + QByteArray::number(cpu) + ' ';
            if (count == 24) {
                fixture += "1234000 120 234000 3456000 123 0 3456 0 0 0\n";
            } else {
                fixture += QByteArray(" 12345678901234567").repeated(8) + " 0 0\n";
            }
        }
        const auto cpuBytes = fixture.size();
        fixture += "intr 1000000\n";
        ProcStat stats;
        parseProcStat(fixture, stats);
        std::vector<double> times;
        constexpr int Batches = 11, Repeats = 2000;
        allocations = 0;
        for (int i = 0; i < Batches; ++i) {
            const auto begin = cpuMicros();
            countAllocations = true;
            for (int n = 0; n < Repeats; ++n) {
                parseProcStat(fixture, stats);
            }
            countAllocations = false;
            times.push_back((cpuMicros() - begin) / Repeats);
            if (stats.cpus.size() != size_t(count)) {
                std::exit(1);
            }
        }
        std::cout << "parse " << count << " CPUs (" << cpuBytes << " CPU bytes): " << median(times) << " CPU us";
#ifdef PTM_COUNT_ALLOCATIONS
        std::cout << "; allocations in " << Batches * Repeats << " parses " << allocations;
#else
        std::cout << "; allocation count unavailable with this libc";
#endif
        std::cout << '\n';
    }
}

void sampleBench(const SystemPaths &paths, int samples, int gapMs, milliseconds cadence)
{
    const auto machine = readMachineInfo(paths);
    std::cout << "Nominal cadence " << cadence.count() << " ms; sleep between samples " << gapMs << " ms\n";
    for (const auto &[name, parts] : {
             std::pair{"Usage", CpuSampleParts(Part::Usage)},
             {"Usage + clocks", Part::Usage | Part::Clocks},
             {"Usage + clocks + cores", Part::Usage | Part::Clocks | Part::CoreTemperatures},
             {"Usage + clocks + cores + power + load",
              Part::Usage | Part::Clocks | Part::CoreTemperatures | Part::Power | Part::Load},
             {"Core temperatures only", Part::CoreTemperatures},
             {"Total page", Part::Usage | Part::Clocks | Part::Power | Part::Load | Part::PackageTemperatures},
             {"Everything", Part::Usage | Part::Clocks | Part::CoreTemperatures | Part::Power | Part::Load
                 | Part::PackageTemperatures},
         }) {
        std::vector<double> discoverCpu, discoverWall, cpu, wall;
        std::vector<double> discoverAllocations;
        for (int i = 0; i < 11; ++i) {
            allocations = 0;
            const auto startWall = wallMicros(), startCpu = cpuMicros();
            countAllocations = true;
            CpuCollector collector(paths, machine);
            collector.sample(parts, {}, cadence);
            countAllocations = false;
            const auto endCpu = cpuMicros(), endWall = wallMicros();
            discoverAllocations.push_back(allocations);
            discoverCpu.push_back(endCpu - startCpu);
            discoverWall.push_back(endWall - startWall);
        }
        const auto before = fdCount();
        CpuCollector collector(paths, machine);
        collector.sample(parts, {}, cadence);
        const CpuSnapshot *snapshot = nullptr;
        size_t maxAllocations = 0, totalAllocations = 0, wattSamples = 0;
        for (int i = 0; i < samples; ++i) {
            std::this_thread::sleep_for(milliseconds(gapMs));
            allocations = 0;
            const auto startWall = wallMicros(), startCpu = cpuMicros();
            countAllocations = true;
            snapshot = collector.sample(parts, {}, cadence);
            countAllocations = false;
            const auto endCpu = cpuMicros(), endWall = wallMicros();
            totalAllocations += allocations;
            maxAllocations = std::max(maxAllocations, allocations);
            cpu.push_back(endCpu - startCpu);
            wall.push_back(endWall - startWall);
            wattSamples += snapshot->power && snapshot->power->watts;
        }

        const auto clocks = std::ranges::count_if(snapshot->cpus, [](const CpuReading &value) {
            return value.clockMHz.has_value();
        });
        const auto cores = std::ranges::count_if(snapshot->cpus, [](const CpuReading &value) {
            return value.coreCelsius.has_value();
        });
        std::cout << name << ": discovery " << median(discoverCpu) << " CPU / " << median(discoverWall)
                  << " wall us; steady " << median(cpu) << " CPU / " << median(wall) << " wall us"
                  << "; fds +" << fdCount() - before
                  << "; clocks " << clocks << "; core temperatures " << cores
                  << "; package temperatures " << snapshot->packageTemperatures.size()
                  << "; watts " << wattSamples << '/' << samples << "; load " << bool(snapshot->load);
#ifdef PTM_COUNT_ALLOCATIONS
        std::cout << "; discovery allocations " << median(discoverAllocations)
                  << "; allocations " << totalAllocations << '/' << samples << " samples (max " << maxAllocations << ')';
#else
        std::cout << "; allocation count unavailable with this libc";
#endif
        std::cout << '\n';
        if (snapshot->power && snapshot->power->state == CpuPowerState::Unavailable) {
            std::cout << "  power unavailable (" << cpuPowerReasonText(snapshot->power->reason).toStdString() << ")\n";
        }
    }
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    auto args = app.arguments();
    auto paths = systemPaths();
    if (args.value(1) == u"--root"_s) {
        const auto root = args.value(2);
        if (root.isEmpty() || !QDir(root).exists()) {
            std::cerr << "--root requires an existing directory\n";
            return 2;
        }
        paths.root = QDir(root).absolutePath();
        args.remove(1, 2);
    }
    if (args.value(1) == u"--machine"_s) {
        bool valid = false;
        const int repeats = args.value(2, u"101"_s).toInt(&valid);
        if (!valid || repeats < 1 || args.size() > 3) {
            return 2;
        }
        machineBench(paths, repeats);
    }
    else {
        bool validSamples = false, validGap = false, validCadence = false;
        const int samples = args.value(1, u"40"_s).toInt(&validSamples);
        const int gapMs = args.value(2, u"50"_s).toInt(&validGap);
        const int cadence = args.value(3, u"2000"_s).toInt(&validCadence);
        if (!validSamples || !validGap || !validCadence || samples < 1 || gapMs < 0
            || cadence < 1 || args.size() > 4) {
            std::cerr << "Usage: ptm-cpu-sample-bench [--root DIRECTORY] [samples=40] [gap-ms=50] [cadence-ms=2000] or --machine [runs=101]\n";
            return 2;
        }
        parserBench();
        sampleBench(paths, samples, gapMs, milliseconds(cadence));
    }
}
