// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "data/systemdata.h"

#include <QByteArrayView>
#include <QFlags>

#include <functional>
#include <memory>
#include <vector>

namespace About
{
using CpuTicks = std::array<quint64, 8>;

struct ProcCpu {
    int cpu;
    std::optional<CpuTicks> ticks;
};

struct ProcStat {
    std::optional<CpuTicks> aggregate;
    std::vector<ProcCpu> cpus; // Sorted by CPU number. A malformed counter line still names an online CPU.
};

// Parses the leading cpu/cpuN lines. Returns true if a following non-CPU line
// was seen, so a reader with a full buffer can tell whether to grow and retry.
bool parseProcStat(QByteArrayView bytes, ProcStat &result);

enum class CpuSamplePart {
    Usage = 1 << 0, // Regular ticks. Reads /proc/stat and advances the usage baseline.
    Online = 1 << 1, // Optional /proc/stat read on immediate ticks, without advancing the baseline.
    Clocks = 1 << 2,
    CoreTemperatures = 1 << 3,
    PackageTemperatures = 1 << 4,
    Power = 1 << 5,
    Load = 1 << 6,
    UsageBaseline = 1 << 7, // Immediate ticks. Seeds usage without emitting a delta.
};
Q_DECLARE_FLAGS(CpuSampleParts, CpuSamplePart)
Q_DECLARE_OPERATORS_FOR_FLAGS(CpuSampleParts)

struct CpuSampleTime {
    std::chrono::nanoseconds monotonic;
    std::chrono::nanoseconds boottime;
    // The live boottime read was bracketed by two monotonic reads.
    std::chrono::nanoseconds uncertainty{};
};

inline bool sampleCrossedSuspend(const CpuSampleTime &previous, const CpuSampleTime &now)
{
    // Require non-overlapping offset bounds to avoid treating the time spent
    // between the live clock reads as suspend. Injected clocks can be exact.
    return now.boottime - now.monotonic > previous.boottime - previous.monotonic + previous.uncertainty;
}

enum class CpuCoreTemperatureReason : quint8 { NotSampled, None, NoCoreSensor, ReadFailed };

enum class CpuTemperatureState : quint8 { Normal, High, Critical };
enum class CpuTemperatureLimitSource : quint8 { Default, Chip, Derived };

struct CpuTemperatureLimits {
    int highCelsius = 80;
    int criticalCelsius = 95;
    CpuTemperatureLimitSource source = CpuTemperatureLimitSource::Default;
    bool operator==(const CpuTemperatureLimits &) const = default;

    CpuTemperatureState state(int celsius) const;
};

enum class CpuClockNote : quint8 { Sysfs, Precise, TooIdle, Restarting, Failed };
enum class CpuClockReason : quint8 {
    None, MissingPmu, Reference, Permission, AccessUnknown, Refused, Unsupported, Files, Offline, Open,
    Starting, Read, PartialActivity, LowActivity
};
enum class CounterAccess : quint8 { Untested, Granted, Denied, Unavailable };

struct ClockStatus {
    CpuClockReason reason = CpuClockReason::None;
    int error = 0; // errno for open failures
    int affected = 0; // busy CPUs restarting or below the activity floor
    bool precise = false;
    bool operator==(const ClockStatus &) const = default;
};

enum class ClockSupport : quint8 { Unknown, Missing, NoBase, Supported };

// Only AboutWindow carries these observations across visits. The sampler
// takes a copy with the generation and returns it with the current sample.
struct ClockPolicy {
    ClockSupport support = ClockSupport::Unknown;
    std::optional<int> live, refused;
    bool capable = false, observed = false, referencePending = false;
    CpuClockReason rejection = CpuClockReason::None;
    QList<int> rejectedOnline;
    bool operator==(const ClockPolicy &) const = default;
    void observe(ClockSupport cpu, std::optional<int> value);
    CpuClockReason unavailable() const;
};
bool effectivePerfCapability();
ClockSupport clockSupport(const SystemPaths &paths, std::optional<unsigned> localBase = {});

// Worker-only event source. Open transfers fd ownership (negative errno
// on failure). The member is opened with the leader fd. No GUI or helper.
class ClockCounters
{
public:
    struct Endpoint {
        quint64 count, enabled, running, aperf, mperf;
    };
    virtual ~ClockCounters() = default;
    virtual int discover() = 0; // zero or errno
    virtual std::optional<int> liveValue() = 0;
    virtual void closeLive() {}
    virtual unsigned localBaseMHz() = 0;
    virtual std::optional<unsigned> baseMHz(int cpu) = 0; // called only on a temporary probe thread
    virtual int openEvent(int cpu, int leader) = 0;
    // Returns byte count or negative errno.
    virtual ssize_t readGroup(int cpu, int leader, Endpoint &out) = 0;
};

struct CpuReading {
    int cpu;
    std::optional<bool> online;
    CpuCoreTemperatureReason coreTemperatureReason = CpuCoreTemperatureReason::NotSampled;
    std::optional<double> usagePercent;
    std::optional<double> clockMHz;
    std::optional<int> coreCelsius;
    CpuTemperatureState coreTemperatureState = CpuTemperatureState::Normal;
    CpuClockNote clockNote = CpuClockNote::Sysfs;
    std::optional<double> busyTicks{}; // Same interval and weights as Speed.
};

struct CpuClockReading {
    int cpu;
    std::optional<double> mhz;
    CpuKind kind = CpuKind::Plain;
    bool operator==(const CpuClockReading &) const = default;
};

enum class CpuSpeedState : quint8 {
    NoDelta, BusyWithoutClocks, Partial, Busy, Idle, NoClocks, IdleWithoutMeasuredClocks
};

// Keep the value and all its tooltip details together across immediate samples.
struct CpuSpeed {
    CpuSpeedState state = CpuSpeedState::NoDelta;
    int busyCpus = 0, missingBusyClocks = 0;
    std::optional<double> mhz, plainMeanMHz;
    std::optional<CpuClockReading> busiest, highest;
    ClockStatus clock{};
    int preciseCpus = 0, onlineCpus = 0;
    CpuClockNote idleCause = CpuClockNote::Sysfs; // dash on an idle group in a precise sample
    bool unavailable() const
    {
        return state == CpuSpeedState::BusyWithoutClocks || state == CpuSpeedState::NoClocks;
    }
    bool operator==(const CpuSpeed &) const = default;
};

enum class CpuTemperatureKind : quint8 { Package, Node };

struct CpuPackageTemperature {
    int packageId;
    int celsius;
    CpuTemperatureKind kind = CpuTemperatureKind::Package;
    CpuTemperatureLimits limits{};
    CpuTemperatureState state = CpuTemperatureState::Normal;
};

struct CpuCoreTemperature {
    int core;
    int celsius;
    CpuTemperatureLimits limits;
    CpuTemperatureState state;
    bool operator==(const CpuCoreTemperature &) const = default;
};

struct CpuTemperatureFallback {
    CpuCoreTemperature hottest;
    std::optional<CpuCoreTemperature> moreSevere;
    bool operator==(const CpuTemperatureFallback &) const = default;
};

enum class CpuTemperatureReason { None, ReadFailed };
enum class CpuPowerPresence { Unknown, Present, Absent };
enum class CpuPowerState { Baseline, Available, Unavailable };
enum class CpuPowerReason { None, Access, NoInterface, ReadFailed, IncompleteZones };
QString cpuPowerReasonText(CpuPowerReason reason);

enum class RaplPolicy { Unknown, Unavailable, Off, Partial, On };

struct RaplZoneAccess {
    QString name;
    std::optional<unsigned> mode; // energy_uj permission bits, independent of the fresh open.
    std::optional<quint64> inode;
};

struct RaplAccess {
    RaplPolicy policy = RaplPolicy::Unknown;
    QString prefix;
    QList<RaplZoneAccess> zones;
    std::optional<bool> readable; // All selected files opened as this user, unset without a complete set.
    QList<RaplZoneAccess> worldReadableAliases;
};

// Worker only. Does not sample energy or touch the CPU page's held files.
RaplAccess readRaplAccess(const SystemPaths &paths, std::stop_token stop = {});

struct CpuPowerReading {
    CpuPowerState state;
    CpuPowerReason reason = CpuPowerReason::None;
    std::optional<double> watts;
};

struct CpuSnapshot {
    qint64 timeMs = 0; // CLOCK_BOOTTIME, in milliseconds (includes time suspended).
    CpuSampleTime sampleTime{};
    std::optional<CpuTicks> aggregateTicks; // Raw /proc/stat; sharing input for Applications in step 4.
    std::vector<CpuReading> cpus;
    std::optional<double> totalPercent, pPercent, ePercent, pCapacity;
    bool breakBefore = false;
    bool usageInterrupted = false; // Awaiting the first valid point after a gap.
    quint64 clockGeneration = 0;
    ClockPolicy clockPolicy;
    CounterAccess counterAccess = CounterAccess::Untested;
    ClockStatus counterAttempt{}; // last open result, independent of retained Speed
    CpuSpeed speed;
    std::optional<CpuSpeed> pSpeed, eSpeed;
    std::vector<CpuPackageTemperature> packageTemperatures;
    std::optional<int> temperatureCelsius, hottestCoreCelsius;
    std::optional<CpuTemperatureFallback> coreTemperatureFallback;
    bool temperatureFromCore = false;
    bool temperatureSensorsKnown = false;
    bool hasTemperatureSensors = false, hasCoreTemperatureSensors = false;
    CpuTemperatureReason temperatureReason = CpuTemperatureReason::None;
    std::optional<CpuPowerReading> power;
    std::optional<std::array<double, 3>> load;

    // A baseline or a transient read error still belongs to a visible source.
    CpuPowerPresence powerPresence() const
    {
        if (!power)
            return CpuPowerPresence::Unknown;
        return power->reason == CpuPowerReason::Access || power->reason == CpuPowerReason::NoInterface
            ? CpuPowerPresence::Absent : CpuPowerPresence::Present;
    }
};

// Worker only. The collector owns its reusable snapshot and file descriptors.
class CpuCollector
{
public:
    using Clock = std::function<CpuSampleTime()>;

    enum class FixtureFiles { Reopen, KeepOpen };
    CpuCollector(SystemPaths paths, const MachineInfo &machine, Clock clock = {},
                 FixtureFiles fixtures = FixtureFiles::Reopen, std::unique_ptr<ClockCounters> counters = {});
    ~CpuCollector();
    CpuCollector(const CpuCollector &) = delete;
    CpuCollector &operator=(const CpuCollector &) = delete;

    // Valid until the next sample or destruction. A cancelled sample returns nullptr.
    // Sensor-only samples use the latest observed online state (or the startup mask).
    const CpuSnapshot *sample(CpuSampleParts parts, std::stop_token stop = {},
                              std::chrono::milliseconds cadence = MemoryCollector::SampleInterval);
    // Applications captures at the process CPU reads, and finishes Usage only
    // after its own walk succeeds. Capturing alone does not change baselines.
    std::optional<CpuTicks> captureStat(std::stop_token stop);
    const CpuSnapshot *finishCapturedUsage(std::stop_token stop, CpuSamplePart part = CpuSamplePart::Usage,
                                           std::chrono::milliseconds cadence = MemoryCollector::SampleInterval);
    CpuSampleTime now() const;
    void resetUsageBaseline();

    // Serialized with sample(). Start before the first Clocks + UsageBaseline
    // of a visit. A different generation starts fresh. Stop also resets all
    // retry budgets and access state, including after a privilege change.
    void startCounters(quint64 generation, const ClockPolicy &policy = {});
    void stopCounters();
    void privilegesChanged();
    // Recheck the zone set on the next Power sample after a sampling break.
    void resetPowerBaseline();

private:
    struct Data;
    std::unique_ptr<Data> d;
};

qint64 cpuHistoryTimeMs(); // Same clock as CpuSnapshot::timeMs.
bool cpuSuspendedSince(const CpuSampleTime &sample);
}
