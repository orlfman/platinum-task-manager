// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "data/systemdata.h"

namespace About
{
struct MeminfoSummary {
    std::optional<quint64> total, free, available;

    // Memory page and history. Applications uses the reported available field.
    std::optional<quint64> usableAvailable() const;
};

struct Meminfo {
    MeminfoSummary summary;
    std::optional<quint64> buffers, cached, dirty, writeback, shmem;
    std::optional<quint64> kReclaimable, sReclaimable, sUnreclaim;
    std::optional<quint64> kernelStack, pageTables, secPageTables, percpu, vmallocUsed;
    std::optional<quint64> committed, commitLimit, swapTotal, swapFree, zswap, zswapped;
    std::optional<quint64> hugePagesTotal, hugePageSize, hugetlb, gpuActive, gpuReclaim;
};

using MemoryProperties = QMap<QString, QString>;
using ReadMemoryProperties = std::function<MemoryProperties(const SystemPaths &)>;

struct MemoryModule {
    unsigned slot = 0;
    bool present = false;
    bool empty = false; // Explicit PRESENT=0. A slot without a known size can be indeterminate.
    std::optional<quint64> sizeBytes, speedMts, configuredSpeedMts, rank;
    std::optional<double> configuredVoltage;
    QString locator, type, formFactor, manufacturer, partNumber;

    std::optional<quint64> runningSpeed() const { return configuredSpeedMts ? configuredSpeedMts : speedMts; }
};

QList<MemoryModule> parseMemoryModules(const MemoryProperties &properties);

struct MemoryPressure {
    struct Average {
        double avg10 = 0;
        double avg60 = 0;
        double avg300 = 0;
    };
    std::optional<Average> some, full;
};

struct ZramStats {
    quint64 storedBytes = 0;
    quint64 compressedBytes = 0;
    quint64 ramBytes = 0;

    std::optional<double> effectiveRatio() const;
    bool operator==(const ZramStats &) const = default;
};

struct ZramDevice {
    QString name;
    bool swap = false;
    std::optional<ZramStats> stats;
};

struct DimmTemperature {
    QString hwmon, busAddress;
    std::optional<int> quarterDegrees;
    int consecutiveFailures = 0;
    int error = 0; // errno, or EINVAL for invalid input.
};

struct MemoryPageSnapshot {
    Meminfo meminfo;
    std::optional<quint64> available, inUse;
    quint64 modified = 0, standby = 0, free = 0; // KiB. With inUse, sums to MemTotal.
    std::optional<quint64> cached, kernelReclaimable, kernelUnreclaimable, hugePagesKib;
    std::optional<int> overcommit;
    bool commitLimitEnforced = false;
    std::optional<quint64> swapUsedKib;
    std::optional<SwapDevices> swaps;
    ZramStats compressed; // Swap zram plus zswap. Payload bytes cover zram only.
    QVarLengthArray<ZramDevice, 8> zram;
    MemoryPressure pressure;
    bool zfsArcPresent = false;

    QList<MemoryModule> modules;
    qsizetype slotsUsed = 0;
    qsizetype slotsTotal = 0; // Confirmed present and explicitly empty RAM slots.
    std::optional<quint64> speedMts, installedKib, reservedKib;
    QString moduleType; // Common type, when known for all present modules.
    QStringList formFactors;

    // Counters are copied by value for up to 32 sensors. Larger boards keep
    // every sensor using the array's heap storage.
    QVarLengthArray<DimmTemperature, 32> dimms;
    bool dimmRead = false; // A temperature transfer was attempted on this sample.
    std::optional<int> hottestDimmDegrees;
};

// Owned by the sampling worker. Applications, full Memory and future history
// share the same meminfo handle. Only the full collector reads the other sources.
class MemoryReaders
{
public:
    explicit MemoryReaders(const SystemPaths &paths);
    ~MemoryReaders();

    MeminfoSummary readMeminfo();
    MemorySnapshot readApplications();

private:
    friend class MemoryPageCollector;
    struct Files;
    std::unique_ptr<Files> m_files;
};

class MemoryPageCollector
{
public:
    using ReadClock = std::function<std::chrono::nanoseconds()>;
    struct DimmReading {
        std::optional<int> milliDegrees;
        int error = 0;
    };
    using ReadDimm = std::function<DimmReading(const QString &tempInput)>;

    explicit MemoryPageCollector(MemoryReaders &readers, ReadMemoryProperties readProperties = {},
                                 ReadClock clock = {}, ReadDimm readDimm = {});
    ~MemoryPageCollector();

    // Call on reopening the page to clear per-sensor back-off. The same
    // 10 s interval still applies, and discovery stays cached.
    void reopen();
    // The returned snapshot belongs to the collector and is updated in place.
    // Copy it before carrying it in a queued refresh.
    const MemoryPageSnapshot *sample(std::stop_token stop = {});

private:
    struct State;
    std::unique_ptr<State> m_state;
};
}
