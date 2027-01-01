// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "processes/procdata.h"
#include "barrier.h"
#include "namedprocesses.h"
#include "processes/procreader.h"
#include "data/detached_p.h"
#include "data/samplefile_p.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QScopedValueRollback>
#include <QTemporaryDir>
#include <QtTest>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <functional>
#include <future>
#include <limits>
#include <optional>
#include <string_view>
#include <sys/stat.h>
#include <sys/inotify.h>
#include <unistd.h>
#include <utility>

using namespace About;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{
using Sweep = ProcessCollector::Sweep;
using CpuUpdate = ProcessCollector::CpuUpdate;

struct Access {
    QHash<QByteArray, uint> owners;
    QSet<QByteArray> missingDirectories;
    QHash<QByteArray, int> failures;
    QHash<QByteArray, int> opens, reads;
    QHash<QByteArray, qint64> rollupCosts;
    std::chrono::nanoseconds rollupTime{};
    int clockReads = 0;
    QHash<int, QByteArray> files;
    int exeReads = 0;
    int attributionLinks = 0;
    int readError = 0;
    int commandReadBytes = 0;
    std::function<void()> afterPss;
};

Access *accessLog = nullptr;
int *closeCount = nullptr;

QByteArray relativeFile(int directory, const char *name)
{
    char path[64], target[4096];
    snprintf(path, sizeof(path), "/proc/self/fd/%d", directory);
    const auto length = ::readlink(path, target, sizeof(target));
    if (length < 0) {
        return name;
    }
    const QByteArray dir(target, length);
    return dir.last(dir.size() - dir.lastIndexOf('/') - 1) + '/' + name;
}

struct Fixture {
    QTemporaryDir dir;
    Access access;
    quint64 boot = 100;
    ProcessPaths paths;

    Fixture()
    {
        paths.root = QFile::encodeName(dir.path());
        paths.pageSize = 4096;
        paths.bootTicks = [this] { return boot; };
        paths.rollupClock = [this] {
            ++access.clockReads;
            return std::chrono::steady_clock::time_point(access.rollupTime);
        };
        accessLog = &access;
    }

    ~Fixture() { accessLog = nullptr; }

    void write(const QString &path, const QByteArray &bytes)
    {
        QFile out(dir.filePath(path));
        QVERIFY(QDir().mkpath(QFileInfo(out).absolutePath()));
        QVERIFY(out.open(QIODevice::WriteOnly));
        QCOMPARE(out.write(bytes), bytes.size());
    }

    void stat(uint pid, char state = 'S', quint64 start = 10, int user = 4, int system = 2,
              const QByteArray &comm = "fixture", quint64 flags = 0, quint64 rssPages = 16, quint64 stack = 0)
    {
        QHash<int, QByteArray> fields{{4, "1"}, {9, QByteArray::number(flags)},
                                    {14, QByteArray::number(user)}, {15, QByteArray::number(system)},
                                    {16, "4000"}, {17, "5000"}, {20, "3"},
                                    {22, QByteArray::number(start)}, {24, QByteArray::number(rssPages)},
                                    {28, QByteArray::number(stack)}};
        QByteArray line = QByteArray::number(pid) + " (" + comm + ") " + state;
        for (int field = 4; field <= (stack ? 28 : 24); ++field) {
            line += ' ' + fields.value(field, "0");
        }
        write(u"%1/stat"_s.arg(pid), line + '\n');
    }

    void pss(uint pid, int kib)
    {
        write(u"%1/smaps_rollup"_s.arg(pid), "Rss: 110 kB\nPss_Dirty: 1 kB\nPss: "
              + QByteArray::number(kib) + " kB\n");
    }

    void process(uint pid, char state = 'S', const QByteArray &comm = "fixture")
    {
        stat(pid, state, 10, 4, 2, comm);
        pss(pid, 21);
    }

    void exe(uint pid, const char *target)
    {
        const auto link = QFile::encodeName(dir.filePath(u"%1/exe"_s.arg(pid)));
        QCOMPARE(::symlink(target, link.constData()), 0);
    }

    void command(uint pid, const QByteArray &text)
    {
        write(u"%1/cmdline"_s.arg(pid), text);
    }
};

struct CgroupFixture : Fixture {
    const QString parent = u"sys/fs/cgroup/user.slice/user-%1.slice/user@%1.service"_s.arg(paths.uid);
    const QString slice = parent + u"/app.slice"_s;
    const QString editor = slice + u"/app-editor-123.scope"_s;
    const QString viewer = slice + u"/app-viewer-123.scope"_s;

    CgroupFixture()
    {
        paths.appSlice = dir.filePath(slice);
        write(u"data/applications/editor.desktop"_s,
              "[Desktop Entry]\nType=Application\nName=Editor\nExec=/fixture/editor\n");
        write(u"data/applications/viewer.desktop"_s,
              "[Desktop Entry]\nType=Application\nName=Viewer\nExec=/fixture/viewer\n");
    }

    SystemPaths system() const
    {
        return {dir.path(), {dir.filePath(u"data"_s)}, {}, paths.uid, {}};
    }

    void group(const QString &path, const QByteArray &pids)
    {
        write(path + u"/cgroup.events"_s, pids.isEmpty() ? "populated 0\n" : "populated 1\n");
        write(path + u"/cgroup.procs"_s, pids);
    }
};

struct WatchProbe {
    enum class Read { Normal, Overflow, Error, Eof };
    static inline WatchProbe *active = nullptr;
    int initError = 0;
    QByteArray addFailure, openFailure;
    int addError = ENOSPC, openError = EACCES, dirReadError = 0;
    Read nextRead = Read::Normal;
    QList<QByteArray> batches;
    int readCalls = 0;
    bool interruptRead = false;
    std::chrono::steady_clock::time_point now{};
    int clockCalls = 0;
    int lastFd = -1;
    int successfulAdds = 0;
    bool watchedBeforeOpen = true, directoryFlags = true;
    QSet<QByteArray> watchedDirectories, openedDirectories;

    explicit WatchProbe(ProcessPaths &paths)
    {
        active = this;
        paths.cgroupWatch = {init, add, read, openDir, readDir};
        paths.watchClock = [this] {
            ++clockCalls;
            return now;
        };
    }

    ~WatchProbe() { active = nullptr; }

    static int init(int flags)
    {
        active->successfulAdds = 0;
        active->watchedDirectories.clear();
        if (active->initError) {
            errno = active->initError;
            return -1;
        }
        return active->lastFd = ::inotify_init1(flags);
    }

    static int add(int fd, const char *path, uint32_t mask)
    {
        if (active->addFailure == path) {
            errno = active->addError;
            return -1;
        }
        const int wd = ::inotify_add_watch(fd, path, mask);
        if (wd >= 0) {
            ++active->successfulAdds;
            if (mask & IN_ONLYDIR)
                active->watchedDirectories.insert(path);
        }
        return wd;
    }

    static ssize_t read(int fd, void *buffer, size_t size)
    {
        ++active->readCalls;
        if (std::exchange(active->interruptRead, false)) {
            errno = EINTR;
            return -1;
        }
        if (!active->batches.isEmpty()) {
            const auto bytes = active->batches.takeFirst();
            if (size_t(bytes.size()) <= size)
                std::memcpy(buffer, bytes.constData(), bytes.size());
            return bytes.size();
        }
        switch (std::exchange(active->nextRead, Read::Normal)) {
        case Read::Overflow: {
            const inotify_event overflow{-1, IN_Q_OVERFLOW, 0, 0};
            std::memcpy(buffer, &overflow, sizeof(overflow));
            return sizeof(overflow);
        }
        case Read::Error:
            errno = EIO;
            return -1;
        case Read::Eof:
            return 0;
        case Read::Normal:
            return ::read(fd, buffer, size);
        }
        return -1;
    }

    static DIR *openDir(const char *path)
    {
        active->watchedBeforeOpen &= active->watchedDirectories.contains(path);
        active->openedDirectories.insert(path);
        if (active->openFailure == path) {
            errno = active->openError;
            return nullptr;
        }
        auto *dir = ::opendir(path);
        if (dir) {
            const int fd = ::dirfd(dir);
            active->directoryFlags &= (::fcntl(fd, F_GETFD) & FD_CLOEXEC) && (::fcntl(fd, F_GETFL) & O_DIRECTORY);
        }
        return dir;
    }

    static dirent *readDir(DIR *dir)
    {
        if (active->dirReadError) {
            errno = active->dirReadError;
            return nullptr;
        }
        return ::readdir(dir);
    }
};

QByteArray watchEvent(uint32_t mask, int wd = 1, uint32_t len = 0)
{
    const inotify_event event{wd, mask, 0, len};
    return QByteArray(reinterpret_cast<const char *>(&event), sizeof(event));
}

QPair<int, int> inotifyCounts()
{
    QPair<int, int> counts{};
    for (const auto &fd : QDir(u"/proc/self/fd"_s).entryList(QDir::AllEntries | QDir::System | QDir::NoDotAndDotDot)) {
        char name[64];
        const auto path = "/proc/self/fd/" + fd.toLatin1();
        const auto length = ::readlink(path.constData(), name, sizeof(name));
        if (length <= 0 || std::string_view(name, length) != "anon_inode:inotify")
            continue;
        ++counts.first;
        QFile info(u"/proc/self/fdinfo/"_s + fd);
        if (info.open(QIODevice::ReadOnly))
            counts.second += info.readAll().count("inotify wd:");
    }
    return counts;
}

ProcessRow row(const std::optional<QList<ProcessRow>> &rows, uint pid)
{
    if (rows) {
        const auto found = std::ranges::find_if(*rows, [pid](const ProcessRow &item) {
            return item.identity.pid == pid;
        });
        if (found != rows->end()) {
            return *found;
        }
    }
    return {};
}

constexpr auto systemCpu(quint64 ticks, quint64 iowait = 0)
{
    return CpuTicks{ticks, 0, 0, 0, iowait, 0, 0, 0};
}
}

extern "C" int __real_openat(int, const char *, int, ...);
extern "C" int __wrap_openat(int directory, const char *name, int flags, ...)
{
    if (!accessLog) {
        return __real_openat(directory, name, flags);
    }
    if (flags & O_DIRECTORY) {
        const int fd = __real_openat(directory, name, flags);
        if (fd >= 0 && accessLog->owners.contains(name)) {
            accessLog->files.insert(fd, name);
        }
        return fd;
    }
    const auto file = relativeFile(directory, name);
    ++accessLog->opens[file];
    if (const int error = accessLog->failures.value(file)) {
        errno = error;
        return -1;
    }
    const int fd = __real_openat(directory, name, flags);
    if (fd >= 0) {
        accessLog->files.insert(fd, file);
    }
    return fd;
}

extern "C" int __real_fstatat(int, const char *, struct stat *, int);
extern "C" int __wrap_fstatat(int fd, const char *name, struct stat *info, int flags)
{
    if (accessLog && accessLog->missingDirectories.contains(name)) {
        errno = ENOENT;
        return -1;
    }
    const int result = __real_fstatat(fd, name, info, flags);
    if (result == 0 && accessLog && accessLog->owners.contains(name)) {
        info->st_uid = accessLog->owners.value(name);
    }
    return result;
}

extern "C" int __real_fstat(int, struct stat *);
extern "C" int __wrap_fstat(int fd, struct stat *info)
{
    const int result = __real_fstat(fd, info);
    if (result == 0 && accessLog && S_ISDIR(info->st_mode)) {
        const auto name = accessLog->files.value(fd);
        if (accessLog->owners.contains(name)) {
            info->st_uid = accessLog->owners.value(name);
        }
    }
    return result;
}

extern "C" int __real_close(int);
extern "C" int __wrap_close(int fd)
{
    if (closeCount) {
        ++*closeCount;
    }
    if (accessLog) {
        accessLog->files.remove(fd);
    }
    return __real_close(fd);
}

extern "C" ssize_t __real_read(int, void *, size_t);
extern "C" ssize_t __wrap_read(int fd, void *buffer, size_t length)
{
    if (!accessLog || !accessLog->files.contains(fd)) {
        return __real_read(fd, buffer, length);
    }
    const auto file = accessLog->files.value(fd);
    ++accessLog->reads[file];
    if (file.endsWith("/cmdline")) {
        accessLog->commandReadBytes = length;
    }
    if (file.endsWith("/smaps_rollup")) {
        accessLog->rollupTime += std::chrono::nanoseconds(accessLog->rollupCosts.value(file, 1000));
        if (accessLog->readError) {
            errno = accessLog->readError;
            return -1;
        }
        auto callback = std::exchange(accessLog->afterPss, {});
        const auto size = __real_read(fd, buffer, length);
        if (callback) {
            callback();
        }
        return size;
    }
    return __real_read(fd, buffer, length);
}

extern "C" ssize_t __real_readlink(const char *name, char *target, size_t size);
extern "C" ssize_t __wrap_readlink(const char *name, char *target, size_t size)
{
    const QByteArrayView path(name);
    if (accessLog && (path.endsWith("/exe") || path.endsWith("/ns/mnt")))
        ++accessLog->attributionLinks;
    return __real_readlink(name, target, size);
}

extern "C" ssize_t __real_readlinkat(int, const char *, char *, size_t);
extern "C" ssize_t __wrap_readlinkat(int fd, const char *name, char *target, size_t size)
{
    if (accessLog && std::string_view(name) == "exe") {
        ++accessLog->exeReads;
        if (const int error = accessLog->failures.value(relativeFile(fd, name))) {
            errno = error;
            return -1;
        }
    }
    return __real_readlinkat(fd, name, target, size);
}

class ProcessDataTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void fdOwnership_data()
    {
        QTest::addColumn<QByteArray>("operation");
        QTest::newRow("moved-from") << QByteArray("moved-from");
        QTest::newRow("move-assign") << QByteArray("move-assign");
        QTest::newRow("self-move") << QByteArray("self-move");
        QTest::newRow("self-reset") << QByteArray("self-reset");
        QTest::newRow("invalid") << QByteArray("invalid");
    }

    void fdOwnership()
    {
        using Detail::Fd;
        QFETCH(QByteArray, operation);
        int closes = 0;
        const QScopedValueRollback countCloses(closeCount, &closes);
        if (operation == "invalid") {
            {
                Fd empty{-1};
                empty.reset();
            }
            QCOMPARE(closes, 0);
            return;
        }

        int ends[2];
        QCOMPARE(::pipe2(ends, O_CLOEXEC), 0);
        Fd writer{ends[1]};
        if (operation == "moved-from") {
            std::optional<Fd> reader;
            {
                Fd source{ends[0]};
                reader.emplace(std::move(source));
            }
            QCOMPARE(closes, 0);
            QCOMPARE(reader->value, ends[0]);
            QCOMPARE(::fcntl(ends[0], F_GETFD), FD_CLOEXEC);
            return;
        }
        if (operation == "move-assign") {
            {
                Fd source{ends[0]};
                writer = std::move(source);
                QCOMPARE(closes, 1);
                QCOMPARE(::fcntl(ends[1], F_GETFD), -1);
                QCOMPARE(errno, EBADF);
            }
            QCOMPARE(closes, 1);
            QCOMPARE(writer.value, ends[0]);
            QCOMPARE(::fcntl(ends[0], F_GETFD), FD_CLOEXEC);
            return;
        }

        Fd reader{ends[0]};
        if (operation == "self-move") {
            auto &sameReader = reader;
            reader = std::move(sameReader);
        } else {
            reader.reset(reader.value);
        }
        QCOMPARE(closes, 0);
        QCOMPARE(reader.value, ends[0]);
        QCOMPARE(::fcntl(ends[0], F_GETFD), FD_CLOEXEC);
    }

    void ownerAndVisibility()
    {
        Fixture f;
        for (const uint pid : {1, 10, 11, 12, 13, 14, 15, 16, 17}) {
            f.process(pid);
        }
        // Synthetic ownership models another user and a setuid-root program.
        f.paths.uid = 1000;
        for (const auto name : {"1", "10", "11", "12", "13", "14", "15", "16", "17"}) {
            f.access.owners.insert(name, 1000);
        }
        f.access.owners["10"] = 2000;
        f.access.owners["11"] = 0;
        f.stat(12, 'I', 10, 0, 0, "fixture", 0x80200000);
        f.stat(1, 'S', 10, 4, 2, "fixture", 0x80000000);
        f.access.failures["13/smaps_rollup"] = EACCES; // setgid, unchanged effective UID
        f.access.failures["14/smaps_rollup"] = EPERM; // capability-raised, same owner
        f.access.failures["15/stat"] = EPERM; // hidepid=1
        f.access.missingDirectories.insert("16"); // hidepid=2/4
        f.access.failures["17/stat"] = ENOENT; // disappears after directory enumeration

        ProcessCollector collector(f.paths);
        const auto rows = collector.sample({}, Sweep::Full);
        QVERIFY(rows);
        QCOMPARE(rows->size(), 3);
        QCOMPARE(row(rows, 1).threads, 3);
        QCOMPARE(row(rows, 1).memory.kib, 21);
        for (const uint pid : {13, 14}) {
            QCOMPARE(row(rows, pid).memory.source, ProcessMemorySource::Rss);
            QCOMPARE(row(rows, pid).memory.kib, 64);
        }
        for (const auto name : {"10/stat", "11/stat", "16/stat", "12/cmdline", "15/smaps_rollup"}) {
            QCOMPARE(f.access.opens.value(name), 0);
        }
    }

    void states_data()
    {
        QTest::addColumn<char>("state");
        QTest::addColumn<QString>("label");
        QTest::newRow("running") << 'R' << u"Running"_s;
        QTest::newRow("sleeping") << 'S' << u"Sleeping"_s;
        QTest::newRow("disk") << 'D' << u"Waiting (disk)"_s;
        QTest::newRow("stopped") << 'T' << u"Stopped"_s;
        QTest::newRow("tracing-stop") << 't' << u"Tracing stop"_s;
        QTest::newRow("zombie") << 'Z' << u"Zombie"_s;
        QTest::newRow("dead-upper") << 'X' << u"Dead"_s;
        QTest::newRow("dead-lower") << 'x' << u"Dead"_s;
        QTest::newRow("idle") << 'I' << u"Idle"_s;
        QTest::newRow("parked") << 'P' << u"Parked"_s;
        QTest::newRow("legacy-w") << 'W' << u"W"_s;
        QTest::newRow("legacy-k") << 'K' << u"K"_s;
        QTest::newRow("unknown") << 'V' << u"V"_s;
    }

    void states()
    {
        QFETCH(char, state);
        QFETCH(QString, label);
        Fixture f;
        f.process(2);
        ProcessCollector collector(f.paths);
        QVERIFY(collector.sample(collector.captureCpu(systemCpu(100)), Sweep::Full, CpuUpdate::Seed));
        f.stat(2, state, 10, 9, 4);
        f.boot = 102;
        const auto rows = collector.sample(collector.captureCpu(systemCpu(200)), Sweep::Even);
        const auto result = row(rows, 2);
        QCOMPARE(result.state, state);
        QCOMPARE(processStatusLabel(result.state), label);
        if (state == 'Z' || state == 'X' || state == 'x') {
            QCOMPARE(result.memory.source, ProcessMemorySource::Hidden);
            QCOMPARE(result.memory.reason, ProcessMemoryReason::NoAddressSpace);
            QVERIFY(!result.cpuPercent);
        } else {
            QCOMPARE(result.cpuPercent, 7);
        }
    }

    void memoryErrors_data()
    {
        QTest::addColumn<int>("locked");
        QTest::newRow("one") << 1;
        QTest::newRow("several") << 2;
        QTest::newRow("all") << 4;
    }

    void memoryErrors()
    {
        QFETCH(int, locked);
        Fixture f;
        for (int pid = 2; pid < 6; ++pid) {
            f.process(pid);
            if (pid - 2 < locked) {
                f.access.failures[QByteArray::number(pid) + "/smaps_rollup"] = (pid & 1) ? EPERM : EACCES;
            }
        }
        f.process(7);
        f.process(9, 'Z');
        f.access.failures["7/smaps_rollup"] = ENOENT;
        f.access.failures["9/smaps_rollup"] = EACCES;
        ProcessCollector collector(f.paths);
        const auto rows = collector.sample({}, Sweep::Full);
        QVERIFY(rows);
        QCOMPARE(rows->size(), 5);
        QCOMPARE(row(rows, 9).memory.reason, ProcessMemoryReason::NoAddressSpace);
        QCOMPARE(row(rows, 9).memory.source, ProcessMemorySource::Hidden);
        QCOMPARE(std::ranges::count_if(*rows, [](const ProcessRow &r) {
            return r.memory.source == ProcessMemorySource::Rss && r.memory.reason == ProcessMemoryReason::AccessDenied;
        }), locked);
    }

    void rollupReadErrorsAndOldKernel()
    {
        Fixture f;
        f.process(2);
        ProcessCollector collector(f.paths);
        f.access.readError = ESRCH;
        auto rows = collector.sample({}, Sweep::Full);
        QCOMPARE(row(rows, 2).memory.source, ProcessMemorySource::Hidden);
        QCOMPARE(row(rows, 2).memory.reason, ProcessMemoryReason::NoAddressSpace);

        f.access.readError = EIO;
        rows = collector.sample({}, Sweep::Full);
        QCOMPARE(row(rows, 2).memory.reason, ProcessMemoryReason::ReadFailed);

        f.access.readError = 0;
        f.write(u"self/stat"_s, {});
        QVERIFY(QFile::remove(f.dir.filePath(u"2/smaps_rollup"_s)));
        rows = collector.sample({}, Sweep::Full);
        QCOMPARE(row(rows, 2).memory.reason, ProcessMemoryReason::RollupUnavailable);
        QCOMPARE(row(rows, 2).memory.source, ProcessMemorySource::Rss);
        QCOMPARE(row(rows, 2).memory.kib, 64);
    }

    void exitAndReuseDuringPss()
    {
        Fixture f;
        f.process(2);
        ProcessCollector collector(f.paths);
        f.access.afterPss = [&] { f.stat(2, 'S', 15); };
        auto rows = collector.sample({}, Sweep::Full);
        QVERIFY(rows && rows->isEmpty());
        f.pss(2, 35);
        rows = collector.sample({}, Sweep::Even);
        QCOMPARE(row(rows, 2).identity.startTime, 15);
        QCOMPARE(row(rows, 2).memory.kib, 35);
        f.access.afterPss = [&] { f.stat(2, 'Z', 15); };
        rows = collector.sample({}, Sweep::Full);
        QCOMPARE(row(rows, 2).state, 'Z');
        QCOMPARE(row(rows, 2).memory.source, ProcessMemorySource::Hidden);
        QVERIFY(!row(rows, 2).cpuPercent);
        f.stat(2, 'S', 15);
        f.access.afterPss = [&] { QVERIFY(QDir(f.dir.filePath(u"2"_s)).removeRecursively()); };
        rows = collector.sample({}, Sweep::Full);
        QVERIFY(rows && rows->isEmpty());
    }

    void staggering()
    {
        Fixture f;
        f.process(2);
        f.process(3);
        f.command(2, "/fixture/fixture\0"_ba);
        f.exe(2, "/fixture/fixture");
        ProcessCollector collector(f.paths);
        const auto tick = [&](Sweep sweep) {
            f.access.opens.clear();
            f.access.reads.clear();
            f.access.exeReads = 0;
            return collector.sample({}, sweep);
        };
        QVERIFY(tick(Sweep::Full));
        QCOMPARE(f.access.reads.value("2/smaps_rollup"), 1);
        QCOMPARE(f.access.reads.value("3/smaps_rollup"), 1);
        QCOMPARE(f.access.exeReads, 2);
        f.pss(2, 22);
        f.pss(3, 33);
        auto rows = tick(Sweep::Even);
        QCOMPARE(row(rows, 2).memory.kib, 22);
        QCOMPARE(row(rows, 3).memory.kib, 21);
        QCOMPARE(f.access.opens.value("3/smaps_rollup"), 1);
        QCOMPARE(f.access.reads.value("3/smaps_rollup"), 0);
        QCOMPARE(f.access.opens.value("3/stat"), 1);
        QCOMPARE(f.access.opens.value("2/stat"), 2);
        QCOMPARE(f.access.exeReads, 0);
        QCOMPARE(f.access.opens.value("2/cmdline"), 0);
        QCOMPARE(f.access.opens.value("3/cmdline"), 0);

        f.process(4);
        f.access.failures["2/smaps_rollup"] = EPERM;
        rows = tick(Sweep::Odd);
        QCOMPARE(f.access.reads.value("2/smaps_rollup"), 0);
        QCOMPARE(f.access.opens.value("2/smaps_rollup"), 1);
        QCOMPARE(row(rows, 2).memory.source, ProcessMemorySource::Rss);
        QCOMPARE(row(rows, 3).memory.kib, 33);
        QCOMPARE(row(rows, 4).memory.kib, 21);
        QCOMPARE(f.access.reads.value("3/smaps_rollup"), 1);
        QCOMPARE(f.access.reads.value("4/smaps_rollup"), 1);

        // Keep the denial through the next designated refresh, then unlock
        // on its cached tick. An open alone cannot publish the old PSS.
        QVERIFY(tick(Sweep::Even));
        f.access.failures.clear();
        rows = tick(Sweep::Odd);
        QCOMPARE(row(rows, 2).memory.reason, ProcessMemoryReason::AwaitingSweep);
        QCOMPARE(f.access.reads.value("2/smaps_rollup"), 0);
        rows = tick(Sweep::Full);
        QCOMPARE(row(rows, 2).memory.source, ProcessMemorySource::Pss);
        QCOMPARE(f.access.reads.value("2/smaps_rollup"), 1);
        QCOMPARE(f.access.reads.value("3/smaps_rollup"), 1);
        QCOMPARE(f.access.reads.value("4/smaps_rollup"), 1);
        QCOMPARE(f.access.opens.value("2/statm"), 0);
    }

    void balancesCostAndReadsOncePerCycle()
    {
        Fixture f;
        const QHash<uint, qint64> costs{{2, 6}, {3, 90}, {4, 6}, {5, 80}, {6, 6}, {7, 20}};
        for (auto it = costs.cbegin(); it != costs.cend(); ++it) {
            f.process(it.key());
            f.access.rollupCosts[QByteArray::number(it.key()) + "/smaps_rollup"] = it.value() * 1000000;
        }
        ProcessCollector collector(f.paths);
        QVERIFY(collector.sample({}, Sweep::Full));
        for (int cycle = 0; cycle < 3; ++cycle) {
            f.access.reads.clear();
            f.access.clockReads = 0;
            const auto start = f.access.rollupTime;
            QVERIFY(collector.sample({}, Sweep::Even));
            const auto middle = f.access.rollupTime;
            QVERIFY(collector.sample({}, Sweep::Odd));
            const auto end = f.access.rollupTime;
            // Parity gives 18 and 190 ms. Greedy placement gives 102 and 106 ms.
            const auto spread = qAbs(((middle - start) - (end - middle)).count());
            QVERIFY2(spread <= 4000000, qPrintable(QString::number(spread) + u" ns spread"_s));
            for (const auto pid : costs.keys()) {
                QCOMPARE(f.access.reads.value(QByteArray::number(pid) + "/smaps_rollup"), 1);
            }
            QCOMPARE(f.access.clockReads, costs.size() + 2);
        }
    }

    void balancesUnmeasuredByRss()
    {
        Fixture f;
        f.process(2);
        f.process(3);
        f.stat(3, 'S', 10, 4, 2, "fixture", 0, 256);
        f.access.failures["3/smaps_rollup"] = EACCES;
        ProcessCollector collector(f.paths);
        QVERIFY(collector.sample({}, Sweep::Full));
        f.access.failures.clear();
        f.access.reads.clear();
        QVERIFY(collector.sample({}, Sweep::Even));
        QCOMPARE(f.access.reads.value("3/smaps_rollup"), 1);
        QCOMPARE(f.access.reads.value("2/smaps_rollup"), 0);
        QVERIFY(collector.sample({}, Sweep::Odd));
        QCOMPARE(f.access.reads.value("3/smaps_rollup"), 1);
        QCOMPARE(f.access.reads.value("2/smaps_rollup"), 1);
    }

    void cycleMembershipAndFullRestart()
    {
        Fixture f;
        f.process(2);
        f.process(3);
        f.process(4);
        f.access.rollupCosts["2/smaps_rollup"] = 8000;
        ProcessCollector collector(f.paths);
        QVERIFY(collector.sample({}, Sweep::Full));

        f.process(5);
        f.access.rollupCosts["5/smaps_rollup"] = 10000;
        f.access.reads.clear();
        QVERIFY(collector.sample({}, Sweep::Even));
        QCOMPARE(f.access.reads.value("5/smaps_rollup"), 1);
        QCOMPARE(f.access.reads.value("4/smaps_rollup"), 0);
        QVERIFY(QDir(f.dir.filePath(u"4"_s)).removeRecursively());
        f.process(6);
        const auto second = collector.sample({}, Sweep::Odd);
        QVERIFY(second);
        QCOMPARE(second->size(), 4);
        QCOMPARE(f.access.reads.value("4/smaps_rollup"), 0);
        QCOMPARE(f.access.reads.value("5/smaps_rollup"), 1);
        QCOMPARE(f.access.reads.value("6/smaps_rollup"), 1);

        f.access.reads.clear();
        QVERIFY(collector.sample({}, Sweep::Even));
        QCOMPARE(f.access.reads.value("5/smaps_rollup"), 1);
        QCOMPARE(f.access.reads.value("2/smaps_rollup"), 0);

        f.access.rollupCosts["2/smaps_rollup"] = 20000;
        f.access.reads.clear();
        QVERIFY(collector.sample({}, Sweep::Full));
        for (const uint pid : {2, 3, 5, 6}) {
            QCOMPARE(f.access.reads.value(QByteArray::number(pid) + "/smaps_rollup"), 1);
        }
        f.access.reads.clear();
        QVERIFY(!collector.sample({}, Sweep::Odd));
        QVERIFY(f.access.reads.isEmpty());
        QVERIFY(collector.sample({}, Sweep::Even));
        QCOMPARE(f.access.reads.value("2/smaps_rollup"), 1);
        QCOMPARE(f.access.reads.value("5/smaps_rollup"), 0);
        QVERIFY(collector.sample({}, Sweep::Odd));
        QCOMPARE(f.access.reads.value("5/smaps_rollup"), 1);
        QCOMPARE(f.access.reads.value("2/smaps_rollup"), 1);
    }

    void cpuIntervals()
    {
        Fixture f;
        f.process(2);
        f.process(3);
        ProcessCollector collector(f.paths);
        auto rows = collector.sample(collector.captureCpu(systemCpu(100, 10)), Sweep::Full, CpuUpdate::Seed);
        QVERIFY(!row(rows, 2).cpuPercent);
        f.boot = 110;
        f.stat(2, 'R', 10, 10, 6);
        f.stat(3, 'R', 105, 20, 1); // Reused PID, born in the interval.
        f.process(4);
        f.stat(4, 'R', 90, 60); // New to the walk, already alive at the seed.
        f.process(5);
        f.stat(5, 'R', 110, 101, 0);
        rows = collector.sample(collector.captureCpu(systemCpu(200, 9)), Sweep::Even);
        QCOMPARE(row(rows, 2).cpuPercent, 10);
        QCOMPARE(row(rows, 3).cpuPercent, 21);
        QVERIFY(!row(rows, 4).cpuPercent);
        QCOMPARE(row(rows, 5).cpuPercent, 100);
        f.stat(2, 'R', 10, 20, 6);
        rows = collector.sample(collector.captureCpu(systemCpu(250)), Sweep::Full, CpuUpdate::Keep);
        QCOMPARE(row(rows, 2).cpuPercent, 10);
        f.boot = 120;
        f.stat(2, 'R', 10, 30, 6);
        f.stat(3, 'R', 105, 1, 1); // Process counter rollback.
        rows = collector.sample(collector.captureCpu(systemCpu(300)), Sweep::Even);
        QCOMPARE(row(rows, 2).cpuPercent, 20);
        QVERIFY(!row(rows, 3).cpuPercent);
        rows = collector.sample(collector.captureCpu(systemCpu(299)), Sweep::Odd);
        QVERIFY(!row(rows, 2).cpuPercent);
        rows = collector.sample(collector.captureCpu(systemCpu(400)), Sweep::Full, CpuUpdate::Seed);
        QVERIFY(!row(rows, 2).cpuPercent);
    }

    void names_data()
    {
        QTest::addColumn<QByteArray>("comm");
        QTest::addColumn<QByteArray>("exe");
        QTest::addColumn<QByteArray>("argv");
        QTest::addColumn<QByteArray>("expected");
        QTest::newRow("extended") << "application-lon"_ba << "/fixture/wrapper"_ba
            << "/fixture/application-long-name\0--synthetic\0"_ba << "application-long-name"_ba;
        QTest::newRow("deleted") << "application-lon"_ba << "/fixture/application-long-name (deleted)"_ba
            << "fixture\0"_ba << "application-long-name"_ba;
        QTest::newRow("self-exe") << "application-lon"_ba << "/fixture/application-long-name"_ba
            << "/proc/self/exe\0--synthetic\0"_ba << "application-long-name"_ba;
        QTest::newRow("login") << "fixture-shell-l"_ba << QByteArray()
            << "-fixture-shell-long\0"_ba << "fixture-shell-long"_ba;
        QTest::newRow("flattened") << "application-lon"_ba << QByteArray()
            << "/fixture/application-long-name --synthetic /another/path\0"_ba << "application-long-name"_ba;
        QTest::newRow("space-in-path") << "fixture with sp"_ba << "/fixture/fixture with spaces"_ba
            << "/fixture/fixture with spaces\0"_ba << "fixture with spaces"_ba;
        QTest::newRow("custom-comm") << "(synthetic)"_ba << "/fixture/launcher"_ba
            << "/fixture/launcher\0"_ba << "(synthetic)"_ba;
        QTest::newRow("script") << "fixture.sh"_ba << "/fixture/interpreter"_ba
            << "/fixture/interpreter\0--flag\0/fixture/fixture.sh\0"_ba << "fixture.sh"_ba;
        QTest::newRow("locked") << "application-lon"_ba << QByteArray()
            << "/fixture/application-long-name\0"_ba << "application-long-name"_ba;
        QTest::newRow("empty") << "fixture"_ba << "/fixture/application-long-name"_ba
            << QByteArray() << "fixture"_ba;
        QTest::newRow("stat-delimiter") << "a) b\n("_ba << "/fixture/launcher"_ba
            << "fixture\0"_ba << "a) b\n("_ba;
    }

    void names()
    {
        QFETCH(QByteArray, comm);
        QFETCH(QByteArray, exe);
        QFETCH(QByteArray, argv);
        QFETCH(QByteArray, expected);
        Fixture f;
        f.process(2, 'S', comm);
        if (!exe.isEmpty()) {
            f.exe(2, exe.constData());
        } else if (QByteArray(QTest::currentDataTag()) == "locked") {
            f.access.failures["2/smaps_rollup"] = EACCES;
            f.access.failures["2/exe"] = EACCES;
        }
        f.command(2, argv);
        ProcessCollector collector(f.paths);
        const auto rows = collector.sample({}, Sweep::Full);
        const auto item = row(rows, 2);
        QVERIFY(item.name == QString::fromUtf8(expected));
        const auto path = exe.endsWith(" (deleted)") ? exe.chopped(10) : exe;
        QVERIFY(item.programPath == QString::fromUtf8(path));
    }

    void execNameCache()
    {
        Fixture f;
        f.process(2, 'S', "first");
        f.exe(2, "/fixture/first");
        f.command(2, "first\0"_ba);
        ProcessCollector collector(f.paths);
        auto rows = collector.sample({}, Sweep::Full);
        QVERIFY(row(rows, 2).name == u"first"_s);
        QVERIFY(collector.sample({}, Sweep::Even));
        f.stat(2, 'S', 10, 4, 2, "second");
        QVERIFY(QFile::remove(f.dir.filePath(u"2/exe"_s)));
        f.exe(2, "/fixture/second");
        f.command(2, "second\0"_ba);
        rows = collector.sample({}, Sweep::Odd);
        QCOMPARE(row(rows, 2).identity.startTime, 10);
        QVERIFY(row(rows, 2).name == u"second"_s);
        QVERIFY(row(rows, 2).programPath == u"/fixture/second"_s);
        f.stat(2, 'Z', 10, 4, 2, "second");
        rows = collector.sample({}, Sweep::Even);
        QVERIFY(row(rows, 2).name == u"second"_s);
        QVERIFY(row(rows, 2).programPath.isEmpty());
    }

    void commandLineReader()
    {
        Fixture f;
        f.process(2);
        ProcessCollector collector(f.paths);
        const ProcessIdentity selected{2, 10};
        QVERIFY(!collector.readCommandLine(selected));
        f.command(2, u"made-up\0word\u061c\u200e\u200f\u202e\u2067\u2069\u206d\n\t\u007f\u0085"_s.toUtf8() + '\xff' + '\0');
        auto text = collector.readCommandLine(selected);
        const auto clean = u"made-up word\ufffd"_s;
        QVERIFY(text && *text == clean);
        f.command(2, QByteArray(9000, 'q'));
        f.access.reads.clear();
        text = collector.readCommandLine(selected);
        // All that was read, and a mark that there may be more (#683).
        QVERIFY(text && *text == u"q"_s.repeated(4096) + u'\u2026');
        QCOMPARE(f.access.commandReadBytes, 4096);
        QCOMPARE(f.access.reads.value("2/cmdline"), 1);

        const auto glyph = u"\U0001f42d"_s;
        f.command(2, glyph.repeated(1023).toUtf8());
        text = collector.readCommandLine(selected);
        QVERIFY(text && *text == glyph.repeated(1023));
        f.command(2, glyph.repeated(1025).toUtf8());
        text = collector.readCommandLine(selected);
        QVERIFY(text && *text == glyph.repeated(1024) + u'\u2026');
        f.command(2, QByteArray(4095, 'q'));
        text = collector.readCommandLine(selected);
        QVERIFY(text && *text == u"q"_s.repeated(4095));
        // The limit can fall inside a character of two, three or four bytes.
        for (const auto &letter : {u"\u00e9"_s, u"\u20ac"_s, glyph}) {
            const auto bytes = letter.toUtf8();
            for (qsizetype kept = 1; kept < bytes.size(); ++kept) {
                f.command(2, QByteArray(4096 - kept, 'q') + bytes + "tail");
                text = collector.readCommandLine(selected);
                QVERIFY(text && *text == u"q"_s.repeated(4096 - kept) + u'\u2026');
            }
        }
        // Half a character that the process itself wrote still shows.
        f.command(2, "word\xf0\x9f");
        text = collector.readCommandLine(selected);
        QVERIFY(text && text->startsWith(u"word\ufffd"_s) && !text->endsWith(u'\u2026'));
        // At the limit, too, if it isn't the limit that cut it (#687): the argument
        // ends there, or no character starts with these bytes.
        for (const auto &[tail, shown] : std::initializer_list<std::pair<QByteArray, int>>{
                 {"\xc3\0"_ba, 1}, {"\xf0\x9f\0\0"_ba, 2}, {"\xe2\0"_ba, 1}, {"\xff"_ba, 1}, {"\xc1"_ba, 1},
                 {"\xf0\x80"_ba, 2}, {"\xe0\x80"_ba, 2}, {"\xed\xa0"_ba, 2}, {"\xf4\x90"_ba, 2}, {"\xf5"_ba, 1}}) {
            const auto whole = 4096 - tail.size();
            f.command(2, QByteArray(whole, 'q') + tail + "tail");
            text = collector.readCommandLine(selected);
            QVERIFY(text && text->startsWith(u"q"_s.repeated(whole) + u'\ufffd') && text->endsWith(u"\ufffd\u2026"_s));
            QVERIFY(text->size() > whole + 1 && text->size() <= whole + shown + 1);
        }
        // Terminators at the limit are cut off, removed characters don't hide the mark.
        f.command(2, QByteArray(4090, 'q') + QByteArray(20, '\0'));
        text = collector.readCommandLine(selected);
        QVERIFY(text && *text == u"q"_s.repeated(4090) + u'\u2026');
        f.command(2, QByteArray(9000, '\n'));
        text = collector.readCommandLine(selected);
        QVERIFY(text && *text == u"\u2026"_s);
        f.access.failures["2/cmdline"] = EACCES;
        QVERIFY(!collector.readCommandLine(selected));
        f.access.failures.clear();
        f.stat(2, 'S', 11);
        QVERIFY(!collector.readCommandLine(selected));
    }

    void owningApplication()
    {
        Fixture f;
        const auto root = f.dir.path();
        const SystemPaths appPaths{root, {root + u"/data"_s}, {}, f.paths.uid, {}};
        QVERIFY(QFile::link(root, f.dir.filePath(u"proc"_s)));
        f.write(u"data/applications/editor.desktop"_s,
                "[Desktop Entry]\nType=Application\nName=Editor\nExec=/fixture/editor\n");
        f.process(2, 'S', "editor");
        f.exe(2, "/fixture/editor");
        f.process(3);
        f.write(u"sys/fs/cgroup/user.slice/user-%1.slice/user@%1.service/app.slice/app-unknown-2.scope/cgroup.procs"_s
                    .arg(f.paths.uid), "2\n3\n");
        MemoryCollector apps(appPaths);
        NamedProcesses collector(f.paths);
        auto rows = collector.sample({}, Sweep::Full, CpuUpdate::Seed, &apps);
        QCOMPARE(row(rows, 2).appId, u"editor"_s);
        QVERIFY(row(rows, 3).appId.isEmpty());
        QVERIFY(collector.sample({}, Sweep::Even, CpuUpdate::Regular, &apps));
        f.access.opens.clear();
        f.access.exeReads = 0;
        rows = collector.sample({}, Sweep::Odd, CpuUpdate::Regular, &apps);
        QCOMPARE(row(rows, 2).appId, u"editor"_s);
        QCOMPARE(f.access.opens.value("2/stat"), 1);
        QCOMPARE(f.access.exeReads, 0);
    }

    void stuckProcess_data()
    {
        QTest::addColumn<QByteArray>("what");
        QTest::addColumn<QByteArray>("path");
        QTest::newRow("memory") << "memory"_ba << "3"_ba;
        QTest::newRow("command") << "command"_ba << QByteArray();
    }

    // One process waits for a drive, and with it whoever looks at it (#753).
    void stuckProcess()
    {
        QFETCH(QByteArray, what);
        QFETCH(QByteArray, path);
        Fixture f;
        f.process(2);
        f.process(3);
        for (uint pid : {2, 3})
            f.write(u"%1/cmdline"_s.arg(pid), "fixture\0"_ba);
        ProcessReader reader(f.paths);
        std::stop_source page, caller;
        const auto wait = [&] { return ProcessReader::Wait{Limits::now() + Limits::values.whole, caller.get_token(), page.get_token()}; };
        const auto seed = [&] { return reader.sample(wait(), reader.captureCpu(systemCpu(100)), Sweep::Full, CpuUpdate::Seed); };
        const auto moved = [&](std::chrono::milliseconds by) {
            moveClock(by);
            reader.reader().clockMoved();
        };
        const auto first = seed();
        QVERIFY(!first.stalled);
        QCOMPARE(first.sample->rows.size(), 2);
        QCOMPARE(reader.ownerCapture(wait())->processes.size(), 2);
        f.stat(3, 'S', 11); // Another process with that number, so everything of it is read.
        {
            Barrier barrier(what, path);
            auto answer = std::async(std::launch::async, seed);
            QVERIFY(barrier.reached());
            moved(2100ms);
            QCOMPARE(answer.wait_for(5s), std::future_status::ready);
            QVERIFY(answer.get().stalled);
            QVERIFY(seed().stalled && !reader.ownerCapture(wait()));
            // It comes back, and what it read then is remembered. The check meets it again (#754).
            const int visits = barrier.visits();
            barrier.open();
            QTest::qWait(20);
            barrier.close();
            QVERIFY(seed().stalled);
            QVERIFY(barrier.reached());
            QVERIFY(barrier.visits() > visits);
            moved(2100ms);
            QVERIFY(!reader.reader().available());
            QCOMPARE(reader.reader().stalls(), 2u);
            barrier.open();
            QTest::qWait(20);
            QVERIFY(seed().stalled);
            QTest::qWait(20);
            QVERIFY(!reader.reader().available()); // After a check that stalled comes a pause.
            moved(31s);
            QVERIFY(seed().stalled);
            QVERIFY(QTest::qWaitFor([&] { return reader.reader().available(); }, 5000));
        }
        // New baselines, so no value covers the wait.
        const auto back = seed();
        QCOMPARE(back.sample->rows.size(), 2);
        QVERIFY(!row(back.sample->rows, 2).cpuPercent);
        // Any of them can run another program by now (#759).
        QVERIFY(back.sample->changes.programs > first.sample->changes.programs);
        f.stat(2, 'S', 10, 14, 2);
        const auto next = reader.sample(wait(), reader.captureCpu(systemCpu(200)), Sweep::Even, CpuUpdate::Regular);
        QCOMPARE(row(next.sample->rows, 2).cpuPercent, 10.);
        // A page switch doesn't wait for anything.
        Barrier barrier("memory", "2");
        auto answer = std::async(std::launch::async, seed);
        QVERIFY(barrier.reached());
        caller.request_stop();
        QCOMPARE(answer.wait_for(5s), std::future_status::ready);
        QVERIFY(answer.get().stalled && reader.reader().available());
        reader.close();
        barrier.open();
        QVERIFY(Detached::finished(5s)); // It uses the fixture.
    }

    // The page is left while the check reads the first process. Neither its command
    // nor another process is read after that (#763).
    void leaveDuringCheck()
    {
        Fixture f;
        for (uint pid : {2, 3}) {
            f.process(pid);
            f.write(u"%1/cmdline"_s.arg(pid), "fixture\0"_ba);
        }
        ProcessReader reader(f.paths);
        std::stop_source page;
        const auto sample = [&] {
            return reader.sample({Limits::now() + Limits::values.whole, {}, page.get_token()}, {}, Sweep::Full, CpuUpdate::Seed);
        };
        {
            Barrier barrier("memory");
            auto answer = std::async(std::launch::async, sample);
            QVERIFY(barrier.reached());
            moveClock(2100ms);
            reader.reader().clockMoved();
            QVERIFY(answer.get().stalled);
            barrier.open();
            QTest::qWait(20);
        }
        {
            Barrier barrier({}); // Every read.
            QVERIFY(sample().stalled);
            QVERIFY(barrier.reached());
            page.request_stop();
            const int visits = barrier.visits();
            barrier.open();
            QTest::qWait(30);
            QCOMPARE(barrier.visits(), visits);
        }
        page = std::stop_source();
        QVERIFY(sample().stalled);
        QVERIFY(QTest::qWaitFor([&] { return reader.reader().available(); }, 5000));
        reader.close();
        QVERIFY(Detached::finished(5s));
    }

    // A list of apps that can't be read costs the names, never the rows (#756).
    void rowsWithoutNames()
    {
        Fixture f;
        f.process(2);
        ProcessCollector processes(f.paths);
        ProcessNames names(f.paths);
        std::optional<ProcessNames::Version> version;
        bool answers = false;
        int asked = 0;
        const ProcessNames::Source source{
            [&] { return version; }, [] { return std::optional<QString>(QString()); }, [&] { return processes.ownerCapture(); },
            [&](const OwnerCapture &) -> std::optional<ProcessNames::Owners> {
                ++asked;
                return answers ? std::optional(ProcessNames::Owners{{{2, u"editor"_s}}, {{u"editor"_s, {u"Editor"_s, {}}}}, *version}) : std::nullopt;
            }};
        const auto update = [&] {
            auto rows = processes.sample({}, Sweep::Cached, CpuUpdate::Keep);
            names.apply(*rows, processes.changes(), source);
            return rows->front().appName;
        };
        QCOMPARE(update(), QString());
        QCOMPARE(asked, 0);
        version = {1, 1};
        QCOMPARE(update(), QString());
        answers = true;
        QCOMPARE(update(), u"Editor"_s); // Asked again, although nothing has changed.
        QCOMPARE(update(), u"Editor"_s);
        QCOMPARE(asked, 2);
        version.reset();
        QCOMPARE(update(), QString());
        version = {1, 1};
        QCOMPARE(update(), u"Editor"_s);
        QCOMPARE(asked, 3);
        // A stall that has come and gone, with the same list (#748).
        version = {1, 2};
        QCOMPARE(update(), u"Editor"_s);
        QCOMPARE(asked, 4);
    }

    void capturedAttributionReadsNoProcessFiles()
    {
        Fixture f;
        const auto root = f.dir.path();
        const SystemPaths paths{root, {root + u"/data"_s}, {}, f.paths.uid, {}};
        QVERIFY(QFile::link(root, f.dir.filePath(u"proc"_s)));
        const auto slice = u"sys/fs/cgroup/user.slice/user-%1.slice/user@%1.service/app.slice"_s.arg(f.paths.uid);
        f.write(slice + u"/app-editor-123.scope/cgroup.procs"_s, "21\n");
        f.write(u"data/applications/editor.desktop"_s,
                "[Desktop Entry]\nType=Application\nName=Editor\nExec=/fixture/editor\n");
        f.write(u"data/applications/foreign.desktop"_s,
                "[Desktop Entry]\nType=Application\nName=Foreign\nIcon=foreign-icon\nExec=/fixture/foreign\n");
        f.process(21);
        f.exe(21, "/fixture/foreign");
        f.write(u"21/cgroup"_s, "");
        f.write(u"21/status"_s, "");
        const int monitor = ::inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
        QVERIFY(monitor >= 0);
        const auto close = qScopeGuard([&] { ::close(monitor); });
        for (const auto &name : {u"21"_s, u"21/stat"_s, u"21/smaps_rollup"_s, u"21/cgroup"_s, u"21/status"_s}) {
            QVERIFY(::inotify_add_watch(monitor, QFile::encodeName(f.dir.filePath(name)).constData(), IN_OPEN) >= 0);
        }
        const QByteArray hostMount = "mnt:[42]";
        const QList<MemoryCollector::OwnerProcess> capture{
            {21, 1, 10, 0, u"/fixture/foreign"_s, false, hostMount},
        };
        MemoryCollector apps(paths);
        QHash<QString, MemoryCollector::ProcessApplication> metadata;
        QCOMPARE(apps.readProcessOwners({}, &capture, &hostMount, &metadata).value(21), u"foreign"_s);
        QCOMPARE(metadata.value(u"foreign"_s).name, u"Foreign"_s);
        QCOMPARE(metadata.value(u"foreign"_s).icon, u"foreign-icon"_s);
        QCOMPARE(f.access.attributionLinks, 0);
        char events[4096];
        QCOMPARE(::read(monitor, events, sizeof(events)), -1);
        QCOMPARE(errno, EAGAIN);
        QFile control(f.dir.filePath(u"21/stat"_s));
        QVERIFY(control.open(QIODevice::ReadOnly));
        QVERIFY(::read(monitor, events, sizeof(events)) > 0);
    }

    void commandApps()
    {
        CgroupFixture f;
        auto paths = f.system();
        paths.sessionScope = u"/user.slice/user-%1.slice/session-7.scope"_s.arg(paths.uid);
        QVERIFY(QFile::link(f.dir.path(), f.dir.filePath(u"proc"_s)));
        f.group(f.slice, "");
        f.group(u"sys/fs/cgroup"_s + paths.sessionScope, "21\n22\n23\n24\n25\n");
        f.write(u"self/mountinfo"_s, "11 1 0:1 / / rw - ext4 /dev/a rw\n");
        const auto tool = QFile::encodeName(f.dir.filePath(u"tool"_s));
        const auto bundle = QFile::encodeName(f.dir.filePath(u"heroic.asar"_s));
        for (auto app : {"vault", "tool", "heroic"}) {
            const auto id = QString::fromLatin1(app);
            f.write(u"data/applications/"_s + id + u".desktop"_s, "[Desktop Entry]\nType=Application\nName=App\nExec="
                    + QFile::encodeName(f.dir.filePath(id)) + '\n');
        }
        f.write(u"vault"_s, "program");
        f.write(u"tool"_s, "#!/bin/python3\n");
        f.write(u"heroic.asar"_s, "data");
        f.write(u"heroic"_s, "#!/bin/sh\nexec electron43 " + bundle + " \"$@\"\n");
        for (int pid : {21, 22}) {
            f.process(pid, 'S', "vault");
            f.command(pid, QFile::encodeName(f.dir.filePath(u"vault"_s)) + '\0');
            f.write(u"%1/comm"_s.arg(pid), "vault\n");
        }
        f.access.failures["21/exe"] = EACCES;
        f.process(23);
        f.exe(23, "/bin/python3");
        f.command(23, "python3\0"_ba + tool + '\0');
        f.process(24);
        f.exe(24, "/usr/lib/electron43/electron");
        f.command(24, "/usr/lib/electron43/electron "_ba + bundle + '\0');
        f.process(25);
        f.exe(25, "/usr/lib/electron43/electron");
        f.command(25, "/usr/lib/electron43/electron --type=renderer "_ba + bundle + '\0');
        MemoryCollector apps(paths);
        f.paths.sessionScope = apps.sessionDirectory();
        NamedProcesses collector(f.paths);
        const auto tick = [&] { return collector.sample({}, Sweep::Cached, CpuUpdate::Keep, &apps); };
        const auto initial = tick();
        QCOMPARE(row(initial, 21).appId, u"vault"_s);
        QVERIFY(row(initial, 22).appId.isEmpty());
        QCOMPARE(row(initial, 23).appId, u"tool"_s);
        QCOMPARE(row(initial, 24).appId, u"heroic"_s);
        QVERIFY(row(initial, 25).appId.isEmpty());
        f.write(u"tool"_s, "#!/bin/perl\n");
        QVERIFY(row(tick(), 23).appId.isEmpty());
        f.write(u"tool"_s, "#!/bin/python3\n");
        QCOMPARE(row(tick(), 23).appId, u"tool"_s);
        f.stat(23, 'S', 10, 4, 2, "fixture", 0, 16, 12345);
        f.command(23, "python3\0/other\0"_ba);
        QVERIFY(row(tick(), 23).appId.isEmpty());
    }

    void sessionMoves()
    {
        CgroupFixture f;
        auto paths = f.system();
        paths.sessionScope = u"/user.slice/user-%1.slice/session-7.scope"_s.arg(paths.uid);
        const auto session = u"sys/fs/cgroup"_s + paths.sessionScope;
        QVERIFY(QFile::link(f.dir.path(), f.dir.filePath(u"proc"_s)));
        f.group(f.slice, "");
        f.group(f.viewer, "22\n");
        f.group(session, "23\n");
        f.group(session + u"/child"_s, "");
        f.process(22);
        f.process(23);
        MemoryCollector apps(paths);
        f.paths.sessionScope = apps.sessionDirectory();
        NamedProcesses collector(f.paths);
        const auto tick = [&] { return collector.sample({}, Sweep::Cached, CpuUpdate::Keep, &apps); };
        QVERIFY(tick());
        f.process(21);
        f.exe(21, "/fixture/worker");
        f.group(f.viewer, "21\n22\n");
        f.process(24);
        f.exe(24, "/fixture/editor");
        f.group(session, "23\n24\n");
        QCOMPARE(row(tick(), 24).appId, u"editor"_s);
        QCOMPARE(apps.readProcessOwners().value(24), u"editor"_s);
        const auto check = [&](const QString &expected) {
            QCOMPARE(row(tick(), 21).appId, expected);
            QCOMPARE(apps.readProcessOwners().value(21), expected);
        };
        check(u"viewer"_s);
        // Model a kernel move: only the destination produces an event. Change
        // the source via a shared mapping, which generates no IN_MODIFY.
        const auto move = [&](const QString &from, const QString &to) {
            QFile file(f.dir.filePath(from + u"/cgroup.procs"_s));
            QVERIFY(file.open(QIODevice::ReadWrite));
            auto *data = file.map(0, file.size());
            QVERIFY(data);
            data[0] = data[1] = ' ';
            QVERIFY(file.unmap(data));
            f.write(to + u"/cgroup.procs"_s, to == f.viewer ? "21\n22\n" : "21\n");
            const auto reads = collector.ownershipReads();
            check(to == f.viewer ? u"viewer"_s : QString());
            QCOMPARE(collector.ownershipReads(), reads + 1);
        };
        move(f.viewer, session + u"/child"_s);
        move(session + u"/child"_s, f.viewer);
    }

    void ownershipInvalidation()
    {
        Fixture f;
        const auto root = f.dir.path();
        const SystemPaths paths{root, {root + u"/data"_s}, {}, f.paths.uid, {}};
        QVERIFY(QFile::link(root, f.dir.filePath(u"proc"_s)));
        const auto slice = u"sys/fs/cgroup/user.slice/user-%1.slice/user@%1.service/app.slice"_s.arg(f.paths.uid);
        f.paths.appSlice = f.dir.filePath(slice);
        f.write(slice + u"/app-editor-123.scope/cgroup.procs"_s, "21\n");
        const auto desktop = u"data/applications/editor.desktop"_s;
        f.write(desktop, "[Desktop Entry]\nType=Application\nName=Editor\nExec=/fixture/editor\n");
        f.process(21);
        MemoryCollector apps(paths);
        NamedProcesses collector(f.paths);
        auto rows = collector.sample({}, Sweep::Full, CpuUpdate::Seed, &apps);
        QCOMPARE(collector.ownershipReads(), 1u);
        QCOMPARE(row(rows, 21).appName, u"Editor"_s);

        rows = collector.sample({}, Sweep::Even, CpuUpdate::Regular, &apps);
        QCOMPARE(collector.ownershipReads(), 1u);
        QCOMPARE(row(rows, 21).appName, u"Editor"_s);

        f.write(desktop, "[Desktop Entry]\nType=Application\nName=Revised Editor\nExec=/fixture/editor\n");
        rows = collector.sample({}, Sweep::Odd, CpuUpdate::Regular, &apps);
        QCOMPARE(collector.ownershipReads(), 2u);
        QCOMPARE(row(rows, 21).appName, u"Revised Editor"_s);

        QVERIFY(QDir(f.dir.filePath(slice + u"/app-editor-123.scope"_s)).removeRecursively());
        rows = collector.sample({}, Sweep::Even, CpuUpdate::Regular, &apps);
        QCOMPARE(collector.ownershipReads(), 3u);
        QVERIFY(row(rows, 21).appName.isEmpty());
    }

    // An exec can keep PID, start time and name. Only the stack address moves.
    void ownershipProgramChange()
    {
        Fixture f;
        const auto root = f.dir.path();
        const SystemPaths paths{root, {root + u"/data"_s}, {}, f.paths.uid, {}};
        QVERIFY(QFile::link(root, f.dir.filePath(u"proc"_s)));
        const auto slice = u"sys/fs/cgroup/user.slice/user-%1.slice/user@%1.service/app.slice"_s.arg(f.paths.uid);
        f.paths.appSlice = f.dir.filePath(slice);
        f.write(slice + u"/app-editor-123.scope/cgroup.procs"_s, "21\n");
        for (const QByteArray id : {"editor", "viewer"})
            f.write(u"data/applications/%1.desktop"_s.arg(QString::fromLatin1(id)),
                    "[Desktop Entry]\nType=Application\nName=" + id + "\nExec=/fixture/" + id + "/client\n");
        const auto mount = [&](const QString &path) {
            QVERIFY(QDir().mkpath(f.dir.filePath(path + u"/ns"_s)));
            QCOMPARE(::symlink("mnt:[1]", QFile::encodeName(f.dir.filePath(path + u"/ns/mnt"_s)).constData()), 0);
        };
        const auto program = [&](const char *path, quint64 stack, const QByteArray &comm = "client") {
            f.stat(21, 'S', 10, 4, 2, comm, 0, 16, stack);
            QFile::remove(f.dir.filePath(u"21/exe"_s));
            f.exe(21, path);
        };
        f.process(21);
        mount(u"self"_s);
        mount(u"21"_s);
        program("/fixture/editor/client", 1000);
        MemoryCollector apps(paths);
        NamedProcesses collector(f.paths);
        QCOMPARE(row(collector.sample({}, Sweep::Full, CpuUpdate::Seed, &apps), 21).appName, u"editor"_s);
        const auto reads = collector.ownershipReads();
        program("/fixture/editor/client", 1000, "renamed");
        QCOMPARE(row(collector.sample({}, Sweep::Even, CpuUpdate::Regular, &apps), 21).appName, u"editor"_s);
        QCOMPARE(collector.ownershipReads(), reads);
        program("/fixture/viewer/client", 2000, "renamed");
        const auto changed = row(collector.sample({}, Sweep::Odd, CpuUpdate::Regular, &apps), 21);
        QCOMPARE(changed.programPath, u"/fixture/viewer/client"_s);
        QCOMPARE(changed.appName, u"viewer"_s);
        QCOMPARE(collector.ownershipReads(), reads + 1);
    }

    void ownershipChurn()
    {
        CgroupFixture f;
        f.group(f.slice, "");
        f.group(f.editor, "21\n");
        f.process(21);
        MemoryCollector apps(f.system());
        NamedProcesses collector(f.paths);
        const auto tick = [&] { return collector.sample({}, Sweep::Cached, CpuUpdate::Keep, &apps); };
        QCOMPARE(row(tick(), 21).appId, u"editor"_s);
        QCOMPARE(collector.watchRebuilds(), 1u);
        quint64 reads = 1;
        for (uint pid = 30; pid < 34; ++pid) {
            f.process(pid);
            QCOMPARE(row(tick(), pid).identity.pid, pid);
            QCOMPARE(collector.ownershipReads(), ++reads);
            QCOMPARE(collector.watchRebuilds(), 1u);
            QVERIFY(QDir(f.dir.filePath(QString::number(pid))).removeRecursively());
            QCOMPARE(row(tick(), pid).identity.pid, 0u);
            QCOMPARE(collector.ownershipReads(), ++reads);
            QCOMPARE(collector.watchRebuilds(), 1u);
        }
    }

    // Applications, an action or the window list can be the first to see a change
    // of an entry. Processes still has to show it (#695).
    void changeSeenByOthers()
    {
        CgroupFixture f;
        f.group(f.slice, "");
        f.group(f.editor, "21\n");
        f.process(21);
        const auto entry = [&](const QByteArray &name) {
            f.write(u"data/applications/editor.desktop"_s, "[Desktop Entry]\nType=Application\nName=" + name + "\nExec=/fixture/editor\n");
        };
        entry("First");
        MemoryCollector apps(f.system());
        NamedProcesses collector(f.paths);
        const auto name = [&] { return row(collector.sample({}, Sweep::Cached, CpuUpdate::Keep, &apps), 21).appName; };
        QCOMPARE(name(), u"First"_s);
        entry("Second");
        apps.scopedControlPids(u"editor"_s, {{u"21"_s, u"/unit"_s}});
        QCOMPARE(name(), u"Second"_s);
        entry("Third");
        apps.read(u"System"_s);
        QCOMPARE(name(), u"Third"_s);
        entry("Fourth");
        apps.windowNames(u"editor"_s);
        apps.read(u"System"_s);
        QCOMPARE(name(), u"Fourth"_s);
        const auto reads = collector.ownershipReads();
        QCOMPARE(name(), u"Fourth"_s);
        apps.read(u"System"_s);
        QCOMPARE(name(), u"Fourth"_s);
        QCOMPARE(collector.ownershipReads(), reads); // Nothing new, nothing read.
    }

    void ownershipNewAndRecreatedScopes()
    {
        CgroupFixture f;
        f.group(f.slice, "");
        f.process(21);
        f.process(22);
        MemoryCollector apps(f.system());
        apps.refreshList();
        apps.windowNames({}); // Its watches for programs don't count here (#651).
        const auto before = inotifyCounts();
        {
            NamedProcesses collector(f.paths);
            const auto tick = [&] { return collector.sample({}, Sweep::Cached, CpuUpdate::Keep, &apps); };
            QVERIFY(row(tick(), 21).appId.isEmpty());
            QCOMPARE(inotifyCounts(), qMakePair(before.first + 1, before.second + 4));

            f.group(f.editor, "21\n");
            QCOMPARE(row(tick(), 21).appId, u"editor"_s);
            QCOMPARE(collector.ownershipReads(), 2u);
            QCOMPARE(collector.watchRebuilds(), 2u);
            const auto twoGroups = qMakePair(before.first + 1, before.second + 7);
            QCOMPARE(inotifyCounts(), twoGroups);

            QVERIFY(QDir(f.dir.filePath(f.editor)).removeRecursively());
            f.group(f.editor, "22\n");
            const auto rows = tick();
            QVERIFY(row(rows, 21).appId.isEmpty());
            QCOMPARE(row(rows, 22).appId, u"editor"_s);
            QCOMPARE(collector.ownershipReads(), 3u);
            QCOMPARE(collector.watchRebuilds(), 3u);
            QCOMPARE(inotifyCounts(), twoGroups);

            f.write(f.editor + u"/cgroup.procs"_s, "21\n22\n");
            QCOMPARE(row(tick(), 21).appId, u"editor"_s);
            QCOMPARE(collector.ownershipReads(), 4u);
            QCOMPARE(collector.watchRebuilds(), 3u);
            QCOMPARE(inotifyCounts(), twoGroups);
        }
        QCOMPARE(inotifyCounts(), before);
    }

    void ownershipNestedWatchBeforeScan()
    {
        CgroupFixture f;
        WatchProbe probe(f.paths);
        const auto nested = f.slice + u"/test.slice"_s;
        const auto scope = nested + u"/app-editor-123.scope"_s;
        f.group(f.slice, "");
        f.group(nested, "");
        f.group(scope, "21\n");
        f.process(21);
        QVERIFY(QFile::link(f.dir.filePath(nested), f.dir.filePath(f.slice + u"/symlink"_s)));
        MemoryCollector apps(f.system());
        NamedProcesses collector(f.paths);
        QCOMPARE(row(collector.sample({}, Sweep::Full, CpuUpdate::Seed, &apps), 21).appId, u"editor"_s);
        QVERIFY(probe.watchedBeforeOpen);
        QVERIFY(probe.directoryFlags);
        QCOMPARE(probe.openedDirectories, (QSet<QByteArray>{
            QFile::encodeName(f.paths.appSlice), QFile::encodeName(f.dir.filePath(nested)),
            QFile::encodeName(f.dir.filePath(scope)),
        }));
        QCOMPARE(probe.successfulAdds, 10);
    }

    void ownershipOccupiedMove()
    {
        CgroupFixture f;
        f.group(f.slice, "");
        f.group(f.editor, "21\n22\n");
        f.group(f.viewer, "23\n");
        for (uint pid = 21; pid <= 23; ++pid)
            f.process(pid);
        MemoryCollector apps(f.system());
        NamedProcesses collector(f.paths);
        const auto tick = [&] { return collector.sample({}, Sweep::Cached, CpuUpdate::Keep, &apps); };
        QCOMPARE(row(tick(), 21).appId, u"editor"_s);
        QCOMPARE(collector.watchRebuilds(), 1u);

        // Mirror the kernel's silent update to the source list with a mapped
        // write. Only the write to the destination list emits IN_MODIFY.
        QFile source(f.dir.filePath(f.editor + u"/cgroup.procs"_s));
        QVERIFY(source.open(QIODevice::ReadWrite));
        auto *bytes = source.map(0, 3);
        QVERIFY(bytes);
        std::memcpy(bytes, "\n\n\n", 3);
        QVERIFY(source.unmap(bytes));
        source.close();
        QCOMPARE(row(tick(), 21).appId, u"editor"_s);
        QCOMPARE(collector.ownershipReads(), 1u);
        f.write(f.viewer + u"/cgroup.procs"_s, "21\n23\n");
        const auto rows = tick();
        QCOMPARE(row(rows, 21).appId, u"viewer"_s);
        QCOMPARE(row(rows, 22).appId, u"editor"_s);
        QCOMPARE(row(rows, 23).appId, u"viewer"_s);
        QCOMPARE(collector.ownershipReads(), 2u);
        QCOMPARE(collector.watchRebuilds(), 1u);
    }

    void ownershipPopulatedFlip()
    {
        CgroupFixture f;
        WatchProbe probe(f.paths);
        f.group(f.slice, "");
        f.group(f.editor, "21\n");
        f.process(21);
        MemoryCollector apps(f.system());
        apps.refreshList();
        apps.windowNames({}); // Its watches for programs don't count here (#651).
        const auto before = inotifyCounts();
        NamedProcesses collector(f.paths);
        const auto tick = [&] { return collector.sample({}, Sweep::Cached, CpuUpdate::Keep, &apps); };
        QCOMPARE(row(tick(), 21).appId, u"editor"_s);
        QCOMPARE(collector.ownershipReads(), 1u);
        QCOMPARE(collector.watchRebuilds(), 1u);
        QCOMPARE(probe.clockCalls, 0);

        f.write(f.editor + u"/cgroup.events"_s, "populated 0\n");
        QCOMPARE(row(tick(), 21).appId, u"editor"_s);
        QCOMPARE(collector.ownershipReads(), 2u);
        QCOMPARE(collector.watchRebuilds(), 1u);
        QCOMPARE(inotifyCounts(), qMakePair(before.first + 1, before.second + 7));
        QCOMPARE(row(tick(), 21).appId, u"editor"_s);
        QCOMPARE(collector.ownershipReads(), 2u);
        QCOMPARE(collector.watchRebuilds(), 1u);
        QCOMPARE(probe.clockCalls, 0);
    }

    void ownershipSetupFailures_data()
    {
        QTest::addColumn<QByteArray>("failure");
        QTest::newRow("init") << QByteArray("init");
        QTest::newRow("add-enospc") << QByteArray("file");
        QTest::newRow("open-dir") << QByteArray("open");
        QTest::newRow("read-dir") << QByteArray("read");
        QTest::newRow("parent") << QByteArray("parent");
        QTest::newRow("slice") << QByteArray("slice");
    }

    void ownershipSetupFailures()
    {
        QFETCH(QByteArray, failure);
        CgroupFixture f;
        WatchProbe probe(f.paths);
        f.group(f.slice, "");
        f.group(f.editor, "21\n");
        f.process(21);
        f.process(22);
        if (failure == "init")
            probe.initError = EMFILE;
        else if (failure == "file")
            probe.addFailure = QFile::encodeName(f.dir.filePath(f.editor + u"/cgroup.procs"_s));
        else if (failure == "open")
            probe.openFailure = QFile::encodeName(f.dir.filePath(f.editor));
        else if (failure == "read")
            probe.dirReadError = EIO;
        else if (failure == "parent")
            probe.addFailure = QFile::encodeName(f.dir.filePath(f.parent));
        else
            probe.addFailure = QFile::encodeName(f.paths.appSlice);
        MemoryCollector apps(f.system());
        apps.refreshList();
        apps.windowNames({}); // Its watches for programs don't count here (#651).
        const auto before = inotifyCounts();
        NamedProcesses collector(f.paths);
        const auto tick = [&] { return collector.sample({}, Sweep::Cached, CpuUpdate::Keep, &apps); };
        QCOMPARE(row(tick(), 21).appId, u"editor"_s);
        QCOMPARE(collector.watchRebuilds(), 1u);
        QCOMPARE(inotifyCounts(), before);
        QCOMPARE(probe.clockCalls, 1);
        if (failure == "file")
            QVERIFY(probe.successfulAdds > 1);
        if (probe.lastFd >= 0) {
            QCOMPARE(::fcntl(probe.lastFd, F_GETFD), -1);
            QCOMPARE(errno, EBADF);
        }
        f.write(f.editor + u"/cgroup.procs"_s, "22\n");
        probe.now += 29s;
        QCOMPARE(row(tick(), 22).appId, u"editor"_s);
        QCOMPARE(collector.ownershipReads(), 2u);
        QCOMPARE(collector.watchRebuilds(), 1u);
        QCOMPARE(inotifyCounts(), before);

        probe.now += 1s;
        QCOMPARE(row(tick(), 22).appId, u"editor"_s);
        QCOMPARE(collector.ownershipReads(), 3u);
        QCOMPARE(collector.watchRebuilds(), 2u);
        QCOMPARE(inotifyCounts(), before);

        probe.initError = probe.dirReadError = 0;
        probe.addFailure.clear();
        probe.openFailure.clear();
        probe.now += 29s;
        QCOMPARE(row(tick(), 22).appId, u"editor"_s);
        QCOMPARE(collector.ownershipReads(), 4u);
        QCOMPARE(collector.watchRebuilds(), 2u);
        QCOMPARE(inotifyCounts(), before);

        probe.now += 1s;
        QCOMPARE(row(tick(), 22).appId, u"editor"_s);
        QCOMPARE(collector.ownershipReads(), 5u);
        QCOMPARE(collector.watchRebuilds(), 3u);
        QCOMPARE(inotifyCounts(), qMakePair(before.first + 1, before.second + 7));
        const int clockCalls = probe.clockCalls;
        probe.now += 31s;
        QCOMPARE(row(tick(), 22).appId, u"editor"_s);
        QCOMPARE(collector.ownershipReads(), 5u);
        QCOMPARE(collector.watchRebuilds(), 3u);
        QCOMPARE(probe.clockCalls, clockCalls);
    }

    void ownershipRefreshFailureRestartsCooldown()
    {
        CgroupFixture f;
        WatchProbe probe(f.paths);
        f.group(f.slice, "");
        f.group(f.editor, "21\n");
        f.process(21);
        probe.addFailure = QFile::encodeName(f.dir.filePath(f.editor + u"/cgroup.procs"_s));
        MemoryCollector apps(f.system());
        apps.refreshList();
        apps.windowNames({}); // Its watches for programs don't count here (#651).
        const auto before = inotifyCounts();
        NamedProcesses collector(f.paths);
        const auto tick = [&](bool refresh = false) {
            return collector.sample({}, Sweep::Cached, CpuUpdate::Keep, &apps, {}, refresh);
        };
        QCOMPARE(row(tick(), 21).appId, u"editor"_s);
        QCOMPARE(collector.watchRebuilds(), 1u);

        probe.now += 20s;
        QCOMPARE(row(tick(true), 21).appId, u"editor"_s);
        QCOMPARE(collector.ownershipReads(), 2u);
        QCOMPARE(collector.watchRebuilds(), 2u);
        QCOMPARE(inotifyCounts(), before);
        probe.addFailure.clear();

        probe.now += 29s;
        QCOMPARE(row(tick(), 21).appId, u"editor"_s);
        QCOMPARE(collector.ownershipReads(), 3u);
        QCOMPARE(collector.watchRebuilds(), 2u);
        QCOMPARE(inotifyCounts(), before);

        probe.now += 1s;
        QCOMPARE(row(tick(), 21).appId, u"editor"_s);
        QCOMPARE(collector.ownershipReads(), 4u);
        QCOMPARE(collector.watchRebuilds(), 3u);
        QCOMPARE(inotifyCounts(), qMakePair(before.first + 1, before.second + 7));
    }

    void ownershipMidWalkEnoent()
    {
        CgroupFixture f;
        WatchProbe probe(f.paths);
        f.group(f.slice, "");
        f.group(f.editor, "21\n");
        f.group(f.viewer, "");
        f.process(21);
        probe.addFailure = QFile::encodeName(f.dir.filePath(f.viewer));
        probe.addError = ENOENT;
        probe.openFailure = QFile::encodeName(f.dir.filePath(f.editor));
        probe.openError = ENOENT;
        MemoryCollector apps(f.system());
        apps.refreshList();
        apps.windowNames({}); // Its watches for programs don't count here (#651).
        const auto before = inotifyCounts();
        NamedProcesses collector(f.paths);
        for (int tick = 0; tick < 3; ++tick) {
            QCOMPARE(row(collector.sample({}, Sweep::Cached, CpuUpdate::Keep, &apps), 21).appId, u"editor"_s);
            QCOMPARE(collector.ownershipReads(), 1u);
            QCOMPARE(collector.watchRebuilds(), 1u);
            QCOMPARE(inotifyCounts(), qMakePair(before.first + 1, before.second + 7));
        }
    }

    void ownershipReadEvents_data()
    {
        QTest::addColumn<int>("event");
        QTest::newRow("overflow") << int(WatchProbe::Read::Overflow);
        QTest::newRow("read-error") << int(WatchProbe::Read::Error);
        QTest::newRow("eof") << int(WatchProbe::Read::Eof);
    }

    void ownershipReadEvents()
    {
        QFETCH(int, event);
        CgroupFixture f;
        WatchProbe probe(f.paths);
        f.group(f.slice, "");
        f.group(f.editor, "21\n");
        f.process(21);
        MemoryCollector apps(f.system());
        apps.refreshList();
        apps.windowNames({}); // Its watches for programs don't count here (#651).
        const auto before = inotifyCounts();
        NamedProcesses collector(f.paths);
        const auto tick = [&] { return collector.sample({}, Sweep::Cached, CpuUpdate::Keep, &apps); };
        QCOMPARE(row(tick(), 21).appId, u"editor"_s);
        probe.interruptRead = true;
        probe.nextRead = WatchProbe::Read(event);
        QCOMPARE(row(tick(), 21).appId, u"editor"_s);
        QCOMPARE(collector.ownershipReads(), 2u);
        QCOMPARE(collector.watchRebuilds(), 2u);
        QCOMPARE(inotifyCounts(), qMakePair(before.first + 1, before.second + 7));
        QCOMPARE(row(tick(), 21).appId, u"editor"_s);
        QCOMPARE(collector.ownershipReads(), 2u);
        QCOMPARE(collector.watchRebuilds(), 2u);
    }

    void ownershipEventBatches_data()
    {
        QTest::addColumn<QList<QByteArray>>("batches");
        QTest::addColumn<bool>("errorAfterBatches");
        QTest::addColumn<int>("reads");
        QTest::addColumn<bool>("topology");
        const auto modify = watchEvent(IN_MODIFY);
        const auto create = watchEvent(IN_CREATE | IN_ISDIR);
        QTest::newRow("modify-then-create") << QList{modify + create} << false << 1 << true;
        QTest::newRow("create-then-modify") << QList{create + modify} << false << 1 << true;
        QTest::newRow("modify-read-then-create-read") << QList{modify, create} << false << 2 << true;
        QTest::newRow("modify-read-then-error") << QList{modify} << true << 2 << true;
        QTest::newRow("modify-drains-to-eagain") << QList{modify + modify, modify} << false << 3 << false;
        QTest::newRow("unmount") << QList{watchEvent(IN_UNMOUNT)} << false << 1 << true;
        QTest::newRow("ignored-alone") << QList{watchEvent(IN_IGNORED)} << false << 1 << true;
        QTest::newRow("unexpected-mask") << QList{watchEvent(IN_ATTRIB)} << false << 1 << true;
        QTest::newRow("modify-with-extra-bit") << QList{watchEvent(IN_MODIFY | IN_ISDIR)} << false << 1 << true;
        QTest::newRow("modify-negative-wd") << QList{watchEvent(IN_MODIFY, -1)} << false << 1 << true;
        QTest::newRow("short-header") << QList{modify.chopped(1)} << false << 1 << true;
        QTest::newRow("oversized-read-count") << QList{QByteArray(4097, '\0')} << false << 1 << true;
        QTest::newRow("oversized-len") << QList{watchEvent(IN_MODIFY, 1, 1)} << false << 1 << true;
        QTest::newRow("max-len")
            << QList{watchEvent(IN_MODIFY, 1, std::numeric_limits<uint32_t>::max())} << false << 1 << true;
        QTest::newRow("trailing-short-header") << QList{modify + modify.chopped(1)} << false << 1 << true;
        // The second header starts at an unaligned address in the read buffer.
        QTest::newRow("unaligned-header")
            << QList{watchEvent(IN_MODIFY, 1, 1) + '\0' + create} << false << 1 << true;
    }

    void ownershipEventBatches()
    {
        QFETCH(QList<QByteArray>, batches);
        QFETCH(bool, errorAfterBatches);
        QFETCH(int, reads);
        QFETCH(bool, topology);
        CgroupFixture f;
        WatchProbe probe(f.paths);
        f.group(f.slice, "");
        f.group(f.editor, "21\n");
        f.process(21);
        MemoryCollector apps(f.system());
        apps.refreshList();
        apps.windowNames({}); // Its watches for programs don't count here (#651).
        const auto before = inotifyCounts();
        NamedProcesses collector(f.paths);
        const auto tick = [&] { return collector.sample({}, Sweep::Cached, CpuUpdate::Keep, &apps); };
        QCOMPARE(row(tick(), 21).appId, u"editor"_s);
        QCOMPARE(collector.watchRebuilds(), 1u);
        probe.batches = batches;
        if (errorAfterBatches)
            probe.nextRead = WatchProbe::Read::Error;
        QCOMPARE(row(tick(), 21).appId, u"editor"_s);
        QCOMPARE(collector.ownershipReads(), 2u);
        QCOMPARE(collector.watchRebuilds(), 1u + uint(topology));
        QCOMPARE(probe.readCalls, reads);
        QCOMPARE(inotifyCounts(), qMakePair(before.first + 1, before.second + 7));
        QCOMPARE(row(tick(), 21).appId, u"editor"_s);
        QCOMPARE(collector.ownershipReads(), 2u);
        QCOMPARE(collector.watchRebuilds(), 1u + uint(topology));
        QCOMPARE(probe.clockCalls, 0);
    }

    void ownershipNoRetry_data()
    {
        QTest::addColumn<bool>("enabled");
        QTest::addColumn<bool>("systemd");
        QTest::newRow("disabled") << false << false;
        QTest::newRow("idle-systemd") << true << true;
    }

    void ownershipNoRetry()
    {
        QFETCH(bool, enabled);
        QFETCH(bool, systemd);
        CgroupFixture f;
        WatchProbe probe(f.paths);
        f.process(21);
        if (!enabled)
            f.paths.appSlice.clear();
        if (systemd) {
            QVERIFY(QDir().mkpath(f.dir.filePath(f.parent)));
        } else {
            QVERIFY(QFile::link(f.dir.path(), f.dir.filePath(u"proc"_s)));
            f.exe(21, "/fixture/editor");
        }
        MemoryCollector apps(f.system());
        apps.refreshList();
        apps.windowNames({}); // Its watches for programs don't count here (#651).
        const auto before = inotifyCounts();
        const auto expected = qMakePair(before.first + int(systemd), before.second + int(systemd));
        NamedProcesses collector(f.paths);
        const auto tick = [&] { return collector.sample({}, Sweep::Cached, CpuUpdate::Keep, &apps); };
        for (int i = 0; i < 4; ++i) {
            QCOMPARE(row(tick(), 21).appId, QString());
            QCOMPARE(collector.ownershipReads(), 1u);
            QCOMPARE(collector.watchRebuilds(), quint64(enabled));
            QCOMPARE(inotifyCounts(), expected);
            QCOMPARE(probe.clockCalls, 0);
            probe.now += 31s;
        }
        if (systemd) {
            f.group(f.slice, "");
            f.group(f.editor, "21\n");
            QCOMPARE(row(tick(), 21).appId, u"editor"_s);
            QCOMPARE(collector.ownershipReads(), 2u);
            QCOMPARE(collector.watchRebuilds(), 2u);
            QCOMPARE(probe.clockCalls, 0);
        }
    }

    void ownershipRefreshRebuilds()
    {
        CgroupFixture f;
        f.group(f.slice, "");
        f.group(f.editor, "21\n");
        f.process(21);
        MemoryCollector apps(f.system());
        NamedProcesses collector(f.paths);
        const auto tick = [&](bool refresh = false) {
            return collector.sample({}, Sweep::Cached, CpuUpdate::Keep, &apps, {}, refresh);
        };
        QCOMPARE(row(tick(), 21).appId, u"editor"_s);
        f.write(u"data/applications/editor.desktop"_s,
                "[Desktop Entry]\nType=Application\nName=New Editor\nExec=/fixture/editor\n");
        QCOMPARE(row(tick(), 21).appName, u"New Editor"_s);
        QCOMPARE(collector.ownershipReads(), 2u);
        QCOMPARE(collector.watchRebuilds(), 1u);
        QCOMPARE(row(tick(true), 21).appName, u"New Editor"_s);
        QCOMPARE(collector.ownershipReads(), 3u);
        QCOMPARE(collector.watchRebuilds(), 2u);
    }

    void thousandProcesses()
    {
        Fixture f;
        for (uint pid = 1; pid <= 1000; ++pid) {
            f.process(pid);
        }
        ProcessCollector collector(f.paths);
        auto rows = collector.sample({}, Sweep::Full);
        QVERIFY(rows);
        QCOMPARE(rows->size(), 1000);
        const auto countReads = [&] {
            return std::ranges::count_if(f.access.reads.keys(), [](const auto &name) {
                return name.endsWith("/smaps_rollup");
            });
        };
        f.access.reads.clear();
        QVERIFY(collector.sample({}, Sweep::Even));
        QCOMPARE(countReads(), 500);
        f.access.reads.clear();
        rows = collector.sample({}, Sweep::Odd);
        QVERIFY(rows);
        QCOMPARE(rows->size(), 1000);
        QCOMPARE(countReads(), 500);
    }
};

QTEST_GUILESS_MAIN(ProcessDataTest)
#include "procdata-test.moc"
