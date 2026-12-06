// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "cpudata.h"

#include <QDir>
#include <QFile>
#include <QObject>

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cmath>
#include <fcntl.h>
#include <tuple>
#include <time.h>
#include <unistd.h>
#include <utility>

using namespace Qt::StringLiterals;
using namespace std::chrono;

namespace About
{
namespace
{
bool space(char c)
{
    return c == ' ' || c == '\t';
}

template <typename T>
std::optional<T> number(QByteArrayView bytes)
{
    bytes = bytes.trimmed();
    if (bytes.isEmpty()) {
        return std::nullopt;
    }
    T value{};
    const auto [last, error] = std::from_chars(bytes.begin(), bytes.end(), value);
    return error == std::errc() && last == bytes.end() ? std::optional(value) : std::nullopt;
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

struct Fd {
    int value = -1;
    Fd() = default;
    Fd(Fd &&other) noexcept : value(std::exchange(other.value, -1)) {}
    Fd &operator=(Fd &&other) noexcept
    {
        reset(std::exchange(other.value, -1));
        return *this;
    }
    ~Fd() { reset(); }
    void reset(int newValue = -1)
    {
        if (value >= 0) {
            ::close(value);
        }
        value = newValue;
    }
};

struct SampleFile {
    QByteArray path;
    Fd fd;
    bool blocked = false; // Clock and coretemp failures wait for hotplug.

    explicit SampleFile(const QString &filePath) : path(QFile::encodeName(filePath)) {}

    ssize_t read(char *buffer, size_t size, bool keepOpen)
    {
        Fd temporary;
        auto &handle = keepOpen ? fd : temporary;
        if (handle.value < 0) {
            int opened;
            do {
                opened = ::open(path.constData(), O_RDONLY | O_CLOEXEC);
            } while (opened < 0 && errno == EINTR);
            if (opened < 0) {
                return -errno;
            }
            handle.reset(opened);
        }
        ssize_t n;
        do {
            n = ::pread(handle.value, buffer, size, 0);
        } while (n < 0 && errno == EINTR);
        return n < 0 ? -errno : n;
    }

    template <typename T>
    std::optional<T> readSensor(bool keepOpen)
    {
        if (blocked) {
            return std::nullopt;
        }
        char bytes[64];
        const auto n = read(bytes, sizeof(bytes), keepOpen);
        if (n > 0 && n < ssize_t(sizeof(bytes))) {
            if (const auto value = number<T>(QByteArrayView(bytes, n))) {
                return value;
            }
        }
        fd.reset();
        blocked = true;
        return std::nullopt;
    }
};

QByteArray readAttribute(const QDir &dir, const QString &name)
{
    QFile file(dir.filePath(name));
    return file.open(QIODevice::ReadOnly | QIODevice::Unbuffered) ? file.read(128).trimmed() : QByteArray();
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

bool suspended(const CpuSampleTime &previous, const CpuSampleTime &now)
{
    // Require non-overlapping offset bounds to avoid treating the time spent
    // between the live clock reads as suspend. Injected clocks can be exact.
    return now.boottime - now.monotonic > previous.boottime - previous.monotonic + previous.uncertainty;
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
    return n == -ENOENT ? CpuPowerReason::NoInterface : CpuPowerReason::ReadFailed;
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

QString cpuPowerReasonText(CpuPowerReason reason)
{
    switch (reason) {
    case CpuPowerReason::Access: return QObject::tr("needs read access to RAPL energy counters");
    case CpuPowerReason::NoInterface: return QObject::tr("no RAPL power interface");
    case CpuPowerReason::ReadFailed: return QObject::tr("could not read RAPL energy counters");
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
        std::optional<double> busyTicks;
        std::optional<size_t> temperature;
    };

    struct Temperature {
        int package;
        int core; // -1 denotes a package sensor. A package of -1 is unmapped.
        SampleFile input;
        bool mapped = false, online = false;
        std::optional<int> celsius;
    };

    struct RaplPackage {
        SampleFile energy;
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
    bool temperaturesKnown = false, temperatureRefresh = false, raplKnown = false;
    bool hasCoretemp = false;
    bool hybrid = false;
    bool pendingBreak = false; // The next point with usage values follows a gap.
    std::optional<CpuSampleTime> usageTime, powerTime;
    struct StatCapture {
        CpuSampleTime time;
        bool valid;
    };
    std::optional<StatCapture> capturedStat;
    CpuSnapshot out;

    Data(SystemPaths paths, const MachineInfo &machine, Clock clock);
    Cpu makeCpu(const CpuTopology &entry) const;
    bool readStat(std::stop_token stop);
    void updateOnline();
    void readUsage(const CpuSampleTime &now, bool statValid, bool measure, milliseconds cadence);
    bool readClocks(std::stop_token stop);
    void calculateSpeed();
    void mapTemperatures();
    void updateTemperatureOnline();
    bool discoverTemperatures(std::stop_token stop);
    bool readTemperatures(CpuSampleParts parts, std::stop_token stop);
    bool discoverRapl(std::stop_token stop);
    bool readPower(const CpuSampleTime &now, std::stop_token stop, milliseconds cadence);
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
            entry.online, {}, {}, {}, {}};
}

bool CpuCollector::Data::readStat(std::stop_token stop)
{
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
        statBuffer.resize(statBuffer.size() * 2);
    }
    return false;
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
        updateTemperatureOnline();
    }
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
    const bool gap = usageTime && (suspended(*usageTime, now)
        || (measure && now.monotonic - usageTime->monotonic > 3 * cadence / 2));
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
            cpu.busyTicks = delta->busy;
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
    double clockSum = 0;
    size_t clockCount = 0;
    for (size_t i = 0; i < cpus.size(); ++i) {
        if (stop.stop_requested()) {
            return false;
        }
        auto &cpu = cpus[i];
        auto &reading = out.cpus[i];
        if (!reading.online.value_or(false)) {
            continue;
        }
        const auto khz = cpu.clock.readSensor<quint64>(keepOpen);
        if (!khz || *khz == 0) {
            continue;
        }
        const auto mhz = double(*khz / 1000);
        reading.clockMHz = mhz;
        if (!out.fastest || mhz > *out.fastest->mhz) {
            out.fastest = CpuClockReading{reading.cpu, mhz};
        }
        clockSum += mhz;
        ++clockCount;
    }
    out.noClocks = clockCount == 0;
    if (clockCount > 0) {
        out.plainMeanMHz = clockSum / clockCount;
    }
    return true;
}

void CpuCollector::Data::calculateSpeed()
{
    double busiest = -1, weightedClock = 0, busyWithClock = 0;
    bool hasDeltaWithClock = false;
    for (size_t i = 0; i < cpus.size(); ++i) {
        const auto busy = cpus[i].busyTicks;
        const auto &reading = out.cpus[i];
        if (!busy) {
            continue;
        }
        if (*busy > busiest) {
            busiest = *busy;
            out.busiest = CpuClockReading{reading.cpu, reading.clockMHz};
        }
        if (reading.clockMHz) {
            hasDeltaWithClock = true;
            busyWithClock += *busy;
            weightedClock += *busy * *reading.clockMHz;
        }
    }
    if (busyWithClock > 0) {
        out.speedMHz = weightedClock / busyWithClock;
    } else if (hasDeltaWithClock) {
        out.speedMHz = out.plainMeanMHz;
        out.idleMean = true;
    }
}

bool CpuCollector::Data::discoverTemperatures(std::stop_token stop)
{
    const QDir hwmon(paths.path(u"sys/class/hwmon"_s));
    QList<QDir> coretemp;
    for (const auto &entry : hwmon.entryList({u"hwmon*"_s}, QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (stop.stop_requested()) {
            return false;
        }
        QDir device(hwmon.filePath(entry));
        // The name is driver metadata. Only coretemp sensor attributes are read.
        if (readAttribute(device, u"name"_s) == "coretemp") {
            coretemp.append(std::move(device));
        }
    }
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

    std::vector<Temperature> found;
    for (const auto &device : coretemp) {
        const auto firstSensor = found.size();
        std::optional<int> package;
        bool ambiguousPackage = false;
        for (const auto &file : device.entryList({u"temp*_label"_s}, QDir::Files)) {
            if (stop.stop_requested()) {
                return false;
            }
            const auto label = readAttribute(device, file);
            const auto input = [&] { return SampleFile(device.filePath(file.chopped(5) + u"input"_s)); };
            if (label.startsWith("Package id ")) {
                if (const auto id = number<int>(QByteArrayView(label).sliced(11)); id && *id >= 0) {
                    ambiguousPackage |= package && package != id;
                    package = id;
                    found.push_back({*id, -1, input(), false, false, {}});
                }
            } else if (label.startsWith("Core ")) {
                if (const auto core = number<int>(QByteArrayView(label).sliced(5)); core && *core >= 0) {
                    found.push_back({-1, *core, input(), false, false, {}});
                }
            }
        }
        for (auto i = firstSensor; i < found.size(); ++i) {
            if (found[i].core != -1) {
                found[i].package = ambiguousPackage ? -1 : package.value_or(onlyPackage);
            }
        }
    }
    // Label file order is arbitrary, including where the package label appears.
    std::ranges::sort(found, {}, [](const Temperature &sensor) { return std::pair(sensor.package, sensor.core); });
    temperatures = std::move(found);
    temperaturesKnown = true;
    temperatureRefresh = false;
    hasCoretemp = !coretemp.isEmpty();
    out.packageTemperatures.reserve(std::ranges::count(temperatures, -1, &Temperature::core));
    mapTemperatures();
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
    const bool readCores = parts.testFlag(CpuSamplePart::CoreTemperatures);
    const bool fallback = readPackages && std::ranges::none_of(temperatures, [](const Temperature &sensor) {
        return sensor.core == -1;
    });
    for (auto &sensor : temperatures) {
        if (stop.stop_requested()) {
            return false;
        }
        const bool package = sensor.core == -1;
        if (package ? !readPackages : ((!readCores && !fallback) || (sensor.mapped && !sensor.online))) {
            continue;
        }
        sensor.celsius.reset();
        if (const auto milliC = sensor.input.readSensor<int>(keepOpen)) {
            sensor.celsius = int(std::round(double(*milliC) / 1000));
            if (package) {
                out.packageTemperatures.push_back({sensor.package, *sensor.celsius});
                out.temperatureCelsius = std::max(out.temperatureCelsius, sensor.celsius);
            } else {
                out.hottestCoreCelsius = std::max(out.hottestCoreCelsius, sensor.celsius);
            }
        }
    }
    if (fallback && out.hottestCoreCelsius) {
        out.temperatureCelsius = out.hottestCoreCelsius;
        out.temperatureFromCore = true;
    }
    if (readPackages && !out.temperatureCelsius) {
        out.temperatureReason = temperatures.empty() ? CpuTemperatureReason::NoSensor : CpuTemperatureReason::ReadFailed;
    }
    if (readCores) {
        for (size_t i = 0; i < cpus.size(); ++i) {
            const auto &cpu = cpus[i];
            auto &reading = out.cpus[i];
            using Reason = CpuCoreTemperatureReason;
            if (reading.online != true)
                continue;
            if (cpu.temperature) {
                reading.coreCelsius = temperatures[*cpu.temperature].celsius;
                reading.coreTemperatureReason = reading.coreCelsius ? Reason::None : Reason::ReadFailed;
            } else {
                reading.coreTemperatureReason = hasCoretemp ? Reason::NoCoreSensor : Reason::NoCoretemp;
            }
        }
    }
    return true;
}

bool CpuCollector::Data::discoverRapl(std::stop_token stop)
{
    const QDir powercap(paths.path(u"sys/class/powercap"_s));
    const auto entries = powercap.entryList({u"intel-rapl:*"_s, u"intel-rapl-mmio:*"_s},
                                           QDir::Dirs | QDir::NoDotAndDotDot);
    std::vector<RaplPackage> found;
    for (const auto &prefix : {u"intel-rapl:"_s, u"intel-rapl-mmio:"_s}) {
        for (const auto &name : entries) {
            if (stop.stop_requested()) {
                return false;
            }
            if (!name.startsWith(prefix)) {
                continue;
            }
            if (!number<unsigned>(name.sliced(prefix.size()).toLatin1())) {
                continue; // Skip subzones such as intel-rapl:0:1.
            }
            const QDir zone(powercap.filePath(name));
            if (readAttribute(zone, u"name"_s).startsWith("package-")) {
                found.push_back({SampleFile(zone.filePath(u"energy_uj"_s)),
                                 number<quint64>(readAttribute(zone, u"max_energy_range_uj"_s))});
            }
        }
        if (!found.empty()) {
            break;
        }
    }
    rapl = std::move(found);
    raplKnown = true;
    return true;
}

bool CpuCollector::Data::readPower(const CpuSampleTime &now, std::stop_token stop, milliseconds cadence)
{
    if (!raplKnown && !discoverRapl(stop)) {
        return false;
    }
    auto reason = rapl.empty() ? CpuPowerReason::NoInterface : CpuPowerReason::None;
    bool canCalculate = powerTime && now.monotonic > powerTime->monotonic
        && now.monotonic - powerTime->monotonic <= 3 * cadence
        && !suspended(*powerTime, now);
    double energyUj = 0;
    for (auto &package : rapl) {
        if (stop.stop_requested()) {
            return false;
        }
        char bytes[64];
        const auto n = package.energy.read(bytes, sizeof(bytes), keepOpen);
        const auto energy = n > 0 && n < ssize_t(sizeof(bytes)) ? number<quint64>(QByteArrayView(bytes, n)) : std::nullopt;
        if (!energy) {
            reason = powerError(n);
            package.energy.fd.reset(); // Reopen next sample, like the other readers (#68).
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
    if (stop.stop_requested()) {
        return false;
    }
    if (reason != CpuPowerReason::None) {
        powerTime.reset();
        out.power = CpuPowerReading{CpuPowerState::Unavailable, reason, {}};
        return true;
    }
    out.power = CpuPowerReading{CpuPowerState::Baseline, CpuPowerReason::None, {}};
    if (canCalculate) {
        const auto elapsed = duration<double>(now.monotonic - powerTime->monotonic).count();
        out.power->state = CpuPowerState::Available;
        out.power->watts = energyUj / (1000000 * elapsed);
    }
    for (auto &package : rapl) {
        package.previous = package.current;
    }
    powerTime = now;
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
        cpu.busyTicks.reset();
        out.cpus.push_back({cpu.topology.cpu, statRequested && !statValid ? std::nullopt : cpu.online,
                            CpuCoreTemperatureReason::NotSampled, {}, {}, {}});
    }

    const bool clocks = parts.testFlag(CpuSamplePart::Clocks);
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
    if (stop.stop_requested() || (parts.testFlag(CpuSamplePart::Power) && !readPower(now, stop, cadence))) {
        return nullptr;
    }
    if (usage || seedUsage) {
        readUsage(now, statValid, usage, cadence);
        out.usageInterrupted = pendingBreak;
        if (usage && clocks) {
            calculateSpeed();
        }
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
    return &out;
}

CpuCollector::CpuCollector(SystemPaths paths, const MachineInfo &machine, Clock clock)
    : d(std::make_unique<Data>(std::move(paths), machine, std::move(clock)))
{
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

void CpuCollector::resetUsageBaseline()
{
    // Use the same re-baseline and pending break as a failed stat read.
    d->readUsage({}, false, false, {});
}

void CpuCollector::resetPowerBaseline()
{
    d->powerTime.reset();
}

bool cpuSuspendedSince(const CpuSampleTime &sample)
{
    return suspended(sample, liveTime());
}

qint64 cpuHistoryTimeMs()
{
    timespec now{};
    ::clock_gettime(CLOCK_BOOTTIME, &now);
    return duration_cast<milliseconds>(seconds(now.tv_sec) + nanoseconds(now.tv_nsec)).count();
}
}
