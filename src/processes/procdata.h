// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "cpu/cpudata.h"
#include "data/systemdata.h"

#include <QHash>
#include <QList>
#include <QString>

#include <chrono>
#include <cstdint>
#include <dirent.h>
#include <functional>
#include <memory>
#include <optional>
#include <stop_token>

namespace About
{
enum class ProcessMemorySource { Hidden, Pss, Rss };
enum class ProcessMemoryReason { None, AccessDenied, NoAddressSpace, RollupUnavailable, ReadFailed, AwaitingSweep };

struct ProcessMemory {
    ProcessMemorySource source = ProcessMemorySource::Hidden;
    ProcessMemoryReason reason = ProcessMemoryReason::ReadFailed;
    quint64 kib = 0;
};

struct ProcessIdentity {
    uint pid = 0;
    quint64 startTime = 0; // /proc/<pid>/stat field 22, in ticks since boot.
    bool operator==(const ProcessIdentity &) const = default;
};

struct ProcessRow {
    ProcessIdentity identity;
    QString name;
    QString programPath;
    char state = '?'; // Kernel state letter, including previously unknown states.
    uint threads = 0;
    std::optional<double> cpuPercent; // Of aggregate machine capacity.
    ProcessMemory memory;
    QString appId;
    QString appName{};
    QString appIcon{};
};

QString processStatusLabel(char state);
bool terminalProcess(char state);

struct ProcessControlStat {
    quint64 startTime;
    uint parent;
    uint session;
    char state;
    QByteArray comm;
};

// On-demand reads from an already opened /proc/<pid> directory.
std::optional<ProcessControlStat> readProcessControlStat(int directory);
std::optional<QByteArray> processCommandFingerprint(int directory);

struct ProcessPaths {
    QByteArray root = "/proc";
    uint uid;
    quint64 pageSize;
    // CLOCK_BOOTTIME in USER_HZ ticks. Fixtures can supply a clock with the same units.
    std::function<std::optional<quint64>()> bootTicks;
    std::function<std::chrono::steady_clock::time_point()> rollupClock;
    QString sessionScope; // Optional directory of the display owner's login scope.
    QString appSlice; // Optional cgroup directory used for attribution invalidation.
    std::function<std::chrono::steady_clock::time_point()> watchClock;
    struct CgroupWatchOps {
        int (*init)(int flags);
        int (*add)(int fd, const char *path, uint32_t mask);
        ssize_t (*read)(int fd, void *buffer, size_t size);
        DIR *(*openDir)(const char *path);
        dirent *(*readDir)(DIR *dir);
    } cgroupWatch; // Defaults to Linux inotify and libc directory reads.

    ProcessPaths();
};

struct ProcessCpuCapture {
    std::optional<CpuTicks> system;
    std::optional<quint64> bootTicks;
};

class ProcessCollector
{
public:
    // Even and Odd select the first and second tick of a cycle. Full restarts it.
    enum class Sweep { Full, Even, Odd, Cached }; // Cached refreshes inventory without advancing the sweep.
    enum class CpuUpdate { Regular, Seed, Keep }; // Keep shows the last rates without advancing the baseline.

    explicit ProcessCollector(ProcessPaths paths = {});
    ~ProcessCollector();
    ProcessCpuCapture captureCpu(std::optional<CpuTicks> system) const; // On any thread.
    // Without the names of the apps, which ProcessNames adds.
    std::optional<QList<ProcessRow>> sample(const ProcessCpuCapture &cpu, Sweep sweep,
                                            CpuUpdate update = CpuUpdate::Regular, std::stop_token stop = {});
    // Counts what can change the app of a process that goes on: its program, and
    // with a login scope also its name and whether it hides.
    struct Changes {
        quint64 programs = 0, names = 0;
        bool operator==(const Changes &) const = default;
    };
    Changes changes() const { return m_changes; }
    // What is needed to find the apps of the last sample's processes.
    std::optional<OwnerCapture> ownerCapture(std::stop_token stop = {}) const;
    // After a stall, so that nothing which is remembered lets a read be skipped.
    void forget();

    // For the on-demand dialog. The caller owns the result and its lifetime.
    std::optional<QString> readCommandLine(ProcessIdentity identity) const;
    static std::optional<QString> readCommandLine(const QByteArray &root, uint uid, ProcessIdentity identity);
    static bool commandLineAvailable(const QByteArray &root, uint uid, ProcessIdentity identity);

private:
    struct CachedProcess {
        quint64 startTime = 0;
        size_t nameHash = 0;
        bool terminal = false;
        bool denied = false;
        QString name;
        QString programPath;
        bool memoryAttempted = false;
        std::optional<Sweep> sweepHalf;
        std::chrono::nanoseconds rollupTime{};
        std::optional<quint64> pss;
        std::optional<quint64> cpuTicks;
        std::optional<double> cpuPercent;
        quint64 seen = 0;
    };

    struct SweepWeight {
        uint pid;
        quint64 rssPages;
        double nanoseconds;
    };

    struct ScannedProcess;

    void assignSweepHalves();

    ProcessPaths m_paths;
    QList<ScannedProcess> m_scanned; // Of the last complete sample.
    Changes m_changes;
    QHash<uint, CachedProcess> m_cache;
    QList<SweepWeight> m_sweepWeights;
    Sweep m_nextHalf = Sweep::Even;
    ProcessCpuCapture m_previousCpu;
    quint64 m_sampleNumber = 0;
};

// The apps of the processes on Processes. It keeps what it has found until
// something can have changed it, so most updates only ask for the version of
// the list. It belongs to the worker of the window and never reads for itself
// what could wait for a drive.
class ProcessNames
{
public:
    explicit ProcessNames(ProcessPaths paths);
    ~ProcessNames();

    struct Version {
        quint64 list = 0, number = 0;
        bool operator==(const Version &) const = default;
    };
    struct Owners {
        QHash<uint, QString> apps;
        QHash<QString, MemoryCollector::ProcessApplication> names;
        Version version;
    };
    // Without an answer the rows stay without names, and the next update asks again.
    struct Source {
        std::function<std::optional<Version>()> version;
        std::function<std::optional<QString>()> session; // The folder of the login scope, or empty.
        std::function<std::optional<OwnerCapture>()> processes;
        std::function<std::optional<Owners>(OwnerCapture)> owners;
    };
    void apply(QList<ProcessRow> &rows, ProcessCollector::Changes changes, const Source &source, bool again = false);
    quint64 ownershipReads() const;
    quint64 watchRebuilds() const;

private:
    struct Ownership;
    ProcessPaths m_paths;
    bool m_sessionKnown;
    std::unique_ptr<Ownership> m_ownership;
};
}
