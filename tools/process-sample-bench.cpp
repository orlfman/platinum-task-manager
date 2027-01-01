// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "processes/procdata.h"
#include "tests/namedprocesses.h"
#include "sample-bench_p.h"

#include <QCoreApplication>
#include <QFile>

#include <array>
#include <cstdarg>
#include <cstdio>
#include <dirent.h>
#include <fcntl.h>
#include <string_view>
#include <unistd.h>

using namespace About;

namespace
{
struct Reads {
    size_t commandLine = 0, executable = 0, rollup = 0;
    int rollupFd = -1;
    double walkWallEnd = 0, walkCpuEnd = 0;
};

Reads *reads = nullptr;

struct Measure {
    std::vector<double> wall, cpu, walkWall, walkCpu;
    size_t allocs = 0, cmdline = 0, exe = 0, rollup = 0;

    template <typename Sample>
    auto run(Sample sample, bool process)
    {
        Reads files;
        reads = &files;
        allocations = 0;
        const auto wallStart = wallMicros(), cpuStart = cpuMicros();
        countAllocations = true;
        auto result = sample();
        countAllocations = false;
        const auto cpuEnd = cpuMicros(), wallEnd = wallMicros();
        reads = nullptr;
        allocs += allocations;
        cmdline += files.commandLine;
        exe += files.executable;
        rollup += files.rollup;
        wall.push_back(wallEnd - wallStart);
        cpu.push_back(cpuEnd - cpuStart);
        if (process) {
            walkWall.push_back(files.walkWallEnd - wallStart);
            walkCpu.push_back(files.walkCpuEnd - cpuStart);
        }
        return result;
    }

    void print(const char *label)
    {
        const auto count = wall.size();
        const auto maxWall = *std::ranges::max_element(wall);
        const auto maxCpu = *std::ranges::max_element(cpu);
        std::printf("%s n=%zu cpu_us=%.1f wall_us=%.1f max_cpu_us=%.1f max_wall_us=%.1f",
                    label, count, median(cpu), median(wall), maxCpu, maxWall);
        if (!walkWall.empty()) {
            std::printf(" walk_cpu_us=%.1f walk_wall_us=%.1f", median(walkCpu), median(walkWall));
        }
#ifdef PTM_COUNT_ALLOCATIONS
        std::printf(" allocations=%zu", allocs);
#endif
        std::printf(" exe_reads=%zu cmdline_reads=%zu pss_reads=%zu\n", exe, cmdline, rollup);
    }
};

void printCounts(const QList<ProcessRow> &rows)
{
    std::array<int, 3> memory{};
    std::array<int, 256> states{};
    for (const auto &row : rows) {
        ++memory[size_t(row.memory.source)];
        ++states[static_cast<unsigned char>(row.state)];
    }
    std::printf("processes=%lld pss=%d rss=%d hidden=%d\n", static_cast<long long>(rows.size()),
                memory[size_t(ProcessMemorySource::Pss)], memory[size_t(ProcessMemorySource::Rss)],
                memory[size_t(ProcessMemorySource::Hidden)]);
    constexpr std::string_view known("RSDTtZXxIPWK");
    for (const auto state : known) {
        std::printf("state_%c=%d ", state, states[size_t(state)]);
        states[size_t(state)] = 0;
    }
    int other = 0;
    for (const auto count : states) {
        other += count;
    }
    std::printf("unknown=%d\n", other);
}
}

extern "C" dirent *__real_readdir(DIR *);
extern "C" dirent *__wrap_readdir(DIR *directory)
{
    const auto entry = __real_readdir(directory);
    if (reads && !entry && !reads->walkWallEnd) {
        const int error = errno;
        reads->walkCpuEnd = cpuMicros();
        reads->walkWallEnd = wallMicros();
        errno = error;
    }
    return entry;
}

extern "C" int __real_openat(int, const char *, int, ...);
extern "C" int __wrap_openat(int directory, const char *file, int flags, ...)
{
    // Statically linked data sources only use read-only openat().
    const int fd = __real_openat(directory, file, flags);
    if (reads) {
        if (std::string_view(file) == "cmdline") {
            reads->commandLine += fd >= 0;
        } else if (std::string_view(file) == "smaps_rollup") {
            reads->rollupFd = fd;
        }
    }
    return fd;
}

extern "C" ssize_t __real_read(int, void *, size_t);
extern "C" ssize_t __wrap_read(int fd, void *data, size_t size)
{
    if (reads && fd == reads->rollupFd) {
        ++reads->rollup;
    }
    return __real_read(fd, data, size);
}

extern "C" int __real_close(int);
extern "C" int __wrap_close(int fd)
{
    if (reads && reads->rollupFd == fd) {
        reads->rollupFd = -1;
    }
    return __real_close(fd);
}

extern "C" ssize_t __real_readlinkat(int, const char *, char *, size_t);
extern "C" ssize_t __wrap_readlinkat(int fd, const char *file, char *target, size_t size)
{
    if (reads && std::string_view(file) == "exe") {
        ++reads->executable;
    }
    return __real_readlinkat(fd, file, target, size);
}

extern "C" ssize_t __real_readlink(const char *, char *, size_t);
extern "C" ssize_t __wrap_readlink(const char *file, char *target, size_t size)
{
    if (reads && std::string_view(file).ends_with("/exe")) {
        ++reads->executable;
    }
    return __real_readlink(file, target, size);
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    bool ok = args.size() == 1;
    const auto samples = args.size() == 1 ? 21 : args.value(1).toInt(&ok);
    if (!ok || samples < 1 || args.size() > 2) {
        std::fputs("Usage: ptm-process-sample-bench [samples=21]\n", stderr);
        return 2;
    }

    const auto cpu = [] {
        QFile stat("/proc/stat");
        ProcStat result;
        if (stat.open(QIODevice::ReadOnly)) {
            parseProcStat(stat.readLine(), result);
        }
        return result.aggregate;
    };
    using Sweep = ProcessCollector::Sweep;
    using Cpu = ProcessCollector::CpuUpdate;
    NamedProcesses collector;
    MemoryCollector apps(systemPaths());
    Measure cold, full, even, odd, coldAttribution, attribution, combinedEven, combinedOdd, invalidatedEven, invalidatedOdd;
    for (int i = 0; i < samples; ++i) {
        ProcessCollector fresh;
        const auto capture = fresh.captureCpu(cpu());
        if (!cold.run([&] { return fresh.sample(capture, Sweep::Full, Cpu::Seed); }, true)) {
            return 1;
        }
    }
    const auto seed = collector.sample(collector.captureCpu(cpu()), Sweep::Full, Cpu::Seed);
    if (!seed || seed->isEmpty()) {
        return 1;
    }
    apps.readProcessOwners();
    for (int i = 0; i < samples; ++i) {
        for (const auto &[sweep, measurement] : {std::pair{Sweep::Even, &even}, {Sweep::Odd, &odd}, {Sweep::Full, &full}}) {
            const auto capture = collector.captureCpu(cpu());
            if (!measurement->run([&] { return collector.sample(capture, sweep); }, true)) {
                return 1;
            }
        }
        const auto paths = systemPaths();
        MemoryCollector fresh(paths);
        coldAttribution.run([&] { return fresh.readProcessOwners(); }, false);
        attribution.run([&] { return apps.readProcessOwners(); }, false);
    }
    const auto publish = collector.sample(collector.captureCpu(cpu()), Sweep::Full, Cpu::Seed, &apps);
    if (!publish) {
        return 1;
    }
    for (int i = 0; i < samples; ++i) {
        for (const auto &[sweep, measurement] : {std::pair{Sweep::Even, &combinedEven}, {Sweep::Odd, &combinedOdd}}) {
            const auto capture = collector.captureCpu(cpu());
            if (!measurement->run([&] { return collector.sample(capture, sweep, Cpu::Regular, &apps); }, true)) {
                return 1;
            }
        }
        for (const auto &[sweep, measurement] : {std::pair{Sweep::Even, &invalidatedEven}, {Sweep::Odd, &invalidatedOdd}}) {
            const auto capture = collector.captureCpu(cpu());
            if (!measurement->run([&] { return collector.sample(capture, sweep, Cpu::Regular, &apps, {}, true); }, true))
                return 1;
        }
    }
    printCounts(*publish);
    const auto attributed = std::ranges::count_if(*publish, [](const ProcessRow &row) { return !row.appId.isEmpty(); });
    std::printf("attributed=%lld\n", static_cast<long long>(attributed));
    cold.print("cold_full");
    full.print("steady_full");
    even.print("steady_half_0");
    odd.print("steady_half_1");
    coldAttribution.print("cold_attribution");
    attribution.print("steady_attribution");
    combinedEven.print("steady_half_0_cached_owners");
    combinedOdd.print("steady_half_1_cached_owners");
    invalidatedEven.print("steady_half_0_refresh_owners");
    invalidatedOdd.print("steady_half_1_refresh_owners");
}
