// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "cpudata.h"
#include "clockcounters_p.h"
#include "raplselect.h"
#include "data/samplefile_p.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QObject>
#include <QVarLengthArray>

#include <algorithm>
#include <bitset>
#include <cerrno>
#include <charconv>
#include <climits>
#include <cmath>
#include <dirent.h>
#include <sys/stat.h>
#include <tuple>
#include <time.h>
#include <utility>

using namespace Qt::StringLiterals;
using namespace std::chrono;

namespace About
{
using Detail::Fd;
using Detail::number;
using Detail::SampleFile;

namespace
{
bool space(char c)
{
    return c == ' ' || c == '\t';
}

std::optional<CpuTicks> parseTicks(const char *pos, const char *end)
{
    // Same fields as parseSystemCpu(). Linux already includes guest and
    // guest_nice in user and nice. Older sources may lack the last four fields.
    CpuTicks fields{};
    for (size_t i = 0; i < fields.size(); ++i) {
        while (pos != end && space(*pos)) {
            ++pos;
        }
        if (pos == end) {
            return i >= 4 ? std::optional(fields) : std::nullopt;
        }
        const auto [last, error] = std::from_chars(pos, end, fields[i]);
        if (error != std::errc() || (last != end && !space(*last))) {
            return std::nullopt;
        }
        pos = last;
    }
    return fields;
}

int wholeCelsius(int milliCelsius)
{
    return int(std::round(double(milliCelsius) / 1000));
}

CpuTemperatureLimits intelTemperatureLimits(const QString &pathPrefix)
{
    // coretemp exposes Ttarget (max) and TjMax (crit) in signed millidegrees.
    const auto limit = [&](const QString &suffix) {
        return wholeCelsius(SampleFile(pathPrefix + suffix).readSensor<int>(false).value_or(0));
    };
    const int high = limit(u"max"_s);
    const int critical = limit(u"crit"_s);
    if (critical > 0 && high > 0 && high < critical)
        return {high, critical, CpuTemperatureLimitSource::Chip};
    if (critical > 15)
        return {critical - 15, critical, CpuTemperatureLimitSource::Derived};
    return {};
}

QByteArray readAttribute(const QDir &dir, const QString &name)
{
    QFile file(dir.filePath(name));
    return file.open(QIODevice::ReadOnly | QIODevice::Unbuffered) ? file.read(128).trimmed() : QByteArray();
}

Fd openAt(int dir, const char *name)
{
    Fd file;
    do {
        file.reset(::openat(dir, name, O_RDONLY | O_CLOEXEC));
    } while (file.value < 0 && errno == EINTR);
    return file;
}

QByteArray readAttribute(const Fd &dir, const char *name)
{
    const auto file = openAt(dir.value, name);
    char bytes[128];
    const auto n = file.value < 0 ? -1 : ::pread(file.value, bytes, sizeof(bytes), 0);
    return n > 0 ? QByteArray(bytes, n).trimmed() : QByteArray();
}

// AMD node numbers use the PCI slot, independently of the hwmon index.
std::optional<int> amdNodeFromPciAddress(QByteArrayView address)
{
    if (address.size() != 12 || address[4] != ':' || address[7] != ':' || address[10] != '.')
        return {};
    const auto hex = [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); };
    if (!std::ranges::all_of(address.first(4), hex) || !std::ranges::all_of(address.sliced(5, 2), hex)
        || !std::ranges::all_of(address.sliced(8, 2), hex) || address[11] < '0' || address[11] > '7') {
        return {};
    }
    int slot = 0;
    std::from_chars(address.data() + 8, address.data() + 10, slot, 16);
    return slot >= 0x18 && slot <= 0x1f ? std::optional(slot - 0x18) : std::nullopt;
}

std::optional<int> amdNode(const QDir &hwmon)
{
    const auto target = QFile::symLinkTarget(hwmon.filePath(u"device"_s));
    if (const auto node = amdNodeFromPciAddress(QFileInfo(target).fileName().toLatin1()))
        return node;

    QFile uevent(hwmon.filePath(u"device/uevent"_s));
    if (uevent.open(QIODevice::ReadOnly)) {
        while (!uevent.atEnd()) {
            const auto line = uevent.readLine();
            if (line.startsWith("PCI_SLOT_NAME="))
                return amdNodeFromPciAddress(QByteArrayView(line).sliced(14).trimmed());
        }
    }
    return {};
}

CpuSampleTime liveTime()
{
    const auto readClock = [](clockid_t clock) {
        timespec ts{};
        ::clock_gettime(clock, &ts);
        return seconds(ts.tv_sec) + nanoseconds(ts.tv_nsec);
    };
    const auto before = readClock(CLOCK_MONOTONIC);
    const auto boot = readClock(CLOCK_BOOTTIME);
    const auto after = readClock(CLOCK_MONOTONIC);
    return {after, boot, after - before};
}

struct Interval {
    double busy = 0;
    double total = 0;
};

std::optional<Interval> difference(const CpuTicks &prev, const CpuTicks &now)
{
    Interval delta;
    for (size_t i = 0; i < now.size(); ++i) {
        if (now[i] < prev[i]) {
            return std::nullopt; // Includes a revision of Linux's iowait counter.
        }
        const auto ticks = double(now[i] - prev[i]);
        delta.total += ticks;
        if (i != 3 && i != 4) { // Busy excludes idle and iowait, as in systemdata.cpp.
            delta.busy += ticks;
        }
    }
    return delta.total > 0 ? std::optional(delta) : std::nullopt;
}

std::optional<std::array<double, 3>> parseLoad(QByteArrayView bytes)
{
    std::array<double, 3> load;
    for (auto &value : load) {
        bytes = bytes.trimmed();
        const auto [last, error] = std::from_chars(bytes.begin(), bytes.end(), value);
        if (error != std::errc() || !std::isfinite(value) || value < 0
            || (last != bytes.end() && !space(*last))) {
            return std::nullopt;
        }
        bytes = bytes.sliced(last - bytes.begin());
    }
    return load;
}

CpuPowerReason powerError(ssize_t n)
{
    if (n == -EACCES || n == -EPERM) {
        return CpuPowerReason::Access;
    }
    // A held file of a removed zone gives ENODEV.
    return n == -ENOENT || n == -ENODEV || n == -EOPNOTSUPP ? CpuPowerReason::NoInterface : CpuPowerReason::ReadFailed;
}
}

bool parseProcStat(QByteArrayView bytes, ProcStat &result)
{
    result.aggregate.reset();
    result.cpus.clear();
    bool first = true, ordered = true;
    while (!bytes.isEmpty() && bytes.startsWith("cpu")) {
        const auto newline = bytes.indexOf('\n');
        const auto line = (newline < 0 ? bytes : bytes.first(newline)).trimmed();
        const auto *pos = line.begin() + 3;
        const auto *end = line.end();
        if (pos != end && space(*pos) && first) {
            result.aggregate = parseTicks(pos, end);
        } else {
            int cpu = 0;
            const auto [last, error] = std::from_chars(pos, end, cpu);
            if (error != std::errc() || cpu < 0 || (last != end && !space(*last))) {
                break;
            }
            ordered &= result.cpus.empty() || result.cpus.back().cpu < cpu;
            result.cpus.push_back({cpu, parseTicks(last, end)});
        }
        first = false;
        bytes = newline < 0 ? QByteArrayView() : bytes.sliced(newline + 1);
    }
    if (!ordered) {
        std::ranges::sort(result.cpus, {}, &ProcCpu::cpu);
        // A repeated CPU number names an online CPU but has no trustworthy counters.
        auto to = result.cpus.begin();
        for (auto from = to; from != result.cpus.end(); ++from) {
            if (to != result.cpus.begin() && (to - 1)->cpu == from->cpu) {
                (to - 1)->ticks.reset();
            } else {
                *to++ = *from;
            }
        }
        result.cpus.erase(to, result.cpus.end());
    }
    return !bytes.isEmpty() && (bytes.contains('\n') || !QByteArrayView("cpu").startsWith(bytes));
}

CpuTemperatureState CpuTemperatureLimits::state(int celsius) const
{
    if (celsius >= criticalCelsius)
        return CpuTemperatureState::Critical;
    if (celsius >= highCelsius)
        return CpuTemperatureState::High;
    return CpuTemperatureState::Normal;
}

QString cpuPowerReasonText(CpuPowerReason reason)
{
    switch (reason) {
    case CpuPowerReason::Access: return QObject::tr("needs read access to RAPL energy counters");
    case CpuPowerReason::NoInterface: return QObject::tr("no RAPL power interface");
    case CpuPowerReason::ReadFailed: return QObject::tr("could not read RAPL energy counters");
    case CpuPowerReason::IncompleteZones: return QObject::tr("incomplete RAPL zones");
    case CpuPowerReason::None: return {};
    }
    return {};
}

struct CpuCollector::Data {
    struct Cpu {
        CpuTopology topology;
        SampleFile clock;
        std::optional<bool> online;
        std::optional<CpuTicks> previous, current;
        std::optional<size_t> temperature;
    };

    struct Temperature {
        int package; // Package ID or AMD node number. -1 is unmapped.
        int core; // -1 denotes a package or node sensor.
        SampleFile input;
        bool mapped = false, online = false;
        std::optional<int> celsius;
        CpuTemperatureKind kind = CpuTemperatureKind::Package;
        CpuTemperatureLimits limits{};
        CpuTemperatureState state = CpuTemperatureState::Normal;
    };

    // The label, range and energy are all opened through one held directory.
    // Its files are gone for good once the zone is, even if another zone gets
    // the same name, so the energy always belongs to the label (#296, #437).
    struct RaplPackage {
        Fd zone;
        Fd energy;
        std::optional<quint64> range;
        quint64 previous = 0, current = 0;
    };

    SystemPaths paths;
    Clock clock;
    bool keepOpen;
    SampleFile statFile, loadFile;
    QByteArray statBuffer;
    ProcStat stat;
    std::vector<Cpu> cpus;
    std::vector<Temperature> temperatures;
    std::vector<RaplPackage> rapl;
    CpuPowerReason raplFailure = CpuPowerReason::NoInterface;
    nanoseconds retryRaplAt{}; // Discovery when empty, fresh-open check otherwise.
    int raplSearches = 0; // Left to do on consecutive samples, after zones went away.
    bool raplFound = false; // The energy files were there since the last discovery.
    bool raplMmio = false, raplMmioLocked = false;
    bool temperaturesKnown = false, temperatureRefresh = false;
    bool hasCoreTemperatureSensors = false;
    bool hybrid = false;
    bool pendingBreak = false; // The next point with usage values follows a gap.
    std::optional<CpuSampleTime> usageTime, powerTime;
    struct StatCapture {
        CpuSampleTime time;
        bool valid;
    };
    std::optional<StatCapture> capturedStat;
    CpuSnapshot out;
    std::unique_ptr<ClockCounters> counters;
    ClockPolicy clockPolicy;
    std::unique_ptr<Detail::ClockSession> session;
    quint64 generation = 0;

    Data(SystemPaths paths, const MachineInfo &machine, Clock clock);
    Cpu makeCpu(const CpuTopology &entry) const;
    bool readStat(std::stop_token stop);
    void updateOnline();
    void readUsage(const CpuSampleTime &now, bool statValid, bool measure, milliseconds cadence);
    bool readClocks(std::stop_token stop);
    void calculateSpeed(bool preciseSample);
    bool usageGap(const CpuSampleTime &now, bool measure, milliseconds cadence) const;
    void mapTemperatures();
    void updateTemperatureOnline();
    bool discoverTemperatures(std::stop_token stop);
    bool discoverIntelTemperatures(const QList<QDir> &coretemp, std::vector<Temperature> &found, std::stop_token stop);
    bool discoverAmdTemperatures(QList<QDir> devices, bool zenpower, std::vector<Temperature> &found, std::stop_token stop);
    bool readTemperatures(CpuSampleParts parts, std::stop_token stop);
    void invalidateRapl();
    void loseRapl();
    bool discoverRapl(std::stop_token stop);
    enum class RaplCheck { Keep, Replaced, Missing, Denied };
    RaplCheck recheckRapl(std::stop_token stop) const;
    bool readPower(std::stop_token stop, milliseconds cadence);
    void readLoad();
    const CpuSnapshot *sample(CpuSampleParts parts, std::stop_token stop, milliseconds cadence,
                              std::optional<StatCapture> capture = {});
};

CpuCollector::Data::Data(SystemPaths systemPaths, const MachineInfo &machine, Clock sampleClock)
    : paths(std::move(systemPaths))
    , clock(sampleClock ? std::move(sampleClock) : Clock(liveTime))
    , keepOpen(paths.root == SystemPaths{}.root)
    , statFile(paths.path(u"proc/stat"_s))
    , loadFile(paths.path(u"proc/loadavg"_s))
    // Allow enough space for all known CPU lines in one read, even on large
    // systems. Each line has an ID and up to ten uint64 counters.
    , statBuffer(std::max<qsizetype>(4096, 224 * (machine.cpuTopology.size() + 2)), Qt::Uninitialized)
{
    cpus.reserve(machine.cpuTopology.size());
    stat.cpus.reserve(machine.cpuTopology.size());
    out.cpus.reserve(machine.cpuTopology.size());
    for (const auto &entry : machine.cpuTopology) {
        cpus.push_back(makeCpu(entry));
    }
    std::ranges::sort(cpus, {}, [](const Cpu &cpu) { return cpu.topology.cpu; });
    const auto has = [&](CpuKind kind) {
        return std::ranges::any_of(cpus, [kind](const Cpu &cpu) { return cpu.topology.kind == kind; });
    };
    hybrid = has(CpuKind::Performance) && has(CpuKind::Efficiency);
}

CpuCollector::Data::Cpu CpuCollector::Data::makeCpu(const CpuTopology &entry) const
{
    return {entry, SampleFile(paths.path(u"sys/devices/system/cpu/cpu%1/cpufreq/scaling_cur_freq"_s.arg(entry.cpu))),
            entry.online, {}, {}, {}};
}

namespace
{
bool readCpuStat(SampleFile &statFile, QByteArray &statBuffer, ProcStat &stat, bool keepOpen, std::stop_token stop)
{
    constexpr qsizetype MaxStatBuffer = 8 * 1024 * 1024;
    while (!stop.stop_requested()) {
        const auto n = statFile.read(statBuffer.data(), size_t(statBuffer.size()), keepOpen);
        if (n <= 0) {
            statFile.fd.reset();
            return false;
        }
        const bool endOfCpuLines = parseProcStat(QByteArrayView(statBuffer.constData(), n), stat);
        if (n < statBuffer.size() || endOfCpuLines) {
            return stat.aggregate.has_value();
        }
        // A full prefix ending at a newline may still omit the next CPU line.
        if (statBuffer.size() >= MaxStatBuffer) {
            statFile.fd.reset();
            return false;
        }
        statBuffer.resize(std::min(statBuffer.size() * 2, MaxStatBuffer));
    }
    return false;
}
}

bool CpuCollector::Data::readStat(std::stop_token stop)
{
    return readCpuStat(statFile, statBuffer, stat, keepOpen, stop);
}

void CpuCollector::Data::updateOnline()
{
    bool changed = false;
    const auto offline = [&](Cpu &cpu) {
        changed |= cpu.online != false;
        cpu.online = false;
        cpu.current.reset();
        cpu.clock.fd.reset();
    };
    auto at = cpus.begin();
    for (const auto &line : stat.cpus) {
        while (at != cpus.end() && at->topology.cpu < line.cpu) {
            offline(*at++);
        }
        if (at == cpus.end() || at->topology.cpu != line.cpu) {
            CpuTopology unknown;
            unknown.cpu = line.cpu;
            at = cpus.insert(at, makeCpu(unknown));
            temperatureRefresh = temperaturesKnown;
        }
        if (at->online == false) {
            at->clock.blocked = false;
            temperatureRefresh = temperaturesKnown;
        }
        changed |= at->online != true;
        at->online = true;
        at->current = line.ticks;
        ++at;
    }
    for (; at != cpus.end(); ++at) {
        offline(*at);
    }
    if (changed) {
        invalidateRapl();
        updateTemperatureOnline();
    }
}

bool CpuCollector::Data::usageGap(const CpuSampleTime &now, bool measure, milliseconds cadence) const
{
    return usageTime && (sampleCrossedSuspend(*usageTime, now)
        || (measure && now.monotonic - usageTime->monotonic > 3 * cadence / 2));
}

void CpuCollector::Data::readUsage(const CpuSampleTime &now, bool statValid, bool measure, milliseconds cadence)
{
    if (!statValid) {
        // The next good sample only re-baselines (#67).
        for (auto &cpu : cpus)
            cpu.previous.reset();
        pendingBreak |= usageTime.has_value();
        usageTime.reset();
        return;
    }

    // A delta across a pause or suspend would be a long stale average
    // (#70): re-baseline instead, and break the line at the next point.
    // A page switch deliberately restarts the timer. Its immediate sample
    // seeds a new interval even when the previous regular tick is old.
    const bool gap = usageGap(now, measure, cadence);
    usageTime = now;
    pendingBreak |= gap;
    double total = 0, pBusy = 0, eBusy = 0, plainBusy = 0;
    int online = 0, pOnline = 0, plainOnline = 0;
    for (size_t i = 0; i < cpus.size(); ++i) {
        auto &cpu = cpus[i];
        if (!cpu.online.value_or(false)) {
            cpu.previous.reset();
            continue;
        }
        const bool p = cpu.topology.kind == CpuKind::Performance;
        const bool plain = cpu.topology.kind == CpuKind::Plain;
        ++online;
        pOnline += p;
        plainOnline += plain;
        const auto previous = std::exchange(cpu.previous, cpu.current);
        if (!measure || gap || !previous || !cpu.current) {
            continue;
        }
        if (const auto delta = difference(*previous, *cpu.current)) {
            total += delta->total;
            (p ? pBusy : plain ? plainBusy : eBusy) += delta->busy;
            out.cpus[i].busyTicks = delta->busy;
            out.cpus[i].usagePercent = 100 * delta->busy / delta->total;
        }
    }
    const bool split = hybrid && online > 0 && plainOnline == 0;
    if (split) {
        out.pCapacity = double(pOnline) / online;
    }
    if (total > 0) {
        out.breakBefore = std::exchange(pendingBreak, false);
        if (split) {
            out.pPercent = 100 * pBusy / total;
            out.ePercent = 100 * eBusy / total;
            out.totalPercent = *out.pPercent + *out.ePercent;
        } else {
            out.totalPercent = 100 * (pBusy + eBusy + plainBusy) / total;
        }
    }
}

bool CpuCollector::Data::readClocks(std::stop_token stop)
{
    for (size_t i = 0; i < cpus.size(); ++i) {
        if (stop.stop_requested()) {
            return false;
        }
        auto &cpu = cpus[i];
        auto &reading = out.cpus[i];
        if (!reading.online.value_or(false)) {
            continue;
        }
        int error = 0;
        auto khz = cpu.clock.readSensor<quint64>(keepOpen, &error);
        if (error && session && session->releaseForSysfs(error, out.timeMs))
            khz = cpu.clock.readSensor<quint64>(keepOpen, &error);
        if (!khz || *khz == 0) {
            continue;
        }
        reading.clockMHz = double(*khz / 1000 + (*khz % 1000 >= 500));
    }
    return true;
}

namespace
{
struct SpeedTotals {
    double clockSum = 0, busiest = 0, weightedClock = 0, busyWithClock = 0;
    int clocks = 0;
    bool measured = false, measuredClock = false;

    // Sorted CPU order and strict comparisons keep the lower CPU on ties.
    void add(CpuSpeed &speed, const CpuReading &reading, std::optional<double> busy, CpuKind kind)
    {
        if (reading.clockMHz) {
            if (!speed.highest || *reading.clockMHz > *speed.highest->mhz)
                speed.highest = CpuClockReading{reading.cpu, reading.clockMHz, kind};
            clockSum += *reading.clockMHz;
            ++clocks;
        }
        if (!busy)
            return;
        measured = true;
        measuredClock |= reading.clockMHz.has_value();
        if (*busy == 0)
            return;
        ++speed.busyCpus;
        if (*busy > busiest) {
            busiest = *busy;
            speed.busiest = CpuClockReading{reading.cpu, reading.clockMHz, kind};
        }
        if (!reading.clockMHz) {
            ++speed.missingBusyClocks;
            return;
        }
        busyWithClock += *busy;
        weightedClock += *busy * *reading.clockMHz;
    }

    void finish(CpuSpeed &speed) const
    {
        if (clocks)
            speed.plainMeanMHz = clockSum / clocks;
        // An idle group's cause applies only to its "—": clocks from CPUs
        // without a usage delta never make the group Idle (§2 row 7, #359).
        if (!speed.clock.precise || !measured || speed.busyCpus || measuredClock)
            speed.idleCause = CpuClockNote::Sysfs;
        if (!measured)
            return;
        if (speed.busyCpus && busyWithClock == 0) {
            speed.state = CpuSpeedState::BusyWithoutClocks;
        } else if (busyWithClock > 0) {
            speed.state = speed.missingBusyClocks ? CpuSpeedState::Partial : CpuSpeedState::Busy;
            speed.mhz = weightedClock / busyWithClock;
        } else if (measuredClock) {
            speed.state = CpuSpeedState::Idle;
            speed.mhz = speed.plainMeanMHz;
        } else {
            speed.state = (clocks || speed.clock.precise) ? CpuSpeedState::IdleWithoutMeasuredClocks
                                                        : CpuSpeedState::NoClocks;
        }
    }
};
}

void CpuCollector::Data::calculateSpeed(bool preciseSample)
{
    SpeedTotals all, p, e;
    // pCapacity is the split decision, including when one type is entirely offline.
    if (out.pCapacity) {
        out.pSpeed.emplace();
        out.eSpeed.emplace();
        out.pSpeed->clock = out.eSpeed->clock = out.speed.clock;
    }
    for (size_t i = 0; i < cpus.size(); ++i) {
        const auto kind = cpus[i].topology.kind;
        const auto busy = out.cpus[i].busyTicks;
        const auto &reading = out.cpus[i];
        if (preciseSample) {
            session->addCoverage(out.speed, i);
            if (out.pCapacity)
                session->addCoverage(kind == CpuKind::Performance ? *out.pSpeed : *out.eSpeed, i);
        }
        all.add(out.speed, reading, busy, hybrid ? kind : CpuKind::Plain);
        if (out.pCapacity) {
            if (kind == CpuKind::Performance)
                p.add(*out.pSpeed, reading, busy, kind);
            else if (kind == CpuKind::Efficiency)
                e.add(*out.eSpeed, reading, busy, kind);
        }
    }
    all.finish(out.speed);
    if (out.pCapacity) {
        p.finish(*out.pSpeed);
        e.finish(*out.eSpeed);
    }
}

bool CpuCollector::Data::discoverTemperatures(std::stop_token stop)
{
    const QDir hwmon(paths.path(u"sys/class/hwmon"_s));
    QList<QDir> coretemp, k10temp, zenpower;
    for (const auto &entry : hwmon.entryList({u"hwmon*"_s}, QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (stop.stop_requested()) {
            return false;
        }
        QDir device(hwmon.filePath(entry));
        const auto driver = readAttribute(device, u"name"_s);
        if (driver == "coretemp")
            coretemp.append(std::move(device));
        else if (driver == "k10temp")
            k10temp.append(std::move(device));
        else if (driver == "zenpower")
            zenpower.append(std::move(device));
    }

    std::vector<Temperature> found;
    const bool complete = !coretemp.isEmpty() ? discoverIntelTemperatures(coretemp, found, stop)
        : !k10temp.isEmpty() ? discoverAmdTemperatures(std::move(k10temp), false, found, stop)
                            : discoverAmdTemperatures(std::move(zenpower), true, found, stop);
    if (!complete)
        return false;

    std::ranges::sort(found, {}, [](const Temperature &sensor) { return std::pair(sensor.package, sensor.core); });
    temperatures = std::move(found);
    temperaturesKnown = true;
    temperatureRefresh = false;
    const auto packageCount = std::ranges::count(temperatures, -1, &Temperature::core);
    hasCoreTemperatureSensors = size_t(packageCount) != temperatures.size();
    out.packageTemperatures.reserve(packageCount);
    mapTemperatures();
    return true;
}

bool CpuCollector::Data::discoverIntelTemperatures(const QList<QDir> &coretemp,
                                                     std::vector<Temperature> &found, std::stop_token stop)
{
    int onlyPackage = -1;
    if (coretemp.size() == 1) {
        for (const auto &cpu : cpus) {
            if (const auto id = cpu.topology.packageId) {
                if (onlyPackage >= 0 && *id != onlyPackage) {
                    onlyPackage = -1;
                    break;
                }
                onlyPackage = *id;
            }
        }
    }

    for (const auto &device : coretemp) {
        const auto firstSensor = found.size();
        std::optional<int> package;
        bool ambiguousPackage = false;
        for (const auto &file : device.entryList({u"temp*_label"_s}, QDir::Files)) {
            if (stop.stop_requested()) {
                return false;
            }
            const auto label = readAttribute(device, file);
            const auto addSensor = [&](int packageId, int core) {
                const auto prefix = device.filePath(file.chopped(5));
                found.push_back({packageId, core, SampleFile(prefix + u"input"_s), false, false, {},
                                 CpuTemperatureKind::Package, intelTemperatureLimits(prefix)});
            };
            if (label.startsWith("Package id ")) {
                if (const auto id = number<int>(QByteArrayView(label).sliced(11)); id && *id >= 0) {
                    ambiguousPackage |= package && package != id;
                    package = id;
                    addSensor(*id, -1);
                }
            } else if (label.startsWith("Core ")) {
                if (const auto core = number<int>(QByteArrayView(label).sliced(5)); core && *core >= 0) {
                    addSensor(-1, *core);
                }
            }
        }
        for (auto i = firstSensor; i < found.size(); ++i) {
            if (found[i].core != -1) {
                found[i].package = ambiguousPackage ? -1 : package.value_or(onlyPackage);
            }
        }
    }
    return true;
}

bool CpuCollector::Data::discoverAmdTemperatures(QList<QDir> devices, bool zenpower,
                                                   std::vector<Temperature> &found, std::stop_token stop)
{
    std::ranges::stable_sort(devices, {}, [](const QDir &device) {
        return number<unsigned>(device.dirName().sliced(5).toLatin1()).value_or(UINT_MAX);
    });
    std::bitset<8> used;
    int nextNode = 0;
    for (const auto &device : std::as_const(devices)) {
        if (stop.stop_requested())
            return false;
        const auto labels = device.entryList({u"temp*_label"_s}, QDir::Files | QDir::System);
        QString die, control;
        for (const auto &file : labels) {
            if (stop.stop_requested())
                return false;
            const auto attribute = readAttribute(device, file);
            QByteArrayView label(attribute);
            if (zenpower && label.startsWith("cpu")) {
                const auto space = label.indexOf(' ');
                if (space <= 3 || !std::ranges::all_of(label.sliced(3, space - 3), [](char c) { return c >= '0' && c <= '9'; }))
                    continue;
                label = label.sliced(space + 1);
            }
            if (label == "Tdie")
                die = file;
            else if (label == "Tctl")
                control = file;
        }

        const auto &label = die.isEmpty() ? control : die;
        QString input;
        if (!label.isEmpty())
            input = label.chopped(5) + u"input"_s;
        else if (!zenpower && labels.isEmpty() && device.exists(u"temp1_input"_s))
            input = u"temp1_input"_s;
        else
            continue;

        int id = -1;
        if (const auto node = amdNode(device); node && !used.test(*node)) {
            id = *node;
            used.set(id);
            nextNode = std::max(nextNode, id + 1);
        }
        found.push_back({id, -1, SampleFile(device.filePath(input)), false, false, {}, CpuTemperatureKind::Node});
    }
    for (auto &sensor : found) {
        if (sensor.package < 0)
            sensor.package = nextNode++;
    }
    return true;
}

void CpuCollector::Data::mapTemperatures()
{
    const auto key = [](const Temperature &s) { return std::pair(s.package, s.core); };
    for (auto &cpu : cpus) {
        cpu.temperature.reset();
        if (!cpu.topology.packageId || !cpu.topology.coreId) {
            continue;
        }
        const auto ids = std::pair(*cpu.topology.packageId, *cpu.topology.coreId);
        const auto sensor = std::ranges::lower_bound(temperatures, ids, {}, key);
        if (sensor != temperatures.end() && key(*sensor) == ids) {
            sensor->mapped = true;
            cpu.temperature = size_t(sensor - temperatures.begin());
        }
    }
    updateTemperatureOnline();
}

void CpuCollector::Data::updateTemperatureOnline()
{
    for (auto &sensor : temperatures) {
        sensor.online = false;
    }
    for (const auto &cpu : cpus) {
        if (cpu.temperature && cpu.online.value_or(false)) {
            temperatures[*cpu.temperature].online = true;
        }
    }
    for (auto &sensor : temperatures) {
        if (sensor.mapped && !sensor.online) {
            sensor.input.fd.reset();
        }
    }
}

bool CpuCollector::Data::readTemperatures(CpuSampleParts parts, std::stop_token stop)
{
    if ((!temperaturesKnown || temperatureRefresh) && !discoverTemperatures(stop)) {
        return false;
    }
    const bool readPackages = parts.testFlag(CpuSamplePart::PackageTemperatures);
    out.temperatureSensorsKnown = true;
    out.hasTemperatureSensors = !temperatures.empty();
    out.hasCoreTemperatureSensors = hasCoreTemperatureSensors;
    const bool readCores = hasCoreTemperatureSensors && parts.testFlag(CpuSamplePart::CoreTemperatures);
    const bool fallback = readPackages && std::ranges::none_of(temperatures, [](const Temperature &sensor) {
        return sensor.core == -1;
    });
    const Temperature *hottestCore = nullptr;
    const Temperature *mostSevereCore = nullptr;
    for (auto &sensor : temperatures) {
        if (stop.stop_requested()) {
            return false;
        }
        const bool package = sensor.core == -1;
        if (package ? !readPackages : ((!readCores && !fallback) || (sensor.mapped && !sensor.online))) {
            continue;
        }
        sensor.celsius.reset();
        sensor.state = CpuTemperatureState::Normal;
        if (const auto milliC = sensor.input.readSensor<int>(keepOpen)) {
            sensor.celsius = wholeCelsius(*milliC);
            sensor.state = sensor.limits.state(*sensor.celsius);
            if (package) {
                out.packageTemperatures.push_back({sensor.package, *sensor.celsius, sensor.kind, sensor.limits, sensor.state});
                out.temperatureCelsius = std::max(out.temperatureCelsius, sensor.celsius);
            } else {
                if (sensor.celsius > out.hottestCoreCelsius) {
                    out.hottestCoreCelsius = sensor.celsius;
                    hottestCore = &sensor;
                }
                if (fallback && (!mostSevereCore || sensor.state > mostSevereCore->state))
                    mostSevereCore = &sensor;
            }
        }
    }
    if (fallback && hottestCore) {
        out.temperatureCelsius = out.hottestCoreCelsius;
        out.temperatureFromCore = true;
        const auto reading = [](const Temperature &sensor) {
            return CpuCoreTemperature{sensor.core, *sensor.celsius, sensor.limits, sensor.state};
        };
        out.coreTemperatureFallback = CpuTemperatureFallback{reading(*hottestCore), {}};
        if (mostSevereCore->state > hottestCore->state)
            out.coreTemperatureFallback->moreSevere = reading(*mostSevereCore);
    }
    if (readPackages && out.hasTemperatureSensors && !out.temperatureCelsius) {
        out.temperatureReason = CpuTemperatureReason::ReadFailed;
    }
    if (readCores) {
        for (size_t i = 0; i < cpus.size(); ++i) {
            const auto &cpu = cpus[i];
            auto &reading = out.cpus[i];
            using Reason = CpuCoreTemperatureReason;
            if (reading.online != true)
                continue;
            if (cpu.temperature) {
                const auto &sensor = temperatures[*cpu.temperature];
                reading.coreCelsius = sensor.celsius;
                reading.coreTemperatureState = sensor.state;
                reading.coreTemperatureReason = reading.coreCelsius ? Reason::None : Reason::ReadFailed;
            } else {
                reading.coreTemperatureReason = Reason::NoCoreSensor;
            }
        }
    }
    return true;
}

void CpuCollector::Data::invalidateRapl()
{
    // Hotplug may change the set of packages or dies. Drop held files and
    // every baseline together, even when another page observed the change.
    rapl.clear();
    powerTime.reset();
    retryRaplAt = {};
    raplSearches = 0;
}

void CpuCollector::Data::loseRapl()
{
    // A driver reload brings the zones back soon, maybe one by one and under
    // other names. Look on the next few samples, then once a minute.
    if (raplFound)
        raplSearches = 5;
    rapl.clear();
    raplFailure = CpuPowerReason::NoInterface;
}

namespace
{
struct RaplSelection {
    CpuPowerReason reason = CpuPowerReason::NoInterface;
    QString prefix;
    QStringList packages;
    std::vector<Fd> zones; // The directory each package's label was read from.
    QStringList mmio;
};

struct RaplCpu {
    int cpu;
    std::optional<bool> online;
    std::optional<int> package;
};

using RaplCpus = QVarLengthArray<RaplCpu, 64>;

Fd openZone(const QDir &powercap, const QString &name)
{
    return Fd(::open(QFile::encodeName(powercap.filePath(name)).constData(), O_PATH | O_DIRECTORY | O_CLOEXEC));
}

// Keep selection separate from energy reads. Only Preferences inspects the
// unused MMIO names, and those can never invalidate a selected primary set.
RaplSelection selectRapl(const SystemPaths &paths, const RaplCpus &cpus, std::stop_token stop)
{
    RaplSelection result;
    if (stop.stop_requested())
        return result;
    const QDir powercap(paths.path(u"sys/class/powercap"_s));
    DIR *dir = ::opendir(QFile::encodeName(powercap.path()).constData());
    if (!dir) {
        if (errno != ENOENT)
            result.reason = CpuPowerReason::ReadFailed;
        return result;
    }
    QStringList primary;
    while (!stop.stop_requested()) {
        errno = 0;
        const auto *entry = ::readdir(dir);
        if (!entry) {
            if (errno)
                result.reason = CpuPowerReason::ReadFailed;
            break;
        }
        if (entry->d_type != DT_DIR && entry->d_type != DT_LNK && entry->d_type != DT_UNKNOWN)
            continue;
        if (const auto prefix = Rapl::prefixOf(entry->d_name))
            (*prefix == Rapl::Prefix::Primary ? primary : result.mmio).append(QString::fromLatin1(entry->d_name));
    }
    ::closedir(dir);
    if (stop.stop_requested() || result.reason == CpuPowerReason::ReadFailed)
        return result;

    primary.sort();
    result.mmio.sort();
    for (const auto prefix : Rapl::order) {
        const auto &entries = prefix == Rapl::Prefix::Primary ? primary : result.mmio;
        if (entries.isEmpty())
            continue;
        std::vector<Rapl::Zone> zones;
        std::vector<Fd> dirs;
        zones.reserve(entries.size());
        dirs.reserve(entries.size());
        for (const auto &name : entries) {
            if (stop.stop_requested())
                return result;
            const auto &dir = dirs.emplace_back(openZone(powercap, name));
            zones.push_back({name.toStdString(), readAttribute(dir, "name").toStdString()});
        }
        const auto selected = Rapl::select(zones);
        if (selected.state == Rapl::State::Empty)
            continue;
        result.reason = CpuPowerReason::IncompleteZones;
        if (selected.state == Rapl::State::IncompleteZones)
            return result;
        QVarLengthArray<Rapl::Cpu, 64> topology;
        for (const auto &cpu : cpus) {
            auto package = cpu.package;
            if (!package && cpu.online == true) {
                if (stop.stop_requested())
                    return result;
                const auto path = u"sys/devices/system/cpu/cpu%1/topology/physical_package_id"_s.arg(cpu.cpu);
                package = SampleFile(paths.path(path)).readSensor<int>(false);
            }
            topology.append({cpu.online, package});
        }
        if (!selected.covers(topology))
            return result;
        for (auto i : selected.indices) {
            result.packages.append(entries[i]);
            result.zones.push_back(std::move(dirs[i]));
        }
        result.prefix = prefix == Rapl::Prefix::Primary ? u"intel-rapl"_s : u"intel-rapl-mmio"_s;
        result.reason = CpuPowerReason::None;
        break;
    }
    return result;
}

RaplZoneAccess energyAccess(const QString &name, const Fd &zone)
{
    struct stat info{};
    if (::fstatat(zone.value, "energy_uj", &info, 0) < 0 || !S_ISREG(info.st_mode))
        return {name, {}, {}};
    return {name, info.st_mode & 07777, info.st_ino};
}

RaplAccess readRaplAccess(const SystemPaths &paths, const RaplSelection &selected, std::stop_token stop)
{
    RaplAccess result;
    if (stop.stop_requested())
        return {};
    if (selected.reason == CpuPowerReason::NoInterface)
        result.policy = RaplPolicy::Unavailable;
    if (selected.reason != CpuPowerReason::None)
        return result;

    result.prefix = selected.prefix;
    bool readable = true, unknown = false;
    qsizetype granted = 0;
    for (qsizetype i = 0; i < selected.packages.size(); ++i) {
        if (stop.stop_requested())
            return {};
        const auto &zone = selected.zones[i];
        result.zones.append(energyAccess(selected.packages[i], zone));
        const auto probe = openAt(zone.value, "energy_uj");
        if (probe.value < 0 && powerError(-errno) == CpuPowerReason::NoInterface)
            result.zones.last() = {selected.packages[i], {}, {}}; // Gone since the line before.
        const auto mode = result.zones.last().mode;
        unknown |= !mode;
        granted += (mode.value_or(0) & S_IROTH) != 0;
        readable &= probe.value >= 0;
    }
    result.readable = readable;
    if (!unknown)
        result.policy = granted == 0 ? RaplPolicy::Off
            : granted == result.zones.size() ? RaplPolicy::On : RaplPolicy::Partial;

    if (selected.prefix == u"intel-rapl") {
        const QDir powercap(paths.path(u"sys/class/powercap"_s));
        for (const auto &name : selected.mmio) {
            if (stop.stop_requested())
                return {};
            const auto zone = openZone(powercap, name);
            if (!Rapl::packageOf(readAttribute(zone, "name").toStdString()))
                continue;
            const auto alias = energyAccess(name, zone);
            if (alias.mode && (*alias.mode & S_IROTH))
                result.worldReadableAliases.append(alias);
        }
    }
    return result;
}
}

RaplAccess readRaplAccess(const SystemPaths &paths, std::stop_token stop)
{
    // A queued request may already have been closed or superseded.
    if (stop.stop_requested())
        return {};
    // No dependency on visiting the CPU page, or on the startup GPU probe.
    // Prefer the short online mask. If unavailable, use the same online
    // evidence as the CPU page before falling back to all known CPUs.
    RaplCpus cpus;
    if (const auto online = readCpuMask(paths.path(u"sys/devices/system/cpu/online"_s))) {
        for (int cpu : *online)
            cpus.append({cpu, true, {}});
    } else {
        SampleFile file(paths.path(u"proc/stat"_s));
        QByteArray buffer(4096, Qt::Uninitialized);
        ProcStat stat;
        if (readCpuStat(file, buffer, stat, false, stop)) {
            for (const auto &cpu : stat.cpus)
                cpus.append({cpu.cpu, true, {}});
        } else if (!stop.stop_requested()) {
            if (const auto present = readCpuMask(paths.path(u"sys/devices/system/cpu/present"_s))) {
                for (int cpu : *present)
                    cpus.append({cpu, true, {}});
            }
        }
    }
    // Zones replaced during the check show up as missing files, never as those
    // of another zone (#439). Then look once more.
    RaplAccess result;
    for (int attempt = 0; attempt < 2; ++attempt) {
        result = readRaplAccess(paths, selectRapl(paths, cpus, stop), stop);
        if (stop.stop_requested())
            return {};
        if (std::ranges::all_of(result.zones, [](const auto &zone) { return zone.mode.has_value(); }))
            break;
    }
    return result;
}

bool CpuCollector::Data::discoverRapl(std::stop_token stop)
{
    RaplCpus topology;
    for (const auto &cpu : cpus)
        topology.append({cpu.topology.cpu, cpu.online, cpu.topology.packageId});
    auto selected = selectRapl(paths, topology, stop);
    if (stop.stop_requested())
        return false;
    std::vector<RaplPackage> found;
    if (selected.reason == CpuPowerReason::None) {
        found.reserve(selected.zones.size());
        for (auto &zone : selected.zones) {
            if (stop.stop_requested())
                return false;
            const auto range = number<quint64>(readAttribute(zone, "max_energy_range_uj"));
            found.push_back({std::move(zone), {}, range});
        }
        raplMmio = selected.prefix != u"intel-rapl";
    } else {
        raplFailure = selected.reason == CpuPowerReason::IncompleteZones
            ? CpuPowerReason::IncompleteZones : CpuPowerReason::NoInterface;
    }
    rapl = std::move(found);
    raplFound = raplMmioLocked = false;
    retryRaplAt = out.sampleTime.boottime + minutes(1);
    return true;
}

CpuCollector::Data::RaplCheck CpuCollector::Data::recheckRapl(std::stop_token stop) const
{
    // Held reads can outlive a permission change. Check identity too.
    auto result = RaplCheck::Keep;
    for (const auto &package : rapl) {
        if (stop.stop_requested())
            break;
        const auto fresh = openAt(package.zone.value, "energy_uj");
        struct stat current, held;
        if (fresh.value < 0 || ::fstat(fresh.value, &current) < 0 || ::fstat(package.energy.value, &held) < 0) {
            const auto error = powerError(-errno);
            if (error == CpuPowerReason::Access)
                return RaplCheck::Denied; // Takes precedence over any missing zone.
            if (error == CpuPowerReason::NoInterface)
                result = RaplCheck::Missing;
            // Other errors are inconclusive. Keep checking the remaining packages.
        } else if (result == RaplCheck::Keep && (current.st_dev != held.st_dev || current.st_ino != held.st_ino)) {
            result = RaplCheck::Replaced;
        }
    }
    return result;
}

bool CpuCollector::Data::readPower(std::stop_token stop, milliseconds cadence)
{
    // Locked MMIO zones may only be standing in while the primary set is away.
    // Any other failure is of a zone known to be the same, so a search can't help.
    if ((rapl.empty() || raplMmioLocked) && (raplSearches > 0 || out.sampleTime.boottime >= retryRaplAt)) {
        if (!discoverRapl(stop))
            return false;
        raplSearches = std::max(raplSearches - 1, 0);
    }
    if (stop.stop_requested()) {
        return false;
    }
    if (rapl.empty()) {
        powerTime.reset();
        out.power = CpuPowerReading{CpuPowerState::Unavailable, raplFailure, {}};
        return true;
    }
    const auto powerNow = clock();
    auto reason = CpuPowerReason::None;
    bool canCalculate = powerTime && powerNow.monotonic > powerTime->monotonic
        && powerNow.monotonic - powerTime->monotonic <= 3 * cadence
        && !sampleCrossedSuspend(*powerTime, powerNow);
    double energyUj = 0;
    bool reopened = true; // Every file of the set opened fresh by this sample.
    for (auto &package : rapl) {
        if (stop.stop_requested()) {
            return false;
        }
        const bool open = package.energy.value < 0;
        reopened &= open;
        if (open)
            package.energy = openAt(package.zone.value, "energy_uj");
        char bytes[64];
        ssize_t n = -1;
        if (package.energy.value >= 0) {
            do {
                n = ::pread(package.energy.value, bytes, sizeof(bytes), 0);
            } while (n < 0 && errno == EINTR);
        }
        if (n < 0)
            n = -errno;
        if (!keepOpen)
            package.energy.reset();
        const auto energy = n > 0 && n < ssize_t(sizeof(bytes)) ? number<quint64>(QByteArrayView(bytes, n)) : std::nullopt;
        if (!energy) {
            reason = powerError(n);
            // Reopen the whole set next sample, like the other readers (#68).
            // A package read earlier in this loop must not keep a held file
            // that outlives its own access while the set is failing (#320).
            for (auto &held : rapl)
                held.energy.reset();
            break;
        }
        package.current = *energy;
        if (canCalculate) {
            const auto prev = package.previous;
            if (*energy >= prev) {
                energyUj += double(*energy - prev);
            } else if (package.range && *package.range > prev) {
                energyUj += double(*package.range - prev + *energy);
            } else {
                canCalculate = false;
            }
        }
    }
    if (keepOpen && reason == CpuPowerReason::None && reopened) {
        // Fresh opens are the check. Count the next minute from them (#321).
        retryRaplAt = out.sampleTime.boottime + minutes(1);
    } else if (out.sampleTime.boottime >= retryRaplAt && keepOpen && reason == CpuPowerReason::None) {
        const auto check = recheckRapl(stop);
        if (stop.stop_requested())
            return false;
        retryRaplAt = out.sampleTime.boottime + minutes(1);
        if (check == RaplCheck::Denied) {
            for (auto &package : rapl)
                package.energy.reset();
            reason = CpuPowerReason::Access;
        } else if (check == RaplCheck::Missing) {
            reason = CpuPowerReason::NoInterface;
        } else if (check == RaplCheck::Replaced) {
            invalidateRapl();
            // A readable replacement stays visible while we re-baseline.
            out.power = CpuPowerReading{CpuPowerState::Baseline, CpuPowerReason::None, {}};
            return true;
        }
    }
    if (stop.stop_requested()) {
        return false;
    }
    raplMmioLocked = raplMmio && reason == CpuPowerReason::Access;
    if (reason == CpuPowerReason::NoInterface)
        loseRapl();
    else
        raplFound = true;
    if (reason != CpuPowerReason::None) {
        powerTime.reset();
        out.power = CpuPowerReading{CpuPowerState::Unavailable, reason, {}};
        return true;
    }
    out.power = CpuPowerReading{CpuPowerState::Baseline, CpuPowerReason::None, {}};
    if (canCalculate) {
        const auto elapsed = duration<double>(powerNow.monotonic - powerTime->monotonic).count();
        out.power->state = CpuPowerState::Available;
        out.power->watts = energyUj / (1000000 * elapsed);
    }
    for (auto &package : rapl) {
        package.previous = package.current;
    }
    powerTime = powerNow;
    return true;
}

void CpuCollector::Data::readLoad()
{
    char bytes[128];
    const auto n = loadFile.read(bytes, sizeof(bytes), keepOpen);
    if (n > 0) {
        out.load = parseLoad(QByteArrayView(bytes, n));
    } else {
        loadFile.fd.reset();
    }
}

const CpuSnapshot *CpuCollector::Data::sample(CpuSampleParts parts, std::stop_token stop, milliseconds cadence,
                                              std::optional<StatCapture> capture)
{
    if (stop.stop_requested()) {
        return nullptr;
    }
    const auto now = capture ? capture->time : clock();
    auto readings = std::move(out.cpus);
    auto packages = std::move(out.packageTemperatures);
    out = {};
    out.cpus = std::move(readings);
    out.packageTemperatures = std::move(packages);
    out.cpus.clear();
    out.packageTemperatures.clear();
    out.timeMs = duration_cast<milliseconds>(now.boottime).count();
    out.sampleTime = now;
    out.clockGeneration = generation;

    const bool usage = parts.testFlag(CpuSamplePart::Usage);
    const bool seedUsage = parts.testFlag(CpuSamplePart::UsageBaseline);
    const bool statRequested = usage || seedUsage || parts.testFlag(CpuSamplePart::Online);
    const bool statValid = capture ? capture->valid : statRequested && readStat(stop);
    if (stop.stop_requested()) {
        return nullptr;
    }
    if (statValid) {
        out.aggregateTicks = stat.aggregate;
        updateOnline();
    }
    for (auto &cpu : cpus) {
        out.cpus.push_back({cpu.topology.cpu, statRequested && !statValid ? std::nullopt : cpu.online,
                            CpuCoreTemperatureReason::NotSampled, {}, {}, {}});
    }

    const bool clocks = parts.testFlag(CpuSamplePart::Clocks);
    const bool interval = clocks && session && (usage || seedUsage);
    if (interval && statValid) {
        session->stage(out, stat, usage && usageTime && !usageGap(now, usage, cadence), stop, [this](size_t i) {
            const auto &cpu = cpus[i];
            return cpu.previous && cpu.current && difference(*cpu.previous, *cpu.current).has_value();
        });
        for (size_t i = 0; i < cpus.size(); ++i) {
            if (session->refreshSensor(i)) {
                cpus[i].clock.fd.reset();
                cpus[i].clock.blocked = false;
            }
        }
    }
    if (clocks && !readClocks(stop)) {
        return nullptr;
    }
    if ((parts.testFlag(CpuSamplePart::PackageTemperatures) || parts.testFlag(CpuSamplePart::CoreTemperatures))
        && !readTemperatures(parts, stop)) {
        return nullptr;
    }
    if (parts.testFlag(CpuSamplePart::Load) && !stop.stop_requested()) {
        readLoad();
    }
    if (stop.stop_requested() || (parts.testFlag(CpuSamplePart::Power) && !readPower(stop, cadence))) {
        return nullptr;
    }
    // Final cancellation point before committing both sets of baselines.
    if (stop.stop_requested())
        return nullptr;
    if (usage || seedUsage) {
        readUsage(now, statValid, usage, cadence);
        out.usageInterrupted = pendingBreak;
    } else if (statValid && hybrid && !stat.cpus.empty()) {
        size_t p = 0, plain = 0;
        for (const auto &cpu : cpus) {
            if (cpu.online == true) {
                p += cpu.topology.kind == CpuKind::Performance;
                plain += cpu.topology.kind == CpuKind::Plain;
            }
        }
        if (plain == 0)
            out.pCapacity = double(p) / stat.cpus.size();
    }
    if (interval)
        session->finish(out, statValid);
    else if (session && (usage || seedUsage))
        session->breakInterval();
    if (clocks)
        calculateSpeed(interval && statValid);
    if (interval && statValid)
        session->applyCells(out);
    return &out;
}

CpuCollector::CpuCollector(SystemPaths paths, const MachineInfo &machine, Clock clock, FixtureFiles fixtures,
                           std::unique_ptr<ClockCounters> counters)
    : d(std::make_unique<Data>(std::move(paths), machine, std::move(clock)))
{
    d->counters = std::move(counters);
    if (fixtures == FixtureFiles::KeepOpen)
        d->keepOpen = true;
}

CpuCollector::~CpuCollector() = default;

const CpuSnapshot *CpuCollector::sample(CpuSampleParts parts, std::stop_token stop, milliseconds cadence)
{
    d->capturedStat.reset();
    return d->sample(parts, stop, cadence);
}

std::optional<CpuTicks> CpuCollector::captureStat(std::stop_token stop)
{
    const auto now = d->clock();
    const bool valid = d->readStat(stop);
    d->capturedStat = Data::StatCapture{now, valid};
    return valid ? d->stat.aggregate : std::nullopt;
}

const CpuSnapshot *CpuCollector::finishCapturedUsage(std::stop_token stop, CpuSamplePart part, milliseconds cadence)
{
    const auto captured = std::exchange(d->capturedStat, std::nullopt);
    return captured ? d->sample(part, stop, cadence, captured) : nullptr;
}

void CpuCollector::startCounters(quint64 generation, const ClockPolicy &policy)
{
    if (d->session && d->generation == generation)
        return;
    if (!d->counters)
        d->counters = Detail::perfCounters(d->paths);
    d->session.reset();
    d->generation = generation;
    d->clockPolicy = policy;
    d->clockPolicy.referencePending = false;
    d->session = std::make_unique<Detail::ClockSession>(*d->counters, d->clockPolicy);
}

void CpuCollector::stopCounters()
{
    d->session.reset();
    ++d->generation;
}

void CpuCollector::privilegesChanged()
{
    stopCounters();
    resetPowerBaseline();
}

CpuSampleTime CpuCollector::now() const
{
    return d->clock();
}

void CpuCollector::resetUsageBaseline()
{
    // Use the same re-baseline and pending break as a failed stat read.
    d->readUsage({}, false, false, {});
}

void CpuCollector::resetPowerBaseline()
{
    d->invalidateRapl();
}

bool cpuSuspendedSince(const CpuSampleTime &sample)
{
    return sampleCrossedSuspend(sample, liveTime());
}

qint64 cpuHistoryTimeMs()
{
    timespec now{};
    ::clock_gettime(CLOCK_BOOTTIME, &now);
    return duration_cast<milliseconds>(seconds(now.tv_sec) + nanoseconds(now.tv_nsec)).count();
}
}
