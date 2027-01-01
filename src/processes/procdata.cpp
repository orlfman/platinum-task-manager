// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "procdata.h"
#include "data/progress_p.h"
#include "data/samplefile_p.h"
#include "data/systemdata.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>

#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <climits>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <limits>
#include <memory>
#include <string_view>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <time.h>
#include <type_traits>
#include <unistd.h>
#include <utility>

namespace About
{
namespace
{
using namespace std::literals;
using Detail::Fd;

constexpr size_t CommandLineLimit = 4096;
constexpr int DirectoryFlags = O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;

QByteArray mountNamespaceAt(int directory, const char *path)
{
    char target[64];
    const auto length = ::readlinkat(directory, path, target, sizeof(target));
    return length > 0 && length < ssize_t(sizeof(target)) ? QByteArray(target, length) : QByteArray();
}

template <typename Number>
bool parseNumber(std::string_view text, Number &value)
{
    if (text.empty()) {
        return false;
    }
    const auto end = text.data() + text.size();
    const auto parsed = std::from_chars(text.data(), end, value);
    return parsed.ec == std::errc{} && parsed.ptr == end;
}

std::string_view takeWord(std::string_view &line)
{
    const auto start = line.find_first_not_of(" \t\n\r"sv);
    if (start == line.npos) {
        line = {};
        return {};
    }
    line.remove_prefix(start);
    const auto length = std::min(line.size(), line.find_first_of(" \t\n\r"sv));
    const auto word = line.substr(0, length);
    line.remove_prefix(length);
    return word;
}

struct StatSample {
    char state = '?';
    uint parent = 0;
    uint threads = 0;
    quint64 startTime = 0;
    quint64 ticks = 0;
    quint64 rssPages = 0;
    size_t nameHash = 0;
    std::array<char, 64> name{};
    size_t nameSize = 0;

    std::string_view comm() const { return {name.data(), nameSize}; }
};

template <bool VerifyOnly = false, bool Control = false>
std::optional<StatSample> readStat(int directory, ProcessControlStat *control = nullptr)
{
    const Fd file{::openat(directory, "stat", O_RDONLY | O_CLOEXEC)};
    char buffer[4096];
    const auto size = file.value < 0 ? -1 : ::read(file.value, buffer, sizeof(buffer));
    if (size <= 0 || size == ssize_t(sizeof(buffer))) {
        return std::nullopt;
    }
    const std::string_view bytes(buffer, size);
    const auto first = bytes.find('(');
    const auto last = bytes.rfind(')');
    if (first == bytes.npos || last == bytes.npos || last <= first) {
        return std::nullopt;
    }
    const auto name = bytes.substr(first + 1, last - first - 1);
    auto line = bytes.substr(last + 1);
    const auto state = takeWord(line);
    if (state.size() != 1 || name.size() > StatSample{}.name.size()) {
        return std::nullopt;
    }

    StatSample sample;
    sample.state = state.front();
    quint64 flags = 0, utime = 0, stime = 0;
    qint64 rss = 0;
    // /proc/<pid>/stat fields after state. Only parse the fields this caller needs.
    for (int field = 4; field <= (VerifyOnly ? 22 : 24); ++field) {
        const auto token = takeWord(line);
        if (token.empty() || (field == 22 && !parseNumber(token, sample.startTime))) {
            return std::nullopt;
        }
        if constexpr (Control) {
            if ((field == 4 && !parseNumber(token, control->parent))
                || (field == 6 && !parseNumber(token, control->session))) {
                return std::nullopt;
            }
        } else if constexpr (!VerifyOnly) {
            if ((field == 4 && !parseNumber(token, sample.parent))
                || (field == 9 && !parseNumber(token, flags))
                || (field == 14 && !parseNumber(token, utime))
                || (field == 15 && !parseNumber(token, stime))
                || (field == 20 && !parseNumber(token, sample.threads))
                || (field == 24 && !parseNumber(token, rss))) {
                return std::nullopt;
            }
        }
    }
    constexpr quint64 kernelThread = 0x00200000;
    if ((flags & kernelThread) || utime > std::numeric_limits<quint64>::max() - stime) {
        return std::nullopt;
    }
    sample.ticks = utime + stime;
    sample.rssPages = std::max<qint64>(0, rss);
    sample.nameHash = qHash(QByteArrayView(name.data(), name.size()));
    if constexpr (!Control) {
        sample.nameHash = Detail::programHash(sample.nameHash, line, 28 - (VerifyOnly ? 22 : 24));
    }
    if constexpr (Control) {
        control->startTime = sample.startTime;
        control->state = sample.state;
        control->comm = QByteArray(name.data(), name.size());
    } else if constexpr (!VerifyOnly) {
        sample.nameSize = name.size();
        std::copy(name.begin(), name.end(), sample.name.begin());
    }
    return sample;
}

bool ownsDirectory(int directory, uint uid, ino_t *inode = nullptr)
{
    struct stat info{};
    if (directory < 0 || ::fstat(directory, &info) != 0 || info.st_uid != uid) {
        return false;
    }
    if (inode) {
        *inode = info.st_ino;
    }
    return true;
}

ssize_t readCommandBytes(int directory, char (&buffer)[CommandLineLimit])
{
    const Fd file{::openat(directory, "cmdline", O_RDONLY | O_CLOEXEC)};
    if (file.value < 0)
        return -1;
    // The same goes for this as for smaps_rollup below.
    Progress::about("command", "");
    const auto size = ::read(file.value, buffer, sizeof(buffer));
    const int error = errno;
    Progress::made();
    errno = error;
    return size;
}

std::string_view basename(std::string_view path)
{
    return path.substr(path.rfind('/') + 1);
}

struct ProcessName {
    QString name;
    QString path;
    bool denied = false;
};

ProcessName readName(int directory, const StatSample &stat)
{
    const auto comm = stat.comm();
    const auto commText = QString::fromUtf8(comm.data(), comm.size());
    if (terminalProcess(stat.state)) {
        return {commText, {}};
    }

    char target[PATH_MAX];
    const auto size = ::readlinkat(directory, "exe", target, sizeof(target));
    const bool denied = size < 0 && (errno == EACCES || errno == EPERM);
    std::string_view exe;
    if (size > 0 && size < ssize_t(sizeof(target))) {
        exe = {target, size_t(size)};
        if (exe.ends_with(" (deleted)"sv)) {
            exe.remove_suffix(" (deleted)"sv.size());
        }
    }
    auto programPath = exe.empty() ? QString() : QString::fromUtf8(exe.data(), exe.size());

    char args[CommandLineLimit];
    const auto length = readCommandBytes(directory, args);
    if (length == 0 || (length > 0 && args[0] == '\0')) {
        return {commText, std::move(programPath), denied};
    }

    const auto exeName = basename(exe);
    if (length > 0) {
        const std::string_view bytes(args, length);
        const auto nul = bytes.find('\0');
        auto arg0 = bytes.substr(0, nul);
        // A flattened argv has only one string. Retain spaces in known paths.
        if ((nul == bytes.npos || nul + 1 == bytes.size()) && arg0 != exe && arg0 != exeName) {
            const auto space = arg0.find_first_of(" \t");
            if (space != arg0.npos && !basename(arg0.substr(0, space)).empty()) {
                arg0 = arg0.substr(0, space);
            }
        }
        if (arg0.starts_with('-')) {
            arg0.remove_prefix(1);
        }
        if (arg0 != "/proc/self/exe"sv && arg0 != "/proc/thread-self/exe"sv) {
            const auto name = basename(arg0);
            const bool complete = arg0.size() < size_t(length) || size_t(length) < CommandLineLimit;
            if (complete && name.starts_with(comm) && name.size() > comm.size()) {
                return {QString::fromUtf8(name.data(), name.size()), std::move(programPath), denied};
            }
        }
    }
    // An unrelated comm may come from PR_SET_NAME or from the kernel for a script.
    const auto name = exeName.starts_with(comm) ? QString::fromUtf8(exeName.data(), exeName.size()) : commText;
    return {name, std::move(programPath), denied};
}

std::optional<quint64> pssKib(int fd, int &error)
{
    char buffer[4096];
    const auto size = ::read(fd, buffer, sizeof(buffer));
    error = size < 0 ? errno : 0;
    if (size <= 0) {
        return std::nullopt;
    }
    std::string_view remaining(buffer, size);
    while (!remaining.empty()) {
        const auto newline = remaining.find('\n');
        auto line = remaining.substr(0, newline);
        if (line.starts_with("Pss:"sv)) {
            line.remove_prefix(4);
            quint64 kib = 0;
            if (parseNumber(takeWord(line), kib) && takeWord(line) == "kB"sv) {
                return kib;
            }
            break;
        }
        remaining.remove_prefix(std::min(remaining.size(), newline) + (newline != remaining.npos));
    }
    return std::nullopt;
}

std::optional<quint64> totalCpuDelta(const std::optional<CpuTicks> &previous, const std::optional<CpuTicks> &current)
{
    if (!previous || !current) {
        return std::nullopt;
    }
    quint64 total = 0;
    for (size_t i = 0; i < current->size(); ++i) {
        if ((*current)[i] < (*previous)[i]) {
            // As in Applications, Linux is allowed to revise iowait.
            if (i == 4) {
                continue;
            }
            return std::nullopt;
        }
        const auto delta = (*current)[i] - (*previous)[i];
        if (delta > std::numeric_limits<quint64>::max() - total) {
            return std::nullopt;
        }
        total += delta;
    }
    return total ? std::optional(total) : std::nullopt;
}

std::optional<quint64> currentBootTicks()
{
    static const auto hz = ::sysconf(_SC_CLK_TCK);
    timespec now{};
    if (hz <= 0 || ::clock_gettime(CLOCK_BOOTTIME, &now) != 0 || now.tv_sec < 0) {
        return std::nullopt;
    }
    return quint64(now.tv_sec) * hz + quint64(now.tv_nsec) * hz / 1000000000;
}

bool isBidiControl(char16_t c)
{
    return c == 0x061c || c == 0x200e || c == 0x200f || (c >= 0x202a && c <= 0x202e)
        || (c >= 0x2066 && c <= 0x206f);
}
}

QString processStatusLabel(char state)
{
    switch (state) {
    case 'R': return QCoreApplication::translate("ProcessStatus", "Running");
    case 'S': return QCoreApplication::translate("ProcessStatus", "Sleeping");
    case 'D': return QCoreApplication::translate("ProcessStatus", "Waiting (disk)");
    case 'T': return QCoreApplication::translate("ProcessStatus", "Stopped");
    case 't': return QCoreApplication::translate("ProcessStatus", "Tracing stop");
    case 'Z': return QCoreApplication::translate("ProcessStatus", "Zombie");
    case 'X':
    case 'x': return QCoreApplication::translate("ProcessStatus", "Dead");
    case 'I': return QCoreApplication::translate("ProcessStatus", "Idle");
    case 'P': return QCoreApplication::translate("ProcessStatus", "Parked");
    default: return QString(QChar::fromLatin1(state));
    }
}

ProcessPaths::ProcessPaths()
    : uid(::getuid()), pageSize(std::max(0L, ::sysconf(_SC_PAGESIZE))), bootTicks(currentBootTicks),
      rollupClock(std::chrono::steady_clock::now), watchClock(std::chrono::steady_clock::now),
      cgroupWatch{::inotify_init1, ::inotify_add_watch, ::read, ::opendir, ::readdir}
{
}

struct ProcessCollector::ScannedProcess {
    uint pid;
    ino_t inode;
    StatSample stat;
};

struct ProcessNames::Ownership {
    enum class CgroupChange { None, Modified, Topology };

    QHash<uint, quint64> identities;
    QHash<uint, QString> owners;
    QHash<QString, MemoryCollector::ProcessApplication> applications;
    Fd watch{-1};
    quint64 reads = 0;
    quint64 rebuilds = 0;
    bool dirty = true;
    bool rebuildWatches;
    std::optional<std::chrono::steady_clock::time_point> lastWatchFailure;
    ProcessNames::Version version;
    ProcessCollector::Changes changes;

    explicit Ownership(bool watchEnabled) : rebuildWatches(watchEnabled) {}

    CgroupChange cgroupsChanged(const ProcessPaths::CgroupWatchOps &ops)
    {
        if (watch.value < 0)
            return CgroupChange::None;
        char events[4096];
        auto change = CgroupChange::None;
        for (;;) {
            const auto count = ops.read(watch.value, events, sizeof(events));
            if (count < 0) {
                if (errno == EINTR)
                    continue;
                if (errno == EAGAIN || errno == EWOULDBLOCK)
                    return change;
                return CgroupChange::Topology;
            }
            if (count == 0 || size_t(count) > sizeof(events))
                return CgroupChange::Topology;
            size_t remaining = size_t(count);
            while (remaining) {
                inotify_event event;
                if (remaining < sizeof(event))
                    return CgroupChange::Topology;
                std::memcpy(&event, events + size_t(count) - remaining, sizeof(event));
                remaining -= sizeof(event);
                if (event.len > remaining || event.mask != IN_MODIFY || event.wd < 0)
                    return CgroupChange::Topology;
                remaining -= event.len;
                change = CgroupChange::Modified;
            }
        }
    }

    bool watchCgroups(const ProcessPaths &paths)
    {
        ++rebuilds;
        watch.reset();
        const auto &ops = paths.cgroupWatch;
        Fd next{ops.init(IN_NONBLOCK | IN_CLOEXEC)};
        if (next.value < 0)
            return false;

        const auto add = [&](const QByteArray &path, uint32_t events) {
            return ops.add(next.value, path.constData(), events) >= 0 ? 0 : errno;
        };
        constexpr uint32_t directoryEvents = IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO | IN_ONLYDIR;
        const QFileInfo slice(paths.appSlice);
        const int parentError = add(QFile::encodeName(slice.absolutePath()), directoryEvents);
        if (parentError)
            return parentError == ENOENT; // No systemd user manager.

        const auto watchTree = [&](const QString &path) {
            auto root = QFile::encodeName(path);
            const int error = add(root, directoryEvents);
            if (error)
                return error == ENOENT;
            return watchGroups(ops, std::move(root), add, directoryEvents);
        };
        // A missing app.slice can come back under the watched parent.
        if (!watchTree(slice.absoluteFilePath()) || (!paths.sessionScope.isEmpty() && !watchTree(paths.sessionScope)))
            return false;
        watch = std::move(next);
        return true;
    }

    static bool watchGroups(const ProcessPaths::CgroupWatchOps &ops, QByteArray root,
                            const auto &add, uint32_t directoryEvents)
    {
        QList<QByteArray> pending;
        pending.append(std::move(root));
        const auto missingOrWatched = [](int error) {
            return error == 0 || error == ENOENT;
        };
        while (!pending.isEmpty()) {
            auto group = pending.takeLast();
            const auto watchFile = [&](QByteArrayView suffix) {
                group.append(suffix);
                const int error = add(group, IN_MODIFY);
                group.chop(suffix.size());
                return missingOrWatched(error);
            };
            if (!watchFile("/cgroup.events") || !watchFile("/cgroup.procs"))
                return false;

            // The directory was watched before it was queued. Linux opendir()
            // opens with O_DIRECTORY and O_CLOEXEC. Keep only one DIR open.
            const auto closeDir = [](DIR *dir) { ::closedir(dir); };
            const std::unique_ptr<DIR, decltype(closeDir)> dir(ops.openDir(group.constData()));
            if (!dir) {
                if (errno == ENOENT)
                    continue;
                return false;
            }
            for (;;) {
                errno = 0;
                const auto *entry = ops.readDir(dir.get());
                if (!entry) {
                    if (!missingOrWatched(errno))
                        return false;
                    break;
                }
                const std::string_view name(entry->d_name);
                if (name == "." || name == "..")
                    continue;
                if (entry->d_type == DT_UNKNOWN) {
                    struct stat info{};
                    if (::fstatat(::dirfd(dir.get()), entry->d_name, &info, AT_SYMLINK_NOFOLLOW) < 0) {
                        if (errno == ENOENT)
                            continue;
                        return false;
                    }
                    if (!S_ISDIR(info.st_mode))
                        continue;
                } else if (entry->d_type != DT_DIR) {
                    continue;
                }
                auto child = group + '/' + entry->d_name;
                const int error = add(child, directoryEvents);
                if (!missingOrWatched(error))
                    return false;
                if (!error)
                    pending.append(std::move(child));
            }
        }
        return true;
    }
};

ProcessCollector::ProcessCollector(ProcessPaths paths) : m_paths(std::move(paths)) {}

ProcessCollector::~ProcessCollector() = default;

ProcessCpuCapture ProcessCollector::captureCpu(std::optional<CpuTicks> system) const
{
    return {system, m_paths.bootTicks ? m_paths.bootTicks() : std::nullopt};
}

void ProcessCollector::assignSweepHalves()
{
    double measuredNanoseconds = 0, measuredPages = 0;
    for (const auto &process : std::as_const(m_sweepWeights)) {
        if (process.nanoseconds > 0 && process.rssPages > 0) {
            measuredNanoseconds += process.nanoseconds;
            measuredPages += double(process.rssPages);
        }
    }
    // Put RSS and timed reads on the same scale. Until there are timings,
    // compare the unmeasured processes by RSS alone.
    const double nsPerPage = measuredPages > 0 ? measuredNanoseconds / measuredPages : 1;
    for (auto &process : m_sweepWeights) {
        if (process.nanoseconds == 0) {
            process.nanoseconds = double(process.rssPages) * nsPerPage;
        }
    }
    std::ranges::sort(m_sweepWeights, [](const SweepWeight &a, const SweepWeight &b) {
        return a.nanoseconds == b.nanoseconds ? a.pid < b.pid : a.nanoseconds > b.nanoseconds;
    });

    double even = 0, odd = 0;
    for (const auto &process : std::as_const(m_sweepWeights)) {
        auto &cache = m_cache[process.pid];
        if (even <= odd) {
            cache.sweepHalf = Sweep::Even;
            even += process.nanoseconds;
        } else {
            cache.sweepHalf = Sweep::Odd;
            odd += process.nanoseconds;
        }
    }
}

std::optional<QList<ProcessRow>> ProcessCollector::sample(const ProcessCpuCapture &cpu, Sweep sweep, CpuUpdate update,
                                                          std::stop_token stop)
{
    if (stop.stop_requested() || (sweep != Sweep::Full && sweep != Sweep::Cached && sweep != m_nextHalf)) {
        return std::nullopt;
    }
    const auto closeDirectory = [](DIR *value) { ::closedir(value); };
    const std::unique_ptr<DIR, decltype(closeDirectory)> root(::opendir(m_paths.root.constData()), closeDirectory);
    if (!root) {
        return std::nullopt;
    }
    const int fd = ::dirfd(root.get());
    QList<ScannedProcess> scanned;
    scanned.reserve(m_cache.size());
    for (;;) {
        if (stop.stop_requested()) {
            return std::nullopt;
        }
        errno = 0;
        const auto entry = ::readdir(root.get());
        if (!entry) {
            if (errno) {
                return std::nullopt;
            }
            break;
        }
        const std::string_view name(entry->d_name);
        uint pid = 0;
        if (name.empty() || name.front() == '0' || !parseNumber(name, pid)) {
            continue;
        }
        struct stat info{};
        if (::fstatat(fd, entry->d_name, &info, AT_SYMLINK_NOFOLLOW) != 0 || !S_ISDIR(info.st_mode)
            || info.st_uid != m_paths.uid) {
            continue;
        }
        const Fd directory{::openat(fd, entry->d_name, DirectoryFlags)};
        ino_t inode = 0;
        if (!ownsDirectory(directory.value, m_paths.uid, &inode)) {
            continue;
        }
        if (const auto stat = readStat(directory.value)) {
            scanned.append({pid, inode, *stat});
        }
        Progress::made();
    }

    if (sweep == Sweep::Full || sweep == Sweep::Even) {
        // Prepare the first plan's storage on a full sweep. Subsequent cycles
        // reuse it, growing only when the inventory outgrows its capacity.
        m_sweepWeights.reserve(scanned.size());
    }
    if (sweep == Sweep::Even) {
        m_sweepWeights.clear();
        for (const auto &process : std::as_const(scanned)) {
            const auto cached = m_cache.constFind(process.pid);
            if (!terminalProcess(process.stat.state) && cached != m_cache.cend() && cached->seen
                && cached->startTime == process.stat.startTime) {
                m_sweepWeights.append(SweepWeight{process.pid, process.stat.rssPages,
                                                  double(cached->rollupTime.count())});
            }
        }
        assignSweepHalves();
    }

    // Consecutive completions share a clock boundary. Seed once at the first
    // read per tick; later intervals include the intervening row bookkeeping.
    std::optional<std::chrono::steady_clock::time_point> lastRollup;
    const auto total = update == CpuUpdate::Regular ? totalCpuDelta(m_previousCpu.system, cpu.system) : std::nullopt;
    const auto sampleNumber = ++m_sampleNumber;
    std::optional<bool> rollupUnavailable;
    QList<ProcessRow> rows;
    rows.reserve(scanned.size());
    for (auto &process : scanned) {
        if (stop.stop_requested()) {
            return std::nullopt;
        }
        auto &stat = process.stat;
        char pidName[std::numeric_limits<uint>::digits10 + 2];
        const auto end = std::to_chars(pidName, pidName + sizeof(pidName) - 1, process.pid).ptr;
        *end = '\0';
        const Fd directory{::openat(fd, pidName, DirectoryFlags)};
        ino_t inode = 0;
        if (!ownsDirectory(directory.value, m_paths.uid, &inode) || inode != process.inode) {
            continue;
        }

        auto &cache = m_cache[process.pid];
        const bool sameProcess = cache.seen && cache.startTime == stat.startTime;
        if (!sameProcess) {
            cache = {};
            cache.startTime = stat.startTime;
        }
        bool isTerminal = terminalProcess(stat.state);
        bool refreshName = !sameProcess || cache.nameHash != stat.nameHash || cache.terminal != isTerminal;
        const bool fresh = !cache.memoryAttempted || sweep == Sweep::Full || cache.sweepHalf == sweep;
        std::chrono::nanoseconds rollupTime{};
        int error = ESRCH;
        std::optional<quint64> pss;
        if (!isTerminal) {
            // Cached ticks still open the file to check access. Only fresh ticks read it.
            const Fd rollup{::openat(directory.value, "smaps_rollup", O_RDONLY | O_CLOEXEC)};
            error = rollup.value < 0 ? errno : 0;
            if (rollup.value >= 0) {
                if (fresh) {
                    if (!lastRollup) {
                        lastRollup = m_paths.rollupClock();
                    }
                    // The kernel takes the lock of the process for this. One that maps a
                    // file on a dead drive can hold it (#753).
                    Progress::about("memory", pidName);
                    pss = pssKib(rollup.value, error);
                    const auto finished = m_paths.rollupClock();
                    rollupTime = std::chrono::duration_cast<std::chrono::nanoseconds>(finished - *lastRollup);
                    lastRollup = finished;
                } else {
                    pss = cache.pss;
                }
            }
        }
        // The next read can wait as well. What the cache says stays true.
        if (stop.stop_requested())
            return std::nullopt;
        ProcessName resolved;
        if (refreshName) {
            resolved = readName(directory.value, stat);
        }
        if (fresh || refreshName || error == ENOENT) {
            // Use the original PID directory for the recheck. Once it goes away,
            // it cannot redirect these reads to a reused PID.
            const auto verify = readStat<true>(directory.value);
            if (!verify || verify->startTime != stat.startTime || verify->nameHash != stat.nameHash
                || !ownsDirectory(directory.value, m_paths.uid)) {
                continue;
            }
            if (terminalProcess(verify->state)) {
                stat.state = verify->state;
                if (!isTerminal) {
                    isTerminal = true;
                    refreshName = true;
                    resolved = readName(directory.value, stat);
                }
                error = ESRCH;
                pss.reset();
            }
        }

        ProcessMemory memory;
        if (error == ENOENT) {
            // A missing file on this PID normally means exit. A kernel without
            // rollup lacks it on self as well, even though self/stat still works.
            if (!rollupUnavailable) {
                const bool missing = ::faccessat(fd, "self/smaps_rollup", F_OK, 0) != 0 && errno == ENOENT;
                rollupUnavailable = missing && ::faccessat(fd, "self/stat", F_OK, 0) == 0;
            }
            if (!*rollupUnavailable) {
                continue;
            }
            memory = {ProcessMemorySource::Rss, ProcessMemoryReason::RollupUnavailable};
        } else if (error == ESRCH) {
            memory.reason = ProcessMemoryReason::NoAddressSpace;
        } else if (error == EACCES || error == EPERM) {
            memory = {ProcessMemorySource::Rss, ProcessMemoryReason::AccessDenied};
        } else if (pss) {
            memory = {ProcessMemorySource::Pss, ProcessMemoryReason::None, *pss};
        } else if (!error && !fresh) {
            memory.reason = ProcessMemoryReason::AwaitingSweep;
        }
        if (memory.source == ProcessMemorySource::Rss) {
            const auto pageSize = m_paths.pageSize;
            if (pageSize == 0 || stat.rssPages > std::numeric_limits<quint64>::max() / pageSize) {
                memory = {};
            } else {
                memory.kib = stat.rssPages * pageSize / 1024;
            }
        }

        Progress::made();
        cache.pss = pss;
        if (pss && rollupTime.count() > 0) {
            cache.rollupTime = rollupTime;
        }
        cache.memoryAttempted = true;
        if (refreshName) {
            // Counted right away, because the cache changes even if this sample
            // is stopped. The owner depends on the program, not on the name.
            m_changes.programs += sameProcess && !isTerminal && !cache.terminal && cache.programPath != resolved.path;
            m_changes.names += sameProcess && (cache.nameHash != stat.nameHash || cache.denied != resolved.denied);
            cache.denied = resolved.denied;
            cache.nameHash = stat.nameHash;
            cache.terminal = isTerminal;
            cache.name = std::move(resolved.name);
            cache.programPath = std::move(resolved.path);
        }
        cache.seen = sampleNumber;

        std::optional<double> percent;
        if (!isTerminal && error != ESRCH) {
            if (update == CpuUpdate::Keep) {
                percent = cache.cpuPercent;
            } else if (total) {
                std::optional<quint64> ticks;
                if (cache.cpuTicks) {
                    if (stat.ticks >= *cache.cpuTicks) {
                        ticks = stat.ticks - *cache.cpuTicks;
                    }
                } else if (m_previousCpu.bootTicks && cpu.bootTicks && stat.startTime > *m_previousCpu.bootTicks
                           && stat.startTime <= *cpu.bootTicks) {
                    ticks = stat.ticks;
                }
                if (ticks) {
                    percent = std::min(100.0, 100.0 * double(*ticks) / double(*total));
                }
            }
        }
        rows.append(ProcessRow{{process.pid, stat.startTime}, cache.name, cache.programPath, stat.state,
                               stat.threads, percent, memory, {}});
    }
    if (stop.stop_requested()) {
        return std::nullopt;
    }
    if (update != CpuUpdate::Keep) {
        // Commit the CPU baselines only after the complete, uncancelled sample.
        for (const auto &process : std::as_const(scanned)) {
            auto cached = m_cache.find(process.pid);
            if (cached != m_cache.end() && cached->seen == sampleNumber) {
                cached->cpuTicks = terminalProcess(process.stat.state) ? std::nullopt : std::optional(process.stat.ticks);
            }
        }
        for (const auto &row : std::as_const(rows)) {
            m_cache[row.identity.pid].cpuPercent = row.cpuPercent;
        }
        m_previousCpu = cpu;
    }
    m_cache.removeIf([sampleNumber](auto entry) { return entry.value().seen != sampleNumber; });
    if (sweep != Sweep::Cached)
        m_nextHalf = sweep == Sweep::Even ? Sweep::Odd : Sweep::Even;
    m_scanned.swap(scanned);
    return rows;
}

void ProcessCollector::forget()
{
    m_cache.clear();
    m_scanned.clear();
    m_previousCpu = {};
    m_nextHalf = Sweep::Even;
    // Nobody can tell any more whether a process runs the same program as before,
    // so its app has to be found again (#759).
    ++m_changes.programs;
    ++m_changes.names;
}

std::optional<OwnerCapture> ProcessCollector::ownerCapture(std::stop_token stop) const
{
    const Fd root{::open(m_paths.root.constData(), DirectoryFlags)};
    if (root.value < 0)
        return std::nullopt;
    OwnerCapture result;
    result.processes.reserve(m_scanned.size());
    for (const auto &source : m_scanned) {
        if (stop.stop_requested())
            return std::nullopt;
        const auto cached = m_cache.constFind(source.pid);
        // Only those that got a row.
        if (cached == m_cache.cend() || cached->startTime != source.stat.startTime)
            continue;
        QByteArray nameSpace;
        if (!cached->terminal && !cached->programPath.isEmpty()) {
            // Match the directory captured by the walk before and after
            // reading the link. No process file is opened for attribution.
            char path[std::numeric_limits<uint>::digits10 + sizeof("/ns/mnt") + 1];
            const auto end = std::to_chars(path, path + sizeof(path), source.pid).ptr;
            *end = '\0';
            struct stat info{};
            const auto stillOwned = [&] {
                return ::fstatat(root.value, path, &info, AT_SYMLINK_NOFOLLOW) == 0
                    && info.st_ino == source.inode && info.st_uid == m_paths.uid;
            };
            if (stillOwned()) {
                std::memcpy(end, "/ns/mnt", sizeof("/ns/mnt"));
                nameSpace = mountNamespaceAt(root.value, path);
                *end = '\0';
                if (!stillOwned())
                    nameSpace.clear();
            }
        }
        result.processes.append({source.pid, source.stat.parent, source.stat.startTime, source.stat.nameHash,
                                 cached->programPath, cached->terminal, nameSpace, cached->denied});
        Progress::made();
    }
    result.hostMount = mountNamespaceAt(root.value, "self/ns/mnt");
    return result;
}

ProcessNames::ProcessNames(ProcessPaths paths) : m_paths(std::move(paths)), m_sessionKnown(!m_paths.sessionScope.isEmpty())
{
    static_assert(!std::is_copy_constructible_v<Ownership>);
    static_assert(!std::is_copy_assignable_v<Ownership>);
}

ProcessNames::~ProcessNames() = default;

quint64 ProcessNames::ownershipReads() const
{
    return m_ownership ? m_ownership->reads : 0;
}

quint64 ProcessNames::watchRebuilds() const
{
    return m_ownership ? m_ownership->rebuilds : 0;
}

void ProcessNames::apply(QList<ProcessRow> &rows, ProcessCollector::Changes changes, const Source &source, bool again)
{
    if (!m_ownership)
        m_ownership = std::make_unique<Ownership>(!m_paths.appSlice.isEmpty());
    auto &ownership = *m_ownership;
    if (!m_sessionKnown && source.session) {
        if (auto folder = source.session()) {
            m_sessionKnown = true;
            m_paths.sessionScope = std::move(*folder);
            if (!m_paths.sessionScope.isEmpty()) {
                ownership.dirty = true;
                ownership.rebuildWatches |= !m_paths.appSlice.isEmpty();
            }
        }
    }
    const auto version = source.version();
    const auto change = ownership.cgroupsChanged(m_paths.cgroupWatch);
    const bool unhealthy = ownership.lastWatchFailure.has_value();
    std::chrono::steady_clock::time_point now;
    ownership.rebuildWatches |= change == Ownership::CgroupChange::Topology || (again && !m_paths.appSlice.isEmpty());
    if (unhealthy) {
        now = m_paths.watchClock();
        ownership.rebuildWatches = again
            || (now >= *ownership.lastWatchFailure && now - *ownership.lastWatchFailure >= 30s);
    }
    const bool programs = changes.programs != ownership.changes.programs
        || (!m_paths.sessionScope.isEmpty() && changes.names != ownership.changes.names);
    ownership.dirty |= programs || again || !version || version != ownership.version || ownership.rebuildWatches || unhealthy
        || change != Ownership::CgroupChange::None
        || rows.size() != ownership.identities.size()
        || std::ranges::any_of(std::as_const(rows), [&](const ProcessRow &row) {
            const auto it = ownership.identities.constFind(row.identity.pid);
            return it == ownership.identities.cend() || *it != row.identity.startTime;
        });
    // It stays out of date until there is an answer.
    if (!version)
        return;
    if (ownership.dirty) {
        if (ownership.rebuildWatches) {
            ownership.rebuildWatches = false;
            if (ownership.watchCgroups(m_paths))
                ownership.lastWatchFailure.reset();
            else
                ownership.lastWatchFailure = unhealthy ? now : m_paths.watchClock();
        }
        ++ownership.reads;
        auto processes = source.processes();
        auto owners = processes ? source.owners(std::move(*processes)) : std::nullopt;
        if (!owners)
            return;
        ownership.owners = std::move(owners->apps);
        ownership.applications = std::move(owners->names);
        ownership.version = owners->version;
        ownership.changes = changes;
        ownership.identities.clear();
        ownership.identities.reserve(rows.size());
        for (const auto &row : std::as_const(rows))
            ownership.identities.insert(row.identity.pid, row.identity.startTime);
        ownership.dirty = false;
    }
    for (auto &row : rows) {
        row.appId = ownership.owners.value(row.identity.pid);
        if (const auto app = ownership.applications.constFind(row.appId); app != ownership.applications.cend()) {
            row.appName = app->name;
            row.appIcon = app->icon;
        }
    }
}

bool terminalProcess(char state)
{
    return state == 'Z' || state == 'X' || state == 'x';
}

std::optional<ProcessControlStat> readProcessControlStat(int directory)
{
    ProcessControlStat control{};
    if (!readStat<true, true>(directory, &control))
        return std::nullopt;
    return control;
}

std::optional<QByteArray> processCommandFingerprint(int directory)
{
    char buffer[CommandLineLimit];
    const auto size = readCommandBytes(directory, buffer);
    if (size < 0)
        return std::nullopt;
    return QCryptographicHash::hash(QByteArrayView(buffer, size), QCryptographicHash::Sha256);
}

namespace
{
// How many bytes at the end begin a UTF-8 character that isn't complete. Bytes
// that can't begin one don't count, they are shown as wrong (#687).
int cutCharacter(QByteArrayView text)
{
    for (int count = 1; count <= 3 && count <= text.size(); ++count) {
        const auto lead = uchar(text[text.size() - count]);
        if ((lead & 0xc0) == 0x80)
            continue;
        const int length = lead >= 0xc2 && lead <= 0xdf ? 2 : lead >= 0xe0 && lead <= 0xef ? 3
            : lead >= 0xf0 && lead <= 0xf4 ? 4 : 0;
        if (count >= length)
            return 0;
        // Too long a form, a surrogate or beyond Unicode.
        const auto second = count > 1 ? uchar(text[text.size() - count + 1]) : uchar(0);
        if (count > 1 && ((lead == 0xe0 && second < 0xa0) || (lead == 0xed && second > 0x9f)
                          || (lead == 0xf0 && second < 0x90) || (lead == 0xf4 && second > 0x8f)))
            return 0;
        return count;
    }
    return 0;
}

bool commandLineMatches(int directory, uint uid, ProcessIdentity identity)
{
    if (!ownsDirectory(directory, uid))
        return false;
    const auto stat = readStat<true>(directory);
    return stat && stat->startTime == identity.startTime && !terminalProcess(stat->state);
}
}

bool ProcessCollector::commandLineAvailable(const QByteArray &root, uint uid, ProcessIdentity identity)
{
    if (identity.pid == 0)
        return false;
    const Fd proc{::open(root.constData(), DirectoryFlags)};
    const Fd directory{::openat(proc.value, QByteArray::number(identity.pid).constData(), DirectoryFlags)};
    if (!commandLineMatches(directory.value, uid, identity))
        return false;
    const Fd file{::openat(directory.value, "cmdline", O_RDONLY | O_CLOEXEC)};
    return file.value >= 0;
}

std::optional<QString> ProcessCollector::readCommandLine(ProcessIdentity identity) const
{
    return readCommandLine(m_paths.root, m_paths.uid, identity);
}

std::optional<QString> ProcessCollector::readCommandLine(const QByteArray &root, uint uid, ProcessIdentity identity)
{
    if (identity.pid == 0)
        return std::nullopt;
    const Fd proc{::open(root.constData(), DirectoryFlags)};
    const Fd directory{::openat(proc.value, QByteArray::number(identity.pid).constData(), DirectoryFlags)};
    if (!commandLineMatches(directory.value, uid, identity))
        return std::nullopt;

    char buffer[CommandLineLimit];
    auto size = readCommandBytes(directory.value, buffer);
    if (size < 0 || !commandLineMatches(directory.value, uid, identity))
        return std::nullopt;

    const bool hitBound = size == ssize_t(sizeof(buffer));
    if (hitBound)
        size -= cutCharacter({buffer, size});
    while (size && buffer[size - 1] == '\0') {
        --size;
    }
    const auto decoded = QString::fromUtf8(buffer, size);
    QString text;
    text.reserve(decoded.size() + 1);
    for (const auto c : decoded) {
        if (c.isNull())
            text += u' ';
        else if (c.category() != QChar::Other_Control && !isBidiControl(c.unicode()))
            text += c;
    }
    if (hitBound)
        text += u'\u2026';
    return text;
}
}
