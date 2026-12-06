// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "memreaders_p.h"

#include <QDir>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <time.h>
#include <vector>

#ifdef PTM_HAVE_LIBUDEV
#include <libudev.h>
#endif

using namespace Qt::StringLiterals;
using namespace std::chrono;

namespace About
{
namespace
{
using Detail::number;
using Detail::parseKibLine;
using Detail::SampleFile;
using Detail::takeLine;
using Detail::takeWord;

Meminfo parseMeminfo(QByteArrayView bytes)
{
    static constexpr std::pair<QByteArrayView, std::optional<quint64> Meminfo::*> fields[] = {
        {"Buffers", &Meminfo::buffers},
        {"Cached", &Meminfo::cached},
        {"CommitLimit", &Meminfo::commitLimit},
        {"Committed_AS", &Meminfo::committed},
        {"Dirty", &Meminfo::dirty},
        {"GPUActive", &Meminfo::gpuActive},
        {"GPUReclaim", &Meminfo::gpuReclaim},
        {"HugePages_Total", &Meminfo::hugePagesTotal},
        {"Hugepagesize", &Meminfo::hugePageSize},
        {"Hugetlb", &Meminfo::hugetlb},
        {"KReclaimable", &Meminfo::kReclaimable},
        {"KernelStack", &Meminfo::kernelStack},
        {"PageTables", &Meminfo::pageTables},
        {"Percpu", &Meminfo::percpu},
        {"SReclaimable", &Meminfo::sReclaimable},
        {"SUnreclaim", &Meminfo::sUnreclaim},
        {"SecPageTables", &Meminfo::secPageTables},
        {"Shmem", &Meminfo::shmem},
        {"SwapFree", &Meminfo::swapFree},
        {"SwapTotal", &Meminfo::swapTotal},
        {"VmallocUsed", &Meminfo::vmallocUsed},
        {"Writeback", &Meminfo::writeback},
        {"Zswap", &Meminfo::zswap},
        {"Zswapped", &Meminfo::zswapped},
    };
    Meminfo result;
    result.summary = Detail::parseMeminfoSummary(bytes);
    while (!bytes.isEmpty()) {
        const auto line = takeLine(bytes);
        const auto colon = line.indexOf(':');
        if (colon <= 0) {
            continue;
        }
        const auto key = line.first(colon);
        const auto *entry = std::ranges::lower_bound(fields, key, {}, [](const auto &field) { return field.first; });
        if (entry != std::end(fields) && entry->first == key) {
            auto &value = result.*entry->second;
            if (!value) {
                value = key == "HugePages_Total" ? number<quint64>(line.sliced(colon + 1)) : parseKibLine(line, key);
            }
        }
    }
    return result;
}

constexpr quint64 Kibibyte = 1024;
constexpr quint64 MaxCount = std::numeric_limits<quint64>::max();

quint64 add(quint64 a, quint64 b)
{
    return a + std::min(b, MaxCount - a);
}

quint64 kibToBytes(quint64 kib)
{
    return std::min(kib, MaxCount / Kibibyte) * Kibibyte;
}

std::optional<quint64> hugePages(const Meminfo &info)
{
    if (info.hugetlb) {
        return *info.hugetlb > 0 ? info.hugetlb : std::nullopt;
    }
    if (info.hugePageSize && *info.hugePageSize > 0 && info.hugePagesTotal && *info.hugePagesTotal > 0
        && *info.hugePagesTotal <= MaxCount / *info.hugePageSize) {
        return *info.hugePagesTotal * *info.hugePageSize;
    }
    return std::nullopt;
}

void deriveMemoryValues(MemoryPageSnapshot &sample)
{
    const auto &info = sample.meminfo;
    sample.available = info.summary.usableAvailable();
    sample.inUse.reset();
    sample.free = sample.modified = sample.standby = 0;
    if (sample.available) {
        sample.inUse = *info.summary.total - *sample.available;
        sample.free = std::min(info.summary.free.value_or(0), *sample.available);
        const auto room = *sample.available - sample.free;
        sample.modified = std::min(add(info.dirty.value_or(0), info.writeback.value_or(0)), room);
        sample.standby = room - sample.modified;
    }

    sample.cached.reset();
    if (info.buffers || info.cached || info.sReclaimable) {
        sample.cached = add(add(info.buffers.value_or(0), info.cached.value_or(0)), info.sReclaimable.value_or(0));
    }
    sample.kernelReclaimable = info.kReclaimable ? info.kReclaimable : info.sReclaimable;
    sample.kernelUnreclaimable = info.sUnreclaim;
    if (sample.kernelUnreclaimable) {
        for (const auto count : {info.kernelStack, info.pageTables, info.secPageTables, info.percpu}) {
            *sample.kernelUnreclaimable = add(*sample.kernelUnreclaimable, count.value_or(0));
        }
    }
    sample.hugePagesKib = hugePages(info);
    sample.commitLimitEnforced = sample.overcommit == 2 && info.commitLimit.value_or(0) != 0;
    sample.swapUsedKib.reset();
    if (info.swapTotal && (info.swapFree || *info.swapTotal == 0)) {
        sample.swapUsedKib = *info.swapTotal - std::min(*info.swapTotal, info.swapFree.value_or(0));
    }
}

QByteArrayView readOptionalProcFile(SampleFile &file, std::span<char> buffer)
{
    if (file.blocked) {
        return {};
    }
    const auto n = file.read(buffer.data(), buffer.size(), true);
    if (n <= 0) {
        file.fd.reset();
        file.blocked = n == -ENOENT;
        return {};
    }
    return size_t(n) < buffer.size() ? QByteArrayView(buffer.data(), n) : QByteArrayView();
}

std::optional<MemoryPressure::Average> parsePressureAverage(QByteArrayView line)
{
    MemoryPressure::Average average;
    for (const auto &[label, out] : {std::pair{QByteArrayView("avg10="), &average.avg10},
                                   {QByteArrayView("avg60="), &average.avg60},
                                   {QByteArrayView("avg300="), &average.avg300}}) {
        const auto word = takeWord(line);
        const auto value = word.startsWith(label) ? number<double>(word.sliced(label.size())) : std::nullopt;
        if (!value || !std::isfinite(*value) || *value < 0 || *value > 100) {
            return std::nullopt;
        }
        *out = *value;
    }
    return average;
}

MemoryPressure parsePressure(QByteArrayView bytes)
{
    MemoryPressure result;
    while (!bytes.isEmpty()) {
        auto line = takeLine(bytes);
        const auto type = takeWord(line);
        if (type == "some") {
            result.some = parsePressureAverage(line);
        } else if (type == "full") {
            result.full = parsePressureAverage(line);
        }
    }
    return result;
}

std::optional<ZramStats> parseZram(QByteArrayView bytes)
{
    const auto stored = number<quint64>(takeWord(bytes));
    const auto compressed = number<quint64>(takeWord(bytes));
    const auto ram = number<quint64>(takeWord(bytes));
    if (!stored || !compressed || !ram) {
        return std::nullopt;
    }
    return ZramStats{*stored, *compressed, *ram};
}

enum ModuleField {
    Present, Size, Speed, ConfiguredSpeed, Rank, Voltage, Locator, Type, FormFactor, Maker, Part, Technology, FieldCount
};
constexpr std::array<QLatin1StringView, FieldCount> ModuleFields = {
    "PRESENT"_L1, "SIZE"_L1, "SPEED_MTS"_L1, "CONFIGURED_SPEED_MTS"_L1, "RANK"_L1, "CONFIGURED_VOLTAGE"_L1,
    "LOCATOR"_L1, "TYPE"_L1, "FORM_FACTOR"_L1, "MANUFACTURER"_L1, "PART_NUMBER"_L1, "MEMORY_TECHNOLOGY"_L1,
};

struct ModuleKey {
    unsigned index;
    size_t field;
};

std::optional<ModuleKey> moduleKey(QStringView key)
{
    constexpr auto prefix = "MEMORY_DEVICE_"_L1;
    if (!key.startsWith(prefix)) {
        return std::nullopt;
    }
    key = key.sliced(prefix.size());
    const auto separator = key.indexOf(u'_');
    if (separator <= 0) {
        return std::nullopt;
    }
    const auto index = key.first(separator);
    if (!std::ranges::all_of(index, [](QChar c) { return c >= u'0' && c <= u'9'; })) {
        return std::nullopt;
    }
    bool ok = false;
    const auto slot = index.toUInt(&ok);
    const auto suffix = key.sliced(separator + 1);
    if (!ok || suffix.isEmpty() || suffix == "SERIAL_NUMBER"_L1 || suffix == "ASSET_TAG"_L1) {
        return std::nullopt;
    }
    const auto field = std::ranges::find_if(ModuleFields, [suffix](auto value) { return suffix == value; });
    return ModuleKey{slot, size_t(field - ModuleFields.begin())};
}

bool oneOf(QStringView val, std::initializer_list<QLatin1StringView> options)
{
    return std::ranges::any_of(options, [val](auto candidate) { return val.compare(candidate, Qt::CaseInsensitive) == 0; });
}

bool modulePlaceholder(QStringView value)
{
    return value.isEmpty() || oneOf(value, {"Not Specified"_L1, "Unknown"_L1, "None"_L1, "Other"_L1, "<OUT OF SPEC>"_L1,
                                          "<BAD INDEX>"_L1, "To Be Filled By O.E.M."_L1, "Default string"_L1,
                                          "NO DIMM"_L1, "N/A"_L1, "0000"_L1});
}

QString moduleText(QStringView value)
{
    return modulePlaceholder(value) ? QString() : value.toString();
}

std::optional<quint64> positive(QStringView value)
{
    bool ok = false;
    const auto parsed = value.toULongLong(&ok);
    return ok && parsed > 0 ? std::optional(parsed) : std::nullopt;
}

std::optional<quint64> moduleSpeed(QStringView text)
{
    const auto speed = positive(text);
    return speed == 65535 ? std::nullopt : speed;
}

MemoryProperties readUdevMemory(const SystemPaths &paths)
{
#ifdef PTM_HAVE_LIBUDEV
    if (paths.root == u"/"_s) {
        const std::unique_ptr<udev, decltype(&udev_unref)> udevContext(udev_new(), udev_unref);
        if (udevContext) {
            const std::unique_ptr<udev_device, decltype(&udev_device_unref)> device(
                udev_device_new_from_syspath(udevContext.get(), "/sys/devices/virtual/dmi/id"), udev_device_unref);
            if (device) {
                MemoryProperties properties;
                for (auto *entry = udev_device_get_properties_list_entry(device.get()); entry; entry = udev_list_entry_get_next(entry)) {
                    const auto name = QLatin1StringView(udev_list_entry_get_name(entry));
                    if (name.startsWith("MEMORY_DEVICE_"_L1)) {
                        auto key = name.toString();
                        if (const auto property = moduleKey(key)) {
                            // Keep slot indices from every public field. Only
                            // retain values for fields the module parser uses.
                            const auto value = property->field < FieldCount ? QString::fromUtf8(udev_list_entry_get_value(entry)) : QString();
                            properties.insert(std::move(key), value);
                        }
                    }
                }
                return properties;
            }
        }
    }
#else
    Q_UNUSED(paths);
#endif
    return {};
}

nanoseconds bootTime()
{
    timespec now{};
    ::clock_gettime(CLOCK_BOOTTIME, &now);
    return seconds(now.tv_sec) + nanoseconds(now.tv_nsec);
}

MemoryPageCollector::DimmReading readTemperature(SampleFile &file)
{
    char buf[64];
    const auto n = file.read(buf, sizeof(buf), true);
    if (n <= 0 || n == ssize_t(sizeof(buf))) {
        file.fd.reset();
        return {{}, n < 0 ? int(-n) : EINVAL};
    }
    const auto value = number<int>(QByteArrayView(buf, n));
    return {value, value ? 0 : EINVAL};
}
}

std::optional<quint64> MeminfoSummary::usableAvailable() const
{
    if (!total) {
        return std::nullopt;
    }
    if (available && *available <= *total) {
        return available;
    }
    return free ? std::optional(std::min(*free, *total)) : std::nullopt;
}

std::optional<double> ZramStats::effectiveRatio() const
{
    return storedBytes >= Kibibyte * Kibibyte && ramBytes > 0 ? std::optional(double(storedBytes) / ramBytes) : std::nullopt;
}

QList<MemoryModule> parseMemoryModules(const MemoryProperties &properties)
{
    std::map<unsigned, std::array<QStringView, FieldCount>> slotFields;
    for (auto it = properties.cbegin(); it != properties.cend(); ++it) {
        if (const auto key = moduleKey(it.key())) {
            auto &slot = slotFields[key->index];
            if (key->field < FieldCount) {
                slot[key->field] = QStringView(it.value()).trimmed();
            }
        }
    }

    QList<MemoryModule> result;
    for (const auto &[index, field] : slotFields) {
        const bool nonRamType = oneOf(field[Type], {"Flash"_L1, "ROM"_L1, "EEPROM"_L1, "FEPROM"_L1, "EPROM"_L1, "SRAM"_L1});
        const auto technology = field[Technology];
        const bool nonRamTechnology = !modulePlaceholder(technology) && technology.compare("DRAM"_L1, Qt::CaseInsensitive) != 0;
        if (nonRamType || nonRamTechnology) {
            continue;
        }
        MemoryModule slot;
        slot.slot = index;
        slot.empty = field[Present] == "0"_L1;
        // systemd emits byte counts, and only emits PRESENT for empty slots.
        if (!slot.empty) {
            slot.sizeBytes = positive(field[Size]);
            slot.present = slot.sizeBytes.has_value();
        }
        slot.locator = moduleText(field[Locator]);
        slot.type = moduleText(field[Type]);
        slot.formFactor = moduleText(field[FormFactor]);
        slot.manufacturer = moduleText(field[Maker]);
        slot.partNumber = moduleText(field[Part]);
        slot.speedMts = moduleSpeed(field[Speed]);
        slot.configuredSpeedMts = moduleSpeed(field[ConfiguredSpeed]);
        slot.rank = positive(field[Rank]);
        bool validVoltage = false;
        const double voltage = field[Voltage].toDouble(&validVoltage);
        if (validVoltage && std::isfinite(voltage) && voltage > 0) {
            slot.configuredVoltage = voltage;
        }
        result.append(std::move(slot));
    }
    return result;
}

struct MemoryPageCollector::State {
    State(MemoryReaders::Files &readers, ReadMemoryProperties properties, ReadClock clock, ReadDimm dimm)
        : files(readers)
        , pressure(files.root.path(u"proc/pressure/memory"_s))
        , overcommit(files.root.path(u"proc/sys/vm/overcommit_memory"_s))
        , readProperties(properties ? std::move(properties) : readUdevMemory)
        , readClock(clock ? std::move(clock) : bootTime)
        , readDimm(std::move(dimm))
    {
    }

    struct DimmSensor {
        QString path;
        SampleFile temperature;
    };

    MemoryReaders::Files &files;
    SampleFile pressure, overcommit;
    MemoryPageSnapshot current;
    ReadMemoryProperties readProperties;
    ReadClock readClock;
    ReadDimm readDimm;
    std::vector<DimmSensor> sensors;
    std::vector<SampleFile> zramFiles;
    std::optional<nanoseconds> lastDimmRead;
    std::optional<quint64> zramRevision, installedKib;
    bool initialized = false;

    void discoverModules()
    {
        current.modules = parseMemoryModules(readProperties(files.root));
        quint64 installed = 0;
        bool complete = true, commonType = true;
        for (const auto &module : std::as_const(current.modules)) {
            if (module.empty) {
                ++current.slotsTotal;
                continue;
            }
            if (!module.present) {
                complete = false;
                continue;
            }
            if (current.slotsUsed == 0) {
                current.moduleType = module.type;
            }
            ++current.slotsUsed;
            ++current.slotsTotal;
            commonType &= module.type.compare(current.moduleType, Qt::CaseInsensitive) == 0;
            complete &= *module.sizeBytes <= MaxCount - installed;
            installed = add(installed, *module.sizeBytes);
            if (const auto speed = module.runningSpeed(); speed && (!current.speedMts || *speed < *current.speedMts)) {
                current.speedMts = speed;
            }
            if (!module.formFactor.isEmpty() && !current.formFactors.contains(module.formFactor, Qt::CaseInsensitive)) {
                current.formFactors.append(module.formFactor);
            }
        }
        if (complete && current.slotsUsed > 0) {
            installedKib = installed / Kibibyte;
        }
        if (!commonType) {
            current.moduleType.clear();
        }
    }

    void discoverDimms()
    {
        const QDir hwmon(files.root.path(u"sys/class/hwmon"_s));
        for (const auto &name : hwmon.entryList({u"hwmon*"_s}, QDir::Dirs)) {
            const QDir device(hwmon.filePath(name));
            const auto attribute = [&device](const QString &path) {
                QFile file(device.filePath(path));
                return file.open(QIODevice::ReadOnly | QIODevice::Unbuffered) ? file.read(64).trimmed() : QByteArray();
            };
            const auto driver = attribute(u"name"_s);
            if ((driver != "spd5118" && driver != "jc42") || attribute(u"temp1_enable"_s) == "0") {
                continue;
            }
            const auto input = device.filePath(u"temp1_input"_s);
            if (!QFileInfo::exists(input)) {
                continue;
            }
            sensors.push_back({input, SampleFile(input)});
            current.dimms.append({name, QFileInfo(QFileInfo(device.filePath(u"device"_s)).symLinkTarget()).fileName(), {}, 0, 0});
        }
    }

    void readDimms(std::stop_token stop)
    {
        if (sensors.empty() || (lastDimmRead && readClock() - *lastDimmRead < seconds(10))) {
            return;
        }
        bool attempted = false;
        for (size_t i = 0; i < sensors.size() && !stop.stop_requested(); ++i) {
            const auto &before = current.dimms.at(qsizetype(i));
            if (before.consecutiveFailures >= 3) {
                continue;
            }
            auto &sensor = sensors[i];
            const auto reading = readDimm ? readDimm(sensor.path) : readTemperature(sensor.temperature);
            const auto degrees = reading.milliDegrees
                ? std::optional(int(std::lround(double(*reading.milliDegrees) / 250))) : std::nullopt;
            const auto failures = degrees ? 0 : before.consecutiveFailures + 1;
            const int error = degrees ? 0 : (reading.error ? reading.error : EINVAL);
            if (degrees != before.quarterDegrees || failures != before.consecutiveFailures || error != before.error) {
                auto &value = current.dimms[qsizetype(i)];
                value.quarterDegrees = degrees;
                value.consecutiveFailures = failures;
                value.error = error;
            }
            attempted = true;
        }
        current.dimmRead = attempted;
        if (attempted) {
            lastDimmRead = readClock();
            std::optional<int> hottest;
            for (const auto &value : std::as_const(current.dimms)) {
                if (value.quarterDegrees > hottest) {
                    hottest = value.quarterDegrees;
                }
            }
            current.hottestDimmDegrees = hottest ? std::optional(int(std::lround(double(*hottest) / 4))) : std::nullopt;
        }
    }

    void discoverZram()
    {
        zramRevision = files.swapRevision;
        zramFiles.clear();
        current.zram.clear();
        QStringList activePaths;
        if (current.swaps) {
            for (const auto &swap : std::as_const(*current.swaps)) {
                if (swap.type == "partition"_L1 && swap.path.startsWith("/dev/"_L1)) {
                    const auto path = files.root.path(swap.path.sliced(1));
                    activePaths.append(path);
                    activePaths.append(QFileInfo(path).canonicalFilePath());
                }
            }
        }
        const QDir block(files.root.path(u"sys/block"_s));
        for (const auto &name : block.entryList({u"zram*"_s}, QDir::Dirs)) {
            const QStringView index = QStringView(name).sliced(4);
            if (index.isEmpty() || !std::ranges::all_of(index, [](QChar digit) { return digit >= u'0' && digit <= u'9'; })) {
                continue;
            }
            const auto node = files.root.path(u"dev/"_s + name);
            zramFiles.emplace_back(block.filePath(name + u"/mm_stat"_s));
            current.zram.append({name, activePaths.contains(node), {}});
        }
    }

    void readCompressed()
    {
        if (zramRevision != files.swapRevision) {
            discoverZram();
        }
        current.compressed = {kibToBytes(current.meminfo.zswapped.value_or(0)), 0,
                              kibToBytes(current.meminfo.zswap.value_or(0))};
        char bytes[256];
        for (size_t i = 0; i < zramFiles.size(); ++i) {
            auto &file = zramFiles[i];
            const auto n = file.read(bytes, sizeof(bytes), true);
            if (n <= 0) {
                file.fd.reset();
            }
            const auto stats = n > 0 && n < ssize_t(sizeof(bytes)) ? parseZram(QByteArrayView(bytes, n)) : std::nullopt;
            const auto index = qsizetype(i);
            if (stats != current.zram.at(index).stats) {
                current.zram[index].stats = stats;
            }
            if (stats && current.zram.at(index).swap) {
                auto &sum = current.compressed;
                sum = {add(sum.storedBytes, stats->storedBytes), add(sum.compressedBytes, stats->compressedBytes),
                       add(sum.ramBytes, stats->ramBytes)};
            }
        }
    }
};

MemoryPageCollector::MemoryPageCollector(MemoryReaders &readers, ReadMemoryProperties readProperties,
                                         ReadClock clock, ReadDimm readDimm)
    : m_state(std::make_unique<State>(*readers.m_files, std::move(readProperties), std::move(clock), std::move(readDimm)))
{
}

MemoryPageCollector::~MemoryPageCollector() = default;

void MemoryPageCollector::reopen()
{
    auto &state = *m_state;
    for (qsizetype i = 0; i < state.current.dimms.size(); ++i) {
        if (state.current.dimms.at(i).consecutiveFailures > 0) {
            auto &sensor = state.current.dimms[i];
            sensor.consecutiveFailures = 0;
            sensor.error = 0;
            state.sensors[size_t(i)].temperature.fd.reset();
        }
    }
}

const MemoryPageSnapshot *MemoryPageCollector::sample(std::stop_token stop)
{
    if (stop.stop_requested()) {
        return nullptr;
    }
    auto &state = *m_state;
    auto &result = state.current;
    if (!state.initialized) {
        state.discoverModules();
        state.discoverDimms();
        result.zfsArcPresent = QFileInfo::exists(state.files.root.path(u"proc/spl/kstat/zfs/arcstats"_s));
        state.initialized = true;
    }
    char meminfoBytes[4096];
    result.meminfo = parseMeminfo(state.files.readMeminfo(meminfoBytes));
    result.swaps.reset();
    result.swaps = state.files.readSwaps();

    char bytes[256];
    result.pressure = parsePressure(readOptionalProcFile(state.pressure, bytes));
    result.overcommit = number<int>(readOptionalProcFile(state.overcommit, bytes));
    if (result.overcommit && (*result.overcommit < 0 || *result.overcommit > 2)) {
        result.overcommit.reset();
    }
    deriveMemoryValues(result);

    result.installedKib.reset();
    result.reservedKib.reset();
    if (state.installedKib && result.meminfo.summary.total && *state.installedKib >= *result.meminfo.summary.total) {
        result.installedKib = state.installedKib;
        result.reservedKib = *state.installedKib - *result.meminfo.summary.total;
    }
    state.readCompressed();
    result.dimmRead = false;
    state.readDimms(stop);
    return stop.stop_requested() ? nullptr : &result;
}
}
