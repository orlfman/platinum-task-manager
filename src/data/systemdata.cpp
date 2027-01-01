// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "systemdata.h"
#include "commandapps_p.h"
#include "evidence_p.h"
#include "memory/memreaders_p.h"
#include "programwatch_p.h"
#include "progress_p.h"

#include <KConfigGroup>
#include <KDesktopFile>
#include <KOSRelease>
#include <KShell>

#include <QCoreApplication>
#include <QDate>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMap>
#include <QProcess>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSet>
#include <QStandardPaths>
#include <QVersionNumber>

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <limits>
#include <linux/limits.h>
#include <sys/inotify.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace About
{
namespace
{
std::optional<QByteArray> readFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    const auto bytes = file.readAll();
    return file.error() == QFileDevice::NoError ? std::optional(bytes) : std::nullopt;
}

bool readFileInto(const QString &path, QByteArray &out)
{
    out.truncate(0);
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    char chunk[4096];
    for (;;) {
        const qint64 n = file.read(chunk, sizeof(chunk));
        if (n > 0) {
            out.append(chunk, qsizetype(n));
        } else if (n == 0) {
            break;
        } else {
            return false;
        }
    }
    return file.error() == QFileDevice::NoError;
}

template <typename Callback>
void forEachLine(QByteArrayView bytes, Callback &&callback)
{
    qsizetype start = 0;
    while (start < bytes.size()) {
        const qsizetype end = bytes.indexOf('\n', start);
        const qsizetype length = (end < 0 ? bytes.size() : end) - start;
        if (!callback(bytes.sliced(start, length))) {
            return;
        }
        if (end < 0) {
            return;
        }
        start = end + 1;
    }
}

std::optional<QByteArray> readFileCapped(const QString &path, qsizetype maxBytes)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    QByteArray out;
    char chunk[4096];
    while (out.size() < maxBytes) {
        const qint64 want = std::min<qint64>(sizeof(chunk), maxBytes - out.size());
        const qint64 n = file.read(chunk, want);
        if (n > 0) {
            out.append(chunk, qsizetype(n));
        } else if (n == 0) {
            break;
        } else {
            return std::nullopt;
        }
    }
    return file.error() == QFileDevice::NoError ? std::optional(out) : std::nullopt;
}

// Read only CPU 0's block from /proc/cpuinfo with small unbuffered reads so
// the kernel's seq_file does not generate blocks (and frequency queries) for
// all remaining CPUs.
std::optional<QByteArray> readFirstCpuinfoBlock(const QString &path, qsizetype maxBytes = 65536)
{
    const QByteArray native = QFile::encodeName(path);
    const int fd = ::open(native.constData(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return std::nullopt;
    }
    QByteArray out;
    out.reserve(2048);
    char chunk[2048];
    bool sawContent = false;
    qsizetype scanPos = 0;
    bool done = false;
    while (!done && out.size() < maxBytes) {
        const ssize_t n = ::read(fd, chunk, std::min<size_t>(sizeof(chunk), size_t(maxBytes - out.size())));
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            ::close(fd);
            return std::nullopt;
        }
        if (n == 0) {
            break;
        }
        out.append(chunk, qsizetype(n));
        while (scanPos < out.size()) {
            const qsizetype nl = out.indexOf('\n', scanPos);
            if (nl < 0) {
                break;
            }
            const auto line = QByteArrayView(out).sliced(scanPos, nl - scanPos).trimmed();
            scanPos = nl + 1;
            if (line.isEmpty()) {
                if (sawContent) {
                    out.truncate(nl);
                    done = true;
                    break;
                }
            } else {
                sawContent = true;
            }
        }
    }
    ::close(fd);
    return out;
}

std::optional<QString> readSymlinkTarget(const QString &path)
{
    const QByteArray native = QFile::encodeName(path);
    char buf[4096];
    const ssize_t n = ::readlink(native.constData(), buf, sizeof(buf) - 1);
    if (n <= 0) {
        return std::nullopt;
    }
    buf[n] = '\0';
    return QFile::decodeName(buf);
}

QString cleanCpuModel(const QString &raw)
{
    QString name = raw;
    name.replace(u"(R)"_s, QString(), Qt::CaseInsensitive);
    name.replace(u"(TM)"_s, QString(), Qt::CaseInsensitive);
    static const QRegularExpression trailingFreq(uR"((?:\s+CPU)?\s*@\s*\d+(?:\.\d+)?\s*[GMK]?Hz\s*$)"_s,
                                                 QRegularExpression::CaseInsensitiveOption);
    name.remove(trailingFreq);
    static const QRegularExpression radeonSuffix(uR"(\s+(?:w/|with)\s+Radeon\b.*?\bGraphics\b)"_s,
                                                 QRegularExpression::CaseInsensitiveOption);
    name.remove(radeonSuffix);
    static const QRegularExpression amdCoreProcessor(uR"(\s+\d+-Core\s+Processor\s*$)"_s,
                                                     QRegularExpression::CaseInsensitiveOption);
    name.remove(amdCoreProcessor);
    static const QRegularExpression trailingProcessor(uR"(\s+Processor\s*$)"_s,
                                                      QRegularExpression::CaseInsensitiveOption);
    name.remove(trailingProcessor);
    name = name.simplified();
    return name.isEmpty() ? raw.simplified() : name;
}

std::optional<QSet<int>> parseCpuList(QByteArrayView bytes, QList<int> *order = nullptr)
{
    const auto trimmed = bytes.trimmed();
    QSet<int> cpus;
    if (trimmed.isEmpty()) {
        return cpus;
    }
    const auto parseNumber = [](QByteArrayView token) -> std::optional<int> {
        if (token.isEmpty()) {
            return std::nullopt;
        }
        for (char c : token) {
            if (c < '0' || c > '9') {
                return std::nullopt;
            }
        }
        bool ok = false;
        const uint value = token.toUInt(&ok);
        if (!ok || value > 65535) {
            return std::nullopt;
        }
        return int(value);
    };
    const auto addCpu = [&](int cpu) {
        if (order && !cpus.contains(cpu)) {
            order->append(cpu);
        }
        cpus.insert(cpu);
    };
    qsizetype pos = 0;
    while (pos <= trimmed.size()) {
        const qsizetype comma = trimmed.indexOf(',', pos);
        const auto part = (comma < 0 ? trimmed.sliced(pos) : trimmed.sliced(pos, comma - pos)).trimmed();
        if (part.isEmpty()) {
            return std::nullopt;
        }
        const qsizetype dash = part.indexOf('-');
        if (dash < 0) {
            const auto value = parseNumber(part);
            if (!value) {
                return std::nullopt;
            }
            addCpu(*value);
        } else {
            if (part.indexOf('-', dash + 1) >= 0) {
                return std::nullopt;
            }
            const auto start = parseNumber(part.first(dash));
            const auto end = parseNumber(part.sliced(dash + 1));
            if (!start || !end || *end < *start || *end - *start > 65535) {
                return std::nullopt;
            }
            for (int c = *start; c <= *end; ++c) {
                addCpu(c);
            }
        }
        if (comma < 0) {
            break;
        }
        pos = comma + 1;
    }
    return cpus;
}

std::optional<quint64> readUintFile(const QString &path)
{
    const auto bytes = readFileCapped(path, 64);
    if (!bytes) {
        return std::nullopt;
    }
    const auto trimmed = QByteArrayView(*bytes).trimmed();
    if (trimmed.isEmpty()) {
        return std::nullopt;
    }
    for (char c : trimmed) {
        if (c < '0' || c > '9') {
            return std::nullopt;
        }
    }
    bool ok = false;
    const auto value = trimmed.toULongLong(&ok);
    return ok ? std::optional(value) : std::nullopt;
}

std::optional<quint32> readHexFile(const QString &path)
{
    const auto bytes = readFileCapped(path, 64);
    if (!bytes) {
        return std::nullopt;
    }
    auto trimmed = QByteArrayView(*bytes).trimmed();
    if (trimmed.startsWith("0x") || trimmed.startsWith("0X")) {
        trimmed = trimmed.sliced(2);
    }
    if (trimmed.isEmpty() || trimmed.size() > 8) {
        return std::nullopt;
    }
    for (char c : trimmed) {
        const bool isHex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        if (!isHex) {
            return std::nullopt;
        }
    }
    bool ok = false;
    const auto value = trimmed.toUInt(&ok, 16);
    return ok ? std::optional(value) : std::nullopt;
}

std::optional<FavoredCpuInfo> computeFavoredCores(const QList<QList<int>> &coreGroup,
                                                  const QList<quint64> &coreValues,
                                                  FavoredCpuInfo::Source source,
                                                  bool fromPerformanceCores)
{
    if (coreGroup.isEmpty() || coreGroup.size() != coreValues.size()) {
        return std::nullopt;
    }
    quint64 highest = 0;
    for (quint64 v : coreValues) {
        highest = std::max(highest, v);
    }
    int favoredCount = 0;
    QList<int> favoredCpus;
    bool hasLower = false;
    quint64 otherMax = 0;
    for (qsizetype i = 0; i < coreGroup.size(); ++i) {
        if (coreValues[i] == highest) {
            ++favoredCount;
            favoredCpus.append(coreGroup[i]);
        } else {
            hasLower = true;
            otherMax = std::max(otherMax, coreValues[i]);
        }
    }
    if (!hasLower || favoredCount <= 0) {
        return std::nullopt;
    }
    std::ranges::sort(favoredCpus);
    return FavoredCpuInfo{favoredCount, std::move(favoredCpus), source, highest, otherMax, fromPerformanceCores};
}

std::optional<FavoredCpuInfo> readFavoredCores(const SystemPaths &paths, const QString &vendorId, bool hasHwpFlag,
                                               bool verifiedIntelHybrid, const QList<QList<int>> &allCores,
                                               const QList<QList<int>> &pCoreGroups,
                                               const QList<CpuTopology> &topology, std::stop_token stop)
{
    // Favored cores (#14): only within a verified comparable Intel core group.
    if (vendorId != u"GenuineIntel"_s || stop.stop_requested()) {
        return std::nullopt;
    }
    const QList<QList<int>> *comparable = nullptr;
    bool fromPerformanceCores = false;
    if (verifiedIntelHybrid && !pCoreGroups.isEmpty()) {
        comparable = &pCoreGroups;
        fromPerformanceCores = true;
    } else if (!QFileInfo::exists(paths.path(u"sys/devices/cpu_core"_s))
               && !QFileInfo::exists(paths.path(u"sys/devices/cpu_atom"_s))
               && QFileInfo(paths.path(u"sys/devices/cpu"_s)).isDir()) {
        comparable = &allCores;
        fromPerformanceCores = false;
    }
    if (!comparable || comparable->size() < 2) {
        return std::nullopt;
    }

    // Primary source: ACPI CPPC highest_perf. Classify every thread of every
    // core before deciding (#16): a gap on one sibling must not hide values on
    // the other, and 255 (0xff) is CPPC's "not provided" value, for which
    // intel_pstate ranks by HWP instead, so it is never compared as a number.
    int cppcPresent = 0;
    int cppcAbsent = 0;
    bool cppcInvalid = false;
    bool cppcSentinel = false;
    bool cppcSiblingsDisagree = false;
    QList<quint64> cppcValues;
    cppcValues.reserve(comparable->size());
    for (const auto &core : *comparable) {
        if (stop.stop_requested()) {
            return std::nullopt;
        }
        std::optional<quint64> coreVal;
        for (int cpu : core) {
            const auto path = paths.path(u"sys/devices/system/cpu/cpu%1/acpi_cppc/highest_perf"_s.arg(cpu));
            const auto val = readUintFile(path);
            if (!val) {
                if (QFileInfo::exists(path)) {
                    ++cppcPresent;
                    cppcInvalid = true;
                } else {
                    ++cppcAbsent;
                }
                continue;
            }
            ++cppcPresent;
            if (*val == 0) {
                cppcInvalid = true;
            } else if (*val == 0xff) {
                cppcSentinel = true;
            } else if (coreVal && *coreVal != *val) {
                cppcSiblingsDisagree = true;
            } else {
                coreVal = *val;
            }
        }
        if (coreVal) {
            cppcValues.append(*coreVal);
        }
    }
    if (cppcPresent > 0 && (cppcAbsent > 0 || cppcInvalid || cppcSiblingsDisagree)) {
        // A sentinel permits HWP fallback only when the CPPC group is complete.
        return std::nullopt;
    }
    if (cppcPresent > 0 && !cppcSentinel) {
        return computeFavoredCores(*comparable, cppcValues, FavoredCpuInfo::Source::Cppc,
                                   fromPerformanceCores);
    }
    if (stop.stop_requested()) {
        return std::nullopt;
    }

    // Fallback when CPPC is absent, or reports 255 (intel_pstate then ranks by
    // HWP, which cpuinfo_max_freq reflects): cpuinfo_max_freq for every core,
    // only under intel_pstate with HWP, so all values share one unit.
    const bool hasHwp = hasHwpFlag
        || QFileInfo::exists(paths.path(u"sys/devices/system/cpu/intel_pstate/hwp_dynamic_boost"_s));
    if (!hasHwp) {
        return std::nullopt;
    }
    QList<quint64> freqValues;
    freqValues.reserve(comparable->size());
    for (const auto &core : *comparable) {
        if (stop.stop_requested()) {
            return std::nullopt;
        }
        std::optional<quint64> coreVal;
        for (int cpu : core) {
            const auto base = paths.path(u"sys/devices/system/cpu/cpu%1/cpufreq/"_s.arg(cpu));
            const auto driver = readFileCapped(base + u"scaling_driver"_s, 64);
            if (!driver || QByteArrayView(*driver).trimmed() != "intel_pstate") {
                return std::nullopt;
            }
            const auto entry = std::ranges::lower_bound(topology, cpu, {}, &CpuTopology::cpu);
            const auto val = entry->maxKHz;
            if (!val || *val == 0) {
                return std::nullopt;
            }
            if (coreVal && *coreVal != *val) {
                return std::nullopt;
            }
            coreVal = *val;
        }
        if (coreVal) {
            freqValues.append(*coreVal);
        }
    }
    return computeFavoredCores(*comparable, freqValues, FavoredCpuInfo::Source::MaxFreq,
                               fromPerformanceCores);
}

void readCpuAttributes(const QString &base, CpuTopology &entry)
{
    const auto native = QFile::encodeName(base);
    const int directory = ::open(native.constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (directory < 0) {
        return;
    }
    const auto read = [directory](const char *name) -> std::optional<quint64> {
        const int fd = ::openat(directory, name, O_RDONLY | O_CLOEXEC);
        if (fd < 0) {
            return std::nullopt;
        }
        char buf[32];
        ssize_t size;
        do {
            size = ::read(fd, buf, sizeof(buf));
        } while (size < 0 && errno == EINTR);
        ::close(fd);
        if (size <= 0 || size == ssize_t(sizeof(buf))) {
            return std::nullopt;
        }
        const auto bytes = QByteArrayView(buf, size).trimmed();
        quint64 value;
        const auto [end, error] = std::from_chars(bytes.begin(), bytes.end(), value);
        return error == std::errc() && end == bytes.end() ? std::optional(value) : std::nullopt;
    };
    const auto package = read("topology/physical_package_id");
    const auto core = read("topology/core_id");
    if (package && *package <= std::numeric_limits<int>::max()) {
        entry.packageId = int(*package);
    }
    if (core && *core <= std::numeric_limits<int>::max()) {
        entry.coreId = int(*core);
    }
    entry.maxKHz = read("cpufreq/cpuinfo_max_freq");
    entry.baseKHz = read("cpufreq/base_frequency");
    if (entry.maxKHz == 0) {
        entry.maxKHz.reset();
    }
    if (entry.baseKHz == 0) {
        entry.baseKHz.reset();
    }
    ::close(directory);
}

void readCpu(const SystemPaths &paths, MachineInfo &info, std::stop_token stop)
{
    info.cpuModel = QObject::tr("Unknown processor");
    QString vendorId;
    bool hasHwpFlag = false;
    if (!stop.stop_requested()) {
        if (const auto block = readFirstCpuinfoBlock(paths.path(u"proc/cpuinfo"_s))) {
            forEachLine(*block, [&](QByteArrayView line) {
                const qsizetype colon = line.indexOf(':');
                if (colon < 0) {
                    return true;
                }
                const auto key = line.first(colon).trimmed();
                const auto val = line.sliced(colon + 1).trimmed();
                if (key == "model name" && info.cpuRawModel.isEmpty() && !val.isEmpty()) {
                    info.cpuRawModel = QString::fromUtf8(val);
                    info.cpuModel = cleanCpuModel(info.cpuRawModel);
                } else if (key == "vendor_id" && vendorId.isEmpty() && !val.isEmpty()) {
                    vendorId = QString::fromLatin1(val);
                } else if (key == "flags" && !hasHwpFlag) {
                    qsizetype pos = 0;
                    while (pos < val.size()) {
                        while (pos < val.size() && (val[pos] == ' ' || val[pos] == '\t')) {
                            ++pos;
                        }
                        const qsizetype start = pos;
                        while (pos < val.size() && val[pos] != ' ' && val[pos] != '\t') {
                            ++pos;
                        }
                        if (val.sliced(start, pos - start) == "hwp") {
                            hasHwpFlag = true;
                            break;
                        }
                    }
                }
                return true;
            });
        }
    }
    if (stop.stop_requested()) {
        return;
    }

    const auto online = readCpuMask(paths.path(u"sys/devices/system/cpu/online"_s));
    const auto present = readCpuMask(paths.path(u"sys/devices/system/cpu/present"_s));
    const QSet<int> onlineCpus = online.value_or(QSet<int>());
    QSet<int> knownCpus = onlineCpus;
    if (present) {
        knownCpus.unite(*present);
    }
    QList<int> cpuList(knownCpus.cbegin(), knownCpus.cend());
    std::ranges::sort(cpuList);
    QList<int> onlineList;
    onlineList.reserve(onlineCpus.size());
    if (!onlineCpus.isEmpty()) {
        info.cpuThreads = int(onlineCpus.size());
        if (present) {
            info.offlineCpus = int(knownCpus.size() - onlineCpus.size());
        }
    }

    QHash<int, QList<int>> siblingsByCpu;
    bool topologyValid = !onlineCpus.isEmpty();
    info.cpuTopology.reserve(cpuList.size());
    for (int cpu : cpuList) {
        if (stop.stop_requested()) {
            return;
        }
        CpuTopology entry;
        entry.cpu = cpu;
        if (online) {
            entry.online = onlineCpus.contains(cpu);
        }
        const auto base = paths.path(u"sys/devices/system/cpu/cpu%1/"_s.arg(cpu));
        const auto topology = base + u"topology/"_s;
        auto raw = readFileCapped(topology + u"core_cpus_list"_s, 4096);
        if (!raw) {
            raw = readFileCapped(topology + u"thread_siblings_list"_s, 4096);
        }
        QList<int> order;
        const auto parsed = raw ? parseCpuList(*raw, &order) : std::nullopt;
        const auto index = order.indexOf(cpu);
        if (parsed && index >= 0) {
            entry.siblingIndex = int(index);
            entry.siblingLeader = order.front();
        }
        readCpuAttributes(base, entry);
        info.cpuTopology.append(entry);

        if (entry.online.value_or(false)) {
            onlineList.append(cpu);
            if (!parsed || index < 0) {
                topologyValid = false;
                continue;
            }
            QList<int> members;
            for (int member : *parsed) {
                if (onlineCpus.contains(member)) {
                    members.append(member);
                }
            }
            std::ranges::sort(members);
            siblingsByCpu.insert(cpu, std::move(members));
        }
    }
    if (topologyValid) {
        for (int cpu : onlineList) {
            const auto &members = siblingsByCpu[cpu];
            for (int sib : members) {
                if (siblingsByCpu.value(sib) != members) {
                    topologyValid = false;
                    break;
                }
            }
            if (!topologyValid) {
                break;
            }
        }
    }
    QList<QList<int>> allCores;
    if (topologyValid) {
        QSet<int> seenCoreFirst;
        for (int cpu : onlineList) {
            const auto &members = siblingsByCpu[cpu];
            if (!seenCoreFirst.contains(members.front())) {
                seenCoreFirst.insert(members.front());
                allCores.append(members);
            }
        }
        info.cpuCores = int(allCores.size());
    }

    // Hybrid P- and E-cores: only from Intel's per-type PMU masks, verified.
    bool verifiedIntelHybrid = false;
    QList<QList<int>> pCoreGroups;
    QList<QList<int>> eCoreGroups;
    const auto pMaskPath = paths.path(u"sys/devices/cpu_core/cpus"_s);
    const auto eMaskPath = paths.path(u"sys/devices/cpu_atom/cpus"_s);
    const auto pMaskBytes = readFileCapped(pMaskPath, 4096);
    const auto eMaskBytes = readFileCapped(eMaskPath, 4096);
    if (topologyValid && pMaskBytes && eMaskBytes) {
        const auto pMask = parseCpuList(*pMaskBytes);
        const auto eMask = parseCpuList(*eMaskBytes);
        if (pMask && eMask) {
            QSet<int> pOnline;
            QSet<int> eOnline;
            for (int cpu : onlineList) {
                if (pMask->contains(cpu)) {
                    pOnline.insert(cpu);
                }
                if (eMask->contains(cpu)) {
                    eOnline.insert(cpu);
                }
            }
            const bool disjoint = std::ranges::none_of(pOnline, [&](int c) { return eOnline.contains(c); });
            const bool coversAll = pOnline.size() + eOnline.size() == onlineList.size();
            bool siblingsAgree = disjoint && coversAll;
            if (siblingsAgree) {
                for (const auto &core : allCores) {
                    const bool inP = pOnline.contains(core.front());
                    for (int sib : core) {
                        if (pOnline.contains(sib) != inP) {
                            siblingsAgree = false;
                            break;
                        }
                    }
                    if (!siblingsAgree) {
                        break;
                    }
                    if (inP) {
                        pCoreGroups.append(core);
                    } else {
                        eCoreGroups.append(core);
                    }
                }
            }
            if (siblingsAgree) {
                verifiedIntelHybrid = true;
                for (auto &entry : info.cpuTopology) {
                    const bool inP = pMask->contains(entry.cpu);
                    const bool inE = eMask->contains(entry.cpu);
                    if (inP != inE) {
                        entry.kind = inP ? CpuKind::Performance : CpuKind::Efficiency;
                    }
                }
                if (!pCoreGroups.isEmpty() && !eCoreGroups.isEmpty()) {
                    info.performanceCores = int(pCoreGroups.size());
                    info.efficiencyCores = int(eCoreGroups.size());
                }
            }
        }
    }

    auto &topology = info.cpuTopology;
    if (topologyValid) {
        info.favoredCores = readFavoredCores(paths, vendorId, hasHwpFlag, verifiedIntelHybrid,
                                            allCores, pCoreGroups, topology, stop);
    }
    for (auto &entry : topology) {
        entry.favored = info.favoredCores && std::ranges::binary_search(info.favoredCores->cpus, entry.cpu);
        auto &limits = entry.kind == CpuKind::Efficiency ? info.eClocks
            : entry.kind == CpuKind::Plain ? info.plainClocks
            : entry.favored ? info.favoredPClocks : info.otherPClocks;
        limits.maxKHz = std::max(limits.maxKHz, entry.maxKHz);
        limits.baseKHz = std::max(limits.baseKHz, entry.baseKHz);
    }
}

QString shortVendorName(quint16 vendorId, const QString &databaseVendor)
{
    switch (vendorId) {
    case 0x1002: return u"AMD"_s;
    case 0x10de: return u"NVIDIA"_s;
    case 0x8086: return u"Intel"_s;
    default: break;
    }
    QString v = databaseVendor;
    static const QRegularExpression brackets(uR"(\[[^\]]*\])"_s);
    v.remove(brackets);
    static const QRegularExpression suffixes(uR"(\b(?:Corporation|Corp\.?|Inc\.?|Ltd\.?|Co\.?)\b)"_s,
                                             QRegularExpression::CaseInsensitiveOption);
    v.remove(suffixes);
    v.remove(u',');
    v.remove(u'.');
    return v.simplified();
}

QString prefixVendor(const QString &vendor, const QString &name)
{
    if (vendor.isEmpty() || name.startsWith(vendor, Qt::CaseInsensitive)) {
        return name;
    }
    return vendor + u' ' + name;
}

QString cleanPciGpuName(quint16 vendorId, const QString &databaseVendor, const QString &rawName)
{
    const QString vendor = shortVendorName(vendorId, databaseVendor);
    const qsizetype open = rawName.indexOf(u'[');
    const qsizetype close = open >= 0 ? rawName.lastIndexOf(u']') : -1;
    if (open > 0 && close > open) {
        const QString codename = rawName.first(open).trimmed();
        const QString bracket = rawName.sliced(open + 1, close - open - 1).trimmed();
        if (!codename.isEmpty() && !bracket.isEmpty()) {
            if (bracket.contains(u'/')) {
                return prefixVendor(vendor, rawName.trimmed());
            }
            return prefixVendor(vendor, bracket) + u" ("_s + codename + u')';
        }
    }
    return prefixVendor(vendor, rawName.trimmed());
}

void lookupAmdGpuIds(const SystemPaths &paths, QList<GpuInfo> &gpus, QList<bool> &named, std::stop_token stop)
{
    int pending = 0;
    for (qsizetype i = 0; i < gpus.size(); ++i) {
        if (gpus[i].hasPciIds && gpus[i].vendorId == 0x1002 && !named[i]) {
            ++pending;
        }
    }
    if (pending == 0 || stop.stop_requested()) {
        return;
    }
    QFile file(paths.path(u"usr/share/libdrm/amdgpu.ids"_s));
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    constexpr qsizetype maxBytes = 512 * 1024;
    qsizetype bytesRead = 0;
    while (!file.atEnd() && bytesRead < maxBytes && pending > 0) {
        if (stop.stop_requested()) {
            return;
        }
        const QByteArray rawLine = file.readLine(4096);
        bytesRead += rawLine.size();
        const auto line = QByteArrayView(rawLine).trimmed();
        if (line.isEmpty() || line.startsWith('#')) {
            continue;
        }
        const qsizetype c1 = line.indexOf(',');
        const qsizetype c2 = c1 >= 0 ? line.indexOf(',', c1 + 1) : -1;
        if (c1 < 0 || c2 < 0) {
            continue;
        }
        bool okDev = false;
        bool okRev = false;
        const uint dev = line.first(c1).trimmed().toUInt(&okDev, 16);
        const uint rev = line.sliced(c1 + 1, c2 - c1 - 1).trimmed().toUInt(&okRev, 16);
        const auto name = line.sliced(c2 + 1).trimmed();
        if (!okDev || !okRev || dev > 0xffff || rev > 0xff || name.isEmpty()) {
            continue;
        }
        for (qsizetype i = 0; i < gpus.size(); ++i) {
            if (!named[i] && gpus[i].hasPciIds && gpus[i].vendorId == 0x1002
                && gpus[i].deviceId == quint16(dev) && gpus[i].revision == quint8(rev)) {
                // Revision-specific names need a revision that was actually read (#18).
                gpus[i].rawName = QString::fromUtf8(name);
                gpus[i].name = gpus[i].rawName;
                gpus[i].vendor = u"AMD"_s;
                named[i] = true;
                --pending;
            }
        }
    }
}

void lookupUdevGpus(const SystemPaths &paths, QList<GpuInfo> &gpus, QList<bool> &named, std::stop_token stop)
{
    for (qsizetype i = 0; i < gpus.size(); ++i) {
        if (stop.stop_requested()) {
            return;
        }
        if (named[i] || !gpus[i].hasPciIds || gpus[i].pciAddress.isEmpty()) {
            continue;
        }
        const auto bytes = readFileCapped(paths.path(u"run/udev/data/+pci:"_s + gpus[i].pciAddress), 65536);
        if (!bytes) {
            continue;
        }
        QString vendor;
        QString model;
        forEachLine(*bytes, [&](QByteArrayView line) {
            if (line.startsWith("E:ID_VENDOR_FROM_DATABASE=")) {
                vendor = QString::fromUtf8(line.sliced(26).trimmed());
            } else if (line.startsWith("E:ID_MODEL_FROM_DATABASE=")) {
                model = QString::fromUtf8(line.sliced(25).trimmed());
            }
            return vendor.isEmpty() || model.isEmpty();
        });
        if (!vendor.isEmpty()) {
            gpus[i].vendor = vendor;
        }
        if (!model.isEmpty()) {
            gpus[i].rawName = model;
            gpus[i].name = cleanPciGpuName(gpus[i].vendorId, gpus[i].vendor, model);
            named[i] = true;
        }
    }
}

void lookupPciIds(const SystemPaths &paths, QList<GpuInfo> &gpus, QList<bool> &named, std::stop_token stop)
{
    QSet<quint16> neededVendors;
    int pending = 0;
    for (qsizetype i = 0; i < gpus.size(); ++i) {
        if (gpus[i].hasPciIds && !named[i]) {
            neededVendors.insert(gpus[i].vendorId);
            ++pending;
        }
    }
    if (pending == 0 || stop.stop_requested()) {
        return;
    }
    QFile file;
    for (const auto &rel : {u"usr/share/hwdata/pci.ids"_s, u"usr/share/misc/pci.ids"_s, u"usr/share/pci.ids"_s}) {
        file.setFileName(paths.path(rel));
        if (file.open(QIODevice::ReadOnly)) {
            break;
        }
    }
    if (!file.isOpen()) {
        return;
    }
    constexpr qsizetype maxBytes = 4 * 1024 * 1024;
    qsizetype bytesRead = 0;
    int lineCount = 0;
    std::optional<quint16> currentVendor;
    QString currentVendorName;
    bool inNeededVendor = false;
    while (!file.atEnd() && bytesRead < maxBytes && pending > 0) {
        if ((++lineCount & 255) == 0 && stop.stop_requested()) {
            return;
        }
        const QByteArray rawLine = file.readLine(4096);
        bytesRead += rawLine.size();
        if (rawLine.isEmpty() || rawLine[0] == '#' || rawLine[0] == '\n' || rawLine[0] == '\r') {
            continue;
        }
        if (rawLine[0] == 'C' && rawLine.size() > 1 && rawLine[1] == ' ') {
            break; // End of vendor/device table, start of PCI device classes.
        }
        if (rawLine[0] != '\t') {
            // Vendor line: 4 hex digits + whitespace + name
            if (rawLine.size() < 6) {
                currentVendor.reset();
                inNeededVendor = false;
                continue;
            }
            bool ok = false;
            const uint vendor = QByteArrayView(rawLine).first(4).toUInt(&ok, 16);
            if (!ok || (rawLine[4] != ' ' && rawLine[4] != '\t')) {
                currentVendor.reset();
                inNeededVendor = false;
                continue;
            }
            currentVendor = quint16(vendor);
            inNeededVendor = neededVendors.contains(*currentVendor);
            if (inNeededVendor) {
                currentVendorName = QString::fromUtf8(QByteArrayView(rawLine).sliced(4).trimmed());
                for (qsizetype i = 0; i < gpus.size(); ++i) {
                    if (!named[i] && gpus[i].hasPciIds && gpus[i].vendorId == *currentVendor
                        && gpus[i].vendor.isEmpty()) {
                        gpus[i].vendor = currentVendorName;
                    }
                }
            }
        } else if (inNeededVendor && currentVendor && rawLine.size() >= 7 && rawLine[1] != '\t') {
            // Device line: single tab + 4 hex digits + whitespace + name
            bool ok = false;
            const uint dev = QByteArrayView(rawLine).sliced(1, 4).toUInt(&ok, 16);
            if (!ok || (rawLine[5] != ' ' && rawLine[5] != '\t')) {
                continue;
            }
            const auto devName = QString::fromUtf8(QByteArrayView(rawLine).sliced(5).trimmed());
            if (devName.isEmpty()) {
                continue;
            }
            for (qsizetype i = 0; i < gpus.size(); ++i) {
                if (!named[i] && gpus[i].hasPciIds && gpus[i].vendorId == *currentVendor
                    && gpus[i].deviceId == quint16(dev)) {
                    gpus[i].rawName = devName;
                    if (gpus[i].vendor.isEmpty()) {
                        gpus[i].vendor = currentVendorName;
                    }
                    gpus[i].name = cleanPciGpuName(gpus[i].vendorId, gpus[i].vendor, devName);
                    named[i] = true;
                    --pending;
                }
            }
        }
    }
}

QList<GpuInfo> readGpus(const SystemPaths &paths, std::stop_token stop)
{
    const QDir drmDir(paths.path(u"sys/class/drm"_s));
    if (!drmDir.exists() || stop.stop_requested()) {
        return {};
    }
    static const QRegularExpression cardPattern(uR"(^card([0-9]+)$)"_s);
    static const QRegularExpression pciBdfPattern(uR"(^[0-9a-fA-F]{4}:[0-9a-fA-F]{2}:[0-9a-fA-F]{2}\.[0-7]$)"_s);

    struct Candidate {
        GpuInfo gpu;
        uint cardNumber = 0;
        bool firmwareFramebuffer = false;
    };
    QList<Candidate> candidates;
    bool hasRealGpu = false;

    for (const auto &entry : drmDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (stop.stop_requested()) {
            return {};
        }
        const auto match = cardPattern.match(entry);
        if (!match.hasMatch()) {
            continue;
        }
        const uint cardNumber = match.captured(1).toUInt();
        const QDir cardDir(drmDir.filePath(entry));
        const QString devicePath = cardDir.filePath(u"device"_s);
        const auto deviceTarget = readSymlinkTarget(devicePath);
        if (!deviceTarget && !QFileInfo(devicePath).isDir()) {
            continue;
        }
        const QString deviceBase = deviceTarget ? QFileInfo(*deviceTarget).fileName() : QString();
        QString driver;
        if (const auto driverTarget = readSymlinkTarget(QDir(devicePath).filePath(u"driver"_s))) {
            driver = QFileInfo(*driverTarget).fileName();
        }

        // Virtual DRM drivers are never real GPUs, even when alone (#9, #15).
        if (driver == u"vgem"_s || driver == u"vkms"_s
            || (driver.isEmpty() && (deviceBase == u"vgem"_s || deviceBase == u"vkms"_s))) {
            continue;
        }
        // The device's driver link names the *platform* driver, not the DRM
        // driver: simpledrm binds "simple-framebuffer", efidrm "efi-framebuffer",
        // ofdrm "of-display" (#17). The DRM names are kept for safety.
        static const QStringList firmwareDrivers = {u"simple-framebuffer"_s, u"efi-framebuffer"_s,
                                                    u"of-display"_s, u"simpledrm"_s, u"efidrm"_s, u"ofdrm"_s};
        const bool isFirmwareFb = firmwareDrivers.contains(driver);

        GpuInfo gpu;
        gpu.drmCard = entry;
        gpu.driver = driver;
        if (!deviceBase.isEmpty() && pciBdfPattern.match(deviceBase).hasMatch()) {
            // Cached PCI identifiers only; never touch power/* or driver files (#10).
            const QDir devDir(devicePath);
            const auto pciClass = readHexFile(devDir.filePath(u"class"_s));
            if (!pciClass || ((*pciClass >> 16) & 0xff) != 0x03) {
                continue;
            }
            const auto vendor = readHexFile(devDir.filePath(u"vendor"_s));
            const auto device = readHexFile(devDir.filePath(u"device"_s));
            if (!vendor || !device || *vendor > 0xffff || *device > 0xffff) {
                continue;
            }
            const auto rev = readHexFile(devDir.filePath(u"revision"_s));
            const auto bootVgaBytes = readFileCapped(devDir.filePath(u"boot_vga"_s), 16);
            gpu.pciAddress = deviceBase.toLower();
            gpu.vendorId = quint16(*vendor);
            gpu.deviceId = quint16(*device);
            if (rev && *rev <= 0xff) {
                gpu.revision = quint8(*rev);
            }
            gpu.hasPciIds = true;
            gpu.bootVga = bootVgaBytes && QByteArrayView(*bootVgaBytes).trimmed() == "1";
        } else {
            gpu.name = !driver.isEmpty() ? driver : entry;
            gpu.rawName = driver;
        }

        if (!isFirmwareFb) {
            hasRealGpu = true;
        }
        candidates.append({std::move(gpu), cardNumber, isFirmwareFb});
    }

    QList<Candidate> filtered;
    for (auto &c : candidates) {
        if (hasRealGpu && c.firmwareFramebuffer) {
            continue;
        }
        filtered.append(std::move(c));
    }

    std::ranges::sort(filtered, [](const Candidate &a, const Candidate &b) {
        if (a.gpu.bootVga != b.gpu.bootVga) {
            return a.gpu.bootVga;
        }
        const bool aPci = !a.gpu.pciAddress.isEmpty();
        const bool bPci = !b.gpu.pciAddress.isEmpty();
        if (aPci != bPci) {
            return aPci;
        }
        if (aPci) {
            if (a.gpu.pciAddress != b.gpu.pciAddress) {
                return a.gpu.pciAddress < b.gpu.pciAddress;
            }
        }
        if (a.cardNumber != b.cardNumber) {
            return a.cardNumber < b.cardNumber;
        }
        return a.gpu.drmCard < b.gpu.drmCard;
    });

    QList<GpuInfo> gpus;
    gpus.reserve(filtered.size());
    QList<bool> named;
    named.reserve(filtered.size());
    for (auto &c : filtered) {
        named.append(!c.gpu.hasPciIds);
        gpus.append(std::move(c.gpu));
    }

    lookupAmdGpuIds(paths, gpus, named, stop);
    lookupUdevGpus(paths, gpus, named, stop);
    lookupPciIds(paths, gpus, named, stop);

    for (qsizetype i = 0; i < gpus.size(); ++i) {
        if (!named[i] && gpus[i].hasPciIds) {
            const auto ids = u"%1:%2"_s
                .arg(gpus[i].vendorId, 4, 16, QChar(u'0'))
                .arg(gpus[i].deviceId, 4, 16, QChar(u'0'));
            gpus[i].name = gpus[i].driver.isEmpty()
                ? QObject::tr("Graphics device %1").arg(ids)
                : QObject::tr("Graphics device %1 (%2)").arg(ids, gpus[i].driver);
        }
    }
    return gpus;
}

struct PssReading {
    std::optional<quint64> pss;
    std::optional<quint64> pssFile;
    std::optional<quint64> pssShmem;
};

PssReading parsePss(QByteArrayView bytes)
{
    PssReading reading;
    forEachLine(bytes, [&](QByteArrayView line) {
        if (!reading.pss) {
            reading.pss = Detail::parseKibLine(line, "Pss");
        }
        if (!reading.pssFile) {
            reading.pssFile = Detail::parseKibLine(line, "Pss_File");
        }
        if (!reading.pssShmem) {
            reading.pssShmem = Detail::parseKibLine(line, "Pss_Shmem");
        }
        return !(reading.pss && reading.pssFile && reading.pssShmem);
    });
    return reading;
}

// Resident memory of a process that refuses its PSS. Its own pages are anonymous,
// the shared ones belong to files and shmem.
struct ResidentKib {
    quint64 own;
    quint64 shared;
};

// /proc/<pid>/statm in pages: size, resident, shared, …
std::optional<ResidentKib> parseStatm(QByteArrayView bytes)
{
    static const quint64 pageKib = quint64(std::max(0L, ::sysconf(_SC_PAGESIZE))) / 1024;
    std::array<quint64, 3> pages{};
    const char *at = bytes.data(), *const end = at + bytes.size();
    for (auto &value : pages) {
        const auto [next, error] = std::from_chars(at, end, value);
        if (error != std::errc() || (next != end && *next != ' ' && *next != '\n')) {
            return std::nullopt;
        }
        at = next == end ? end : next + 1;
    }
    const auto [size, resident, shared] = pages;
    if (!pageKib || shared > resident || resident > std::numeric_limits<quint64>::max() / pageKib) {
        return std::nullopt;
    }
    return ResidentKib{(resident - shared) * pageKib, shared * pageKib};
}

// Whether the kernel refuses a file, rather than not having it.
bool refusesReading(const QString &path)
{
    const int fd = ::open(QFile::encodeName(path).constData(), O_RDONLY | O_CLOEXEC);
    if (fd >= 0) {
        ::close(fd);
        return false;
    }
    return errno == EACCES || errno == EPERM;
}

bool checkedAdd(quint64 &sum, quint64 value)
{
    if (value > std::numeric_limits<quint64>::max() - sum) {
        return false;
    }
    sum += value;
    return true;
}

// Aggregate CPU ticks from /proc/stat's first "cpu" line:
//   cpu user nice system idle iowait irq softirq steal [guest guest_nice]
// Per Linux proc_stat(5), guest and guest_nice are already included in user
// and nice, so only the first 8 columns are summed. Busy excludes idle and
// iowait. Using the aggregate line across samples automatically accounts for
// CPUs going offline or online during the interval.
std::optional<std::array<quint64, 8>> parseSystemCpu(QByteArrayView bytes)
{
    const qsizetype lineEnd = bytes.indexOf('\n');
    auto line = lineEnd < 0 ? bytes : bytes.first(lineEnd);
    if (!line.isEmpty() && line.back() == '\r') {
        line.chop(1);
    }
    if (line.size() <= 3 || !line.startsWith("cpu") || (line[3] != ' ' && line[3] != '\t')) {
        return std::nullopt;
    }
    std::array<quint64, 8> fields{};
    int count = 0;
    qsizetype pos = 3;
    while (count < 8) {
        while (pos < line.size() && (line[pos] == ' ' || line[pos] == '\t')) {
            ++pos;
        }
        if (pos >= line.size()) {
            break;
        }
        const qsizetype start = pos;
        while (pos < line.size() && line[pos] != ' ' && line[pos] != '\t') {
            ++pos;
        }
        bool ok = false;
        const quint64 value = line.sliced(start, pos - start).toULongLong(&ok);
        if (!ok) {
            return std::nullopt;
        }
        fields[count++] = value;
    }
    if (count < 4) {
        return std::nullopt;
    }
    return fields;
}

struct CpuInterval {
    quint64 total = 0;
    quint64 busy = 0;
};

std::optional<CpuInterval> cpuInterval(const std::array<quint64, 8> &previous,
                                       const std::array<quint64, 8> &current)
{
    constexpr size_t idle = 3;
    constexpr size_t iowait = 4;
    CpuInterval interval;
    for (size_t i = 0; i < current.size(); ++i) {
        if (current[i] < previous[i]) {
            // Linux can revise iowait downward. Other rollbacks invalidate the interval.
            if (i == iowait) {
                continue;
            }
            return std::nullopt;
        }
        const auto delta = current[i] - previous[i];
        if (!checkedAdd(interval.total, delta)) {
            return std::nullopt;
        }
        if (i != idle && i != iowait) {
            interval.busy += delta;
        }
    }
    return interval.total > 0 ? std::optional(interval) : std::nullopt;
}

quint64 userHz()
{
    static const long ticksPerSecond = ::sysconf(_SC_CLK_TCK);
    return ticksPerSecond > 0 ? quint64(ticksPerSecond) : 0;
}

// /proc/<pid>/stat starttime uses clock ticks since boot, including suspend.
std::optional<quint64> readBootTicks(const SystemPaths &paths, QByteArray &buffer)
{
    const auto hz = userHz();
    if (hz == 0) {
        return std::nullopt;
    }
    if (paths.root == u"/"_s) {
        timespec now{};
        if (::clock_gettime(CLOCK_BOOTTIME, &now) == 0 && now.tv_sec >= 0) {
            return quint64(now.tv_sec) * hz + quint64(now.tv_nsec) * hz / 1000000000;
        }
        return std::nullopt;
    }
    if (!readFileInto(paths.path(u"proc/uptime"_s), buffer)) {
        return std::nullopt;
    }
    const auto separator = buffer.indexOf(' ');
    const auto uptime = QByteArrayView(buffer).first(separator < 0 ? buffer.size() : separator).trimmed();
    const auto point = uptime.indexOf('.');
    if (point <= 0 || uptime.size() - point != 3) {
        return std::nullopt;
    }
    bool secondsOk = false;
    bool fractionOk = false;
    const auto seconds = uptime.first(point).toULongLong(&secondsOk);
    const auto hundredths = uptime.sliced(point + 1).toULongLong(&fractionOk);
    if (!secondsOk || !fractionOk || hundredths >= 100 || seconds > (std::numeric_limits<quint64>::max() - hz) / hz) {
        return std::nullopt;
    }
    return seconds * hz + hundredths * hz / 100;
}

using Detail::number;
using Detail::SampleFile;
using Detail::takeLine;
using Detail::takeWord;

QByteArrayView readText(SampleFile &file, std::span<char> buffer, QByteArray &overflow)
{
    if (!overflow.isEmpty()) {
        buffer = {overflow.data(), size_t(overflow.size())};
    }
    for (;;) {
        const auto n = file.read(buffer.data(), buffer.size(), true);
        if (n <= 0) {
            file.fd.reset();
            return {};
        }
        if (size_t(n) < buffer.size()) {
            return {buffer.data(), n};
        }
        // A large table can overflow the stack buffer, especially with long
        // escaped paths. Reread from zero so one sample never splices tables.
        overflow.resizeForOverwrite(qsizetype(buffer.size()) * 2);
        buffer = {overflow.data(), size_t(overflow.size())};
    }
}

QString decodeSwapPath(QByteArrayView encoded)
{
    QByteArray decoded;
    decoded.reserve(encoded.size());
    for (qsizetype i = 0; i < encoded.size(); ++i) {
        if (encoded[i] == '\\' && i + 3 < encoded.size()) {
            const auto digits = encoded.sliced(i + 1, 3);
            if (std::ranges::all_of(digits, [](char digit) { return digit >= '0' && digit <= '7'; })) {
                const int value = (digits[0] - '0') * 64 + (digits[1] - '0') * 8 + (digits[2] - '0');
                if (value > 0 && value <= 255) {
                    decoded.append(char(value));
                    i += 3;
                    continue;
                }
            }
        }
        decoded.append(encoded[i]);
    }
    return QFile::decodeName(decoded);
}

QByteArrayView nextSwapLine(QByteArrayView &bytes)
{
    while (!bytes.isEmpty()) {
        const auto line = takeLine(bytes).trimmed();
        if (!line.isEmpty()) {
            return line;
        }
    }
    return {};
}

// An unreadable table has no revision result. Otherwise report device-list changes.
std::optional<bool> parseSwaps(QByteArrayView bytes, QByteArrayView previous, SwapDevices &devices)
{
    if (!takeLine(bytes).startsWith("Filename")) {
        return std::nullopt;
    }
    takeLine(previous);
    bool devicesChanged = false;
    qsizetype row = 0;
    for (auto line = nextSwapLine(bytes); !line.isEmpty(); line = nextSwapLine(bytes), ++row) {
        auto old = nextSwapLine(previous);
        if (line == old) {
            continue;
        }
        const auto path = takeWord(line);
        const auto type = takeWord(line);
        bool validSize = false;
        const auto size = takeWord(line).toULongLong(&validSize);
        const auto used = number<quint64>(takeWord(line));
        if (!validSize || takeWord(line).isEmpty() || !line.isEmpty()) {
            return std::nullopt;
        }
        if (row == devices.size()) {
            devices.append({decodeSwapPath(path), QString::fromLatin1(type), size, used});
            devicesChanged = true;
            continue;
        }
        const bool samePath = path == takeWord(old);
        const bool sameType = type == takeWord(old);
        const auto &before = devices.at(row);
        if (samePath && sameType && size == before.kib && used == before.usedKib) {
            continue;
        }
        auto &device = devices[row];
        if (!samePath) {
            auto decoded = decodeSwapPath(path);
            devicesChanged |= device.path != decoded;
            device.path = std::move(decoded);
        }
        if (!sameType) {
            device.type = QString::fromLatin1(type);
            devicesChanged = true;
        }
        device.kib = size;
        device.usedKib = used;
    }
    if (row < devices.size()) {
        devices.resize(row);
        devicesChanged = true;
    }
    return devicesChanged;
}

using DesktopFiles = QMap<QString, QByteArray>;
using ProcessGroups = QMap<QString, QSet<QString>>;

struct AppScope {
    QString app;
    QSet<QString> pids;
    bool sandboxed = false;
    bool closed = false; // What is above it says nothing.
    bool reassigned = false;
};
using AppScopes = QHash<QString, AppScope>;

bool excludedUnit(const QString &unit)
{
    return unit.startsWith(u"app-dbus"_s);
}

QString unescapeUnit(QStringView id)
{
    auto input = id.toUtf8();
    QByteArray decoded;
    for (qsizetype i = 0; i < input.size(); ++i) {
        if (i + 3 < input.size() && input[i] == '\\' && input[i + 1] == 'x') {
            const auto digits = input.mid(i + 2, 2);
            bool ok = false;
            const auto byte = digits.toUInt(&ok, 16);
            if (ok && byte && std::ranges::all_of(digits, [](char c) {
                    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
                })) {
                decoded.append(char(byte));
                i += 3;
                continue;
            }
        }
        decoded.append(input[i]);
    }
    return QString::fromUtf8(decoded);
}

// An empty ID denotes a recognized app unit without a desktop entry.
std::optional<QString> appId(const QString &unit, const DesktopFiles &files)
{
    static const auto uuid = u"[a-fA-F0-9]{8}(?:-[a-fA-F0-9]{4}){3}-[a-fA-F0-9]{12}"_s;
    static const QRegularExpression unitPattern(
        uR"(^(?:app-(.+?)(?:@[^@]+)?\.service|app-(.+?)-(?:%1|[A-Za-z0-9]+)\.scope|(snap\..+)[.-]%1\.scope)$)"_s.arg(uuid));
    const auto match = unitPattern.match(unit);
    if (!match.hasMatch()) {
        return std::nullopt;
    }
    const auto id = match.captured(1) + match.captured(2) + match.captured(3);
    QStringList candidates{id};
    const bool autostart = unit.endsWith(u"@autostart.service"_s);
    if (!match.captured(3).isEmpty()) {
        auto exported = id.mid(5);
        candidates.append(exported.replace(u'.', u'_'));
    } else if (!autostart) {
        // Split launcher prefixes before decoding escaped dashes inside IDs.
        for (auto separator = id.indexOf(u'-'); separator >= 0; separator = id.indexOf(u'-', separator + 1)) {
            candidates.append(id.mid(separator + 1));
        }
    }
    for (auto candidate : candidates) {
        candidate = unescapeUnit(candidate);
        if (candidate.endsWith(u".desktop"_s)) {
            candidate.chop(QStringView(u".desktop").size());
        }
        if (!candidate.isEmpty() && files.contains(candidate)) {
            return candidate;
        }
    }
    return autostart ? std::nullopt : std::optional<QString>(QString());
}

bool collectPids(const QString &path, QSet<QString> &pids)
{
    const auto bytes = readFile(QDir(path).filePath(u"cgroup.procs"_s));
    if (!bytes)
        return false;
    for (const auto &line : bytes->split('\n')) {
        bool ok = false;
        const uint pid = line.toUInt(&ok);
        if (ok && pid > 0)
            pids.insert(QString::number(pid));
    }
    return true;
}

// Chromium's own name is also what Electron calls itself unless the app sets
// another, so with a PID it doesn't say which app this is.
bool genericChromiumScope(const QString &unit)
{
    static const QRegularExpression pattern(u"^app-org\\.chromium\\.Chromium-[0-9]+\\.scope$"_s);
    return unit.startsWith(u"app-org.chromium"_s) && pattern.match(unit).hasMatch();
}

// What a unit below app.slice says, for rows and for actions. Without an id it's
// no part of an app, and with an empty one other things decide.
struct UnitApp {
    std::optional<QString> id;
    bool sandboxed = false, closed = false;
};

bool decimal(QStringView text)
{
    return !text.isEmpty() && std::ranges::all_of(text, [](QChar c) { return c >= u'0' && c <= u'9'; });
}

QString gameId(QStringView text, QStringView prefix)
{
    if (!text.startsWith(prefix))
        return {};
    const auto number = text.sliced(prefix.size());
    return decimal(number) ? u"steam/"_s + number : QString();
}

bool steamReaper(QStringView path)
{
    return path.endsWith(u"/steamrt64/reaper") || path.endsWith(u"/ubuntu12_32/reaper");
}

UnitApp unitApp(const QString &path, const DesktopFiles &files)
{
    const auto last = path.lastIndexOf(u'/');
    const auto unit = path.sliced(last + 1);
    const auto slices = last < 0 ? QStringList() : path.first(last).split(u'/');
    if (excludedUnit(unit) || std::ranges::any_of(slices, excludedUnit)) {
        return {};
    }
    // A game is a closed unit. Neither a launcher inside nor a desktop
    // file with the same suffix as its unit can change its identity.
    if (unit.startsWith(u"app-steam-app") && unit.endsWith(u".scope")) {
        const auto base = QStringView(unit).chopped(6);
        const auto dash = base.lastIndexOf(u'-');
        if (decimal(base.sliced(dash + 1))) {
            const auto game = gameId(base.first(dash), u"app-steam-app");
            if (!game.isEmpty())
                return {game, true, true};
        }
    }
    const bool sandboxed = unit.startsWith(u"app-flatpak-"_s) || unit.startsWith(u"snap."_s);
    if (genericChromiumScope(unit)) {
        return {QString()};
    }
    if (auto id = appId(unit, files); id || unit.startsWith(u"app-"_s) || unit.startsWith(u"snap."_s)) {
        return {std::move(id), sandboxed};
    }
    if (unit.startsWith(u"dbus-"_s)) {
        return {};
    }
    // Every tab can have a unit, from VTE in many terminals and from tmux. A tmux
    // session can move to another terminal, so its panes belong to none.
    static const QRegularExpression tab(u"^(vte|tmux)-spawn-[0-9a-f]{8}(?:-[0-9a-f]{4}){3}-[0-9a-f]{12}\\.scope$"_s);
    const auto match = tab.match(unit);
    if (match.captured(1) == u"tmux") {
        return {QString(), false, true};
    }
    // GNOME Terminal puts all of its units into a slice with its name.
    for (auto slice = slices.crbegin(); slice != slices.crend(); ++slice) {
        if (auto id = slice->endsWith(u".slice") ? appId(slice->chopped(6) + u".service"_s, files) : std::nullopt; id && !id->isEmpty()) {
            return {std::move(id)};
        }
    }
    return match.hasMatch() ? UnitApp{QString()} : UnitApp{};
}

void collectUnit(const QString &root, const QString &scope, const UnitApp &app, ProcessGroups &groups,
                 QSet<QString> &unmatched, QSet<QString> &excluded, QHash<QString, QString> &scopes,
                 AppScopes &appScopes)
{
    const auto &id = app.id;
    QSet<QString> pids;
    collectPids(root, pids);
    QDirIterator children(root, QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks,
                          QDirIterator::Subdirectories);
    while (children.hasNext()) {
        collectPids(children.next(), pids);
    }
    if (!id) {
        excluded.unite(pids);
        return;
    }
    for (const auto &pid : pids) {
        auto existing = scopes.find(pid);
        if (existing == scopes.end()) {
            scopes.insert(pid, scope);
        } else {
            // A move during the walk makes both observations unreliable.
            // An empty scope alone would still permit executable-only control.
            excluded.insert(pid);
        }
    }
    if (id->isEmpty()) {
        unmatched.unite(pids);
    } else {
        groups[*id].unite(pids);
    }
    appScopes.insert(scope, {*id, std::move(pids), app.sandboxed, app.closed});
}

void cgroupApps(const QDir &slice, const DesktopFiles &files, ProcessGroups &groups,
                QSet<QString> &unmatched, QSet<QString> &excluded,
                QHash<QString, QString> &scopes, AppScopes &appScopes, const QString &cgroupRoot,
                const QString &above = {}) // The slices on the way from app.slice.
{
    for (const auto &unit : slice.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
        const auto root = slice.filePath(unit);
        if (!excludedUnit(unit) && unit.endsWith(u".slice"_s)) {
            cgroupApps(QDir(root), files, groups, unmatched, excluded, scopes, appScopes, cgroupRoot, above + unit + u'/');
            continue;
        }
        const auto scope = root.mid(cgroupRoot.size());
        const auto app = unitApp(above.isEmpty() ? unit : above + unit, files);
        collectUnit(root, scope, app, groups, unmatched, excluded, scopes, appScopes);
    }
}

// Runs whatever its options or files name, often for many apps at once. An entry
// can hide that in an option, as in python3 -mhttp.server or python3 %f.
bool runtimeProgram(const QString &path)
{
    static const QRegularExpression runtime(
        u"^(python|pypy|perl|ruby|node|nodejs|deno|bun|java|javaw|mono|mono-sgen|dotnet|php|lua|luajit|tclsh|wish|guile|"
        "gjs|gjs-console|cjs|qml|qmlscene|electron|wine|wine64|wine-preloader|wine64-preloader|flatpak|"
        "sh|bash|dash|ash|zsh|ksh|mksh|fish|busybox|toybox|"
        "xdg-open|gio|gio-launch-desktop|gtk-launch|kde-open|kioclient|exo-open)"
        // As in python3.14t, wine64-10.0 and qml-qt6.
        "([-.]?[0-9][-.0-9a-z]*|-qt[0-9]+)?$"_s);
    return runtime.match(path.sliced(path.lastIndexOf(u'/') + 1)).hasMatch();
}

struct DesktopProgram {
    QString path, word;
    bool identifies = false, plain = false, commandCandidate = false; // As in DesktopEntry.
};

qsizetype desktopProgramIndex(const QStringList &words)
{
    qsizetype at = 0;
    if (!words.isEmpty() && QFileInfo(words.front()).fileName() == u"env"_s) {
        for (++at; at < words.size(); ++at) {
            const auto &word = words[at];
            if (word == u"--"_s) {
                ++at;
                break;
            }
            if (word == u"-u"_s || word == u"--unset"_s || word == u"-C"_s || word == u"--chdir"_s) {
                ++at;
            } else if (!word.startsWith(u'-') && !word.contains(u'=')) {
                break;
            }
        }
    }
    return at;
}

DesktopProgram desktopExecutable(const QString &exec, const QSet<QString> &shells, QString &shortcut,
                                 ProgramWatch &watch, Evidence &evidence, const QString &id)
{
    const auto words = KShell::splitArgs(exec);
    if (words.size() == 2 && words.front() == u"steam")
        shortcut = gameId(words.back(), u"steam://rungameid/");
    const auto at = desktopProgramIndex(words);
    if (at >= words.size()) {
        return {};
    }
    // sh -c …, python3 script, flatpak run …, wine …, terminal -e …: with an
    // argument that isn't an option or a field code, the program only runs
    // something else. It would claim every other process that uses it. An option
    // with a path or an address in it can do the same.
    static const QRegularExpression fieldCode(u"^(%[a-zA-Z])+$"_s);
    bool runsOther = false, plain = true;
    for (auto word = words.cbegin() + at + 1; word != words.cend(); ++word) {
        if (word->isEmpty() || *word == u"--"_s || word->startsWith(u"@@") || fieldCode.match(*word).hasMatch()) {
            continue;
        }
        plain = false;
        runsOther |= !word->startsWith(u'-') || word->contains(u'/') || word->startsWith(u"--app=") || word->startsWith(u"--app-id=");
    }
    const auto &exe = words[at];
    const auto found = watch.search(exe, id);
    const auto absolute = QDir::isAbsolutePath(exe) ? exe : found;
    if (absolute.isEmpty()) {
        // No legacy launcher. A program installed later can become an
        // exact match when its PATH directory changes.
        return {{}, exe, false, false, !runsOther};
    }
    const auto canonical = evidence.resolve(absolute);
    const auto program = canonical.isEmpty() ? absolute : canonical;
    // A login shell starts everything in a terminal, whether or not it has an
    // entry of its own. All snaps share one program.
    return {program, exe, !runsOther && !shells.contains(program) && program != u"/usr/bin/snap"_s && !runtimeProgram(program), plain, !runsOther};
}

// Many packages start their program through a script that ends in exec. Nothing
// is run here. A path below a variable is looked for next to the script.
QString startScriptTarget(const QString &script, ProgramWatch &watch, Evidence &evidence, const QString &id, int depth = 3)
{
    watch.follow(script, id);
    const auto text = depth ? evidence.read(script, 256 + 16 * 1024) : std::nullopt;
    if (!text || !text->startsWith("#!"))
        return {};
    const auto line = text->first(std::min<qsizetype>({256, text->size(), text->indexOf('\n') + 1 ? text->indexOf('\n') + 1 : 256}));
    if (!line.trimmed().endsWith("sh"))
        return {};
    static const QRegularExpression exec(uR"re(^\s*exec\s+(?:-a\s+(?:"[^"\n]*"|\S+)\s+)?(?:"([^"\n]+)"|([^\s"]+)))re"_s,
                                         QRegularExpression::MultilineOption);
    static const QRegularExpression below(uR"(^\$(?:\w+|\{\w+\})/([^$]+)$)"_s);
    QString target;
    for (auto found = exec.globalMatch(QString::fromUtf8(text->sliced(line.size()).left(16 * 1024))); found.hasNext();) {
        const auto match = found.next();
        const auto word = match.captured(1) + match.captured(2);
        const auto beside = below.match(word);
        const auto path = beside.hasMatch() ? QFileInfo(script).dir().filePath(beside.captured(1))
            : word.contains(u'$') ? QString()
            : word.contains(u'/') ? word : watch.search(word, id);
        watch.follow(path, id);
        if (QDir::isAbsolutePath(path) && evidence.regular(path)) {
            target = evidence.resolve(path); // The last one counts.
        }
    }
    const auto next = target.isEmpty() ? QString() : startScriptTarget(target, watch, evidence, id, depth - 1);
    return next.isEmpty() ? target : next;
}

// The program that a command line names, and the word after it. A process can
// rewrite its command into one string with spaces and leave zeros behind. The
// path can have spaces too, so the shortest one that is a file counts.
std::pair<QByteArray, QByteArray> commandStart(QByteArray command, Evidence &evidence, const QByteArray &known = {})
{
    while (command.endsWith('\0'))
        command.chop(1);
    const char separator = command.contains('\0') ? '\0' : ' ';
    auto end = command.indexOf(separator);
    const auto first = command.first(std::max<qsizetype>(end, 0));
    if (separator == ' ' && command.startsWith('/') && first != known && first != "/proc/self/exe") {
        constexpr int maxSpaces = 16; // Text can follow instead of a path.
        auto at = end;
        for (int spaces = 0; end >= 0 && spaces <= maxSpaces; ++spaces) {
            if (evidence.regular(QFile::decodeName(at < 0 ? command : command.first(at)))) {
                end = at;
                break;
            }
            if (at < 0)
                break;
            at = command.indexOf(' ', at + 1);
        }
    }
    if (end < 0)
        return {command, {}};
    const auto next = command.indexOf(separator, end + 1);
    return {command.first(end), command.sliced(end + 1, (next < 0 ? command.size() : next) - end - 1)};
}

// Chromium names the kind of every helper in the first option. Its command line
// stays readable. No app's first process has one.
bool chromiumHelperCommand(const QByteArray &command, const QString &program, Evidence &evidence)
{
    const auto option = commandStart(command, evidence, QFile::encodeName(program)).second;
    return option == "--type=zygote" || option == "--type=utility" || option == "--type=gpu-process" || option == "--type=renderer";
}

QSet<QString> loginShells(const QString &path, ProgramWatch &watch, Evidence &evidence)
{
    QSet<QString> shells;
    watch.follow(path, {});
    if (const auto list = evidence.readAll(path, 1024 * 1024)) {
        for (const auto &line : list->split('\n')) {
            if (line.startsWith('/')) {
                watch.follow(QFile::decodeName(line.trimmed()), {});
                if (const auto shell = evidence.resolve(QFile::decodeName(line.trimmed())); !shell.isEmpty()) {
                    shells.insert(shell);
                }
            }
        }
    }
    return shells;
}

struct ProcessStatSample {
    quint64 startTime = 0;
    quint64 cpuTicks = 0; // utime + stime in clock ticks (USER_HZ)
    size_t nameHash = 0;
};

// Single-pass parse of /proc/<pid>/stat into the caller's reusable buffer so
// per-PID reads on every 2 s tick do not allocate:
//   field 3  (first after comm's closing ')'): state
//   field 14: utime (clock ticks in user mode)
//   field 15: stime (clock ticks in kernel mode)
//   field 22: starttime (clock ticks since boot; guards against PID reuse)
//   field 28: startstack (moves with every exec, 0 once the process hides)
// Zombies and dead states ('Z', 'X', 'x') return std::nullopt.
template <bool IdentityOnly = false>
std::optional<ProcessStatSample> processStatSample(const QDir &process, QByteArray &buffer,
                                                   uint *parent = nullptr, char *stateOut = nullptr)
{
    if (!readFileInto(process.filePath(u"stat"_s), buffer)) {
        return std::nullopt;
    }
    const auto endOfName = buffer.lastIndexOf(')');
    if (endOfName < 0) {
        return std::nullopt;
    }
    const QByteArrayView bytes(buffer);
    qsizetype pos = endOfName + 1;
    const auto nextToken = [&]() -> QByteArrayView {
        while (pos < bytes.size() && (bytes[pos] == ' ' || bytes[pos] == '\t')) {
            ++pos;
        }
        const qsizetype start = pos;
        while (pos < bytes.size() && bytes[pos] != ' ' && bytes[pos] != '\t'
               && bytes[pos] != '\n' && bytes[pos] != '\r') {
            ++pos;
        }
        return bytes.sliced(start, pos - start);
    };

    const auto state = nextToken(); // field 3
    if (stateOut && !state.isEmpty()) {
        *stateOut = state[0];
    }
    if (state.isEmpty() || state[0] == 'Z' || state[0] == 'X' || state[0] == 'x') {
        return std::nullopt;
    }
    quint64 utime = 0;
    quint64 stime = 0;
    quint64 startTime = 0;
    const auto ppid = nextToken(); // field 4: PPID
    if (parent) {
        *parent = ppid.toUInt();
    }
    for (int field = 5; field <= 22; ++field) {
        const auto token = nextToken();
        if (token.isEmpty()) {
            return std::nullopt;
        }
        if (field == 22 || (!IdentityOnly && (field == 14 || field == 15))) {
            bool ok = false;
            const quint64 value = token.toULongLong(&ok);
            if (!ok) {
                return std::nullopt;
            }
            if (field == 14) {
                utime = value;
            } else if (field == 15) {
                stime = value;
            } else {
                startTime = value;
            }
        }
    }
    if (utime > std::numeric_limits<quint64>::max() - stime) {
        return std::nullopt;
    }
    const auto startOfName = parent ? buffer.indexOf('(') : -1;
    auto nameHash = startOfName >= 0 && startOfName < endOfName
        ? qHash(bytes.sliced(startOfName + 1, endOfName - startOfName - 1)) : 0;
    if (parent) {
        nameHash = Detail::programHash(nameHash, std::string_view(bytes.data() + pos, bytes.size() - pos), 28 - 22);
    }
    return ProcessStatSample{startTime, utime + stime, nameHash};
}

QString processExe(const QDir &process, bool *denied = nullptr)
{
    const auto path = QFile::encodeName(process.filePath(u"exe"_s));
    char target[PATH_MAX];
    const auto size = ::readlink(path.constData(), target, sizeof(target));
    if (denied) {
        *denied = size < 0 && (errno == EACCES || errno == EPERM);
    }
    if (size <= 0 || size == ssize_t(sizeof(target))) {
        return {};
    }
    target[size] = '\0';
    const auto exe = QFile::decodeName(target);
    return normalizedProcessExe(QDir::isAbsolutePath(exe) ? exe : QDir::cleanPath(process.filePath(exe)));
}

QByteArray mountNamespace(const QDir &process)
{
    // ns/mnt is a magic link with a relative token such as mnt:[4026531841].
    // Compare the tokens without resolving them against each PID directory.
    const auto path = QFile::encodeName(process.filePath(u"ns/mnt"_s));
    char target[64];
    const auto size = ::readlink(path.constData(), target, sizeof(target));
    return size > 0 && size < ssize_t(sizeof(target)) ? QByteArray(target, size) : QByteArray();
}

QString wrapperDirectory(const QString &exe, const QString &root, Evidence &evidence)
{
    const auto folder = QFileInfo(exe).path();
    const auto dir = root != u"/"_s && folder.startsWith(root) ? folder.sliced(root.size()) : folder;
    // Match alternatives only next to a script in a private package
    // directory. Shared executable directories would mix unrelated apps.
    if (!(dir.startsWith(u"/usr/lib/"_s) || dir.startsWith(u"/usr/lib64/"_s)
          || dir.startsWith(u"/usr/local/lib/"_s) || dir.startsWith(u"/opt/"_s))
        || QFileInfo(dir).fileName() == u"bin"_s) {
        return {};
    }
    return evidence.read(exe, 2) == "#!"_ba ? folder : QString();
}

using IdsByPath = QHash<QString, QSet<QString>>;

QString uniqueId(const QSet<QString> &ids)
{
    return ids.size() == 1 ? *ids.begin() : QString();
}

QString launcherOwner(const QString &exe, const IdsByPath &launchers, const IdsByPath &wrapperDirs)
{
    if (exe.isEmpty()) {
        return {};
    }
    const auto exact = launchers.constFind(exe);
    return uniqueId(exact != launchers.cend() ? *exact : wrapperDirs.value(QFileInfo(exe).path()));
}

// Chromium and Electron move their first process from the unit it was started
// in to a scope with its own PID in the name. Its helpers stay behind.
// The process that a scope is named after, or 0.
uint scopeProcess(QStringView scope)
{
    return scope.endsWith(u".scope") ? scope.chopped(6).sliced(scope.lastIndexOf(u'-') + 1).toUInt() : 0;
}

bool scopeNamedAfter(const QString &scope, const QString &pid)
{
    auto name = QStringView(scope);
    if (!name.endsWith(u".scope"))
        return false;
    name.chop(6);
    return name.endsWith(pid) && name.chopped(pid.size()).endsWith(u'-');
}

struct ProcessOwner {
    QString parent;
    QString app;
    QString startedIn{}; // The app of the unit it moved out of.
    QString program{};
    QString scope{};
};

void attributeProcesses(const auto &readOwner, const auto &startsProgram,
                        const QSet<QString> &unmatched, const QSet<QString> &excluded,
                        ProcessGroups &groups, std::stop_token stop)
{
    QHash<QString, QString> known;
    for (auto group = groups.cbegin(); group != groups.cend(); ++group) {
        for (const auto &pid : *group) {
            known.insert(pid, group.key());
        }
    }

    QHash<QString, ProcessOwner> identities;
    const auto identityFor = [&](const QString &pid) {
        if (const auto found = identities.constFind(pid); found != identities.cend()) {
            return *found;
        }
        const auto identity = readOwner(pid);
        identities.insert(pid, identity);
        return identity;
    };
    const auto resolve = [&](const QString &pid) {
        QString id, program, scope;
        QSet<QString> seen;
        for (auto ancestor = pid; !ancestor.isEmpty() && !seen.contains(ancestor);) {
            if (stop.stop_requested() || excluded.contains(ancestor)) {
                return QString();
            }
            if (known.contains(ancestor)) {
                const auto app = known.value(ancestor);
                return id.isEmpty() && !steamGame(app) ? app : id;
            }
            seen.insert(ancestor);
            const auto identity = identityFor(ancestor);
            if (!identity.app.isEmpty() && id.isEmpty()) {
                id = identity.app;
                program = identity.program;
                scope = identity.scope;
            }
            // As in a unit that names the app, what is above doesn't matter, and
            // the program that the app starts is its own. In a unit of its own it's
            // another instance.
            if (!identity.startedIn.isEmpty()) {
                const bool own = scope == identity.scope && startsProgram(identity.startedIn, program);
                return id.isEmpty() || own ? identity.startedIn : id;
            }
            ancestor = identity.parent;
        }
        return id;
    };
    for (const auto &pid : unmatched) {
        if (stop.stop_requested()) {
            return;
        }
        if (known.contains(pid)) {
            continue;
        }
        const auto id = resolve(pid);
        if (!id.isEmpty()) {
            groups[id].insert(pid);
        }
    }
}

QString plasmaVersion(const SystemPaths &paths, std::stop_token stop)
{
    for (const auto &dataDir : paths.dataDirs) {
        for (const auto &session : {u"wayland-sessions/plasma.desktop"_s,
                                    u"xsessions/plasmax11.desktop"_s, u"xsessions/plasma.desktop"_s}) {
            const auto file = QDir(dataDir).filePath(session);
            if (QFileInfo(file).isFile()) {
                const auto version = KDesktopFile(file).desktopGroup().readEntry("X-KDE-PluginInfo-Version");
                if (!version.isEmpty()) {
                    return version;
                }
            }
        }
    }
    if (stop.stop_requested()) {
        return {};
    }
    const auto shell = QStandardPaths::findExecutable(paths.plasmaShell);
    if (shell.isEmpty() || stop.stop_requested()) {
        return {};
    }
    QProcess process;
    process.start(shell, {u"--version"_s});
    QElapsedTimer elapsed;
    elapsed.start();
    while (process.state() != QProcess::NotRunning && !stop.stop_requested() && elapsed.elapsed() < 500) {
        process.waitForFinished(40);
    }
    if (process.state() != QProcess::NotRunning) {
        process.kill();
        process.waitForFinished();
        return {};
    }
    if (stop.stop_requested() || process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        return {};
    }
    const auto output = QString::fromLocal8Bit(process.readAllStandardOutput()).trimmed();
    const auto prefix = u"plasmashell "_s;
    return output.startsWith(prefix) ? output.mid(prefix.size()) : QString();
}

// The official LXQt version is that of liblxqt. The link that programs load
// leads to a file with the full version in its name. lxqt-session can print it
// too, but first it asks D-Bus for the name of the session manager.
QString lxqtVersion(const SystemPaths &paths)
{
    const auto prefix = u"liblxqt.so."_s;
    for (const auto &directory : {u"usr/lib/x86_64-linux-gnu/"_s, u"usr/lib/aarch64-linux-gnu/"_s, u"usr/lib64/"_s,
                                  u"usr/lib/"_s, u"usr/local/lib64/"_s, u"usr/local/lib/"_s}) {
        const QFileInfo target(QFile::symLinkTarget(paths.path(directory + prefix + u'2')));
        const auto file = target.fileName();
        // A link can be left behind without its library (#627).
        if (file.startsWith(prefix) && target.isFile()) {
            const auto text = QStringView(file).sliced(prefix.size());
            qsizetype end = 0;
            const auto version = QVersionNumber::fromString(text, &end);
            if (version.segmentCount() > 1 && end == text.size())
                return version.toString();
        }
    }
    return {};
}
}

QString desktopName(const SystemPaths &paths)
{
    for (const auto &desktop : paths.desktops) {
        if (desktop == u"KDE")
            return u"KDE Plasma"_s;
        if (desktop == u"LXQt")
            return desktop;
    }
    return {};
}

QString desktopVersion(const SystemPaths &paths, std::stop_token stop)
{
    const auto name = desktopName(paths);
    return name.isEmpty() ? name : name == u"LXQt" ? lxqtVersion(paths) : plasmaVersion(paths, stop);
}

int unixSocketPeer(const QByteArray &address, bool abstract, std::optional<uint> uid)
{
    sockaddr_un endpoint{};
    if (address.isEmpty() || address.contains('\0') || address.size() >= qsizetype(sizeof(endpoint.sun_path)))
        return 0;
    endpoint.sun_family = AF_UNIX;
    std::memcpy(endpoint.sun_path + int(abstract), address.constData(), address.size());
    const int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (fd < 0)
        return 0;
    const auto cleanup = qScopeGuard([fd] { close(fd); });
    // The abstract namespace includes only the bytes explicitly passed.
    const auto size = offsetof(sockaddr_un, sun_path) + address.size() + 1;
    if (connect(fd, reinterpret_cast<sockaddr *>(&endpoint), size) != 0)
        return 0;
    ucred credentials{};
    socklen_t length = sizeof(credentials);
    if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &credentials, &length) != 0 || length != sizeof(credentials))
        return 0;
    return !uid || credentials.uid == *uid ? credentials.pid : 0;
}

bool processInScope(const QDir &process, const QString &scope)
{
    const auto cgroup = readFile(process.filePath(u"cgroup"_s));
    if (!cgroup)
        return false;
    const auto expected = "0::" + scope.toUtf8();
    bool matches = false;
    forEachLine(*cgroup, [&](QByteArrayView line) {
        if (!line.startsWith("0::"))
            return true;
        matches = line == expected || (line.startsWith(expected) && line.sliced(expected.size()).startsWith('/'));
        return false;
    });
    return matches;
}

QString normalizedProcessExe(QString exe)
{
    if (exe.endsWith(u" (deleted)"_s)) {
        exe.chop(QStringView(u" (deleted)").size());
    }
    return exe;
}

QString SystemPaths::path(const QString &relative) const
{
    return QDir(root).filePath(relative);
}

SystemPaths systemPaths()
{
    SystemPaths paths;
    paths.dataDirs = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
    paths.dataDirs.append(QDir(paths.dataDirs.front()).filePath(u"flatpak/exports/share"_s));
    paths.dataDirs.append({u"/var/lib/flatpak/exports/share"_s, u"/var/lib/snapd/desktop"_s});
    paths.dataDirs.removeDuplicates();
    paths.desktops = qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(u':', Qt::SkipEmptyParts);
    paths.uid = getuid();
    paths.plasmaShell = u"plasmashell"_s; // Looked for by desktopVersion().
    return paths;
}

std::optional<QSet<int>> readCpuMask(const QString &path)
{
    const auto bytes = readFileCapped(path, 4096);
    return bytes ? parseCpuList(*bytes) : std::nullopt;
}

MachineInfo readMachineInfo(const SystemPaths &paths, std::stop_token stop)
{
    MachineInfo result;
    result.bannerName = u"Linux"_s;
    result.prettyName = u"Linux"_s;
    for (const auto &relative : {u"etc/os-release"_s, u"usr/lib/os-release"_s}) {
        const auto path = paths.path(relative);
        if (!QFileInfo(path).isReadable()) {
            continue;
        }
        const KOSRelease release(path);
        const auto version = release.versionId();
        static const QRegularExpression releaseNumber(uR"(^[0-9]+(?:\.[0-9]+)*$)"_s);
        static const QRegularExpression nameSeparator(uR"([^\p{L}\p{N}.]+)"_s);
        result.bannerName = release.name();
        result.prettyName = release.prettyName();
        const auto nameWords = result.bannerName.split(nameSeparator, Qt::SkipEmptyParts);
        if (release.buildId().compare(u"rolling"_s, Qt::CaseInsensitive) != 0
            && releaseNumber.match(version).hasMatch()
            && !nameWords.contains(version) && !nameWords.contains(u'v' + version, Qt::CaseInsensitive)
            && !QDate::fromString(version, u"yyyyMMdd"_s).isValid()
            && !QDate::fromString(version, u"yyyy.MM.dd"_s).isValid()) {
            result.bannerName += u' ' + version;
        }
        break;
    }
    result.kernelRelease = QString::fromLatin1(readFile(paths.path(u"proc/sys/kernel/osrelease"_s))
                                                  .value_or(QByteArray()).trimmed());
    readCpu(paths, result, stop);
    result.gpus = readGpus(paths, stop);
    return result;
}

MemorySnapshot readMemory(const SystemPaths &paths, const QString &prettyName, std::stop_token stop)
{
    MemoryCollector collector(paths);
    return collector.read(prettyName, stop);
}

std::optional<MemoryCollector::FileStamp> MemoryCollector::desktopFileStamp(const QByteArray &nativePath)
{
    const auto info = nativePath.isEmpty() ? std::nullopt : m_entryEvidence->look(nativePath);
    if (!info || !S_ISREG(info->st_mode)) {
        return std::nullopt;
    }
    const auto &st = *info;
    return FileStamp{qint64(st.st_mtim.tv_sec), qint64(st.st_mtim.tv_nsec),
                     qint64(st.st_ctim.tv_sec), qint64(st.st_ctim.tv_nsec),
                     qint64(st.st_size), quint64(st.st_ino), quint64(st.st_dev)};
}

// Only subtract targets and add warnings for existing rows. Discovery
// still requires the exact identifying desktop entry named "steam".
bool steamClientId(QStringView id)
{
    return !id.compare(u"steam", Qt::CaseInsensitive)
        || !id.compare(u"com.valvesoftware.Steam", Qt::CaseInsensitive)
        || !id.compare(u"steam_steam", Qt::CaseInsensitive);
}

QString steamWindow(QStringView name)
{
    return gameId(name, u"steam_app_");
}

bool MemoryCollector::steamClient(const QString &exe) const
{
    if (!exe.endsWith(u"/steamrt64/steam") && !exe.endsWith(u"/ubuntu12_32/steam"))
        return false;
    const auto entry = m_entries.constFind(u"steam"_s);
    return entry != m_entries.cend() && entry->identifies && !entry->name.isEmpty()
        && !m_launchers.contains(exe) && !m_wrapperDirs.contains(QFileInfo(exe).path());
}

bool commandRuntime(const QString &path)
{
    return runtimeProgram(path);
}

bool commandScope(const QString &scope, const QString &session)
{
    return !session.isEmpty() && (scope == session || genericChromiumScope(scope.section(u'/', -1)));
}

using FileStat = struct stat;

bool MemoryCollector::updateSession()
{
    if (!m_paths.waylandSocket.isEmpty())
        resolveSession();
    if (m_paths.sessionScope.isEmpty() || m_commands)
        return false;
    m_commands = std::make_unique<CommandApps>();
    m_commands->report(*m_entryEvidence);
    m_indexValid = false;
    return true;
}

bool MemoryCollector::desktopFilesChanged(bool lookAtPrograms)
{
    updateSession();
    if (m_commands && !m_paths.sessionScope.isEmpty() && m_commands->refresh(m_paths)) {
        ++m_desktopVersion;
        for (auto &identity : m_processIdentities)
            identity.byCommand.reset();
    }
    if (!m_filesLoaded) {
        return true;
    }
    bool changed = false;
    const auto programs = m_programs->changed(lookAtPrograms);
    for (const auto &id : programs) {
        changed = true;
        if (id.isEmpty()) { // A folder of many programs, or the login shells.
            m_programs = std::make_unique<ProgramWatch>(m_entryEvidence.get());
            m_loginShells.reset();
            m_entries.clear();
        } else if (const auto entry = m_entries.find(id); entry != m_entries.end()) {
            entry->stamp = {};
        }
    }
    for (const auto &dir : m_watchedDirs) {
        const auto info = m_entryEvidence->look(dir.nativePath);
        const bool exists = info && S_ISDIR(info->st_mode);
        const auto st = info.value_or(FileStat{});
        if (exists != dir.exists || (exists
            && (qint64(st.st_mtim.tv_sec) != dir.mtimeSec || qint64(st.st_mtim.tv_nsec) != dir.mtimeNsec
                || qint64(st.st_ctim.tv_sec) != dir.ctimeSec || qint64(st.st_ctim.tv_nsec) != dir.ctimeNsec
                || quint64(st.st_ino) != dir.ino || quint64(st.st_nlink) != dir.nlink))) {
            changed = true;
            break;
        }
    }
    if (!changed) {
        // Targets can change outside the watched applications directories.
        changed = std::ranges::any_of(m_watchedLinks, [&](const WatchedLink &link) {
            return desktopFileStamp(link.nativePath) != link.target;
        });
    }
    if (m_desktopWatchesComplete) {
        // Directory timestamps catch creations, removals and replacements.
        // Drain inotify for edits that keep the directory listing intact.
        alignas(inotify_event) char events[4096];
        ssize_t count;
        do {
            count = ::read(m_desktopWatchFd, events, sizeof(events));
            for (ssize_t offset = 0; offset < count;) {
                const auto &event = *reinterpret_cast<const inotify_event *>(events + offset);
                changed |= (event.mask & IN_Q_OVERFLOW)
                    || (m_desktopWatchIds.contains(event.wd)
                        && (!event.len || QByteArrayView(event.name).endsWith(".desktop")));
                offset += sizeof(inotify_event) + event.len;
            }
        } while (count > 0 || (count < 0 && errno == EINTR));
        return changed || (count < 0 && errno != EAGAIN);
    }
    return changed;
}

void MemoryCollector::refreshDesktopFiles()
{
    m_files.clear();
    m_watchedDirs.clear();
    m_watchedLinks.clear();
    if (m_desktopWatchFd < 0) {
        m_desktopWatchFd = ::inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    }
    m_desktopWatchesComplete = m_desktopWatchFd >= 0;
    QSet<int> watches;
    const auto watchDir = [&](const QString &path) {
        const QByteArray native = QFile::encodeName(path);
        const auto info = m_entryEvidence->look(native);
        const bool exists = info && S_ISDIR(info->st_mode);
        const auto st = info.value_or(FileStat{});
        m_watchedDirs.append({native, exists,
                              exists ? qint64(st.st_mtim.tv_sec) : 0,
                              exists ? qint64(st.st_mtim.tv_nsec) : 0,
                              exists ? qint64(st.st_ctim.tv_sec) : 0,
                              exists ? qint64(st.st_ctim.tv_nsec) : 0,
                              exists ? quint64(st.st_ino) : 0,
                              exists ? quint64(st.st_nlink) : 0});
        if (exists && m_desktopWatchesComplete) {
            const int watch = m_entryEvidence->watch(m_desktopWatchFd, native, IN_CLOSE_WRITE | IN_ATTRIB | IN_ONLYDIR);
            m_desktopWatchesComplete = watch >= 0;
            if (watch >= 0) {
                watches.insert(watch);
            }
        }
        return exists;
    };
    for (const auto &dir : m_paths.dataDirs) {
        const QDir applications(QDir(dir).filePath(u"applications"_s));
        if (!watchDir(applications.path())) {
            continue;
        }
        const auto top = QFile::encodeName(applications.path());
        QList<QByteArray> folders{top};
        for (qsizetype i = 0; i < folders.size(); ++i) {
            const auto folder = folders.at(i);
            // Its own watch comes before the list, so that no change falls in between.
            if (i)
                watchDir(QFile::decodeName(folder));
            m_entryEvidence->list(folder, [&](const QByteArray &name, unsigned char type) {
                if (name.startsWith('.'))
                    return;
                const auto nativePath = folder + '/' + name;
                if (type == DT_DIR) {
                    folders.append(nativePath);
                    return;
                }
                constexpr QByteArrayView suffix(".desktop");
                if (name.size() < suffix.size() || name.last(suffix.size()).compare(suffix, Qt::CaseInsensitive) != 0)
                    return;
                // Also dangling links. Their targets can change elsewhere without
                // changing any of the applications directory timestamps.
                const auto stamp = type == DT_REG ? std::nullopt : desktopFileStamp(nativePath);
                if (type == DT_LNK)
                    m_watchedLinks.append({nativePath, stamp});
                if (type != DT_REG && !stamp)
                    return;
                auto id = QFile::decodeName(nativePath.sliced(top.size() + 1).chopped(suffix.size()));
                id.replace(u'/', u'-');
                if (!id.isEmpty() && !m_files.contains(id))
                    m_files.insert(id, nativePath);
            });
        }
    }
    for (auto it = m_entries.begin(); it != m_entries.end();) {
        if (m_files.contains(it.key())) {
            ++it;
        } else {
            m_programs->forget(it.key());
            it = m_entries.erase(it);
        }
    }
    if (m_desktopWatchesComplete) {
        for (int watch : std::as_const(m_desktopWatchIds)) {
            if (!watches.contains(watch)) {
                ::inotify_rm_watch(m_desktopWatchFd, watch);
            }
        }
        m_desktopWatchIds = std::move(watches);
    } else if (m_desktopWatchFd >= 0) {
        ::close(m_desktopWatchFd);
        m_desktopWatchFd = -1;
        m_desktopWatchIds.clear();
    }
    ++m_desktopVersion;
    m_filesLoaded = true;
    m_indexValid = false;
}

void MemoryCollector::refreshDesktopEntry(const QString &id, const QByteArray &nativePath)
{
    // With a valid index nobody has reported the change yet.
    const auto entryChanged = [this] { m_desktopVersion += std::exchange(m_indexValid, false); };
    auto &entry = m_entries[id];
    const auto stamp = desktopFileStamp(nativePath);
    if (!stamp) {
        if (!entry.nativePath.isEmpty()) {
            m_programs->forget(id);
            entry = {};
            entryChanged();
        }
        return;
    }
    if (entry.nativePath != nativePath || entry.stamp != *stamp) {
        const auto text = m_entryEvidence->readAll(QFile::decodeName(nativePath), 16 * 1024 * 1024);
        const auto parsed = text ? m_parser->parse(nativePath, *text, *m_entryEvidence) : EntryText();
        if (!entry.nativePath.isEmpty())
            m_programs->forget(id);
        entry = {nativePath, *stamp, {}, {}, {}, {}};
        if (parsed.visible) {
            entry.name = parsed.name;
            entry.icon = parsed.icon;
            if (!m_loginShells) {
                m_loginShells = loginShells(m_paths.path(u"etc/shells"_s), *m_programs, *m_entryEvidence);
            }
            const auto program = desktopExecutable(parsed.exec, *m_loginShells, entry.shortcut, *m_programs, *m_entryEvidence, id);
            entry.exe = program.path;
            entry.word = program.word;
            entry.startupClass = parsed.startupClass;
            entry.commandCandidate = program.commandCandidate;
            entry.identifies = program.identifies;
            entry.plain = program.plain;
            entry.target = entry.exe.isEmpty() ? QString() : startScriptTarget(entry.exe, *m_programs, *m_entryEvidence, id);
            entry.wrapperDir = wrapperDirectory(entry.exe, QFileInfo(m_paths.root).canonicalFilePath(), *m_entryEvidence);
        }
        entryChanged();
    }
}

bool MemoryCollector::ensureProcessIndex(std::stop_token stop, bool look)
{
    if (m_indexValid && m_desktopWatchesComplete && !look) {
        return true;
    }
    // Desktop files can be edited in place or become contenders for the
    // same executable without changing a directory's listing.
    for (auto it = m_files.cbegin(); it != m_files.cend(); ++it) {
        if (stop.stop_requested()) {
            return false;
        }
        refreshDesktopEntry(it.key(), it.value());
    }
    if (m_indexValid) {
        return true;
    }
    m_games.clear();
    m_launchers.clear();
    m_wrapperDirs.clear();
    if (m_commands)
        m_commands->beginIndex(m_loginShells.value_or(QSet<QString>()));
    // Of several entries for one program, the only plain one is the program's
    // own. The others are variants of it, like a browser's profile.
    QHash<QString, QStringList> plain;
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it) {
        if (it->identifies && it->plain) {
            plain[it->exe].append(it.key());
        }
    }
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it) {
        if (stop.stop_requested()) {
            return false;
        }
        const auto &entry = it.value();
        if (m_commands && !entry.word.isEmpty())
            m_commands->add(it.key(), entry.word, entry.commandCandidate);
        if (!entry.identifies || (!entry.plain && plain.value(entry.exe).size() == 1)) {
            continue;
        }
        if (!entry.exe.isEmpty()) {
            m_launchers[entry.exe].insert(it.key());
        }
        if (!entry.wrapperDir.isEmpty()) {
            m_wrapperDirs[entry.wrapperDir].insert(it.key());
        }
    }
    if (m_commands)
        m_commands->finishIndex();
    m_indexValid = true;
    for (auto &identity : m_processIdentities) {
        identity.byCommand.reset();
        identity.launcher.reset();
    }
    return true;
}

MeminfoSummary Detail::parseMeminfoSummary(QByteArrayView bytes)
{
    MeminfoSummary result;
    while (!bytes.isEmpty()) {
        const auto line = takeLine(bytes);
        if (!result.total) {
            result.total = Detail::parseKibLine(line, "MemTotal");
        }
        if (!result.free) {
            result.free = Detail::parseKibLine(line, "MemFree");
        }
        if (!result.available) {
            result.available = Detail::parseKibLine(line, "MemAvailable");
        }
        if (result.total && result.free && result.available) {
            break;
        }
    }
    return result;
}

MemoryReaders::Files::Files(const SystemPaths &paths)
    : root{.root = paths.root, .dataDirs = {}, .desktops = {}, .plasmaShell = {}}
    , meminfo(root.path(u"proc/meminfo"_s))
    , swaps(root.path(u"proc/swaps"_s))
{
}

QByteArrayView MemoryReaders::Files::readMeminfo(std::span<char> buffer)
{
    return readText(meminfo, buffer, meminfoOverflow);
}

void MemoryReaders::Files::readSwaps(std::optional<SwapDevices> &snapshot)
{
    char bytes[512];
    const auto text = readText(swaps, bytes, swapsOverflow);
    if (text != lastSwaps) {
        const bool wasValid = swapsValid;
        const auto devicesChanged = parseSwaps(text, wasValid ? QByteArrayView(lastSwaps) : QByteArrayView(), swapDevices);
        swapsValid = devicesChanged.has_value();
        const bool listChanged = wasValid != swapsValid || devicesChanged.value_or(false);
        if (listChanged) {
            ++swapRevision;
        }
        if (!swapsValid) {
            swapDevices.clear();
        }

        auto capacity = std::max(qsizetype(sizeof(bytes)), swapsOverflow.size());
        if (listChanged && swapsValid) {
            // Leave space for Size, Used and Priority to grow to 64-bit widths.
            constexpr qsizetype numericHeadroom = 3 * 21;
            capacity = std::max(capacity, text.size() + numericHeadroom * swapDevices.size() + 1);
        }
        lastSwaps.reserve(capacity);
        lastSwaps.resizeForOverwrite(text.size());
        if (!text.isEmpty()) {
            std::copy_n(text.data(), text.size(), lastSwaps.data());
        }
        if (capacity > qsizetype(sizeof(bytes)) && capacity > swapsOverflow.size()) {
            // Copy the text first because it may point into swapsOverflow.
            swapsOverflow.resizeForOverwrite(capacity);
        }
    }
    if (swapsValid) {
        snapshot = swapDevices;
    } else {
        snapshot.reset();
    }
}

MemoryReaders::MemoryReaders(const SystemPaths &paths) : m_files(std::make_unique<Files>(paths)) {}
MemoryReaders::~MemoryReaders() = default;

MeminfoSummary MemoryReaders::readMeminfo()
{
    char bytes[4096];
    return Detail::parseMeminfoSummary(m_files->readMeminfo(bytes));
}

MemorySnapshot MemoryReaders::readApplications()
{
    const auto memory = readMeminfo();
    MemorySnapshot snapshot;
    snapshot.total = memory.total;
    snapshot.available = memory.available;
    snapshot.free = memory.free;
    m_files->readSwaps(snapshot.swaps);
    return snapshot;
}

MemoryCollector::MemoryCollector(SystemPaths paths)
    : m_paths(std::move(paths))
    , m_parser(std::make_unique<EntryParser>(m_paths.desktops))
    , m_entryEvidence(std::make_unique<Evidence>())
    , m_processEvidence(std::make_unique<Evidence>())
{
    m_programs = std::make_unique<ProgramWatch>(m_entryEvidence.get());
}

struct MemoryCollector::CompleteEntries {
    QMap<QString, QByteArray> files;
    QHash<QString, DesktopEntry> entries;
    QHash<QString, QSet<QString>> launchers, wrapperDirs;
    std::optional<QSet<QString>> loginShells;
    std::shared_ptr<const CommandApps::State> commands; // Only with a login scope.
    quint64 version = 0;
};

MemoryReaders &MemoryCollector::memoryReaders()
{
    if (!m_memoryReaders) {
        m_memoryReaders = std::make_unique<MemoryReaders>(m_paths);
    }
    return *m_memoryReaders;
}

MemoryCollector::~MemoryCollector()
{
    if (m_procStatFd >= 0) {
        ::close(m_procStatFd);
    }
    if (m_desktopWatchFd >= 0) {
        ::close(m_desktopWatchFd);
    }
}

std::optional<MemoryCollector::SystemCpuSample> MemoryCollector::readSystemCpu()
{
    if (m_paths.root == u"/"_s) {
        if (m_procStatFd < 0) {
            m_procStatFd = ::open("/proc/stat", O_RDONLY | O_CLOEXEC);
        }
        if (m_procStatFd >= 0) {
            // Reuse the fd and copy only the prefix needed for the aggregate line.
            // The kernel may generate the rest of /proc/stat in the same read.
            char buf[512];
            ssize_t n = 0;
            do {
                n = ::pread(m_procStatFd, buf, sizeof(buf), 0);
            } while (n < 0 && errno == EINTR);
            if (n > 0) {
                if (std::memchr(buf, '\n', size_t(n)) != nullptr || size_t(n) < sizeof(buf)) {
                    return parseSystemCpu(QByteArrayView(buf, qsizetype(n)));
                }
            } else {
                ::close(m_procStatFd);
                m_procStatFd = -1;
            }
        }
    }
    if (!readFileInto(m_paths.path(u"proc/stat"_s), m_readBuffer)) {
        return std::nullopt;
    }
    return parseSystemCpu(m_readBuffer);
}

std::optional<MemoryCollector::ScopeCpuTime> MemoryCollector::readScopeCpu(const QString &path)
{
    // Start with cgroup v2's first few fields. usage_usec includes descendant
    // cgroups and tasks that have exited. Identify the file generation via fd.
    QFile file(path);
    struct stat info{};
    if (!file.open(QIODevice::ReadOnly | QIODevice::Unbuffered) || ::fstat(file.handle(), &info) != 0) {
        return std::nullopt;
    }
    char buffer[256];
    const auto bytes = file.read(buffer, sizeof(buffer));
    if (bytes <= 0) {
        return std::nullopt;
    }
    auto text = QByteArrayView(buffer, bytes);
    if (bytes == sizeof(buffer)) {
        text = text.first(text.lastIndexOf('\n') + 1);
    }
    std::optional<ScopeCpuTime> sample;
    forEachLine(text, [&](QByteArrayView line) {
        constexpr QByteArrayView prefix("usage_usec ");
        if (line.startsWith(prefix)) {
            bool ok = false;
            const auto usage = line.sliced(prefix.size()).trimmed().toULongLong(&ok);
            if (ok) {
                sample = ScopeCpuTime{quint64(info.st_dev), quint64(info.st_ino), usage, {}};
            }
            return false;
        }
        return true;
    });
    return sample;
}

MemoryCollector::CachedProcessIdentity &MemoryCollector::processIdentity(
    const QString &pid, const QDir &process, quint64 startTime, size_t nameHash, const QString *currentExe,
    ProcessIdentities *own, bool denied)
{
    auto &identities = own ? *own : m_processIdentities;
    auto found = identities.find(pid);
    // exec normally changes comm. Action verification also checks the link
    // even when two different executables happen to have the same comm.
    if (found != identities.end() && found->startTime == startTime && found->nameHash == nameHash
        && (!currentExe || (found->executable == *currentExe && found->denied == denied))) {
        return *found;
    }
    const auto exe = currentExe ? *currentExe : processExe(process, &denied);
    return *identities.insert(pid, {startTime, nameHash, exe, {}, {}, {}, {}, denied});
}

// Looks up something that a process names. After an error, "again" does the very
// same with what the process is by then. Until that works, nothing is certain,
// whatever else can be read (#723).
template<class Lookup>
auto MemoryCollector::processLookup(const QString &process, LookupKind kind, Lookup lookup, std::function<void(Evidence &)> again)
{
    Evidence evidence;
    auto result = lookup(evidence);
    if (evidence.dropped() && !m_processEvidence->failed())
        *m_processEvidence = evidence;
    if (evidence.error()) {
        m_processEvidence->fail(QFile::encodeName(evidence.file()));
        m_steamRead.reset(); // Steam's short check needs a complete one before it.
        const auto known = [&](const UnknownLookup &other) { return other.kind == kind && other.process == process; };
        if (std::ranges::none_of(m_unknownLookups, known))
            m_unknownLookups.push_back({process, kind, std::move(again), evidence.file()});
    }
    return result;
}

std::optional<QString> MemoryCollector::readCommandOwner(const QDir &process, const QString &exe, bool denied, bool login)
{
    const auto ask = [this](const QString &path, const QString &exe, bool denied, bool login, Evidence &evidence) {
        m_commands->report(evidence);
        auto owner = m_commands->owner(QDir(path), exe, denied, login);
        m_commands->report(*m_entryEvidence);
        return owner;
    };
    const auto path = process.path();
    return processLookup(path, login ? LookupKind::LoginOwner : LookupKind::Owner,
        [&](Evidence &evidence) { return ask(path, exe, denied, login, evidence); },
        [=](Evidence &evidence) {
            bool denied = false;
            const auto exe = processExe(QDir(path), &denied);
            ask(path, exe, denied, login, evidence);
        });
}

std::optional<QString> MemoryCollector::commandOwner(CachedProcessIdentity &identity, const QDir &process, bool login)
{
    if (login && !identity.denied && steamClient(identity.executable))
        return u"steam"_s;
    // A cached login-scope shell cannot follow its PID into a Chromium unit.
    if (identity.byCommand && identity.loginCommand != login)
        identity.byCommand.reset();
    identity.loginCommand = login;
    if (!identity.byCommand) {
        const auto owner = readCommandOwner(process, identity.executable, identity.denied, login);
        if (m_processEvidence->failed())
            return std::nullopt; // Nothing to remember. The update has no result.
        identity.byCommand = owner.value_or(QString());
        identity.oldClaim = !owner;
    }
    return identity.oldClaim ? std::nullopt : identity.byCommand;
}

const QString &MemoryCollector::identityLauncher(CachedProcessIdentity &identity)
{
    if (!identity.launcher)
        identity.launcher = launcherOwner(identity.executable, m_launchers, m_wrapperDirs);
    return *identity.launcher;
}

// The two attribution phases bracket the existing Applications CPU capture.
struct MemoryCollector::AppAttribution {
    struct Sample {
        std::optional<ProcessStatSample> cpu;
        uint parent = 0;
        const QString *executable = nullptr;
        const QByteArray *mountNamespace = nullptr;
        bool denied = false;
    };
    ProcessGroups groups;
    QSet<QString> unmatched, excluded;
    QHash<QString, QString> scopes;
    AppScopes appScopes;
    QString cgroupRoot;
    bool needsProcessIndex = false;
    bool captured = false;
    std::optional<ProcessIdentities> fresh; // For an action, which trusts nothing remembered.
    const QByteArray *hostMount = nullptr;
    QHash<QString, Sample> samples;
    // A process that moved to a scope of its own, and the app it was started in.
    QHash<uint, QString> startedIn;
};

// The existing negative identity check also applies to a positive command
// match. A conflict with another launcher can still veto a target.
bool MemoryCollector::startsProgram(const QString &app, const QString &executable) const
{
    const auto entry = m_entries.constFind(app);
    if (entry == m_entries.cend() || executable.isEmpty())
        return false;
    // Programs next to a start script are its own, unless they have an entry.
    return executable == entry->exe || executable == entry->target
        || (!entry->wrapperDir.isEmpty() && !m_launchers.contains(executable) && QFileInfo(executable).path() == entry->wrapperDir);
}

// Several entries can start one program, like a browser and a profile of it. In
// the unit of one of them it belongs to that one, even if the program alone
// names another.
QString MemoryCollector::launcherInUnit(CachedProcessIdentity &identity, const QString &unitApp)
{
    const auto &owner = identityLauncher(identity);
    return !owner.isEmpty() && owner != unitApp && startsProgram(unitApp, identity.executable) ? unitApp : owner;
}

// The command of a process. It can wait like its memory (#753).
static std::optional<QByteArray> readCommand(const QDir &process, qsizetype most)
{
    Progress::made();
    if (Progress::over())
        return std::nullopt;
    const auto path = process.filePath(u"cmdline"_s);
    if (Progress::beforeRead)
        Progress::about("command", QFile::encodeName(path).constData());
    auto command = readFileCapped(path, most);
    Progress::made();
    return command;
}

// The program that a command names, resolved like the launchers in desktopExecutable().
static QString namedProgram(const QByteArray &command, Evidence &evidence)
{
    const auto program = QFile::decodeName(commandStart(command, evidence).first);
    // Chromium starts its helpers as /proc/self/exe, which would be this app here.
    if (program.startsWith(u"/proc/"_s))
        return {};
    const auto resolved = QDir::isAbsolutePath(program) ? evidence.resolve(program) : QString();
    return resolved.isEmpty() ? program : resolved;
}

bool MemoryCollector::commandNamesOtherApp(const QDir &process, const QString &rowApp)
{
    const auto command = readCommand(process, 4096);
    auto comm = readFile(process.filePath(u"comm"_s));
    if (comm && comm->endsWith('\n'))
        comm->chop(1);
    if (!command || !comm || comm->isEmpty())
        return true;
    const auto path = process.path();
    const auto program = processLookup(path, LookupKind::Program,
        [&](Evidence &evidence) { return namedProgram(*command, evidence); },
        [path](Evidence &evidence) {
            namedProgram(readCommand(QDir(path), 4096).value_or(QByteArray()), evidence);
        });

    // A full path that is a launcher decides. Its file name could match others.
    QSet<QString> byProgram, byComm;
    if (QDir::isAbsolutePath(program)) {
        byProgram = m_launchers.value(program);
        if (byProgram.isEmpty()) {
            if (const auto owner = launcherOwner(program, m_launchers, m_wrapperDirs); !owner.isEmpty())
                byProgram.insert(owner);
        }
    }
    const bool exact = !byProgram.isEmpty();
    const auto name = program.sliced(program.lastIndexOf(u'/') + 1);
    for (auto launcher = m_launchers.cbegin(); launcher != m_launchers.cend(); ++launcher) {
        const auto file = launcher.key().sliced(launcher.key().lastIndexOf(u'/') + 1);
        if (!exact && file == name)
            byProgram.unite(*launcher);
        if (QFile::encodeName(file).left(15) == *comm) // As much as the kernel keeps.
            byComm.unite(*launcher);
    }
    // The row's app can start the same program, see launcherInUnit().
    const auto entry = m_entries.value(rowApp);
    const bool own = startsProgram(rowApp, program);
    if (own)
        byProgram.insert(rowApp);
    for (const auto &path : {entry.exe, entry.target, own ? program : QString()}) {
        const auto file = path.sliced(path.lastIndexOf(u'/') + 1);
        if (!exact && !file.isEmpty() && file == name)
            byProgram.insert(rowApp);
        if (QFile::encodeName(file).left(15) == *comm)
            byComm.insert(rowApp);
    }
    const auto other = [&](const QSet<QString> &apps) { return !apps.isEmpty() && !apps.contains(rowApp); };
    return other(byProgram) || other(byComm);
}

const QByteArray &MemoryCollector::selfMountNamespace()
{
    if (!m_mountNamespace) {
        m_mountNamespace = mountNamespace(QDir(m_paths.path(u"proc/self"_s)));
    }
    return *m_mountNamespace;
}

// Without a unit, only the app's own launcher makes a process a target.
QString MemoryCollector::controlExecutable(const DesktopEntry &entry, const QString &executable, const QDir &process,
                                           const std::optional<QByteArray> &nameSpace)
{
    if (executable.isEmpty() || !entry.identifies || !QDir::isAbsolutePath(entry.exe) || m_launchers.value(entry.exe).size() != 1) {
        return {};
    }
    const bool alternative = !entry.wrapperDir.isEmpty() && m_wrapperDirs.value(entry.wrapperDir).size() == 1
        && QFileInfo(executable).absolutePath() == entry.wrapperDir;
    if (executable != entry.exe && !alternative) {
        return {};
    }
    const auto &host = selfMountNamespace();
    return host.isEmpty() || (nameSpace ? *nameSpace : mountNamespace(process)) == host ? executable : QString();
}

// Only requested by the picker, on its worker. A missing key is unknown,
// an empty value ambiguous. Reserve the empty key for the selected group.
std::optional<QHash<QString, QString>> MemoryCollector::windowNames(const QString &row)
{
    const std::lock_guard lock(m_collectionMutex);
    repeatLookups();
    refreshEntries({});
    if (!finishRead(false) || m_retryEntries || !m_unknownLookups.empty() || Progress::over())
        return std::nullopt;
    QHash<QString, QString> names;
    if (steamGame(row))
        names.insert({}, row);
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it) {
        if (it->name.isEmpty())
            continue;
        const auto &id = it.key();
        const auto &path = it->exe;
        // A shared runner or a browser's web app is a distinct entry
        // even when its executable is also an app in its own right.
        const auto group = it->identifies && !path.isEmpty() && !path.endsWith(u"/snap") ? path : id;
        if (id == row)
            names.insert({}, group);
        // Use the same snapshot as attribution. Reopening every launcher
        // here would block other collectors for the duration of that I/O.
        for (const auto &alias : {id, id.section(u'.', -1), it->startupClass,
                                  it->shortcut.isEmpty() ? it->word.section(u'/', -1) : QString(),
                                  it->shortcut.isEmpty() ? path.section(u'/', -1) : QString()}) {
            if (alias.isEmpty())
                continue;
            const auto key = alias.toCaseFolded();
            if (names.value(key, group) == group)
                names.insert(key, group);
            else
                names.insert(key, {});
        }
    }
    return names;
}

// A list with an error isn't used, not even the rest of it: a missing entry can
// be a rival of any other (#714). So everything goes back to the last complete
// one, and the next try starts from nothing.
void MemoryCollector::dropEntries()
{
    // Without the claims of command lines, a login scope would look different.
    if (m_complete && m_commands && !m_complete->commands)
        m_complete.reset();
    if (m_complete) {
        m_files = m_complete->files;
        m_entries = m_complete->entries;
        m_launchers = m_complete->launchers;
        m_wrapperDirs = m_complete->wrapperDirs;
        m_loginShells = m_complete->loginShells;
        if (m_commands)
            m_commands->restore(*m_complete->commands);
        m_desktopVersion = m_complete->version;
    } else {
        m_files.clear();
        m_entries.clear();
        m_launchers.clear();
        m_wrapperDirs.clear();
        ++m_desktopVersion;
    }
    m_games.clear();
    m_indexValid = m_complete != nullptr;
    for (auto &identity : m_processIdentities) {
        identity.byCommand.reset();
        identity.launcher.reset();
    }
}

bool MemoryCollector::refreshEntries(std::stop_token stop, bool look, bool fresh)
{
    constexpr auto Retry = std::chrono::seconds(30);
    const bool again = m_retryEntries.has_value();
    fresh |= std::exchange(m_readAnew, false);
    if (again && !fresh && std::chrono::steady_clock::now() < *m_retryEntries) {
        // The login scope and the mounts to avoid are about now.
        if (updateSession())
            dropEntries();
        if (m_commands && m_commands->refreshMounts(m_paths)) {
            for (auto &identity : m_processIdentities)
                identity.byCommand.reset();
        }
        return m_complete != nullptr;
    }
    const auto before = std::exchange(*m_entryEvidence, {});
    bool changed = false;
    std::vector<Game> games;
    if (!fresh && !again) {
        changed = desktopFilesChanged(look);
    } else {
        // Whatever is remembered, also about files that nobody reports (#699).
        // Looking for changes first would be for nothing. Only the mounts to avoid
        // have to be known before anything is read.
        if (m_commands)
            m_commands->refreshMounts(m_paths);
        games = m_games;
        m_programs = std::make_unique<ProgramWatch>(m_entryEvidence.get());
        m_loginShells.reset();
        m_entries.clear();
        if (m_commands)
            m_commands->readAgain();
        changed = true;
    }
    if (changed)
        refreshDesktopFiles();
    const bool finished = ensureProcessIndex(stop, look);
    m_parser->closeCopy();
    m_parser->keep(m_files); // Also after an error, which can last (#731).
    if (m_entryEvidence->dropped()) {
        // All stays as it was, also an earlier error. What has changed since is seen
        // by whoever reads next, because that is everything.
        *m_entryEvidence = before;
        dropEntries();
        m_steamRead.reset();
        m_readAnew = true;
        if (before.error()) { // It was about to find out whether that one still matters.
            const std::lock_guard lock(m_stateMutex);
            ++m_ticket;
        }
        return false;
    }
    if (m_entryEvidence->failed()) {
        dropEntries();
        // It may be about a file that no entry needs any more. Only a reading
        // of everything can tell.
        if (finished && !fresh && !again)
            return refreshEntries(stop, false, true);
        m_steamRead.reset();
        m_retryEntries = std::chrono::steady_clock::now() + Retry;
        const std::lock_guard lock(m_stateMutex);
        ++m_ticket;
        m_available = false;
        m_unreadable = m_entryEvidence->file();
        return finished && m_complete;
    }
    if (!finished)
        return false;
    m_retryEntries.reset();
    const auto sameClaims = [&] {
        return m_commands ? m_complete->commands && m_complete->commands->claims == m_commands->claims() : !m_complete->commands;
    };
    if ((fresh || again) && m_complete && m_complete->files == m_files && m_complete->entries == m_entries && sameClaims()) {
        // Nothing new for the pages.
        m_desktopVersion = m_complete->version;
        m_games = std::move(games);
    } else if (!m_complete || m_complete->version != m_desktopVersion) {
        m_complete = std::make_unique<CompleteEntries>(
            CompleteEntries{m_files, m_entries, m_launchers, m_wrapperDirs, m_loginShells,
                            m_commands ? m_commands->save() : nullptr, m_desktopVersion});
    }
    return true;
}

void MemoryCollector::repeatLookups(std::stop_token stop)
{
    m_processEvidence->clear();
    std::erase_if(m_unknownLookups, [&](UnknownLookup &lookup) {
        if (stop.stop_requested() || Progress::over())
            return false;
        // In /proc, so it doesn't wait. A process that has ended has no program
        // any more. If that can't be told, the lookup would find nothing either,
        // which says nothing.
        char program[1];
        const auto link = QFile::encodeName(lookup.process + u"/exe"_s);
        if (uninterrupted([&] { return ::readlink(link.constData(), program, sizeof(program)); }) < 0 && errno != EACCES && errno != EPERM)
            return errno == ENOENT || errno == ESRCH;
        // The same goes for what the lookup needs to know about the process.
        for (const auto &name : {u"/cmdline"_s, u"/comm"_s}) {
            Progress::made();
            if (Progress::over())
                return false;
            QFile file(lookup.process + name);
            Progress::about("command", QFile::encodeName(file.fileName()).constData());
            if (!file.open(QIODevice::ReadOnly | QIODevice::Unbuffered) || (file.read(1), file.error() != QFileDevice::NoError))
                return false;
        }
        Evidence evidence;
        lookup.again(evidence);
        if (evidence.error())
            lookup.file = evidence.file();
        // A command that wasn't read any more looks like one that names nothing.
        return !evidence.failed() && !Progress::over();
    });
}

// At the end of every update and check. An error about one process counts for
// all of them, because it can change the app of others (#719).
bool MemoryCollector::finishRead(bool page)
{
    const bool known = (m_complete || !m_retryEntries) && !m_processEvidence->error();
    m_readAnew |= m_processEvidence->dropped(); // It can have remembered a part.
    const std::lock_guard lock(m_stateMutex);
    if (!known)
        ++m_ticket;
    // One of those that are left. The last one can have recovered (#729).
    if (m_processEvidence->error())
        m_unreadable = m_processEvidence->file();
    else if (!m_unknownLookups.empty())
        m_unreadable = m_unknownLookups.front().file;
    else if (m_retryEntries)
        m_unreadable = m_entryEvidence->file();
    m_available = known && !m_retryEntries && m_unknownLookups.empty();
    if (page) {
        m_appInfo = {!known ? AppInfo::Missing : m_retryEntries ? AppInfo::Old : AppInfo::Current,
                     m_processEvidence->error() ? m_processEvidence->file() : m_retryEntries ? m_entryEvidence->file() : QString()};
    }
    return known;
}

std::optional<quint64> MemoryCollector::ticket() const
{
    const std::lock_guard lock(m_stateMutex);
    return m_available ? std::optional(m_ticket) : std::nullopt;
}

quint64 MemoryCollector::number() const
{
    const std::lock_guard lock(m_stateMutex);
    return m_ticket;
}

bool MemoryCollector::whileTicket(quint64 ticket, const std::function<void()> &work) const
{
    const std::lock_guard lock(m_stateMutex);
    if (!m_available || m_ticket != ticket)
        return false;
    work();
    return true;
}

QString MemoryCollector::unreadableFile() const
{
    const std::lock_guard lock(m_stateMutex);
    // One from an earlier error can be read again (#769).
    return m_available ? QString() : m_unreadable;
}

AppInfo MemoryCollector::appInfo() const
{
    const std::lock_guard lock(m_stateMutex);
    return m_appInfo;
}

// The pages may miss a change that nobody reports. An action may not, so it
// reads every entry and what it starts again, whatever is remembered (#699).
bool MemoryCollector::readEntriesForAction(const QString &app)
{
    // Steam asks again before every signal. Compare the files then.
    const auto now = std::chrono::steady_clock::now();
    const bool again = steamClientId(app) && !m_retryEntries && m_steamRead && now - *m_steamRead < std::chrono::seconds(1);
    // Only a collector that has never read anything has nothing to forget. One
    // without entries can still remember the login shells (#702).
    const bool fresh = m_filesLoaded && !again;
    if (!refreshEntries({}, again, fresh) || m_retryEntries)
        return false;
    if (steamClientId(app) && fresh)
        m_steamRead = now;
    return true;
}

std::optional<QSet<QString>> MemoryCollector::scopedControlPids(const QString &app, const QHash<QString, QString> &targetScopes,
                                                                quint64 *ticket)
{
    if (app.isEmpty() || targetScopes.isEmpty())
        return QSet<QString>();
    const std::lock_guard lock(m_collectionMutex);
    repeatLookups();
    if (!readEntriesForAction(app) || !m_unknownLookups.empty()) {
        finishRead(false);
        return std::nullopt;
    }

    const auto &session = m_paths.sessionScope;
    const auto slice = u"/user.slice/user-%1.slice/user@%1.service/app.slice/"_s.arg(m_paths.uid);
    const auto cgroupRoot = m_paths.path(u"sys/fs/cgroup"_s);
    const QDir proc(m_paths.path(u"proc"_s));
    const auto hostMount = mountNamespace(QDir(proc.filePath(u"self"_s)));
    QHash<QString, QSet<QString>> units;
    QSet<QString> inSession;
    for (auto target = targetScopes.cbegin(); target != targetScopes.cend(); ++target) {
        if (!session.isEmpty() && *target == session)
            inSession.insert(target.key());
        else if (target->startsWith(slice) && QDir::cleanPath(*target) == *target)
            units[*target].insert(target.key());
    }

    QSet<QString> verified;
    QByteArray statBuffer;
    // In a unit that names an app, the unit has the whole answer. Otherwise it
    // depends on other processes, units and entries, so the rows are built
    // again without anything remembered. The process still has to be there.
    std::optional<AppAttribution> current;
    const auto rows = [&]() -> const AppAttribution & {
        if (!current) {
            current.emplace();
            current->fresh.emplace();
            if (!readAppInventory(*current, {}) || !resolveAppAttribution(*current, {}))
                current.emplace();
        }
        return *current;
    };
    for (auto target = targetScopes.cbegin(); target != targetScopes.cend(); ++target) {
        if (!target->isEmpty())
            continue;
        const QDir process(proc.filePath(target.key()));
        const auto entry = m_entries.constFind(app);
        if (entry != m_entries.cend() && !controlExecutable(*entry, processExe(process), process).isEmpty()
            && rows().scopes.value(target.key()).isEmpty() && !rows().excluded.contains(target.key())
            && rows().groups.value(app).contains(target.key())) {
            verified.insert(target.key());
        }
    }
    // Check the login scope first. If a shell needs an outside parent,
    // queue that parent for the same unit check as a direct target. Never
    // return the parent itself unless it was also independently selected.
    QHash<QString, QString> needsParent; // Session PID -> its outside parent.
    QSet<QString> provedParents;
    const auto checkUnit = [&](const QString &scope, const QSet<QString> &pids, bool login) {
        const auto [id, sandboxed, closed] = login ? UnitApp{QString()} : unitApp(scope.sliced(slice.size()), m_files);
        if (!id || (!id->isEmpty() && !steamGame(*id) && m_entries.value(*id).name.isEmpty()))
            return;
        const auto path = cgroupRoot + scope;
        QSet<QString> members;
        bool complete = collectPids(path, members);
        QDirIterator children(path, QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks,
                              QDirIterator::Subdirectories);
        while (complete && children.hasNext())
            complete = collectPids(children.next(), members);
        if (!complete)
            return;

        struct Identity {
            uint parent;
            QString launcher;
            bool sameMount;
            QString program{};
        };
        const bool commands = m_commands && commandScope(scope, session);
        ProcessIdentities fresh;
        QHash<QString, std::optional<Identity>> observed;
        const auto identityFor = [&](const QString &pid) -> std::optional<Identity> {
            if (const auto cached = observed.constFind(pid); cached != observed.cend())
                return *cached;
            std::optional<Identity> identity;
            const QDir process(proc.filePath(pid));
            uint parent = 0;
            if ((!login || (!rows().excluded.contains(pid) && rows().scopes.value(pid) == scope))
                && processInScope(process, scope)
                && (!id->isEmpty() || QFileInfo(process.path()).ownerId() == m_paths.uid)) {
                const auto sample = processStatSample<true>(process, statBuffer, &parent);
                bool denied = false;
                const auto executable = processExe(process, &denied);
                const auto nameSpace = denied ? QByteArray() : mountNamespace(process);
                if (sample && denied) {
                    // Without an identity it and its children are left alone.
                    // Its mount namespace is hidden too.
                    const auto owner = commands ? readCommandOwner(process, {}, true) : QString();
                    if (owner && !commandNamesOtherApp(process, app))
                        identity = Identity{parent, *owner, true};
                } else if (sample && !executable.isEmpty() && !nameSpace.isEmpty() && !hostMount.isEmpty()) {
                    auto &cached = processIdentity(pid, process, sample->startTime, sample->nameHash, &executable,
                                                   commands ? &fresh : nullptr);
                    std::optional owner = launcherInUnit(cached, *id);
                    if (commands && owner->isEmpty() && nameSpace == hostMount)
                        owner = commandOwner(cached, process, login);
                    if (owner)
                        identity = Identity{parent, *owner, nameSpace == hostMount, executable};
                }
            }
            observed.insert(pid, identity);
            return identity;
        };
        for (const auto &pid : pids) {
            if (!members.contains(pid) || (current && current->excluded.contains(pid)))
                continue;
            const bool parent = !login && std::ranges::find(needsParent, pid) != needsParent.cend();
            const auto accept = [&] {
                if (parent)
                    provedParents.insert(pid);
                if (targetScopes.value(pid) == scope)
                    verified.insert(pid);
            };
            if (parent) {
                // No later Target::matchesIdentity() checks a supporting PID.
                const QDir process(proc.filePath(pid));
                struct stat info{};
                if (::stat(QFile::encodeName(process.path()).constData(), &info) != 0 || info.st_uid != m_paths.uid
                    || !identityFor(pid))
                    continue;
            }
            // A stale unit or an earlier launcher match cannot overrule
            // the fresh Steam ancestry check, including for an outside parent.
            if ((steamClientId(app) || steamGame(app))
                && (!rows().groups.value(app).contains(pid) || rows().scopes.value(pid) != scope
                    || rows().excluded.contains(pid)))
                continue;
            if (sandboxed) {
                if (*id == app && (!steamGame(app) || processInScope(QDir(proc.filePath(pid)), scope)))
                    accept();
                continue;
            }

            const auto candidate = identityFor(pid);
            if (!candidate)
                continue;

            // The nearest launcher decides, then the unit. Programs in another
            // mount namespace have none and stay with a unit that has an app,
            // but not below a process that can't be identified.
            const bool unitOnly = !candidate->sameMount && !id->isEmpty();
            QString owner, first;
            auto ancestor = pid;
            bool identified = true;
            for (auto remaining = members.size(); owner.isEmpty() && members.contains(ancestor); --remaining) {
                const auto identity = identityFor(ancestor);
                identified = identity && remaining > 0;
                if (!identified)
                    break;
                if (!unitOnly && identity->sameMount)
                    owner = identity->launcher;
                // Proof for the main process counts like an app in the unit's name.
                if (!login && !owner.isEmpty() && owner != app && id->isEmpty() && startsProgram(app, identity->program)
                    && rows().startedIn.value(scopeProcess(scope.section(u'/', -1))) == app)
                    owner = app;
                first = std::exchange(ancestor, QString::number(identity->parent));
            }
            if (!identified)
                continue;
            if (owner.isEmpty()) {
                if (processInScope(QDir(proc.filePath(ancestor)), scope))
                    continue;
                if (login) {
                    // Inventory supplies the enclosing unit (e.g. Konsole's
                    // main.scope is below it), never proof of ownership.
                    const auto &fresh = rows();
                    const auto outside = fresh.scopes.value(ancestor);
                    if (!fresh.excluded.contains(ancestor) && outside.startsWith(slice)
                        && fresh.groups.value(app).contains(pid)) {
                        units[outside].insert(ancestor);
                        needsParent.insert(pid, ancestor);
                    }
                    continue;
                }
                owner = !id->isEmpty() ? *id : rows().startedIn.value(first.toUInt());
            }
            if (owner == app && (!id->isEmpty() || rows().groups.value(app).contains(pid)))
                accept();
        }
    };
    if (!inSession.isEmpty())
        checkUnit(session, inSession, true);
    for (auto unit = units.cbegin(); unit != units.cend(); ++unit)
        checkUnit(unit.key(), *unit, false);
    for (auto it = needsParent.cbegin(); it != needsParent.cend(); ++it) {
        if (provedParents.contains(*it))
            verified.insert(it.key());
    }
    // An unnamed unit can trigger the inventory after another unit was
    // already checked. A duplicate disqualifies the PID in either order.
    if (current)
        verified.subtract(current->excluded);
    // Also an error that only the last look has met.
    if (!finishRead(false) || m_retryEntries || Progress::over())
        return std::nullopt;
    if (ticket) {
        const std::lock_guard state(m_stateMutex);
        *ticket = m_ticket;
    }
    return verified;
}

// Called under m_collectionMutex. Never infer the display's login from our
// own cgroup or the user manager's environment. A failed lookup stays empty.
void MemoryCollector::resolveSession()
{
    const auto socket = std::exchange(m_paths.waylandSocket, {});
    if (!socket.startsWith('/'))
        return;
    const int pid = unixSocketPeer(socket, false, m_paths.uid);
    if (pid <= 1)
        return;
    const auto file = readFile(m_paths.path(u"proc/%1/cgroup"_s.arg(pid)));
    if (!file)
        return;
    const auto prefix = "/user.slice/user-" + QByteArray::number(m_paths.uid) + ".slice/";
    QString scope;
    for (const auto &line : file->split('\n')) {
        if (!line.startsWith("0::"))
            continue;
        if (!scope.isEmpty() || !line.startsWith("0::" + prefix) || line.contains('\0'))
            return;
        const auto path = QString::fromUtf8(line.sliced(3));
        if (QDir::cleanPath(path) != path)
            return;
        const auto unit = path.sliced(prefix.size()).section(u'/', 0, 0);
        static const QRegularExpression login(uR"(\Asession-[A-Za-z0-9]+\.scope\z)"_s);
        if (!login.match(unit).hasMatch())
            return;
        scope = QString::fromLatin1(prefix) + unit;
    }
    m_paths.sessionScope = scope;
    if (!scope.isEmpty())
        m_paths.sessionPeer = QString::number(pid);
}

QString MemoryCollector::sessionScope()
{
    const std::lock_guard lock(m_collectionMutex);
    if (!m_paths.waylandSocket.isEmpty())
        resolveSession();
    return m_paths.sessionScope;
}

QString MemoryCollector::sessionDirectory()
{
    const auto scope = sessionScope();
    return scope.isEmpty() ? QString() : m_paths.path(u"sys/fs/cgroup"_s) + scope;
}

std::optional<bool> MemoryCollector::ordinarySessionApp(int pid)
{
    SystemPaths paths;
    {
        const std::lock_guard lock(m_collectionMutex);
        if (!m_paths.waylandSocket.isEmpty())
            resolveSession();
        if (m_paths.sessionScope.isEmpty())
            return false;
        paths = m_paths;
    }
    // A warning must neither trust the pages' process identities nor consume
    // their desktop-file notifications. This lookup runs only on demand.
    MemoryCollector check(paths);
    AppAttribution data;
    data.fresh.emplace();
    const auto key = QString::number(pid);
    // Only something certain may weaken the warning.
    const auto known = [&] { return !check.m_retryEntries && !check.m_processEvidence->failed() && !Progress::over(); };
    // An error that it meets counts for the actions that are open, like one of ours (#775).
    const auto count = qScopeGuard([&] {
        if (check.m_ticket || check.m_processEvidence->error()) {
            const std::lock_guard lock(m_stateMutex);
            ++m_ticket;
        }
    });
    if (!check.readAppInventory(data, {}))
        return std::nullopt;
    if (data.excluded.contains(key) || data.scopes.value(key) != paths.sessionScope)
        return known() ? std::optional(false) : std::nullopt;
    if (!check.resolveAppAttribution(data, {}) || !known())
        return std::nullopt;
    if (!processInScope(QDir(paths.path(u"proc/"_s + key)), paths.sessionScope))
        return false;
    for (auto group = data.groups.cbegin(); group != data.groups.cend(); ++group) {
        if (group->contains(key))
            return !paths.drawsDesktop(group.key());
    }
    return false;
}

bool MemoryCollector::readAppInventory(AppAttribution &data, std::stop_token stop)
{
    if (!refreshEntries(stop))
        return false;

    const auto &paths = m_paths;
    const QDir userManager(paths.path(u"sys/fs/cgroup/user.slice/user-%1.slice/user@%1.service"_s.arg(paths.uid)));
    if (!userManager.exists())
        return true;
    auto &groups = data.groups;
    auto &unmatched = data.unmatched;
    auto &excluded = data.excluded;
    auto &scopes = data.scopes;
    auto &appScopes = data.appScopes;
    auto &needsProcessIndex = data.needsProcessIndex;
    auto &cgroupRoot = data.cgroupRoot;
    cgroupRoot = paths.path(u"sys/fs/cgroup"_s);
    cgroupApps(QDir(userManager.filePath(u"app.slice"_s)), m_files, groups, unmatched, excluded,
               scopes, appScopes, cgroupRoot);
    if (!paths.sessionScope.isEmpty()) {
        collectUnit(cgroupRoot + paths.sessionScope, paths.sessionScope, UnitApp{QString()}, groups,
                    unmatched, excluded, scopes, appScopes);
    }
    needsProcessIndex = !unmatched.isEmpty()
        || std::ranges::any_of(appScopes, [](const AppScope &scope) { return !scope.app.isEmpty(); });
    for (auto it = groups.begin(); it != groups.end();) {
        const auto entry = m_entries.constFind(it.key());
        if (it->isEmpty() || (!steamGame(it.key()) && (entry == m_entries.cend() || entry->name.isEmpty()))) {
            excluded.unite(*it);
            it = groups.erase(it);
        } else {
            ++it;
        }
    }
    return true;
}

bool MemoryCollector::resolveAppAttribution(AppAttribution &data, std::stop_token stop)
{
    const auto &paths = m_paths;
    const QDir proc(paths.path(u"proc"_s));
    auto &groups = data.groups;
    auto &unmatched = data.unmatched;
    const auto &excluded = data.excluded;
    const auto &scopes = data.scopes;
    auto &appScopes = data.appScopes;
    auto &attributionSamples = data.samples;
    const AppAttribution::Sample missing;
    const auto sampleFor = [&](const QString &pid, const QDir &process) -> const AppAttribution::Sample & {
        const auto found = attributionSamples.constFind(pid);
        if (found != attributionSamples.cend()) {
            return *found;
        }
        if (data.captured) {
            return missing;
        }
        AppAttribution::Sample sample;
        sample.cpu = processStatSample(process, m_readBuffer, &sample.parent);
        Progress::made();
        return *attributionSamples.insert(pid, sample);
    };
    const auto identityFor = [&](const QString &pid, const QDir &process, const AppAttribution::Sample &sample)
        -> CachedProcessIdentity & {
        return processIdentity(pid, process, sample.cpu->startTime, sample.cpu->nameHash, sample.executable,
                               data.fresh ? &*data.fresh : nullptr, sample.denied);
    };
    const auto hostMount = [&]() -> const QByteArray & {
        if (data.captured && data.hostMount) {
            return *data.hostMount;
        }
        return selfMountNamespace();
    };
    // A kernel can be built without mount namespaces. Then all paths are the
    // host's.
    const auto noNamespaces = [&] { return hostMount().isEmpty(); };
    const auto hostPaths = [&](const QByteArray &nameSpace) { return noNamespaces() || nameSpace == hostMount(); };
    const auto sameMount = [&](CachedProcessIdentity &identity, const QDir &process,
                               const AppAttribution::Sample &sample) {
        if (data.captured) {
            return data.hostMount && !data.hostMount->isEmpty() && sample.mountNamespace && *sample.mountNamespace == *data.hostMount;
        }
        selfMountNamespace();
        if (!identity.mountNamespace) {
            identity.mountNamespace = mountNamespace(process);
        }
        // An unreadable namespace cannot establish a host-path match.
        return !m_mountNamespace->isEmpty() && identity.mountNamespace == m_mountNamespace;
    };

    const auto identityOf = [&](const QString &pid, const QDir &process) -> CachedProcessIdentity * {
        const auto &sample = sampleFor(pid, process);
        return sample.cpu ? &identityFor(pid, process, sample) : nullptr;
    };
    const auto programOf = [&](const QString &pid) {
        const auto *identity = identityOf(pid, QDir(proc.filePath(pid)));
        return identity ? identity->executable : QString();
    };
    const auto commOf = [&](const QString &pid) {
        const QDir process(proc.filePath(pid));
        auto *identity = identityOf(pid, process);
        if (identity && !identity->comm) {
            identity->comm = readFile(process.filePath(u"comm"_s)).value_or(QByteArray());
        }
        return identity ? *identity->comm : QByteArray();
    };
    const auto nameSpaceOf = [&](const QString &pid) {
        const QDir process(proc.filePath(pid));
        if (data.captured) {
            const auto *nameSpace = sampleFor(pid, process).mountNamespace;
            return nameSpace ? *nameSpace : QByteArray();
        }
        auto *identity = identityOf(pid, process);
        if (identity && !identity->mountNamespace) {
            identity->mountNamespace = mountNamespace(process);
        }
        return identity ? *identity->mountNamespace : QByteArray();
    };

    // Whether a helper runs the program of the process that started it.
    const auto sameProgram = [&](const QString &helper, const QString &starter) {
        if (const auto program = programOf(starter); !program.isEmpty()) {
            // Only a main process hides on its own, never just its helper. The
            // same path in another mount namespace is another file.
            if (programOf(helper) != program) {
                return false;
            }
            const auto nameSpace = noNamespaces() ? QByteArray() : nameSpaceOf(starter);
            return noNamespaces() || (!nameSpace.isEmpty() && nameSpaceOf(helper) == nameSpace);
        }
        const auto comm = commOf(starter);
        return !comm.isEmpty() && commOf(helper) == comm;
    };

    // Read again each time, because a helper looks like its main process until it
    // runs its own command, and a hidden one shows no other change.
    const auto chromiumHelper = [&](const QString &pid) {
        const auto isHelper = [](const QString &path, const QString &program, Evidence &evidence) {
            return chromiumHelperCommand(readCommand(QDir(path), 4096).value_or(QByteArray()), program, evidence);
        };
        const auto path = proc.filePath(pid);
        return processLookup(path, LookupKind::Helper,
            [&](Evidence &evidence) { return isHelper(path, programOf(pid), evidence); },
            [=](Evidence &evidence) { isHelper(path, processExe(QDir(path)), evidence); });
    };

    // A process that moved has no launcher when several apps share its program,
    // like a system-wide Electron. A child inherits its parent's unit, so its
    // helpers show where it was started. Other children don't. A unit can also be
    // made for another app that it starts, even on the same Electron. The main
    // process belongs to the app of its helper. Empty means unknown.
    auto &startedIn = data.startedIn;
    QSet<uint> ambiguous;
    for (const auto &pid : std::as_const(unmatched)) {
        const auto scope = scopes.constFind(pid);
        if (scope != scopes.cend() && *scope != paths.sessionScope && !excluded.contains(pid) && scopeNamedAfter(*scope, pid)) {
            startedIn.insert(pid.toUInt(), {});
        }
    }

    if (!m_launchers.isEmpty() || !startedIn.isEmpty()) {
        for (auto scope = appScopes.begin(); scope != appScopes.end(); ++scope) {
            if (scope->sandboxed || !groups.contains(scope->app)) {
                continue;
            }
            // Even a unit with one PID can be named for the wrong app.
            QHash<QString, QString> foreign;
            for (const auto &pid : scope->pids) {
                if (stop.stop_requested()) {
                    return false;
                }
                if (excluded.contains(pid) || scopes.value(pid) != scope.key()) {
                    continue;
                }
                const QDir process(proc.filePath(pid));
                const auto &sample = sampleFor(pid, process);
                if (!sample.cpu) {
                    continue;
                }
                const auto starter = sample.parent;
                auto &identity = identityFor(pid, process, sample);
                const auto owner = launcherInUnit(identity, scope->app);
                if (!owner.isEmpty() && owner != scope->app && sameMount(identity, process, sample)) {
                    foreign.insert(pid, owner);
                }
                // Last, because it can add samples and identities.
                const auto app = foreign.value(pid, scope->app);
                if (const auto parent = startedIn.find(starter);
                    parent != startedIn.end() && *parent != app && !scopeNamedAfter(scope.key(), pid)
                    && (!data.fresh || processInScope(process, scope.key()))
                    && sameProgram(pid, QString::number(starter)) && chromiumHelper(pid)) {
                    if (!parent->isEmpty()) {
                        ambiguous.insert(starter);
                    }
                    *parent = app;
                }
            }
            if (foreign.isEmpty()) {
                continue;
            }
            for (const auto &pid : scope->pids) {
                if (stop.stop_requested()) {
                    return false;
                }
                if (excluded.contains(pid) || scopes.value(pid) != scope.key()) {
                    continue;
                }
                const auto sample = attributionSamples.constFind(pid);
                if (sample == attributionSamples.cend() || !sample->cpu) {
                    continue;
                }
                QString owner = foreign.value(pid);
                const QDir process(proc.filePath(pid));
                if (owner.isEmpty() && launcherInUnit(identityFor(pid, process, *sample), scope->app) == scope->app) {
                    continue;
                }
                uint parent = sample->parent;
                // Parentage only propagates within this unit. The bound also
                // protects against a cycle in a changing proc snapshot.
                for (qsizetype left = scope->pids.size(); owner.isEmpty() && parent && left > 0; --left) {
                    const auto ancestor = QString::number(parent);
                    if (scopes.value(ancestor) != scope.key() || excluded.contains(ancestor)) {
                        break;
                    }
                    owner = foreign.value(ancestor);
                    const auto above = attributionSamples.constFind(ancestor);
                    if (above == attributionSamples.cend()) {
                        break;
                    }
                    // The unit's own app can be the nearest one again.
                    if (const QDir directory(proc.filePath(ancestor)); owner.isEmpty() && above->cpu) {
                        auto &identity = identityFor(ancestor, directory, *above);
                        if (launcherInUnit(identity, scope->app) == scope->app && sameMount(identity, directory, *above)) {
                            break;
                        }
                    }
                    parent = above->parent;
                }
                if (owner.isEmpty()) {
                    continue;
                }
                // A hidden process has no path to compare, only its ancestors.
                auto &identity = identityFor(pid, process, *sample);
                if (identity.executable.isEmpty() || sameMount(identity, process, *sample)) {
                    groups[owner].insert(pid);
                    groups[scope->app].remove(pid);
                    scope->reassigned = true;
                }
            }
        }
    }
    for (const auto pid : std::as_const(ambiguous)) {
        startedIn.remove(pid);
    }
    if (!unmatched.isEmpty()) {
        const auto readOwner = [&](const QString &pid) -> ProcessOwner {
            const QDir process(proc.filePath(pid));
            const auto &sample = sampleFor(pid, process);
            if (!sample.cpu && !sample.parent) {
                return {};
            }
            const auto scope = appScopes.constFind(scopes.value(pid));
            const bool sandboxed = scope != appScopes.cend() && scope->sandboxed;
            const auto above = QString::number(sample.parent);
            const bool ends = scope != appScopes.cend() && scope->closed && scopes.value(above) != scope.key();
            const auto parent = ends ? QString() : above;
            if (!sample.cpu) {
                if (QFileInfo(process.path()).ownerId() != paths.uid) {
                    return {};
                }
                auto app = sandboxed ? QString() : launcherOwner(processExe(process), m_launchers, m_wrapperDirs);
                if (!app.isEmpty() && !hostPaths(mountNamespace(process))) {
                    app.clear();
                }
                return {parent, app};
            }
            auto &identity = identityFor(pid, process, sample);
            if (sample.executable || !identity.ownedByUser) {
                identity.ownedByUser = sample.executable || QFileInfo(process.path()).ownerId() == paths.uid;
            }
            if (!*identity.ownedByUser) {
                return {};
            }
            // A path in another mount namespace isn't a launcher here.
            auto app = sandboxed ? QString() : identityLauncher(identity);
            if (app.isEmpty() && !sandboxed && m_commands && !excluded.contains(pid)
                && commandScope(scopes.value(pid), paths.sessionScope)) {
                const bool login = scopes.value(pid) == paths.sessionScope;
                const auto owner = commandOwner(identity, process, login);
                // Without an answer it belongs to nobody, not to its parent (#705).
                if (!owner && (identity.denied || sameMount(identity, process, sample)))
                    return {};
                app = owner.value_or(QString());
            }
            if (!app.isEmpty() && !identity.denied && !sameMount(identity, process, sample)
                && (!noNamespaces() || app == u"steam" || CommandApps::isShell(identity.executable))) {
                app.clear();
            }
            return {parent, app, sandboxed ? QString() : startedIn.value(pid.toUInt()), identity.executable,
                    scope == appScopes.cend() ? QString() : scope.key()};
        };
        const auto starts = [this](const QString &app, const QString &program) { return startsProgram(app, program); };
        attributeProcesses(readOwner, starts, unmatched, excluded, groups, stop);
    }

    // Each parent chain is checked once per inventory, never shared
    // between signals. A provisional false result also breaks cycles.
    QSet<QString> visited, safe, compositors;
    QList<QString> chain;
    const auto trace = [&](QString pid) {
        chain.clear();
        while (pid != u"1") {
            if (stop.stop_requested() || excluded.contains(pid))
                return false;
            if (visited.contains(pid))
                return safe.contains(pid);
            visited.insert(pid);
            chain.append(pid);
            const QDir process(proc.filePath(pid));
            uint parent = 0;
            const auto unit = scopes.constFind(pid);
            if (unit == scopes.cend()) {
                // A helper outside app.slice can lead back to reaper.
                // An omitted member of a monitored unit is a gap.
                const auto file = readFile(process.filePath(u"cgroup"_s));
                const auto path = file ? file->trimmed() : QByteArray();
                if (!path.startsWith("0::/") || path.contains('\n') || path.contains("/app.slice/")
                    || (!paths.sessionScope.isEmpty() && (path == "0::" + paths.sessionScope.toUtf8()
                        || path.startsWith("0::" + paths.sessionScope.toUtf8() + '/')))
                    || !processStatSample<true>(process, m_readBuffer, &parent))
                    return false;
                bool denied = false;
                const auto exe = processExe(process, &denied);
                // The user manager adopts detached launchers. Its exe
                // can be private even to the user. It is never a target.
                if (denied && parent == 1) {
                    const auto uid = QByteArray::number(paths.uid);
                    return path == "0::/user.slice/user-" + uid + ".slice/user@" + uid + ".service/init.scope"
                        && QFileInfo(process.path()).ownerId() == paths.uid
                        && readFile(process.filePath(u"comm"_s)) == "systemd\n"_ba;
                }
                if (exe.isEmpty() || steamReaper(exe))
                    return false;
            } else {
                if (steamGame(appScopes.constFind(*unit)->app))
                    return false;
                const auto &sample = sampleFor(pid, process);
                if (!sample.cpu)
                    return false;
                const auto &identity = identityFor(pid, process, sample);
                if (steamReaper(identity.executable))
                    return false;
                if (pid == paths.sessionPeer && *unit == paths.sessionScope)
                    return true;
                parent = sample.parent;
                if (identity.executable.isEmpty()) {
                    // KWin can hide its executable while its wrapper owns the
                    // Wayland socket. This proves ancestry only, never a target.
                    const auto &peer = paths.sessionPeer;
                    if (!identity.denied || *unit != paths.sessionScope || peer.isEmpty()
                        || QString::number(parent) != peer || scopes.value(peer) != *unit
                        || QFileInfo(process.path()).ownerId() != paths.uid
                        || readFile(process.filePath(u"comm"_s)) != "kwin_wayland\n"_ba
                        || !processInScope(process, *unit))
                        return false;
                    const QDir wrapper(proc.filePath(peer));
                    if (QFileInfo(wrapper.path()).ownerId() != paths.uid || !processInScope(wrapper, *unit)
                        || processExe(wrapper) != u"/usr/bin/kwin_wayland_wrapper")
                        return false;
                    compositors.insert(pid);
                }
            }
            if (!parent)
                return false;
            pid = QString::number(parent);
        }
        return true;
    };
    for (auto group = groups.begin(); group != groups.end(); ++group) {
        if (!steamClientId(group.key()))
            continue;
        group->removeIf([&](const QString &pid) {
            if (pid != paths.sessionPeer && trace(pid)) {
                for (const auto &member : std::as_const(chain))
                    safe.insert(member);
                if (!compositors.contains(pid))
                    return false;
            }
            if (auto scope = appScopes.find(scopes.value(pid)); scope != appScopes.end())
                scope->reassigned = true;
            return true;
        });
    }
    return !stop.stop_requested();
}

void MemoryCollector::pruneProcessIdentities(const AppAttribution &data)
{
    std::erase_if(m_games, [&](const Game &game) { return !data.groups.contains(game.id); });
    const auto &attributionSamples = data.samples;
    m_processIdentities.removeIf([&](QHash<QString, CachedProcessIdentity>::iterator entry) {
        const auto sample = attributionSamples.constFind(entry.key());
        return sample == attributionSamples.cend() || !sample->cpu || sample->cpu->startTime != entry->startTime;
    });
}

quint64 MemoryCollector::refreshList()
{
    const std::lock_guard lock(m_collectionMutex);
    refreshEntries({});
    repeatLookups();
    finishRead(true);
    return m_desktopVersion;
}

void MemoryCollector::forgetCpu()
{
    const std::lock_guard lock(m_collectionMutex);
    m_previousCpu.clear();
    m_previousScopeCpu.clear();
    m_previousSystemCpu.reset();
    ++m_cpuSeries;
}

void MemoryCollector::readAgain(std::stop_token stop)
{
    const std::lock_guard lock(m_collectionMutex);
    m_processIdentities.clear();
    m_games.clear();
    m_recentPss.clear();
    m_mountNamespace.reset();
    m_steamRead.reset();
    repeatLookups(stop);
    if (!m_filesLoaded)
        m_retryEntries.reset(); // Or it would still wait.
    refreshEntries(stop, false, m_filesLoaded);
    finishRead(false);
}

// Only the two pages need a display label. Never consult the wrapper's
// arguments to authorize an action or open any path supplied by the game.
const MemoryCollector::DesktopEntry *MemoryCollector::displayEntry(const QString &id, const AppAttribution &data)
{
    if (!steamGame(id)) {
        const auto entry = m_entries.constFind(id);
        return entry == m_entries.cend() || entry->name.isEmpty() ? nullptr : &*entry;
    }
    QString unit;
    for (auto it = data.appScopes.cbegin(); it != data.appScopes.cend(); ++it) {
        if (it->app == id && !it->pids.isEmpty() && (unit.isEmpty() || it.key() < unit))
            unit = it.key();
    }
    if (unit.isEmpty())
        return nullptr;
    const auto pid = unit.chopped(6).section(u'-', -1);
    const QDir process(m_paths.path(u"proc/"_s + pid));
    const bool member = data.scopes.value(pid) == unit && !data.excluded.contains(pid);
    const auto sample = member ? data.samples.constFind(pid) : data.samples.cend();
    const auto stat = sample != data.samples.cend() ? sample->cpu
        : member && !data.captured ? processStatSample<true>(process, m_readBuffer) : std::nullopt;
    const auto start = stat ? stat->startTime : 0;
    auto found = std::ranges::find(m_games, id, &Game::id);
    if (found != m_games.end() && found->unit == unit && found->start == start)
        return &found->entry;
    auto &game = found == m_games.end() ? m_games.emplace_back() : *found;
    game = {id, unit, start, {}};
    QString first;
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it) {
        if (it->shortcut == id && !it->name.isEmpty() && (first.isEmpty() || it.key() < first))
            first = it.key();
    }
    auto &entry = game.entry;
    if (!first.isEmpty()) {
        const auto shortcut = m_entries.constFind(first);
        entry.name = shortcut->name;
        entry.icon = shortcut->icon;
        return &entry;
    }
    entry.icon = m_entries.value(u"steam"_s).icon;
    if (entry.icon.isEmpty())
        entry.icon = u"steam"_s;
    entry.name = QCoreApplication::translate("MemoryCollector", "Steam game %1").arg(id.sliced(6));
    if (!stat || QFileInfo(process.path()).ownerId() != m_paths.uid || !processInScope(process, unit)
        || !steamReaper(processExe(process)))
        return &entry;
    const auto command = readCommand(process, 65536);
    if (!command || command->size() == 65536 || !command->endsWith('\0'))
        return &entry;
    const auto words = command->split('\0');
    constexpr QByteArrayView marker("/steamapps/common/");
    for (auto it = words.crbegin(); it != words.crend(); ++it) {
        const auto at = it->lastIndexOf(marker);
        if (!it->startsWith('/') || at < 0)
            continue;
        const auto begin = at + marker.size();
        const auto end = it->indexOf('/', begin);
        if (end < 0)
            continue;
        auto folder = QString::fromUtf8(it->sliced(begin, end - begin));
        folder.removeIf([](QChar c) {
            return c.category() == QChar::Other_Control || c.category() == QChar::Other_Format
                || c.category() == QChar::Separator_Line || c.category() == QChar::Separator_Paragraph;
        });
        folder = folder.trimmed();
        if (!folder.isEmpty() && folder.size() <= 100)
            entry.name = folder;
        break;
    }
    return &entry;
}

QHash<uint, QString> MemoryCollector::readProcessOwners(std::stop_token stop, const QList<OwnerProcess> *capture,
                                                       const QByteArray *hostMount,
                                                       QHash<QString, ProcessApplication> *applications)
{
    const std::lock_guard lock(m_collectionMutex);
    if (stop.stop_requested()) {
        return {};
    }
    if (m_readBuffer.capacity() < 4096) {
        m_readBuffer.reserve(4096);
    }
    AppAttribution data;
    repeatLookups();
    const auto missing = [&]() -> QHash<uint, QString> {
        // Also an update that was stopped can have met an error.
        if (!stop.stop_requested() || m_processEvidence->failed())
            finishRead(true);
        return {};
    };
    if (!readAppInventory(data, stop)) {
        return missing();
    }
    if (capture) {
        data.captured = true;
        data.hostMount = hostMount;
        data.samples.reserve(capture->size());
        for (const auto &process : *capture) {
            AppAttribution::Sample sample;
            if (!process.terminal) {
                sample = {ProcessStatSample{process.startTime, 0, process.nameHash}, process.parent,
                          &process.executable, &process.mountNamespace, process.denied};
            }
            data.samples.insert(QString::number(process.pid), sample);
        }
    }
    if (!resolveAppAttribution(data, stop) || m_processEvidence->failed()) {
        return missing();
    }
    QHash<uint, QString> owners;
    for (auto group = data.groups.cbegin(); group != data.groups.cend(); ++group) {
        const auto *entry = displayEntry(group.key(), data);
        if (!entry) {
            continue;
        }
        for (const auto &pid : *group) {
            if (!data.excluded.contains(pid) && (!data.captured || data.samples.contains(pid))) {
                const auto id = pid.toUInt();
                if (!owners.contains(id)) {
                    owners.insert(id, group.key());
                    if (applications && !applications->contains(group.key()))
                        applications->insert(group.key(), {entry->name, entry->icon});
                }
            }
        }
    }
    if (stop.stop_requested()) {
        return {};
    }
    pruneProcessIdentities(data);
    finishRead(true);
    return owners;
}

MemorySnapshot MemoryCollector::read(const QString &prettyName, std::stop_token stop, PssMode pssMode,
                                     const ReadSystemCpu &sharedCpu)
{
    const std::lock_guard lock(m_collectionMutex);
    if (stop.stop_requested()) {
        return {};
    }
    const auto &paths = m_paths;
    const auto sampleStarted = std::chrono::steady_clock::now();
    const bool trackPss = pssMode != PssMode::Uncached;
    const bool resetCpuBaseline = pssMode == PssMode::Refresh;
    const bool mayReusePss = pssMode == PssMode::Scheduled && sampleStarted - m_previousSample < PssInterval;
    QHash<QString, CachedPss> nextPss;
    if (m_readBuffer.capacity() < 4096) {
        m_readBuffer.reserve(4096);
    }
    MemorySnapshot result = memoryReaders().readApplications();
    result.cpuSeries = m_cpuSeries;
    AppAttribution attribution;
    repeatLookups();
    // Everything but the apps doesn't depend on their files.
    const auto withoutApps = [&]() -> MemorySnapshot {
        if (!stop.stop_requested() || m_processEvidence->failed())
            finishRead(true);
        if (stop.stop_requested())
            return {};
        result.appsKnown = false;
        return result;
    };
    if (!readAppInventory(attribution, stop)) {
        if (sharedCpu && !stop.stop_requested())
            sharedCpu(stop);
        return withoutApps();
    }

    // Take CPU snapshots together, before any PSS page walks. Keep the same
    // process stat reads for PSS identity checks.
    const auto bootTicks = readBootTicks(paths, m_readBuffer);
    if (stop.stop_requested()) {
        return {};
    }
    const auto systemCpuSample = sharedCpu ? sharedCpu(stop) : readSystemCpu();
    const auto interval = !resetCpuBaseline && systemCpuSample && m_previousSystemCpu
        ? cpuInterval(*m_previousSystemCpu, *systemCpuSample) : std::nullopt;
    if (!resolveAppAttribution(attribution, stop) || m_processEvidence->failed()) {
        return withoutApps();
    }
    const QDir proc(paths.path(u"proc"_s));
    const auto &groups = attribution.groups;
    const auto &scopes = attribution.scopes;
    const auto &excluded = attribution.excluded;
    const auto &cgroupRoot = attribution.cgroupRoot;
    const auto &appScopes = attribution.appScopes;
    const auto &attributionSamples = attribution.samples;
    const bool needsProcessIndex = attribution.needsProcessIndex;

    QHash<QString, double> appCpuTicks;
    QHash<QString, ScopeCpuTime> nextScopeCpu;
    QSet<QString> measuredScopes;
    const double ticksPerUsec = double(userHz()) / 1000000;
    for (auto scope = appScopes.cbegin(); scope != appScopes.cend(); ++scope) {
        if (stop.stop_requested()) {
            return {};
        }
        // When any PID moved, neither row can claim this unit's aggregate.
        // Keep no scope baseline so the first exclusive tick uses PID deltas too.
        if (ticksPerUsec == 0 || scope->reassigned || !groups.contains(scope->app)
            || std::ranges::any_of(scope->pids, [&](const QString &pid) {
                   return excluded.contains(pid) || scopes.value(pid) != scope.key();
               })) {
            continue;
        }
        auto sample = readScopeCpu(cgroupRoot + scope.key() + u"/cpu.stat"_s);
        if (!sample) {
            continue;
        }
        sample->app = scope->app;
        nextScopeCpu.insert(scope.key(), *sample);
        const auto previous = m_previousScopeCpu.constFind(scope.key());
        if (interval && previous != m_previousScopeCpu.cend() && previous->device == sample->device
            && previous->inode == sample->inode && previous->app == sample->app
            && sample->usageUsec >= previous->usageUsec) {
            appCpuTicks[scope->app] += double(sample->usageUsec - previous->usageUsec) * ticksPerUsec;
            measuredScopes.insert(scope.key());
        }
    }

    QHash<QString, CachedCpuTime> nextCpu;
    nextCpu.reserve(m_previousCpu.size());
    for (auto group = groups.cbegin(); group != groups.cend(); ++group) {
        for (const auto &pid : *group) {
            if (stop.stop_requested()) {
                return {};
            }
            if (excluded.contains(pid) || nextCpu.contains(pid)) {
                continue;
            }
            const auto earlier = attributionSamples.constFind(pid);
            const auto stat = earlier == attributionSamples.cend()
                ? processStatSample(QDir(proc.filePath(pid)), m_readBuffer) : earlier->cpu;
            if (!stat) {
                continue;
            }
            const auto scope = scopes.value(pid);
            nextCpu.insert(pid, {stat->startTime, stat->cpuTicks, group.key(), scope});
            if (!interval || measuredScopes.contains(scope)) {
                continue;
            }
            const auto previous = m_previousCpu.constFind(pid);
            if (previous != m_previousCpu.cend() && previous->startTime == stat->startTime) {
                if (previous->app == group.key() && previous->scope == scope && stat->cpuTicks >= previous->ticks) {
                    appCpuTicks[group.key()] += double(stat->cpuTicks - previous->ticks);
                }
            } else if (m_previousCpuBootTicks && bootTicks
                       && stat->startTime > *m_previousCpuBootTicks && stat->startTime <= *bootTicks) {
                appCpuTicks[group.key()] += double(stat->cpuTicks);
            }
        }
    }

    QSet<QString> sampled;
    quint64 appNonFileTotal = 0;
    bool partial = false, approximate = false;
    for (auto group = groups.cbegin(); group != groups.cend(); ++group) {
        // Use the same metadata that was used for attribution.
        const auto *entry = displayEntry(group.key(), attribution);
        if (group->isEmpty() || !entry) {
            continue;
        }
        AppMemory row{group.key(), entry->name, entry->icon, std::nullopt, std::nullopt, false, {}, {}, {}};
        QHash<QString, quint64> startTimes;
        for (const auto &pid : *group) {
            if (stop.stop_requested()) {
                return {};
            }
            if (sampled.contains(pid) || excluded.contains(pid)) {
                continue;
            }
            sampled.insert(pid);
            row.pids.insert(pid);
            const QDir process(paths.path(u"proc/"_s + pid));
            const auto scope = scopes.value(pid);
            if (!scope.isEmpty()) {
                row.scopes.insert(pid, scope);
            } else if (needsProcessIndex) {
                const auto stat = nextCpu.constFind(pid);
                const auto cached = m_processIdentities.constFind(pid);
                const bool known = stat != nextCpu.cend() && cached != m_processIdentities.cend()
                    && cached->startTime == stat->startTime;
                const auto control = controlExecutable(*entry, known ? cached->executable : processExe(process), process,
                                                       known ? cached->mountNamespace : std::nullopt);
                if (!control.isEmpty()) {
                    row.controlExecutables.insert(pid, control);
                }
            }
            if (trackPss) {
                const auto stat = nextCpu.constFind(pid);
                if (stat != nextCpu.cend()) {
                    startTimes.insert(pid, stat->startTime);
                }
            }
        }
        if (row.pids.isEmpty()) {
            continue;
        }
        const bool completeIdentity = startTimes.size() == row.pids.size();
        const auto previous = m_recentPss.constFind(group.key());
        if (mayReusePss && completeIdentity && previous != m_recentPss.cend()
            && previous->startTimes == startTimes
            && std::ranges::all_of(row.pids, [&](const QString &pid) {
                // Opening the file checks that it is still accessible, without
                // triggering the kernel's page-table walk.
                return QFile(paths.path(u"proc/%1/smaps_rollup"_s.arg(pid))).open(QIODevice::ReadOnly);
            })) {
            row.kib = previous->kib;
            appNonFileTotal += previous->nonFileKib;
            result.apps.append(std::move(row));
            // Reuse an exact result once. The next tick collects fresh PSS.
            continue;
        }

        quint64 nonFileKib = 0;
        // For an estimate, see below.
        quint64 measuredShared = 0, hiddenShared = 0, estimated = 0;
        bool measured = false, hides = false;
        bool cacheable = trackPss && completeIdentity;
        for (const auto &pid : row.pids) {
            if (stop.stop_requested()) {
                return {};
            }
            const QDir process(paths.path(u"proc/"_s + pid));
            const auto path = process.filePath(u"smaps_rollup"_s);
            // Can wait for a drive that the process waits for (#753).
            if (Progress::beforeRead)
                Progress::about("memory", QFile::encodeName(path).constData());
            const auto pss = readFileInto(path, m_readBuffer) ? parsePss(m_readBuffer) : PssReading{};
            Progress::made();
            std::optional<ResidentKib> hidden;
            if (!pss.pss && refusesReading(path) && readFileInto(process.filePath(u"statm"_s), m_readBuffer)) {
                hidden = parseStatm(m_readBuffer);
            }
            if (pss.pss || hidden) {
                // The number can belong to another process by now, also if the
                // first one had ended before its CPU time was read.
                const auto now = processStatSample(process, m_readBuffer);
                const auto known = nextCpu.constFind(pid);
                if (now && (known == nextCpu.cend() || now->startTime != known->startTime)) {
                    cacheable = false;
                    row.partial = true;
                    continue;
                }
                if (!now) {
                    // Exited or became a zombie right after the read. An exact
                    // reading is still that process's (as before caching); just
                    // don't cache it.
                    cacheable = false;
                    hidden.reset();
                }
            }
            if (pss.pss) {
                row.kib = row.kib.value_or(0) + *pss.pss;
                const auto fileKib = pss.pssFile.value_or(0);
                nonFileKib += *pss.pss - std::min(*pss.pss, fileKib);
                measuredShared += fileKib + pss.pssShmem.value_or(0);
                measured = true;
            } else if (hidden) {
                cacheable = false;
                hides = true;
                row.kib = row.kib.value_or(0) + hidden->own;
                estimated += hidden->own;
                nonFileKib += hidden->own;
                hiddenShared = std::max(hiddenShared, hidden->shared);
            } else {
                cacheable = false;
                if (process.exists()) {
                    char state = 0;
                    processStatSample(process, m_readBuffer, nullptr, &state);
                    if (state != 'Z' && state != 'X' && state != 'x' && process.exists()) {
                        row.partial = true;
                    }
                }
            }
        }
        if (hides) {
            // An app's processes mostly share the same files, so these count
            // once. The PSS of the others has a part of them already.
            const auto shared = hiddenShared - std::min(hiddenShared, measuredShared);
            *row.kib += shared;
            estimated += shared;
            // A tiny helper that hides doesn't make the whole figure doubtful.
            using enum AppMemory::Estimate;
            row.estimate = !measured ? All : estimated >= *row.kib / 100.0 ? Part : Small;
            approximate |= row.approximate();
        }
        appNonFileTotal += nonFileKib;
        if (cacheable && row.kib) {
            nextPss.insert(group.key(), {std::move(startTimes), *row.kib, nonFileKib});
        }
        if (row.kib || row.partial) {
            partial |= row.partial;
            result.apps.append(std::move(row));
        }
    }
    std::optional<quint64> system;
    if (result.total && result.available) {
        const auto used = *result.total - std::min(*result.total, *result.available);
        system = used - std::min(used, appNonFileTotal);
    }
    std::optional<double> systemCpu;
    if (interval) {
        double attributed = 0;
        for (const auto &row : std::as_const(result.apps)) {
            attributed += appCpuTicks.value(row.id);
        }
        // Account for the remaining sampling skew and differing counter precision
        // without reporting more app CPU than the entire machine used.
        const double busy = double(interval->busy);
        const double scale = attributed > busy ? busy / attributed : 1.0;
        const double percentPerTick = 100.0 / double(interval->total);
        for (auto &row : result.apps) {
            const auto ticks = appCpuTicks.constFind(row.id);
            if (ticks != appCpuTicks.cend()) {
                row.cpuPercent = *ticks * scale * percentPerTick;
            }
        }
        systemCpu = (busy - std::min(busy, attributed)) * percentPerTick;
    }
    result.apps.append({{}, prettyName, {}, system, systemCpu, partial, {}, {}, {},
                        approximate ? AppMemory::Estimate::Part : AppMemory::Estimate::None});
    std::ranges::sort(result.apps, [](const auto &left, const auto &right) {
        const int order = QString::localeAwareCompare(left.name, right.name);
        return order == 0 ? left.id < right.id : order < 0;
    });
    if (stop.stop_requested()) {
        return {};
    }
    m_recentPss.swap(nextPss);
    pruneProcessIdentities(attribution);
    m_previousCpu.swap(nextCpu);
    m_previousScopeCpu.swap(nextScopeCpu);
    m_previousSystemCpu = systemCpuSample;
    m_previousCpuBootTicks = bootTicks;
    m_previousSample = sampleStarted;
    finishRead(true);
    return result;
}
}
