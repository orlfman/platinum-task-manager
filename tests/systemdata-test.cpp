// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "barrier.h"
#include "processes/procdata.h"
#include "data/detached_p.h"
#include "data/commandapps_p.h"
#include "data/programwatch_p.h"
#include "data/systemdata.h"
#include "processes/appcontrol.h"
#include "cpu/cpudata.h"

#include <KConfigGroup>
#include <KDesktopFile>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QRegularExpression>
#include <QtTest>

#include <algorithm>
#include <csignal>
#include <cstdarg>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <functional>
#include <future>
#include <linux/limits.h>
#include <linux/openat2.h>
#include <poll.h>
#include <string_view>
#include <sys/eventfd.h>
#include <sys/inotify.h>
#include <sys/syscall.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <thread>
#include <unistd.h>

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;
using namespace About;

namespace
{
struct AttributionReads {
    int executables = 0;
    int namespaces = 0;
};

AttributionReads *attributionReads = nullptr;

// As in the header of the window.
QString desktop(const SystemPaths &paths, std::stop_token stop = {})
{
    return (desktopName(paths) + u' ' + desktopVersion(paths, stop)).trimmed();
}

// Whether Processes would ask for the owners again: something is new since the
// last time, or there was no answer then.
bool listChanged(MemoryCollector &apps)
{
    static QHash<const MemoryCollector *, quint64> seen;
    const bool missing = apps.appInfo().state == AppInfo::Missing;
    const auto before = seen.value(&apps, apps.listVersion());
    return seen.insert(&apps, apps.refreshList()).value() != before || missing;
}

struct Fixture {
    QTemporaryDir dir;
    SystemPaths paths;

    Fixture()
        : paths{dir.path(), {dir.filePath(u"user-data"_s), dir.filePath(u"usr/share"_s)}, {u"KDE"_s}, getuid(), {}}
    {
    }

    void file(const QString &path, const QByteArray &bytes)
    {
        QFile output(dir.filePath(path));
        QVERIFY(QDir().mkpath(QFileInfo(output).absolutePath()));
        QVERIFY(output.open(QIODevice::WriteOnly));
        QCOMPARE(output.write(bytes), bytes.size());
    }

    void desktop(const QString &id, const QByteArray &name, const QByteArray &extra = {},
                 const QString &dataDir = u"usr/share"_s)
    {
        file(dataDir + u"/applications/"_s + id + u".desktop"_s,
             "[Desktop Entry]\nType=Application\nName=" + name + "\nIcon=test-app\n" + extra);
    }

    void pss(int pid, int kib)
    {
        file(u"proc/%1/smaps_rollup"_s.arg(pid),
             "Rss: 100000 kB\nPss: " + QByteArray::number(kib) + " kB\nPss_File: 90 kB\n");
    }

    void cgroup(const QString &unit, const QByteArray &pids)
    {
        file(u"sys/fs/cgroup/user.slice/user-%1.slice/user@%1.service/app.slice/%2/cgroup.procs"_s
                 .arg(paths.uid).arg(unit), pids);
    }

    void proc(int pid, int ppid, const QString &exe, const QByteArray &name = "test")
    {
        const auto root = u"proc/%1/"_s.arg(pid);
        file(root + u"stat"_s, QByteArray::number(pid) + " (" + name + ") S " + QByteArray::number(ppid) + " 0 0\n");
        QVERIFY(QFile::link(exe, dir.filePath(root + u"exe"_s)));
    }

    void stat(int pid, int parent, int ticks = 0, int startTime = 10, const QByteArray &name = "worker")
    {
        file(u"proc/%1/stat"_s.arg(pid), QByteArray::number(pid) + " (" + name + ") S " + QByteArray::number(parent)
             + QByteArray(" 0").repeated(9) + ' ' + QByteArray::number(ticks) + " 0"
             + QByteArray(" 0").repeated(6) + ' ' + QByteArray::number(startTime) + QByteArray(" 0").repeated(10) + '\n');
    }

    void mount(const QString &pid, const char *ns = "mnt:[1]")
    {
        const auto dirPath = dir.filePath(u"proc/%1/ns"_s.arg(pid));
        QVERIFY(QDir().mkpath(dirPath));
        const auto link = QFile::encodeName(dirPath + u"/mnt"_s);
        QCOMPARE(::symlink(ns, link.constData()), 0);
    }

    void appProcess(int pid, int parent, const QString &exe, const char *ns = "mnt:[1]")
    {
        proc(pid, parent, exe);
        stat(pid, parent);
        mount(QString::number(pid), ns);
        pss(pid, 100);
    }
    void verifyProcessOwners(const QList<AppMemory> &apps)
    {
        MemoryCollector attribution(paths);
        verifyProcessOwners(attribution, apps);
    }

    void verifyProcessOwners(MemoryCollector &attribution, const QList<AppMemory> &apps)
    {
        QHash<uint, QString> expected;
        for (const auto &app : apps) {
            if (!app.id.isEmpty()) {
                for (const auto &pid : app.pids) {
                    expected.insert(pid.toUInt(), app.id);
                }
            }
        }
        // Keep the original Applications link-read assertions independent.
        auto *previous = std::exchange(attributionReads, nullptr);
        const auto restore = qScopeGuard([previous] { attributionReads = previous; });
        QCOMPARE(attribution.readProcessOwners(), expected);
    }

};

const QByteArray SwapHeader = "Filename\tType\tSize\tUsed\tPriority\n";
}

static bool exhaustWatches = false;
static std::function<void()> onProgramWatch; // Before a new one starts to look.
extern "C" int __real_inotify_init1(int);
// Cancels a reading while the index of command lines is being built.
static std::stop_source stopIndex;
static int stopAfterAdding = 0;
namespace About
{
extern void realAdd(CommandApps *, const QString &, const QString &, bool) __asm__("__real__ZN5About11CommandApps3addERK7QStringS3_b");
void wrapAdd(CommandApps *, const QString &, const QString &, bool) __asm__("__wrap__ZN5About11CommandApps3addERK7QStringS3_b");
void wrapAdd(CommandApps *apps, const QString &id, const QString &word, bool candidate)
{
    realAdd(apps, id, word, candidate);
    if (stopAfterAdding && !--stopAfterAdding)
        stopIndex.request_stop();
}
}

extern "C" int __wrap_inotify_init1(int flags)
{
    if (onProgramWatch)
        onProgramWatch();
    if (exhaustWatches) {
        errno = EMFILE;
        return -1;
    }
    return __real_inotify_init1(flags);
}

// A drive that gives an error for one path and everything below it. Our own
// calls get it, those of Qt and KConfig don't.
static std::function<void()> onFault;
static std::function<void(QByteArrayView)> onStat;
static std::function<void(const char *)> onCopy; // Before KConfig reads it.
static struct Fault {
    // Every look at it, only opening it, after a part has been read, or only one
    // call on a descriptor of it. Next is the call that comes next, wherever it is.
    enum Kind { Any, Open, Read, Stat, Access, Link, Next };
    QByteArray path;
    int error = 0;
    Kind kind = Any;
    int met = 0;
    int times = -1; // How often it fails before it's gone.
    bool exact = false;
    QSet<QByteArray> *seen = nullptr; // Every file that is looked at, with or without an error.
    bool hits(QByteArrayView file, Kind now)
    {
        if (seen && file.startsWith(path))
            seen->insert(file.toByteArray());
        if (!error || !times)
            return false;
        if (kind != Next && (now != kind || !file.startsWith(path)
                             || (file.size() > path.size() && (exact || file[path.size()] != '/'))))
            return false;
        ++met;
        --times;
        if (onFault)
            onFault();
        errno = error;
        return true;
    }
    // Opening is also a look.
    bool opens(QByteArrayView file) { return hits(file, Any) || hits(file, Open); }
    bool on(Kind now) const { return error && (kind == now || kind == Next); }
} fault;
static QHash<void *, std::pair<QByteArray, int>> openFolders;
static std::chrono::nanoseconds clockOffset{};
extern "C" {
ssize_t __real_readlink(const char *, char *, size_t);
int __real_stat(const char *, struct stat *);
int __real_lstat(const char *, struct stat *);
int __real_open(const char *, int, ...);
int __real_openat(int, const char *, int, ...);
DIR *__real_opendir(const char *);
dirent *__real_readdir(DIR *);
char *__real_realpath(const char *, char *);
int __real_access(const char *, int);
ssize_t __real_read(int, void *, size_t);
int __wrap_stat(const char *path, struct stat *info)
{
    const int result = fault.hits(path, Fault::Any) ? -1 : __real_stat(path, info);
    if (onStat)
        onStat(path);
    return result;
}
int __wrap_lstat(const char *path, struct stat *info) { return fault.hits(path, Fault::Any) ? -1 : __real_lstat(path, info); }
int __wrap_access(const char *path, int mode) { return fault.hits(path, Fault::Any) ? -1 : __real_access(path, mode); }
char *__wrap_realpath(const char *path, char *to) { return fault.hits(path, Fault::Any) ? nullptr : __real_realpath(path, to); }
static QByteArray fdPath(int fd)
{
    char target[PATH_MAX];
    const auto size = __real_readlink(("/proc/self/fd/" + QByteArray::number(fd)).constData(), target, sizeof(target));
    return QByteArray(target, std::max<ssize_t>(size, 0));
}
int __wrap_open(const char *path, int flags, ...)
{
    va_list rest;
    va_start(rest, flags);
    const int mode = flags & O_CREAT || (flags & O_TMPFILE) == O_TMPFILE ? va_arg(rest, int) : 0;
    va_end(rest);
    // Our code looks first and then opens the same file for reading.
    constexpr QByteArrayView own("/proc/self/fd/");
    if (fault.error && QByteArrayView(path).startsWith(own))
        return fault.hits(fdPath(atoi(path + own.size())), Fault::Open) ? -1 : __real_open(path, flags, mode);
    if (fault.hits(path, Fault::Any) || (!(flags & O_PATH) && fault.hits(path, Fault::Open)))
        return -1;
    return __real_open(path, flags, mode);
}
int __real_fstat(int, struct stat *);
int __real_faccessat(int, const char *, int, int);
ssize_t __real_readlinkat(int, const char *, char *, size_t);
int __wrap_fstat(int fd, struct stat *info)
{
    return fault.on(Fault::Stat) && fault.hits(fdPath(fd), Fault::Stat) ? -1 : __real_fstat(fd, info);
}
int __wrap_faccessat(int fd, const char *path, int mode, int flags)
{
    return fault.on(Fault::Access) && fault.hits(fdPath(fd), Fault::Access) ? -1 : __real_faccessat(fd, path, mode, flags);
}
ssize_t __wrap_readlinkat(int fd, const char *path, char *target, size_t size)
{
    return fault.on(Fault::Link) && fault.hits(fdPath(fd), Fault::Link) ? -1 : __real_readlinkat(fd, path, target, size);
}
int __wrap_openat(int folder, const char *path, int flags, ...)
{
    va_list rest;
    va_start(rest, flags);
    const int mode = flags & O_CREAT || (flags & O_TMPFILE) == O_TMPFILE ? va_arg(rest, int) : 0;
    va_end(rest);
    if (fault.error && fault.hits(*path == '/' ? QByteArray(path) : fdPath(folder) + '/' + path, Fault::Any))
        return -1;
    return __real_openat(folder, path, flags, mode);
}
ssize_t __wrap_read(int fd, void *buffer, size_t size)
{
    if (fault.on(Fault::Read) && (fault.kind == Fault::Next || ::lseek(fd, 0, SEEK_CUR) > 0) && fault.hits(fdPath(fd), Fault::Read))
        return -1;
    return __real_read(fd, buffer, fault.error && fault.kind == Fault::Read && fdPath(fd) == fault.path ? 1 : size);
}
DIR *__wrap_opendir(const char *path)
{
    if (fault.opens(path))
        return nullptr;
    auto *dir = __real_opendir(path);
    if (dir && fault.error)
        openFolders.insert(dir, {path, 0});
    return dir;
}
dirent *__wrap_readdir(DIR *dir)
{
    if (fault.kind == Fault::Next && fault.hits({}, Fault::Read))
        return nullptr;
    if (const auto open = openFolders.find(dir); open != openFolders.end() && ++open->second > 3 && fault.hits(open->first, Fault::Read))
        return nullptr;
    return __real_readdir(dir);
}
}
// Tests are in /tmp, which can be a mount of its own. With this it looks like one with /.
static bool oneMount = false;
static int noWatch = 0; // Why there isn't any.
extern "C" {
int __real_inotify_add_watch(int, const char *, uint32_t);
int __wrap_inotify_add_watch(int fd, const char *path, uint32_t events)
{
    if (noWatch) {
        errno = noWatch;
        return -1;
    }
    return fault.hits(path, Fault::Any) ? -1 : __real_inotify_add_watch(fd, path, events);
}
long __real_syscall(long, ...);
long __wrap_syscall(long number, ...)
{
    va_list rest;
    va_start(rest, number);
    long values[6];
    for (auto &value : values)
        value = va_arg(rest, long);
    va_end(rest);
    if (number == SYS_openat2) {
        const auto *path = reinterpret_cast<const char *>(values[1]);
        if (fault.hits(path, Fault::Any))
            return -1;
        auto how = *reinterpret_cast<const open_how *>(values[2]);
        if (oneMount)
            how.resolve &= ~quint64(RESOLVE_NO_XDEV);
        return __real_syscall(number, values[0], path, &how, sizeof(how));
    }
    return __real_syscall(number, values[0], values[1], values[2], values[3], values[4], values[5]);
}
}
extern std::chrono::steady_clock::time_point realNow() __asm__("__real__ZNSt6chrono3_V212steady_clock3nowEv");
std::chrono::steady_clock::time_point wrapNow() __asm__("__wrap__ZNSt6chrono3_V212steady_clock3nowEv");
std::chrono::steady_clock::time_point wrapNow() { return realNow() + clockOffset; }

// A folder without any room. A file can be made there, but nothing written.
static QByteArray fullFolder;
extern bool realFlush(QFileDevice *) __asm__("__real__ZN11QFileDevice5flushEv");
bool wrapFlush(QFileDevice *) __asm__("__wrap__ZN11QFileDevice5flushEv");
bool wrapFlush(QFileDevice *file)
{
    return (fullFolder.isEmpty() || !QFile::encodeName(file->fileName()).startsWith(fullFolder)) && realFlush(file);
}

extern void realDesktopFile(KDesktopFile *, const QString &) __asm__("__real__ZN12KDesktopFileC1ERK7QString");
void wrapDesktopFile(KDesktopFile *, const QString &) __asm__("__wrap__ZN12KDesktopFileC1ERK7QString");
void wrapDesktopFile(KDesktopFile *file, const QString &path)
{
    if (onCopy)
        onCopy(QFile::encodeName(path).constData());
    realDesktopFile(file, path);
}

std::function<void(std::string_view)> onReadlink;
extern "C" ssize_t __wrap_readlink(const char *path, char *target, size_t size)
{
    if (fault.hits(path, Fault::Any))
        return -1;
    if (attributionReads) {
        const std::string_view file(path);
        if (file.ends_with("/exe")) {
            ++attributionReads->executables;
        } else if (file.ends_with("/ns/mnt")) {
            ++attributionReads->namespaces;
        }
    }
    if (onReadlink)
        onReadlink(path);
    // A locked process refuses both links, whatever else can be read.
    const std::string_view file(path);
    for (const auto link : {std::string_view("/exe"), std::string_view("/ns/mnt")}) {
        if (file.ends_with(link)
            && ::access((std::string(file.substr(0, file.size() - link.size())) + "/locked").c_str(), F_OK) == 0) {
            errno = EACCES;
            return -1;
        }
    }
    return __real_readlink(path, target, size);
}

class SystemDataTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    // Entries without a found program must not lead to a file without a name.
    void init() { QTest::failOnWarning(QRegularExpression(u"No file name specified"_s)); }
    void distro_data();
    void distro();
    void desktopOfSession_data();
    void desktopOfSession();
    void swaps_data();
    void swaps();
    void systemdApps();
    void systemdAppInventory();
    void displayScope();
    void sessionInventory_data();
    void sessionInventory();
    void duplicateUnits();
    void shellStarts_data();
    void shellStarts();
    void steamPartialTree();
    void steamBoundaries_data();
    void steamBoundaries();
    void steamCpu();
    void steamStarts_data();
    void steamStarts();
    void steamShortcutWithoutWatches();
    void steamGame_data();
    void steamGame();
    void commandRecheck_data();
    void commandRecheck();
    void hiddenPath();
    void largeScript();
    void unreadableScript();
    void changedLauncher_data();
    void changedLauncher();
    void scriptInterpreter();
    void commandLimits();
    void commandScopeMoves();
    void commandMountGuard();
    void changedStart_data();
    void changedStart();
    void changedShells();
    void changedShellsInLogin();
    void actionAfterLastEntry_data();
    void actionAfterLastEntry();
    void cancelledIndex();
    void oldClaimAndParent_data();
    void oldClaimAndParent();
    void brokenCommandPath_data();
    void brokenCommandPath();
    void actionsMatchNew_data();
    void actionsMatchNew();
    void actionsReadAgain_data();
    void actionsReadAgain();
    void processesSeeOnce();
    void programWatch();
    void releasedWatches();
    void scriptOnOverlay_data();
    void scriptOnOverlay();
    void commandOwners();
    void commandRules_data();
    void commandRules();
    void scriptChanges();
    void scriptInPath();
    void windowNameCache();
    void sessionNumber();
    void launcherPrefixes_data();
    void launcherPrefixes();
    void splitApplication();
    void chatGptScope_data();
    void chatGptScope();
    void singleExecutableScope_data();
    void singleExecutableScope();
    void scopedControlPids();
    void scopedControlLocked();
    void movedMainProcess_data();
    void movedMainProcess();
    void movedWithoutLaunchers();
    void incompleteStat();
    void generalPrograms_data();
    void generalPrograms();
    void unitMadeForChild_data();
    void unitMadeForChild();
    void helperOfOtherApp();
    void helperBeforeExec_data();
    void helperBeforeExec();
    void joinedCommandOfOtherApp_data();
    void joinedCommandOfOtherApp();
    void sharedProgram_data();
    void sharedProgram();
    void runtimeBelowOtherApp();
    void startScripts_data();
    void startScripts();
    void severalEntries_data();
    void severalEntries();
    void sameFolder();
    void terminalTabs_data();
    void terminalTabs();
    void entryChangesDuringAction();
    void proofLostBetweenSignals_data();
    void proofLostBetweenSignals();
    void claimChangesDuringAction();
    void driveErrors_data();
    void driveErrors();
    void driveMissing_data();
    void driveMissing();
    void driveRetry();
    void driveProcess_data();
    void driveProcess();
    void driveDuringCheck();
    void driveWarning();
    void driveCommands_data();
    void driveCommands();
    void driveInterrupted_data();
    void driveInterrupted();
    void driveRollback();
    void driveOtherProcess_data();
    void driveOtherProcess();
    void driveTwoProcesses();
    void drivePrepareGap();
    void driveSteam();
    void drivePipe();
    void driveUnused();
    void driveDuringAction_data();
    void driveDuringAction();
    void entryTexts();
    void entryCopy();
    void entryFull();
    void entrySize();
    void driveFileName();
    void driveMounted();
    void driveForgets();
    void stalls_data();
    void stalls();
    void leaveAtEveryRead();
    void stallThenError();
    void noFileAfterRecovery();
    void stallAndReusedPid();
    void stallWhilePreparing();
    void stallBeforeSignal_data();
    void stallBeforeSignal();
    void stallOfWarning();
    void errorInWarning_data();
    void errorInWarning();
    void actionGivenUp_data();
    void actionGivenUp();
    void givenUpAfterError();
    void noRoomForWatches_data();
    void noRoomForWatches();
    void errorWhileGivenUp_data();
    void errorWhileGivenUp();
    void readsOnlyWhileWanted();
    void terminalScope();
    void steamService();
    void sandboxedScopes();
    void loginApplications();
    void attributionCache();
    void attributionOnlyReads();
    void appPssCadence();
    void sharedExecutableAttribution();
    void excludesDbusSubtree_data();
    void excludesDbusSubtree();
    void zombieAndCache();
    void directoryCacheAndParser();
    void launcherMetadataChanges();
    void desktopLinkTargets_data();
    void desktopLinkTargets();
    void cancelVersion();
    void unavailableMemory();
    void hiddenMemory_data();
    void hiddenMemory();
    void hiddenMemoryChanges();
    void memoryOfReusedPid_data();
    void memoryOfReusedPid();
    void plasmaFallback();
    void cpuModel();
    void cpuTopology();
    void cpuTopologyDetails();
    void favoredCores();
    void gpusAndNames();
    void gpuNoWakeSentinels();
    void appCpuDeltaAndSystem_data();
    void appCpuDeltaAndSystem();
    void appCpuEdgeCases();
    void appCpuScopeAccounting();
    void appCpuSampleBeforePss_data();
    void appCpuSampleBeforePss();
};

namespace
{
// A process that refuses its exact memory. Other processes can still read statm.
void hideMemory(Fixture &f, int pid, const QByteArray &statm)
{
    f.pss(pid, 1);
    QVERIFY(QFile::setPermissions(f.dir.filePath(u"proc/%1/smaps_rollup"_s.arg(pid)), {}));
    f.file(u"proc/%1/statm"_s.arg(pid), statm);
}

void memoryStat(Fixture &f, int pid, int start, char state = 'S')
{
    f.file(u"proc/%1/stat"_s.arg(pid), QByteArray::number(pid) + " (app) " + state + QByteArray(" 0").repeated(18) + ' '
               + QByteArray::number(start) + " 0\n");
}
}

void SystemDataTest::hiddenMemory_data()
{
    using Exact = QList<QList<int>>; // PSS, of it files and shmem, in kB with pages of 4 kB.
    using enum AppMemory::Estimate;
    QTest::addColumn<Exact>("readable");
    QTest::addColumn<QByteArrayList>("hidden"); // statm
    QTest::addColumn<int>("pages"); // Expected on top of the PSS.
    QTest::addColumn<int>("less"); // Shared memory in the PSS that isn't counted again, in kB.
    QTest::addColumn<int>("own"); // Pages that leave the system's row.
    QTest::addColumn<AppMemory::Estimate>("estimate");
    QTest::addColumn<bool>("partial");
    using L = QByteArrayList;
    const Exact none, one{{400, 100, 20}}, large{{4000, 900, 100}, {2000, 0, 0}};
    QTest::newRow("exact") << one << L{} << 0 << 0 << 0 << None << false;
    QTest::newRow("one-process") << none << L{"900 115 90 1 0 5 0\n"} << 115 << 0 << 25 << All << false;
    QTest::newRow("shared-once") << none << L{"900 100 90", "900 80 60 1 0 5 0\n", "900 100 95 1 0 5 0\n"} << 130 << 0 << 35 << All << false;
    QTest::newRow("mixed") << one << L{"900 510 500 1 0 5 0\n", "900 5 4 1 0 5 0\n"} << 511 << 120 << 11 << Part << false;
    // The readable processes bring more shared memory than the hidden one has.
    QTest::newRow("mixed-small") << large << L{"900 12 2 1 0 5 0\n"} << 10 << 0 << 10 << Small << false;
    // From 1 % on it matters. Shared memory that is added counts as well.
    QTest::newRow("one-percent") << Exact{{3960, 0, 0}} << L{"900 10 0 1 0 5 0\n"} << 10 << 0 << 10 << Part << false;
    QTest::newRow("less") << Exact{{3964, 0, 0}} << L{"900 10 0 1 0 5 0\n"} << 10 << 0 << 10 << Small << false;
    QTest::newRow("shared-matters") << Exact{{3960, 40, 0}} << L{"900 20 20 1 0 5 0\n"} << 20 << 40 << 0 << Part << false;
    QTest::newRow("shared-elsewhere") << Exact{{3960, 80, 0}} << L{"900 20 20 1 0 5 0\n"} << 20 << 80 << 0 << Small << false;
    QTest::newRow("no-memory") << none << L{"0 0 0 0 0 0 0\n", "900 7 3 1 0 5 0\n"} << 7 << 0 << 4 << All << false;
    for (const char *bad : {"", "900 115", "900 115 x", "900 115 116 1 0 5 0", "900 -5 3 1", "900 115.5 90", "900 99999999999999999999 1", "900 9223372036854775807 1"}) {
        QTest::addRow("bad-alone(%s)", bad) << none << L{bad} << 0 << 0 << 0 << None << true;
        QTest::addRow("bad-with-other(%s)", bad) << none << L{bad, "900 115 90 1 0 5 0\n"} << 115 << 0 << 25 << All << true;
    }
}

void SystemDataTest::hiddenMemory()
{
    QFETCH(QList<QList<int>>, readable);
    QFETCH(QByteArrayList, hidden);
    QFETCH(int, pages);
    QFETCH(int, less);
    QFETCH(int, own);
    QFETCH(AppMemory::Estimate, estimate);
    QFETCH(bool, partial);
    const int page = int(::sysconf(_SC_PAGESIZE) / 1024);
    Fixture f;
    f.file(u"proc/meminfo"_s, "MemTotal: 9000000 kB\nMemAvailable: 4000000 kB\n");
    f.desktop(u"vault"_s, "Vault");
    QByteArray pids;
    int pid = 40, exact = 0, exactOwn = 0;
    for (const auto &process : readable) {
        f.file(u"proc/%1/smaps_rollup"_s.arg(++pid), "Rss: 9000 kB\nPss: " + QByteArray::number(process[0] * page / 4) + " kB\nPss_Dirty: 5 kB\nPss_Anon: 7 kB\nPss_File: "
                   + QByteArray::number(process[1] * page / 4) + " kB\nPss_Shmem: " + QByteArray::number(process[2] * page / 4) + " kB\n");
        f.file(u"proc/%1/statm"_s.arg(pid), "900 800 1 1 0 5 0\n"); // Never needed.
        exact += process[0] * page / 4;
        exactOwn += (process[0] - process[1]) * page / 4;
    }
    const int first = pid;
    for (const auto &statm : hidden)
        hideMemory(f, ++pid, statm);
    for (int id = 41; id <= pid; ++id) {
        memoryStat(f, id, 100 + id);
        pids += QByteArray::number(id) + '\n';
    }
    f.cgroup(u"app-vault-1.scope"_s, pids);
    const auto rows = readMemory(f.paths, u"System"_s).apps;
    QCOMPARE(rows.size(), 2);
    const auto &app = rows[1], &system = rows[0];
    QCOMPARE(app.id, u"vault"_s);
    const quint64 expected = quint64(exact + pages * page - less * page / 4);
    QCOMPARE(app.kib, expected || first > 40 ? std::optional(expected) : std::nullopt);
    QCOMPARE(app.estimate, estimate);
    QCOMPARE(app.partial, partial);
    QCOMPARE(system.kib, std::optional<quint64>(5000000 - exactOwn - own * page));
    QCOMPARE(system.estimate, app.approximate() ? AppMemory::Estimate::Part : AppMemory::Estimate::None);
    QCOMPARE(system.partial, partial);
}

// An app can hide or show itself at any time, and an estimate is never reused.
void SystemDataTest::hiddenMemoryChanges()
{
    using Mode = MemoryCollector::PssMode;
    const quint64 page = quint64(::sysconf(_SC_PAGESIZE) / 1024);
    Fixture f;
    f.file(u"proc/meminfo"_s, "MemTotal: 9000000 kB\nMemAvailable: 4000000 kB\n");
    f.desktop(u"vault"_s, "Vault");
    f.cgroup(u"app-vault-1.scope"_s, "41\n");
    memoryStat(f, 41, 100);
    f.pss(41, 300);
    MemoryCollector collector(f.paths);
    const auto check = [&](Mode mode, std::optional<quint64> kib, bool approximate, bool partial) {
        const auto rows = collector.read(u"System"_s, {}, mode).apps;
        QCOMPARE(rows.size(), 2);
        QCOMPARE(rows[1].kib, kib);
        QCOMPARE(rows[1].approximate(), approximate);
        QCOMPARE(rows[1].partial, partial);
    };
    check(Mode::Refresh, 300, false, false);
    hideMemory(f, 41, "900 115 90 1 0 5 0\n");
    check(Mode::Scheduled, 115 * page, true, false);
    f.file(u"proc/41/statm"_s, "900 125 90 1 0 5 0\n");
    check(Mode::Scheduled, 125 * page, true, false);
    QVERIFY(QFile::remove(f.dir.filePath(u"proc/41/smaps_rollup"_s)));
    f.pss(41, 305);
    check(Mode::Scheduled, 305, false, false); // At once, not the last estimate.
    hideMemory(f, 41, "900 125 90 1 0 5 0\n");
    check(Mode::Scheduled, 125 * page, true, false);
    QVERIFY(QFile::remove(f.dir.filePath(u"proc/41/statm"_s)));
    check(Mode::Scheduled, std::nullopt, false, true);
    f.file(u"proc/41/statm"_s, "900 125 90 1 0 5 0\n");
    // Without the file nothing was refused, as on a kernel that doesn't have it.
    QVERIFY(QFile::remove(f.dir.filePath(u"proc/41/smaps_rollup"_s)));
    check(Mode::Scheduled, std::nullopt, false, true);
    f.pss(41, 310);
    check(Mode::Scheduled, 310, false, false);
    // One that has ended is no part of the app any more.
    hideMemory(f, 41, "900 125 90 1 0 5 0\n");
    memoryStat(f, 41, 100, 'Z');
    QCOMPARE(collector.read(u"System"_s, {}, Mode::Refresh).apps.size(), 1);
}

void SystemDataTest::memoryOfReusedPid_data()
{
    QTest::addColumn<bool>("hidden");
    QTest::addColumn<bool>("known"); // Whether the first one still ran when the CPU was read.
    QTest::newRow("exact") << false << true;
    QTest::newRow("exact-ended") << false << false;
    QTest::newRow("hidden") << true << true;
    QTest::newRow("hidden-ended") << true << false;
}

// Another process can get the number just before its memory is read.
void SystemDataTest::memoryOfReusedPid()
{
    QFETCH(bool, hidden);
    QFETCH(bool, known);
    Fixture f;
    f.file(u"proc/meminfo"_s, "MemTotal: 9000000 kB\nMemAvailable: 4000000 kB\n");
    f.desktop(u"vault"_s, "Vault");
    f.cgroup(u"app-vault-1.scope"_s, "41\n");
    memoryStat(f, 41, 100, known ? 'S' : 'Z');
    const auto name = hidden ? u"proc/41/statm"_s : u"proc/41/smaps_rollup"_s;
    if (hidden)
        hideMemory(f, 41, "");
    else
        f.file(name, "");
    // The read waits here until the new process is there.
    const auto fifo = QFile::encodeName(f.dir.filePath(name));
    QVERIFY(QFile::remove(QFile::decodeName(fifo)));
    QCOMPARE(::mkfifo(fifo, 0600), 0);
    const int watch = ::inotify_init1(IN_CLOEXEC);
    QVERIFY(watch >= 0);
    const auto closeWatch = qScopeGuard([watch] { ::close(watch); });
    const int writer = ::open(fifo, O_RDWR | O_CLOEXEC);
    QVERIFY(writer >= 0);
    QVERIFY(::inotify_add_watch(watch, fifo, IN_OPEN) >= 0);
    MemorySnapshot result;
    MemoryCollector collector(f.paths);
    std::jthread reader([&] { result = collector.read(u"System"_s); });
    pollfd events{watch, POLLIN, 0};
    const bool reached = ::poll(&events, 1, 3000) == 1;
    memoryStat(f, 41, 200);
    const QByteArray contents = hidden ? "900 115 90 1 0 5 0\n" : "Pss: 200 kB\nPss_File: 20 kB\nPss_Shmem: 0 kB\n";
    const auto written = ::write(writer, contents.constData(), contents.size());
    if (!reached)
        ::unlink(fifo);
    ::close(writer);
    reader.join();
    QVERIFY(reached);
    QCOMPARE(written, contents.size());
    QCOMPARE(result.apps.size(), 2);
    QVERIFY(!result.apps[1].kib);
    QVERIFY(result.apps[1].partial && !result.apps[1].approximate());
    QCOMPARE(result.apps[0].kib, std::optional<quint64>(5000000));
}

void SystemDataTest::appPssCadence()
{
    using Mode = MemoryCollector::PssMode;
    Fixture fixture;
    const auto setAvailable = [&](int kib) {
        fixture.file(u"proc/meminfo"_s, "MemTotal: 1000 kB\nMemAvailable: " + QByteArray::number(kib) + " kB\n");
    };
    const auto setStart = [&](int pid, int start) {
        fixture.file(u"proc/%1/stat"_s.arg(pid), QByteArray::number(pid) + " (test ) process) S"
                     + QByteArray(" 0").repeated(18) + ' ' + QByteArray::number(start) + " 0\n");
    };
    setAvailable(500);
    fixture.desktop(u"editor"_s, "Editor");
    fixture.cgroup(u"app-editor-123.scope"_s, "42\n");
    setStart(42, 101);
    fixture.pss(42, 100);
    MemoryCollector collector(fixture.paths);
    const auto check = [&](Mode mode, int appKib, int systemKib) {
        const auto result = collector.read(u"System"_s, {}, mode);
        QCOMPARE(result.apps.size(), 2);
        QCOMPARE(result.apps[0].id, u"editor"_s);
        QCOMPARE(result.apps[0].kib, std::optional<quint64>(appKib));
        QCOMPARE(result.apps[1].kib, std::optional<quint64>(systemKib));
        QVERIFY(!result.apps[0].partial);
    };
    check(Mode::Refresh, 100, 490);
    fixture.pss(42, 150);
    setAvailable(450);
    check(Mode::Scheduled, 100, 540);
    check(Mode::Scheduled, 150, 490);

    setStart(42, 201); // A replacement process has the same PID.
    fixture.pss(42, 225);
    check(Mode::Scheduled, 225, 415);
    fixture.cgroup(u"app-editor-123.scope"_s, "42\n43\n");
    setStart(43, 301);
    fixture.pss(42, 320);
    fixture.pss(43, 100);
    check(Mode::Scheduled, 420, 310);

    fixture.pss(43, 120);
    check(Mode::Refresh, 440, 290); // An exposed window starts with fresh PSS.
    QVERIFY(QFile::remove(fixture.dir.filePath(u"proc/43/smaps_rollup"_s)));
    const auto partial = collector.read(u"System"_s, {}, Mode::Scheduled);
    QCOMPARE(partial.apps.size(), 2);
    QCOMPARE(partial.apps[0].kib, std::optional<quint64>(320));
    QVERIFY(partial.apps[0].partial);
    QVERIFY(partial.apps[1].partial);

    fixture.pss(43, 110);
    check(Mode::Scheduled, 430, 300); // Partial samples never seed the cache.
    fixture.cgroup(u"app-editor-123.scope"_s, "42\n");
    fixture.pss(42, 190);
    check(Mode::Scheduled, 190, 450);
}

void SystemDataTest::distro_data()
{
    QTest::addColumn<QByteArray>("release");
    QTest::addColumn<QString>("expectedBanner");
    QTest::addColumn<QString>("expectedPretty");
    QTest::newRow("Fedora") << QByteArray("NAME=\"Fedora Linux\"\nVERSION_ID=43\nPRETTY_NAME=\"Fedora Linux 43 (KDE)\"\n")
                           << u"Fedora Linux 43"_s << u"Fedora Linux 43 (KDE)"_s;
    QTest::newRow("already-versioned") << QByteArray("NAME=\"Fedora Linux 43 (KDE)\"\nVERSION_ID=43\nPRETTY_NAME=Fedora\n")
                                      << u"Fedora Linux 43 (KDE)"_s << u"Fedora"_s;
    QTest::newRow("Ubuntu") << QByteArray("NAME=Ubuntu\nVERSION_ID=\"26.04\"\nPRETTY_NAME=\"Ubuntu 26.04 LTS\"\n")
                           << u"Ubuntu 26.04"_s << u"Ubuntu 26.04 LTS"_s;
    QTest::newRow("Debian") << QByteArray("NAME=\"Debian GNU/Linux\"\nVERSION_ID=13\nPRETTY_NAME=\"Debian GNU/Linux 13\"\n")
                           << u"Debian GNU/Linux 13"_s << u"Debian GNU/Linux 13"_s;
    QTest::newRow("Arch") << QByteArray("NAME=\"Arch Linux\"\nPRETTY_NAME=\"Arch Linux\"\n")
                         << u"Arch Linux"_s << u"Arch Linux"_s;
    QTest::newRow("CachyOS") << QByteArray("NAME=\"CachyOS Linux\"\nVERSION_ID=2026\nBUILD_ID=rolling\nPRETTY_NAME=CachyOS\n")
                            << u"CachyOS Linux"_s << u"CachyOS"_s;
    QTest::newRow("Tumbleweed") << QByteArray("NAME=\"openSUSE Tumbleweed\"\nVERSION_ID=20261120\nPRETTY_NAME=\"openSUSE Tumbleweed\"\n")
                               << u"openSUSE Tumbleweed"_s << u"openSUSE Tumbleweed"_s;
    QTest::newRow("NixOS") << QByteArray("NAME=NixOS\nVERSION_ID=\"26.05\"\nPRETTY_NAME=\"NixOS 26.05 (Yarara)\"\n")
                          << u"NixOS 26.05"_s << u"NixOS 26.05 (Yarara)"_s;
    QTest::newRow("Alpine") << QByteArray("NAME=\"Alpine Linux\"\nVERSION_ID=3.24.0\nPRETTY_NAME=\"Alpine Linux v3.24\"\n")
                           << u"Alpine Linux 3.24.0"_s << u"Alpine Linux v3.24"_s;
    QTest::newRow("escaped") << QByteArray("NAME=\"Example \\\"Edition\\\"\"\nPRETTY_NAME='Example Linux'\n")
                            << u"Example \"Edition\""_s << u"Example Linux"_s;
}

void SystemDataTest::distro()
{
    QFETCH(QByteArray, release);
    QFETCH(QString, expectedBanner);
    QFETCH(QString, expectedPretty);
    Fixture fixture;
    fixture.file(u"usr/lib/os-release"_s, release);
    fixture.file(u"proc/sys/kernel/osrelease"_s, "7.0.1-test\n");
    fixture.file(u"usr/share/wayland-sessions/plasma.desktop"_s,
                 "[Desktop Entry]\nName=Plasma\nX-KDE-PluginInfo-Version=6.8.3\n");
    const auto result = readMachineInfo(fixture.paths);
    QCOMPARE(result.bannerName, expectedBanner);
    QCOMPARE(result.prettyName, expectedPretty);
    QCOMPARE(result.kernelRelease, u"7.0.1-test"_s);
    QCOMPARE(desktop(fixture.paths), u"KDE Plasma 6.8.3"_s);
    fixture.file(u"etc/os-release"_s, "NAME=Local\nPRETTY_NAME=Local\n");
    QCOMPARE(readMachineInfo(fixture.paths).bannerName, u"Local"_s);
}

void SystemDataTest::swaps_data()
{
    QTest::addColumn<QByteArray>("contents");
    QTest::addColumn<QString>("firstPath");
    QTest::addColumn<int>("count");
    QTest::newRow("empty") << QByteArray() << QString() << 0;
    QTest::newRow("zram") << QByteArray("/dev/zram0 partition 1024 0 10\n") << u"/dev/zram0"_s << 1;
    QTest::newRow("partition") << QByteArray("/dev/nvme0n1p2 partition 1024 0 -2\n") << u"/dev/nvme0n1p2"_s << 1;
    QTest::newRow("file") << QByteArray("/var/swap\\040file file 1024 0 -2\n") << u"/var/swap file"_s << 1;
    QTest::newRow("non-octal") << QByteArray("/var/swap\\+40file file 1024 0 -2\n") << u"/var/swap\\+40file"_s << 1;
    QTest::newRow("multiple") << QByteArray("/dev/zram0 partition 1024 0 10\n/swapfile file 1024 0 -2\n")
                             << u"/dev/zram0"_s << 2;
    QTest::newRow("malformed") << QByteArray("/swapfile file ? 0 -2\n") << QString() << -1;
}

void SystemDataTest::swaps()
{
    QFETCH(QByteArray, contents);
    QFETCH(QString, firstPath);
    QFETCH(int, count);
    Fixture fixture;
    fixture.file(u"proc/swaps"_s, SwapHeader + contents);
    const auto memory = readMemory(fixture.paths, u"Linux"_s);
    if (count < 0) {
        QVERIFY(!memory.swaps);
        return;
    }
    QVERIFY(memory.swaps);
    QCOMPARE(memory.swaps->size(), count);
    if (count > 0) {
        QCOMPARE(memory.swaps->front().path, firstPath);
        QCOMPARE(memory.swaps->front().kib, 1024);
    }
}

void SystemDataTest::systemdApps()
{
    Fixture fixture;
    fixture.file(u"proc/meminfo"_s, "MemTotal: 10000 kB\nMemAvailable: 5000 kB\n");
    fixture.desktop(u"my-browser"_s, "Browser");
    fixture.desktop(u"org.example.Paint"_s, "Paint");
    fixture.desktop(u"book_reader"_s, "Book Reader");
    fixture.desktop(u"folder/tool"_s, "Tool");
    fixture.desktop(u"hidden"_s, "Hidden", "Hidden=true\n", u"user-data"_s);
    fixture.desktop(u"hidden"_s, "Overridden");
    fixture.desktop(u"gnome-only"_s, "Gnome only", "OnlyShowIn=GNOME;\n");
    fixture.desktop(u"excluded"_s, "Excluded", "NoDisplay=true\n");
    fixture.desktop(u"dbus-example"_s, "D-Bus helper");
    fixture.desktop(u"autostart"_s, "Z Autostart");
    fixture.cgroup(u"app-my\\x2dbrowser@uuid.service"_s, "101\n102\n");
    fixture.cgroup(u"app-my\\x2dbrowser-550e8400-e29b-41d4-a716-446655440000.scope"_s, "101\n0\nlost\n");
    fixture.cgroup(u"app-my\\x2dbrowser-550e8400-e29b-41d4-a716-446655440000.scope/child"_s, "103\n999\n");
    fixture.cgroup(u"app-flatpak-org.example.Paint-7.scope"_s, "104\n");
    fixture.cgroup(u"snap.book.reader.74e84b05-cf8b-46f6-938a-eae575c215a9.scope"_s, "105\n");
    fixture.cgroup(u"tools.slice/app-folder\\x2dtool.service"_s, "106\n");
    fixture.cgroup(u"app-hidden@uuid.service"_s, "200\n");
    fixture.cgroup(u"app-gnome\\x2donly@uuid.service"_s, "200\n");
    fixture.cgroup(u"app-excluded@uuid.service"_s, "200\n");
    fixture.cgroup(u"app-autostart@autostart.service"_s, "210\n");
    fixture.cgroup(u"app-dbus-example@uuid.service"_s, "200\n");
    fixture.cgroup(u"app-unknown@uuid.service"_s, "200\n");
    fixture.pss(101, 100);
    fixture.pss(102, 200);
    fixture.pss(103, 300);
    fixture.pss(104, 400);
    fixture.pss(105, 500);
    fixture.file(u"proc/106/stat"_s, "106 (tool) S 1\n");
    fixture.pss(200, 900);
    fixture.pss(210, 150);

    const auto memory = readMemory(fixture.paths, u"Linux"_s);
    fixture.verifyProcessOwners(memory.apps);
    QCOMPARE(memory.total, 10000);
    QCOMPARE(memory.available, 5000);
    QCOMPARE(memory.apps.size(), 6);
    QCOMPARE(memory.apps[0].id, u"book_reader"_s);
    QCOMPARE(memory.apps[0].kib, 500);
    QCOMPARE(memory.apps[1].id, u"my-browser"_s);
    QCOMPARE(memory.apps[1].icon, u"test-app"_s);
    QVERIFY(!memory.apps[1].pids.contains(u"101"_s)); // Listed by both units.
    QCOMPARE(memory.apps[1].kib, 500);
    QVERIFY(!memory.apps[1].partial);
    QCOMPARE(memory.apps[2].name, u"Linux"_s);
    QCOMPARE(memory.apps[2].kib, 3900);
    QVERIFY(memory.apps[2].partial);
    QCOMPARE(memory.apps[3].id, u"org.example.Paint"_s);
    QCOMPARE(memory.apps[3].kib, 400);
    QCOMPARE(memory.apps[4].id, u"folder-tool"_s);
    QVERIFY(!memory.apps[4].kib);
    QVERIFY(memory.apps[4].partial);
    QCOMPARE(memory.apps[5].id, u"autostart"_s);
    QCOMPARE(memory.apps[5].pids, QSet<QString>{u"210"_s});
    QCOMPARE(memory.apps[5].kib, 150);

    fixture.file(u"proc/meminfo"_s, "MemTotal: 10000 kB\nMemAvailable: 9999 kB\n");
    QCOMPARE(readMemory(fixture.paths, u"Linux"_s).apps[2].kib, 0);
}

void SystemDataTest::systemdAppInventory()
{
    Fixture fixture;
    fixture.desktop(u"background"_s, "Background", "Exec=/fixture/background\n");
    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor\n");
    fixture.proc(100, 1, u"/fixture/background"_s);
    fixture.proc(101, 1, u"/fixture/editor"_s);
    fixture.pss(100, 5000);
    fixture.pss(101, 1200);

    const auto manager = fixture.paths.path(u"sys/fs/cgroup/user.slice/user-%1.slice/user@%1.service"_s.arg(fixture.paths.uid));
    const auto slice = QDir(manager).filePath(u"app.slice"_s);
    MemoryCollector collector(fixture.paths);
    const auto ids = [&] {
        QStringList result;
        const auto apps = collector.read(u"Linux"_s).apps;
        fixture.verifyProcessOwners(apps);
        for (const auto &app : apps) {
            result.append(app.id);
        }
        return result;
    };
    const QStringList systemOnly{QString()};
    const QStringList withEditor{u"editor"_s, QString()};
    QCOMPARE(ids(), systemOnly);
    QVERIFY(QDir().mkpath(manager));
    QCOMPARE(ids(), systemOnly);
    QVERIFY(QDir().mkpath(slice));
    QCOMPARE(ids(), systemOnly);
    fixture.cgroup(u"app-editor-101.scope"_s, {});
    QCOMPARE(ids(), systemOnly);
    fixture.cgroup(u"app-unknown-101.scope"_s, "101\n");
    QCOMPARE(ids(), withEditor);
    fixture.cgroup(u"app-unknown-101.scope"_s, {});
    fixture.cgroup(u"app-editor-101.scope"_s, "101\n");
    QCOMPARE(ids(), withEditor);
    fixture.cgroup(u"app-editor-101.scope"_s, {});
    QCOMPARE(ids(), systemOnly);
}

void SystemDataTest::displayScope()
{
    Fixture f;
    const auto uid = f.paths.uid;
    const auto base = u"/user.slice/user-%1.slice/"_s.arg(uid);
    const auto scope = base + u"session-c7.scope"_s;
    const auto path = u"proc/%1/cgroup"_s.arg(getpid());
    const auto root = f.paths.path(u"sys/fs/cgroup"_s);
    f.cgroup(u"app-editor-1.scope"_s, {});
    const auto socket = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    QVERIFY(socket >= 0);
    const auto cleanup = qScopeGuard([&] { ::close(socket); });
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    const auto name = QFile::encodeName(f.dir.filePath(u"display"_s));
    QVERIFY(name.size() < qsizetype(sizeof(addr.sun_path)));
    std::memcpy(addr.sun_path, name.constData(), name.size());
    QVERIFY(::bind(socket, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) == 0);
    f.file(path, "0::" + scope.toUtf8() + '\n');
    QVERIFY(MemoryCollector(f.paths).sessionDirectory().isEmpty()); // No display.
    f.paths.waylandSocket = name;
    QVERIFY(MemoryCollector(f.paths).sessionDirectory().isEmpty()); // No listener.
    QVERIFY(::listen(socket, 16) == 0);
    QCOMPARE(unixSocketPeer(name, false, uid + 1), 0);
    MemoryCollector collector(f.paths);
    QCOMPARE(collector.sessionDirectory(), root + scope);
    f.file(path, "0::" + base.toUtf8() + "user@" + QByteArray::number(uid) + ".service/session.slice/kwin.service\n");
    QCOMPARE(collector.sessionDirectory(), root + scope); // Read once.
    QVERIFY(MemoryCollector(f.paths).sessionDirectory().isEmpty());
    f.file(path, "1:name=systemd:/other\n0::" + scope.toUtf8() + "/child/main.scope\n");
    QCOMPARE(MemoryCollector(f.paths).sessionDirectory(), root + scope);
    f.paths.uid++;
    QVERIFY(MemoryCollector(f.paths).sessionDirectory().isEmpty());
    // Even in that user's own login, the display has to be that user's.
    f.file(path, "0::/user.slice/user-" + QByteArray::number(f.paths.uid) + ".slice/session-3.scope\n");
    QVERIFY(MemoryCollector(f.paths).sessionDirectory().isEmpty());
    f.paths.uid = uid;
    for (const auto &bad : {"session-.scope", "session-3.scope.old", "session-3.scope/../other",
                            "user@1.service/session-3.scope", "session-3.scope\n0::/other"}) {
        f.file(path, "0::" + base.toUtf8() + bad + '\n');
        QVERIFY(MemoryCollector(f.paths).sessionDirectory().isEmpty());
    }
    f.file(path, "0::/user.slice/user-999999.slice/session-5.scope\n");
    QVERIFY(MemoryCollector(f.paths).sessionDirectory().isEmpty());
    QVERIFY(QFile::remove(f.dir.filePath(path)));
    QVERIFY(MemoryCollector(f.paths).sessionDirectory().isEmpty());
}

namespace
{
struct CommandFixture : Fixture {
    const QString session = u"/user.slice/user-%1.slice/session-7.scope"_s.arg(paths.uid);
    const QString slice = u"/user.slice/user-%1.slice/user@%1.service/app.slice/"_s.arg(paths.uid);
    const QString chromium = slice + u"app-org.chromium.Chromium-30.scope"_s;
    const QByteArray bin = QFile::encodeName(dir.filePath(u"bin/"_s));
    const QByteArray bundle = bin + "bundle.asar";
    const QByteArray start = "#!/bin/sh\nexec electron39 " + bundle + " \"$@\"\n";
    QMap<QString, QByteArray> members;
    std::function<void()> onAttribution; // After each check, before its answer is used.
    CommandFixture()
    {
        paths.sessionScope = session;
        mount(u"self"_s);
        cgroup(u"other.service"_s, {});
        file(u"proc/self/mountinfo"_s, "11 1 0:1 / / rw - ext4 /dev/a rw\n");
        file(u"bin/tool"_s, "#!/usr/bin/env python3\n");
        file(u"bin/vault"_s, "binary");
        file(u"bin/electron"_s, "binary");
        file(u"bin/python3.14"_s, "binary");
        file(u"bin/bundle.asar"_s, "data");
        file(u"bin/run"_s, start);
        desktop(u"safe"_s, "Safe", "Exec=" + bin + "vault %f\n");
        desktop(u"script"_s, "Script", "Exec=" + bin + "tool %U\n");
        desktop(u"bundle"_s, "Bundle", "Exec=" + bin + "run %u\n");
    }

    std::function<void(AppReader &)> beforeGate; // After every check of a process.
    std::function<void(AppReader &)> onOpen; // After an action has begun, before it asks about apps.

    std::shared_ptr<const EndTargets> prepare(const AppMemory &row, const std::shared_ptr<MemoryCollector> &apps, int &sent,
                                              std::function<void()> onSend = {})
    {
        for (const auto &pid : row.pids)
            file(u"proc/"_s + pid + u"/environ"_s, {});
        EndTaskSource source;
        source.procRoot = dir.filePath(u"proc"_s);
        source.uid = paths.uid;
        const auto reader = std::make_shared<AppReader>(apps);
        source.desktop.apps = reader;
        source.graphicalSessions = [] { return 1; };
        source.openPidfd = [reader, this](int) {
            if (onOpen)
                onOpen(*reader);
            return eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
        };
        source.stalls = [reader] { return reader->reader().stalls(); };
        source.sendSignal = [&sent](int, int) {
            ++sent;
            return 0;
        };
        source.attributedPids = [reader, this](const auto &id, const auto &scopes) {
            auto answer = attributionOf(*reader, id, scopes);
            if (onAttribution)
                onAttribution();
            return answer;
        };
        source.ticket = [reader] { return reader->ticket(); };
        // What happens after a signal comes after the gate, which nothing may read in.
        source.whileTicket = [reader, onSend, this](quint64 ticket, const auto &send) {
            if (beforeGate)
                beforeGate(*reader);
            const bool done = reader->whileTicket(ticket, send);
            if (done && onSend)
                onSend();
            return done;
        };
        return prepareEndTask(row, {}, source);
    }

    void add(int pid, const QByteArray &exe, const QByteArray &command, bool hidden = false,
             int parent = 1, QString scope = {})
    {
        if (scope.isEmpty())
            scope = session;
        const auto prefix = u"proc/%1/"_s.arg(pid);
        const auto name = exe.mid(exe.lastIndexOf('/') + 1).left(15);
        appProcess(pid, parent, QFile::decodeName(exe));
        stat(pid, parent, 0, 10, name);
        file(prefix + u"comm"_s, name + '\n');
        file(prefix + u"cmdline"_s, command);
        if (hidden)
            file(prefix + u"locked"_s, {});
        file(prefix + u"cgroup"_s, "0::" + scope.toUtf8() + '\n');
        members[scope] += QByteArray::number(pid) + '\n';
        file(u"sys/fs/cgroup"_s + scope + u"/cgroup.procs"_s, members.value(scope));
    }
};
}

void SystemDataTest::shellStarts_data()
{
    QTest::addColumn<QByteArray>("kind");
    for (const auto *kind : {"sh","bash","env","login","hidden","chromium","large","option","relative","late",
                             "command","busybox","shared","rival","python","wrong","tab","mount","blocked","flag",
                             "hidden-direct","other-root","no-root","root-change"})
        QTest::newRow(kind) << QByteArray(kind);
}

void SystemDataTest::shellStarts()
{
    QFETCH(QByteArray, kind);
    CommandFixture f;
    const auto path = f.bin + "paint";
    auto script = "#!/bin/bash\n"_ba;
    if (kind == "sh") script = "#!/bin/sh\n";
    if (kind == "env") script = "#!/usr/bin/env bash\n";
    if (kind == "large") script += QByteArray(16385, ' ');
    if (kind == "flag") script = "#!/bin/sh -e\n";
    if (kind == "python") script = "#!/usr/bin/python3\n";
    f.file(u"bin/paint"_s, script);
    f.desktop(u"paint"_s, "Paint", "Exec=" + path + (kind == "shared" ? " other\n" : "\n"));
    if (kind == "rival") f.desktop(u"rival"_s, "Rival", "Exec=" + path + '\n');
    if (kind == "blocked")
        f.file(u"proc/self/mountinfo"_s, "11 1 0:1 / / rw - ext4 /dev/a rw\n12 11 0:4 / " + f.bin.chopped(1) + " rw - nfs server rw\n");
    const auto exe = f.bin + (kind == "wrong" ? "python3" : kind == "busybox" ? "busybox" : "bash");
    f.file(u"bin/bash"_s, "shell");
    auto cmd = "bash\0"_ba;
    if (kind == "login") cmd.prepend('-');
    if (kind == "late") cmd += "file\0"_ba;
    if (kind == "option") cmd += "-e\0"_ba;
    if (kind == "command") cmd += "-c\0"_ba;
    if (kind == "busybox") cmd = "busybox\0sh\0"_ba;
    cmd += (kind == "relative" ? "paint"_ba : path) + '\0';
    const auto scope = kind == "chromium" ? f.chromium : kind == "tab"
        ? f.slice + u"vte-spawn-01234567-1234-1234-1234-123456789abc.scope"_s : f.session;
    const bool disguised = kind == "hidden-direct";
    f.add(20, exe, disguised ? path + '\0' : cmd, disguised || kind == "hidden", 1, scope);
    if (disguised)
        f.file(u"proc/20/comm"_s, "paint\n");
    const auto root = f.dir.filePath(u"proc/20/root"_s);
    f.file(u"other"_s + QFile::decodeName(path), "#!/bin/bash\n# unrelated\n");
    if (kind != "no-root")
        QVERIFY(QFile::link(kind == "other-root" ? f.dir.filePath(u"other"_s) : u"/"_s, root));
    if (kind == "mount") {
        QVERIFY(QFile::remove(f.dir.filePath(u"proc/20/ns/mnt"_s)));
        f.mount(u"20"_s, "mnt:[2]");
    }
    f.add(21, f.bin + "wine-preloader", "wine\0"_ba, false, 20, scope);
    f.add(22, "/bin/wineserver", "server\0"_ba);
    f.add(23, f.bin + "vault", "vault\0"_ba, false, 20, scope);
    auto apps = std::make_shared<MemoryCollector>(f.paths);
    const auto rows = apps->read(u"System"_s).apps;
    f.verifyProcessOwners(*apps, rows);
    const bool valid = kind == "bash" || kind == "env" || kind == "sh" || kind == "root-change";
    const auto owner = apps->readProcessOwners();
    QCOMPARE(owner.value(20), valid ? u"paint"_s : QString());
    QCOMPARE(owner.value(21), owner.value(20));
    QVERIFY(!owner.contains(22));
    QCOMPARE(owner.value(23), u"safe"_s);
    const QSet<QString> expected{u"20"_s, u"21"_s};
    QCOMPARE(apps->scopedControlPids(u"paint"_s, {{u"20"_s, scope},{u"21"_s, scope},{u"23"_s, scope}}).value(),
             valid ? expected : QSet<QString>());
    if (!valid) return;
    const auto row = std::ranges::find(rows, u"paint"_s, &AppMemory::id);
    QVERIFY(row != rows.end());
    f.file(u"bin/wine-preloader"_s, "wine");
    int sent = 0;
    const auto targets = f.prepare(*row, apps, sent);
    QCOMPARE(endTargetCount(*targets), 2);
    QVERIFY(needsWindowRecheck(*targets));
    if (kind == "root-change") {
        QVERIFY(QFile::remove(root));
        QVERIFY(QFile::link(f.dir.filePath(u"other"_s), root));
        QVERIFY(recheckWindowPids(*targets).isEmpty());
        signalTargets(*targets, SIGTERM);
        endTask(*targets);
        QCOMPARE(sent, 0);
        return;
    }
    f.file(u"proc/20/cmdline"_s, cmd + "other\0"_ba);
    QVERIFY(!recheckWindowPids(*targets).contains(20));
    f.file(u"proc/20/cmdline"_s, "bash\0-c\0other\0"_ba);
    QVERIFY(recheckWindowPids(*targets).isEmpty());
    endTask(*targets);
    QCOMPARE(sent, 0);
}

void SystemDataTest::steamBoundaries_data()
{
    QTest::addColumn<QByteArray>("kind");
    for (const auto *kind : {"outside", "hidden", "gap", "cycle", "alias", "flatpak", "deep", "manager", "lookalike"})
        QTest::newRow(kind) << QByteArray(kind);
}

void SystemDataTest::steamBoundaries()
{
    QFETCH(QByteArray, kind);
    CommandFixture f;
    f.paths.sessionScope.clear();
    const auto app = kind == "flatpak" ? u"com.valvesoftware.Steam"_s : kind == "alias" ? u"Steam"_s : u"steam"_s;
    const auto scope = f.slice + (kind == "flatpak" ? u"app-flatpak-com.valvesoftware.Steam-12.scope"_s
                                                   : u"app-"_s + app + u"@1.service"_s);
    const auto outside = f.slice.chopped(10) + u"background.slice/helper.service"_s;
    f.desktop(app, "Client", "Exec=" + f.bin + "client\n");
    f.file(u"bin/client"_s, "binary");
    if (kind == "manager" || kind == "lookalike")
        f.add(19, "/usr/lib/systemd/systemd", {}, true, 1, kind == "manager" ? f.slice.chopped(10) + u"init.scope"_s : outside);
    if (kind == "deep")
        f.add(19, "/usr/lib/systemd/systemd", {}, false, 1, outside);
    f.add(20, f.bin + "client", {}, false, kind == "deep" || kind == "manager" || kind == "lookalike" ? 19 : 1, scope);
    const bool external = kind == "outside" || kind == "hidden" || kind == "gap" || kind == "cycle";
    if (kind != "gap")
        f.add(30, kind == "cycle" ? "/bin/helper" : "/opt/steamrt64/reaper", {}, kind == "hidden",
              kind == "cycle" ? 31 : 20, kind == "hidden" ? outside : scope);
    f.add(31, "/bin/helper", {}, false, 30, external ? outside : scope);
    f.add(32, f.bin + "vault", {}, false, 31, scope);
    QVERIFY(QFile::remove(f.dir.filePath(u"proc/32/ns/mnt"_s)));
    f.mount(u"32"_s, "mnt:[2]");
    QSet<QString> expected{u"20"_s};
    if (kind == "deep") {
        for (int i = 40; i < 140; ++i) {
            f.add(i, f.bin + "client", {}, false, i == 40 ? 20 : i - 1, scope);
            expected.insert(QString::number(i));
        }
    }
    auto apps = std::make_shared<MemoryCollector>(f.paths);
    int visits = 0;
    onReadlink = [&](std::string_view path) {
        if (path.ends_with("/19/exe"))
            ++visits;
    };
    const auto clear = qScopeGuard([] { onReadlink = {}; });
    const auto rows = apps->read(u"System"_s).apps;
    const auto row = std::ranges::find(rows, app, &AppMemory::id);
    if (kind == "lookalike") {
        QVERIFY(row == rows.end());
        QVERIFY(apps->scopedControlPids(app, {{u"20"_s, scope}}).value().isEmpty());
        return;
    }
    QVERIFY(row != rows.end());
    if (kind == "deep") {
        // One outside ancestor shared by the whole chain. No missing
        // check and no second walk within a single inventory.
        QCOMPARE(visits, 1);
        visits = 0;
        QCOMPARE(apps->scopedControlPids(app, row->scopes).value(), expected);
        QCOMPARE(visits, 1);
    }
    // Even a stale row must lose the game before preparation.
    auto stale = *row;
    stale.pids.insert(u"32"_s);
    stale.scopes.insert(u"32"_s, scope);
    int sent = 0;
    const auto targets = f.prepare(stale, apps, sent);
    QCOMPARE(endTargetCount(*targets), expected.size());
    QVERIFY(needsWindowRecheck(*targets));
    QVERIFY(!recheckWindowPids(*targets).contains(32));
    signalTargets(*targets, SIGTERM);
    endTask(*targets);
    QCOMPARE(sent, 2 * expected.size());
    QCOMPARE(row->pids, expected);
    f.verifyProcessOwners(*apps, rows);
}

void SystemDataTest::steamPartialTree()
{
    CommandFixture f;
    f.paths.sessionScope.clear();
    const auto scope = f.slice + u"app-steam@1.service"_s;
    f.desktop(u"steam"_s, "Steam", "Exec=" + f.bin + "client\n");
    f.file(u"bin/client"_s, "program");
    f.add(20, f.bin + "client", {}, false, 1, scope);
    f.add(21, f.bin + "client", {}, false, 20, scope);
    auto apps = std::make_shared<MemoryCollector>(f.paths);
    const auto rows = apps->read(u"System"_s).apps;
    const auto row = std::ranges::find(rows, u"steam"_s, &AppMemory::id);
    QVERIFY(row != rows.end());
    int sent = 0;
    auto targets = f.prepare(*row, apps, sent);
    QCOMPARE(endTargetCount(*targets), 2);
    // A launcher is now below reaper but cgroup.procs missed its parent.
    f.add(30, "/opt/steamrt64/reaper", {}, false, 20, scope);
    f.stat(21, 30);
    f.file(u"sys/fs/cgroup"_s + scope + u"/cgroup.procs"_s, "20\n21\n");
    const auto windows = recheckWindowPids(*targets);
    endTask(*targets);
    QCOMPARE(sent, 1);
    QCOMPARE(windows, QSet<int>{20});
    // The first send changes the second target's tree. The pidfd, unit
    // and executable stay the same. Recheck ancestry for the second send.
    f.stat(21, 20);
    f.stat(30, 1);
    f.file(u"sys/fs/cgroup"_s + scope + u"/cgroup.procs"_s, "20\n21\n30\n");
    sent = 0;
    targets = f.prepare(*row, apps, sent, [&] {
        f.stat(20, 30);
        f.stat(21, 30);
    });
    QCOMPARE(endTargetCount(*targets), 2);
    signalTargets(*targets, SIGTERM);
    QCOMPARE(sent, 1);
}

void SystemDataTest::steamCpu()
{
    CommandFixture f;
    f.paths.sessionScope.clear();
    const auto unit = f.slice + u"app-steam@1.service"_s;
    f.desktop(u"steam"_s, "Client", "Exec=/opt/steam\n");
    f.add(20, "/opt/steam", {}, false, 1, unit);
    f.add(21, "/opt/steamrt64/reaper", {}, false, 20, unit);
    f.add(22, "/opt/game", {}, false, 21, unit);
    const auto cpu = u"sys/fs/cgroup"_s + unit + u"/cpu.stat"_s;
    f.file(cpu, "usage_usec 10000000\n");
    f.file(u"proc/stat"_s, "cpu 1000 0 0 9000 0 0 0 0\n");
    MemoryCollector collector(f.paths);
    collector.read(u"System"_s, {}, MemoryCollector::PssMode::Refresh);
    f.file(cpu, "usage_usec 11000000\n");
    f.file(u"proc/stat"_s, "cpu 1200 0 0 9800 0 0 0 0\n");
    f.stat(20, 1, 30);
    f.stat(22, 21, 70);
    const auto rows = collector.read(u"System"_s, {}, MemoryCollector::PssMode::Scheduled).apps;
    const auto client = std::ranges::find(rows, u"steam"_s, &AppMemory::id);
    QVERIFY(client != rows.end());
    QCOMPARE(client->cpuPercent, 3.0);
    QCOMPARE(client->kib, 100);
}

void SystemDataTest::steamStarts_data()
{
    QTest::addColumn<QByteArray>("kind");
    for (const auto *kind : {"login","plasma","old","overlay","deleted","hidden","missing","shared","mount","other",
                             "prefix","suffix","rival","orphan","reparent","container","changed","below","unreadable",
                             "kwin","kwin-readable","kwin-other","kwin-wrapper","kwin-peer","kwin-parent",
                             "kwin-scope","kwin-missing","kwin-moved","kwin-change"})
        QTest::newRow(kind) << QByteArray(kind);
}

void SystemDataTest::steamStarts()
{
    QFETCH(QByteArray, kind);
    CommandFixture f;
    const auto unit = f.slice + u"app-steam@1.service"_s;
    const bool named = kind == "plasma" || kind == "reparent" || kind == "container" || kind == "changed"
        || kind == "below" || kind == "unreadable";
    if (named) f.paths.sessionScope.clear();
    const auto scope = named ? unit : kind == "other" ? f.chromium : f.session;
    if (kind == "overlay") f.file(u"proc/self/mountinfo"_s, "11 1 0:1 / / rw - overlay overlay rw\n");
    if (kind != "missing")
        f.desktop(u"steam"_s, "Client", "Exec=/opt/steam" + (kind == "hidden" ? "\nHidden=true\n"_ba :
                  kind == "shared" ? " other\n"_ba : "\n"_ba));
    const auto folder = f.bin + (kind == "old" ? "ubuntu12_32/" : kind == "prefix" ? "mysteamrt64/" : "steamrt64/");
    const auto suffix = kind == "deleted" ? " (deleted)"_ba : QByteArray();
    const auto client = folder + (kind == "suffix" ? "steam2" : "steam") + suffix;
    if (kind == "rival") f.desktop(u"rival"_s, "Other", "Exec=" + client + '\n');
    f.file(u"bin/"_s + QFile::decodeName(client.sliced(f.bin.size())), "client");
    f.file(u"bin/helper"_s, "helper");
    if (kind == "login") {
        f.add(10, "/usr/bin/labwc", {}, true);
        f.paths.sessionPeer = u"10"_s;
    }
    if (kind.startsWith("kwin")) {
        f.add(10, kind == "kwin-wrapper" ? "/other/kwin_wayland_wrapper" : "/usr/bin/kwin_wayland_wrapper", {}, false);
        f.paths.sessionPeer = kind == "kwin-peer" ? u"13"_s : u"10"_s;
        f.add(11, kind == "kwin-other" ? "/bin/helper" : "/usr/bin/kwin_wayland", {},
              kind != "kwin-readable" && kind != "kwin-missing", kind == "kwin-parent" ? 13 : 10,
              kind == "kwin-scope" ? f.chromium : f.session);
        if (kind == "kwin-parent")
            f.add(13, "/bin/helper", {}, false, 10);
        if (kind == "kwin-missing")
            QVERIFY(QFile::remove(f.dir.filePath(u"proc/11/exe"_s)));
        if (kind == "kwin-moved")
            f.file(u"proc/11/cgroup"_s, "0::/other\n");
        f.add(12, "/usr/bin/lxqt-session", {}, false, 11);
    }
    f.add(20, client, {}, false, kind == "login" ? 10 : kind.startsWith("kwin") ? 12 : 1, scope);
    f.add(21, f.bin + "helper", {}, false, 20, scope);
    const auto isolate = [&](int pid) {
        QVERIFY(QFile::remove(f.dir.filePath(u"proc/%1/ns/mnt"_s.arg(pid))));
        f.mount(QString::number(pid), "mnt:[2]");
    };
    if (kind == "mount") isolate(20);
    isolate(21);
    f.add(30, folder + "reaper" + suffix, {}, false, kind == "reparent" || kind == "orphan" ? 1 : 21, scope);
    f.add(31, kind == "below" ? "/opt/steam"_ba : "game"_ba, {}, false, 30, scope);
    f.add(32, "/bin/game", {}, false, 31, scope);
    isolate(32);
    if (kind == "container" || kind == "login") isolate(30);
    if (kind == "unreadable") QVERIFY(QFile::remove(f.dir.filePath(u"proc/30/exe"_s)));
    f.add(33, f.bin + "vault", {}, false, 31, scope);
    auto apps = std::make_shared<MemoryCollector>(f.paths);
    const auto rows = apps->read(u"System"_s).apps;
    f.verifyProcessOwners(*apps, rows);
    const auto owners = apps->readProcessOwners();
    const bool valid = named || kind == "kwin" || kind == "kwin-readable" || kind == "kwin-change"
        || kind == "login" || kind == "old" || kind == "overlay" || kind == "deleted" || kind == "orphan";
    QCOMPARE(owners.value(20) == u"steam", valid);
    if (kind == "rival") QCOMPARE(owners.value(20), u"rival"_s);
    QHash<QString, QString> targets;
    for (int pid : {20,21,30,31,32,33}) targets.insert(QString::number(pid), scope);
    if (kind.startsWith("kwin")) {
        for (int pid : {10,11,12})
            targets.insert(QString::number(pid), scope);
    }
    const QSet<QString> expected{u"20"_s, u"21"_s};
    QCOMPARE(apps->scopedControlPids(u"steam"_s, targets).value(), valid ? expected : QSet<QString>());
    if (!valid) return;
    QCOMPARE(owners.value(33), u"safe"_s);
    const auto row = std::ranges::find(rows, u"steam"_s, &AppMemory::id);
    QVERIFY(row != rows.end());
    QCOMPARE(row->pids, expected);
    int sent = 0;
    const auto prepared = f.prepare(*row, apps, sent);
    QCOMPARE(endTargetCount(*prepared), 2);
    QVERIFY(needsWindowRecheck(*prepared));
    if (kind == "kwin-change") {
        QCOMPARE(recheckWindowPids(*prepared), (QSet<int>{20,21}));
        f.file(u"proc/11/comm"_s, "helper\n");
        QVERIFY(recheckWindowPids(*prepared).isEmpty());
        endTask(*prepared);
        signalTargets(*prepared, SIGTERM);
        QCOMPARE(sent, 0);
        return;
    }
    if (kind == "changed") {
        f.stat(21, 30);
        f.stat(30, 20);
        QCOMPARE(recheckWindowPids(*prepared), QSet<int>{20});
    }
    endTask(*prepared);
    QCOMPARE(sent, kind == "changed" ? 1 : 2);
    sent = 0;
    signalTargets(*prepared, SIGTERM);
    QCOMPARE(sent, kind == "changed" ? 1 : 2);
}

void SystemDataTest::steamShortcutWithoutWatches()
{
    CommandFixture f;
    f.paths.sessionScope.clear();
    const auto unit = f.slice + u"app-app42.slice/app-steam-app42-30.scope"_s;
    f.add(30, "/bin/game", {}, false, 1, unit);
    const auto shortcut = "Exec=steam steam://rungameid/42\n"_ba;
    f.desktop(u"game"_s, "First", shortcut);
    exhaustWatches = true;
    const auto restore = qScopeGuard([] { exhaustWatches = false; });
    MemoryCollector apps(f.paths);
    const auto id = u"steam/42"_s;
    const auto name = [&] {
        const auto rows = apps.read(u"System"_s).apps;
        const auto row = std::ranges::find(rows, id, &AppMemory::id);
        return row == rows.end() ? QString() : row->name;
    };
    QCOMPARE(name(), u"First"_s);
    QVERIFY(!listChanged(apps));
    f.desktop(u"game"_s, "Edited", shortcut);
    QCOMPARE(name(), u"Edited"_s);
    QVERIFY(listChanged(apps));
    QVERIFY(!listChanged(apps));
    f.desktop(u"game"_s, "Other", "Exec=steam steam://rungameid/43\n");
    QVERIFY(listChanged(apps));
    QHash<QString, MemoryCollector::ProcessApplication> labels;
    QCOMPARE(apps.readProcessOwners({}, nullptr, nullptr, &labels).value(30), id);
    QCOMPARE(labels.value(id).name, u"Steam game 42"_s);
    QCOMPARE(name(), u"Steam game 42"_s);
}

void SystemDataTest::steamGame_data()
{
    QTest::addColumn<QByteArray>("kind");
    for (const auto *kind : {"plasma","login","shortcut","option","long","wrong-pid","wrong-exe","extra","letters","no-pid","slice","no-client"})
        QTest::newRow(kind) << QByteArray(kind);
}

void SystemDataTest::steamGame()
{
    QFETCH(QByteArray, kind);
    CommandFixture f;
    const auto id = u"steam/42"_s;
    const auto steam = u"steam"_s;
    const auto client = kind == "login" ? f.session : f.slice + u"app-steam@1.service"_s;
    if (kind != "login") f.paths.sessionScope.clear();
    f.desktop(steam, "Client", "Exec=/opt/steam\n");
    f.desktop(u"steam_app_42"_s, "Other", "Exec=/opt/other\n");
    if (kind == "shortcut" || kind == "extra") {
        f.desktop(u"zz"_s, "Later", "Exec=steam steam://rungameid/42 %U\n");
        f.desktop(u"aa"_s, "First", kind == "extra" ? "Exec=steam steam://rungameid/42 extra\n" : "Exec=steam steam://rungameid/42\n");
        if (kind == "shortcut") f.desktop(u"ab"_s, "Second", "Exec=steam steam://rungameid/42\n");
    }
    auto unit = f.slice + u"app-app42.slice/app-steam-app42-30.scope"_s;
    if (kind == "wrong-pid") unit.replace(u"-30."_s, u"-20."_s);
    if (kind == "letters") unit.replace(u"42-30"_s, u"4a-30"_s);
    if (kind == "no-pid") unit.replace(u"-30."_s, u"."_s);
    if (kind == "slice") unit.replace(u"/app.slice/"_s, u"/session.slice/"_s);
    f.file(u"bin/steamrt64/steam"_s, "client");
    f.file(u"bin/steamrt64/reaper"_s, "wrapper");
    f.add(20, f.bin + "steamrt64/steam", {}, false, 1, client);
    const auto folder = kind == "long" ? QByteArray(101, 'a') : "F\x01o\xe2\x80\xaeo"_ba;
    auto command = "reaper\0/lib/steamapps/common/Runtime/a\0/games/steamapps/common/"_ba + folder + "/start\0"_ba;
    if (kind == "option") command = "reaper\0--opt=/lib/steamapps/common/Wrong/a\0"_ba;
    f.add(30, f.bin + (kind == "wrong-exe" ? "vault" : "steamrt64/reaper"), command, false, 20, unit);
    f.add(31, f.bin + "vault", {}, false, 30, unit);
    QVERIFY(QFile::remove(f.dir.filePath(u"proc/31/ns/mnt"_s)));
    f.mount(u"31"_s, "mnt:[2]");
    if (kind == "no-client") {
        f.file(u"sys/fs/cgroup"_s + client + u"/cgroup.procs"_s, {});
        f.stat(30, 1);
    }
    const int watch = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    QVERIFY(watch >= 0);
    const auto cleanup = qScopeGuard([watch]{ ::close(watch); });
    QVERIFY(inotify_add_watch(watch, QFile::encodeName(f.dir.filePath(u"proc/30/cmdline"_s)), IN_OPEN) >= 0);
    auto apps = std::make_shared<MemoryCollector>(f.paths);
    const auto rows = apps->read(u"System"_s).apps;
    const auto row = std::ranges::find(rows, id, &AppMemory::id);
    if (kind == "letters" || kind == "no-pid" || kind == "slice") {
        QVERIFY(row == rows.end());
        QVERIFY(apps->scopedControlPids(id, {{u"30"_s, unit}}).value().isEmpty());
        return;
    }
    QVERIFY(row != rows.end());
    const bool fallback = kind == "long" || kind == "option" || kind.startsWith("wrong");
    QCOMPARE(row->name, kind == "shortcut" ? u"First"_s : fallback ? u"Steam game 42"_s : u"Foo"_s);
    char buffer[4096];
    const auto reads = ::read(watch, buffer, sizeof(buffer));
    QCOMPARE(reads > 0, !kind.startsWith("wrong") && kind != "shortcut");
    f.verifyProcessOwners(*apps, rows);
    QHash<QString, MemoryCollector::ProcessApplication> labels;
    QCOMPARE(apps->readProcessOwners({}, nullptr, nullptr, &labels).value(31), id);
    QCOMPARE(labels.value(id).name, row->name);
    const QSet<QString> game{u"30"_s, u"31"_s};
    QCOMPARE(row->pids, game);
    const QHash<QString, QString> scopes{{u"20"_s, client}, {u"30"_s, unit}, {u"31"_s, unit}};
    const QSet<QString> clientPids = kind == "no-client" ? QSet<QString>() : QSet<QString>{u"20"_s};
    QCOMPARE(apps->scopedControlPids(steam, scopes).value(), clientPids);
    EndTaskSource source;
    source.uid = f.paths.uid;
    source.procRoot = f.dir.filePath(u"proc"_s);
    source.desktop.apps = std::make_shared<AppReader>(apps);
    QCOMPARE(desktopCritical(31, source), DesktopCritical::None);
    QCOMPARE(apps->scopedControlPids(id, scopes).value(), game);
    QCOMPARE(::read(watch, buffer, sizeof(buffer)), -1);
    int sent = 0;
    const auto prepared = f.prepare(*row, apps, sent);
    QCOMPARE(recheckWindowPids(*prepared), (QSet<int>{30,31}));
    QVERIFY(needsWindowRecheck(*prepared));
    signalTargets(*prepared, SIGTERM);
    QCOMPARE(sent, 0);
    endTask(*prepared);
    QCOMPARE(sent, 2);
    f.file(u"sys/fs/cgroup"_s + client + u"/cgroup.procs"_s, {});
    f.stat(30, 1);
    QCOMPARE(apps->readProcessOwners().value(31), id);
    QCOMPARE(apps->scopedControlPids(id, scopes).value(), game);
    QCOMPARE(::read(watch, buffer, sizeof(buffer)), -1);
}

void SystemDataTest::commandRecheck_data()
{
    QTest::addColumn<QByteArray>("change");
    for (const auto *change : {"blocked", "blocked-link", "blocked-late", "here-doc", "conditional",
                               "redirect", "continuation", "vertical-tab", "joined", "joined-path",
                               "joined-option", "joined-change", "separate-path",
                               "binary", "oversize", "empty", "unreadable", "valid"})
        QTest::newRow(change) << QByteArray(change);
}

void SystemDataTest::commandRecheck()
{
    QFETCH(QByteArray, change);
    CommandFixture f;
    const auto path = qgetenv("PATH");
    const auto restore = qScopeGuard([&] { qputenv("PATH", path); });
    const auto early = QFile::encodeName(f.dir.filePath(u"early"_s));
    const auto mount = "11 1 0:1 / / rw - ext4 /dev/a rw\n12 11 0:4 / "_ba + early + " rw - nfs server rw\n";
    if (change.startsWith("blocked")) {
        f.file(u"early/run"_s, "#!/bin/sh\nexec other\n");
        QCOMPARE(::chmod((early + "/run").constData(), 0755), 0);
        QCOMPARE(::chmod((f.bin + "run").constData(), 0755), 0);
        auto first = early;
        if (change == "blocked-link") {
            first += "-link";
            QVERIFY(QFile::link(QFile::decodeName(early), QFile::decodeName(first)));
        }
        qputenv("PATH", first + ':' + f.bin.chopped(1));
        f.desktop(u"bundle"_s, "Bundle", "Exec=run %u\n");
        if (change == "blocked-late")
            QVERIFY(QFile::remove(QFile::decodeName(early + "/run")));
        else
            f.file(u"proc/self/mountinfo"_s, mount);
    } else if (change == "vertical-tab") {
        f.file(u"bin/run"_s, "#!/bin/sh\n\vexec electron39 " + f.bundle + "\n");
    } else if (change == "here-doc") {
        f.file(u"bin/run"_s, "#!/bin/sh\ncat <<EOF\nexec electron39 " + f.bundle + "\nEOF\n");
    } else if (change == "conditional") {
        f.file(u"bin/run"_s, f.start + "if true; then exec electron39 \"$file\"; fi\n");
    } else if (change == "redirect") {
        f.file(u"bin/run"_s, f.start + "exec</dev/null electron39 $file\n");
    } else if (change == "continuation") {
        f.file(u"bin/run"_s, "#!/bin/sh\necho \\\nexec electron39 " + f.bundle + "\n");
    } else {
        // Shape of the packaged wrapper, including the prelude and trailing arguments.
        f.file(u"bin/run"_s, "#!/bin/sh\nexport DEV=0\n\n# comment\nulimit -c 0\n"
               "export LIB=/usr/lib/example.so\ncd /usr/lib/app\nexec electron39 " + f.bundle + " $@\n");
        f.desktop(u"rival"_s, "Rival", "Exec=" + f.bin + "other\n");
        QByteArray contents = "binary";
        if (change == "oversize")
            contents = "#!/bin/sh\n" + QByteArray(17000, ' ');
        else if (change == "empty")
            contents.clear();
        f.file(u"bin/other"_s, contents);
        if (change == "unreadable")
            QCOMPARE(::chmod((f.bin + "other").constData(), 0), 0);
    }

    f.file(u"bin/electron39"_s, "binary");
    const auto exe = f.bin + "electron39";
    auto cmd = exe + '\0' + f.bundle + '\0';
    const auto second = f.bundle + " 2/other.asar";
    if (change.startsWith("joined") || change == "separate-path") {
        // Both the short prefix and the full spaced path are registered.
        f.file(u"bin/bundle.asar 2/other.asar"_s, "data");
        f.file(u"bin/two"_s, "#!/bin/sh\nexec electron39 \"" + second + "\" \"$@\"\n");
        f.desktop(u"second"_s, "Second", "Exec=" + f.bin + "two\n");
        cmd = exe + ' ' + f.bundle + '\0';
        if (change == "joined-path")
            cmd = exe + ' ' + second + '\0';
        else if (change == "joined-option")
            cmd = exe + " --user-data-dir=/tmp/a " + f.bundle + ' ' + second + '\0';
        else if (change == "separate-path")
            cmd = exe + '\0' + second + '\0';
    }
    f.add(20, exe, cmd);
    f.file(u"proc/20/environ"_s, {});
    auto apps = std::make_shared<MemoryCollector>(f.paths);
    EndTaskSource source;
    source.procRoot = f.dir.filePath(u"proc"_s);
    source.uid = f.paths.uid;
    source.desktop.apps = std::make_shared<AppReader>(apps);
    source.graphicalSessions = [] { return 1; };
    source.openPidfd = [](int) { return eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK); };
    int sent = 0;
    source.sendSignal = [&](int, int) { ++sent; return 0; };
    source.attributedPids = [&](const auto &id, const auto &scopes) { return apps->scopedControlPids(id, scopes); };
    AppMemory row;
    row.id = u"bundle"_s;
    row.pids.insert(u"20"_s);
    row.scopes.insert(u"20"_s, f.session);
    const auto targets = prepareEndTask(row, {}, source);
    const bool rival = change == "binary" || change == "oversize" || change == "empty" || change == "unreadable";
    if (change == "joined-change") {
        QCOMPARE(endTargetCount(*targets), 1);
        f.file(u"proc/20/cmdline"_s, exe + ' ' + second + '\0');
    } else if (change == "blocked-late") {
        QCOMPARE(endTargetCount(*targets), 1);
        f.file(u"proc/self/mountinfo"_s, mount);
    } else if (rival) {
        QCOMPARE(endTargetCount(*targets), 1);
        QCOMPARE(apps->readProcessOwners().value(20), row.id);
        if (change == "unreadable")
            QCOMPARE(::chmod((f.bin + "other").constData(), 0755), 0);
        f.file(u"bin/other"_s, f.start);
    }
    const auto windows = recheckWindowPids(*targets);
    endTask(*targets);
    const bool valid = change == "valid" || change == "joined";
    QCOMPARE(sent, int(valid));
    QCOMPARE(windows.contains(20), valid);
    QCOMPARE(apps->readProcessOwners().value(20) == row.id, valid);
    const auto fresh = MemoryCollector(f.paths).readProcessOwners().value(20);
    QCOMPARE(fresh == row.id, valid);
    if (change == "separate-path") {
        QCOMPARE(fresh, u"second"_s);
        QVERIFY(apps->scopedControlPids(fresh, row.scopes).value().contains(u"20"_s));
    } else if (change.startsWith("joined") && !valid) {
        QVERIFY(fresh.isEmpty());
        QVERIFY(apps->scopedControlPids(u"second"_s, row.scopes).value().isEmpty());
    }
    f.verifyProcessOwners(*apps, apps->read(u"System"_s).apps);
}

void SystemDataTest::hiddenPath()
{
    CommandFixture f;
    const auto path = qgetenv("PATH");
    const auto restore = qScopeGuard([&] { qputenv("PATH", path); });
    const auto first = QFile::encodeName(f.dir.filePath(u"first"_s));
    qputenv("PATH", first + ':' + f.bin.chopped(1));
    QCOMPARE(::chmod((f.bin + "vault").constData(), 0755), 0);
    f.add(20, f.bin + "vault", "vault\0"_ba, true);
    MemoryCollector apps(f.paths);
    QCOMPARE(apps.readProcessOwners().value(20), u"safe"_s);
    f.file(u"proc/self/mountinfo"_s, "11 1 0:1 / / rw - ext4 /dev/a rw\n12 11 0:4 / "_ba
           + first + " rw - overlay overlay rw\n");
    QVERIFY(!apps.readProcessOwners().contains(20));
    QVERIFY(apps.scopedControlPids(u"safe"_s, {{u"20"_s, f.session}}).value().isEmpty());
}

void SystemDataTest::largeScript()
{
    CommandFixture f;
    f.add(20, "/bin/python3", "python3\0"_ba + f.bin + "tool\0"_ba);
    f.add(21, "/lib/electron", "electron\0"_ba + f.bundle + '\0');
    f.file(u"bin/tool"_s, "#!/usr/bin/python3\n" + QByteArray(17000, ' '));
    // A prefix of a large wrapper must never count as the last exec.
    f.file(u"bin/run"_s, f.start + QByteArray(17000, ' ') + "exec other\n");
    MemoryCollector apps(f.paths);
    QCOMPARE(apps.readProcessOwners(), (QHash<uint, QString>{{20, u"script"_s}}));
    QVERIFY(apps.scopedControlPids(u"script"_s, {{u"20"_s, f.session}}).value().contains(u"20"_s));
    QVERIFY(apps.scopedControlPids(u"bundle"_s, {{u"21"_s, f.session}}).value().isEmpty());
    f.file(u"bin/tool"_s, "#!/usr/bin/python3" + QByteArray(17000, ' ') + '\n');
    QVERIFY(apps.readProcessOwners().isEmpty());
}

void SystemDataTest::unreadableScript()
{
    CommandFixture f;
    f.add(20, "/bin/python3", "python3\0"_ba + f.bin + "tool\0"_ba);
    MemoryCollector apps(f.paths);
    QCOMPARE(apps.readProcessOwners().value(20), u"script"_s);
    listChanged(apps);
    for (const auto mode : {0000, 0111}) {
        QCOMPARE(::chmod((f.bin + "tool").constData(), mode), 0);
        QVERIFY(listChanged(apps));
        QVERIFY(apps.readProcessOwners().isEmpty());
        QVERIFY(apps.scopedControlPids(u"script"_s, {{u"20"_s, f.session}}).value().isEmpty());
        QVERIFY(!listChanged(apps));
        QVERIFY(!listChanged(apps));
    }
    QCOMPARE(::chmod((f.bin + "tool").constData(), 0755), 0);
    QVERIFY(listChanged(apps));
    QCOMPARE(apps.readProcessOwners().value(20), u"script"_s);
    QVERIFY(!listChanged(apps));
}

void SystemDataTest::changedLauncher_data()
{
    QTest::addColumn<bool>("electron");
    QTest::newRow("direct") << false;
    QTest::newRow("bundle") << true;
}

void SystemDataTest::changedLauncher()
{
    QFETCH(bool, electron);
    CommandFixture f;
    const auto id = electron ? u"bundle"_s : u"script"_s;
    if (electron) {
        f.add(20, "/lib/electron", "electron\0"_ba + f.bundle + '\0');
        f.file(u"bin/second"_s, f.start);
    } else {
        f.add(20, "/bin/python3", "python3\0"_ba + f.bin + "tool\0"_ba);
        QVERIFY(QFile::link(u"tool"_s, f.dir.filePath(u"bin/second"_s)));
    }
    f.desktop(u"rival"_s, "Rival", "Exec=" + f.bin + "second\n");
    MemoryCollector apps(f.paths);
    QVERIFY(apps.readProcessOwners().isEmpty());
    // Losing access to the same program must keep its veto.
    QVERIFY(QFile::remove(f.dir.filePath(u"bin/second"_s)));
    QVERIFY(apps.readProcessOwners().isEmpty());
    QVERIFY(apps.scopedControlPids(id, {{u"20"_s, f.session}}).value().isEmpty());
    // Changing the program in the entry retires that veto.
    f.desktop(u"rival"_s, "Rival", "Exec=" + f.bin + "missing\n");
    QCOMPARE(apps.readProcessOwners().value(20), id);
    QCOMPARE(apps.readProcessOwners(), MemoryCollector(f.paths).readProcessOwners());
    QVERIFY(apps.scopedControlPids(id, {{u"20"_s, f.session}}).value().contains(u"20"_s));
}

void SystemDataTest::scriptInterpreter()
{
    CommandFixture f;
    f.add(20, "/bin/python3", "python3\0"_ba + f.bin + "tool\0"_ba);
    MemoryCollector apps(f.paths);
    for (auto line : {"#! /usr/bin/python3", "#!\t/usr/bin/python3 -u", "#!  /usr/bin/env python3", "#!/bin/sh python3"}) {
        f.file(u"bin/tool"_s, QByteArray(line) + '\n');
        const bool expected = !QByteArrayView(line).contains("/bin/sh");
        QCOMPARE(apps.readProcessOwners().value(20) == u"script", expected);
        QCOMPARE(apps.scopedControlPids(u"script"_s, {{u"20"_s, f.session}}).value().contains(u"20"_s), expected);
    }
}

void SystemDataTest::commandLimits()
{
    CommandFixture f;
    const auto path = qgetenv("PATH");
    const auto restore = qScopeGuard([&] { qputenv("PATH", path); });
    qputenv("PATH", f.bin.chopped(1));
    QCOMPARE(::chmod((f.bin + "vault").constData(), 0755), 0);
    f.add(10, f.bin + "vault", "vault\0"_ba, true);
    f.add(11, f.bin + "vault", "vault\0"_ba);
    QVERIFY(QFile::remove(f.dir.filePath(u"proc/11/exe"_s)));
    f.add(12, f.bin + "near", f.bin + "near\0"_ba, true);
    f.file(u"bin/near"_s, "program");
    const auto longName = u"abcdefghijklmnéditor"_s;
    f.file(u"bin/"_s + longName, "binary");
    const auto exe = f.bin + longName.toUtf8();
    f.desktop(u"editor"_s, "Editor", "Exec=" + exe + '\n');
    f.add(13, exe, exe + '\0', true);
    f.add(20, "/bin/python3", "python3\0"_ba + f.bin + "tool\0"_ba);
    MemoryCollector collector(f.paths);
    QCOMPARE(collector.readProcessOwners(), (QHash<uint, QString>{{10, u"safe"_s}, {13, u"editor"_s}, {20, u"script"_s}}));
    QVERIFY(collector.scopedControlPids(u"safe"_s, {{u"10"_s, f.session}}).value().contains(u"10"_s));
    f.desktop(u"safe"_s, "Profile", "Exec=" + f.bin + "vault --app-id=mail\n");
    f.desktop(u"editor"_s, "Editor", "Exec=" + exe + "\nNoDisplay=true\n");
    f.desktop(u"another"_s, "Another", "Exec=" + f.bin + "tool\n");
    QVERIFY(collector.readProcessOwners().isEmpty());
    QVERIFY(collector.scopedControlPids(u"safe"_s, {{u"10"_s, f.session}}).value().isEmpty());
    f.desktop(u"another"_s, "Another", "Exec=" + f.bin + "tool\nNoDisplay=true\n");
    QCOMPARE(collector.readProcessOwners().value(20), u"script"_s);
    f.file(u"proc/20/cmdline"_s, "python3\0"_ba + f.bin + "tool");
    QVERIFY(collector.scopedControlPids(u"script"_s, {{u"20"_s, f.session}}).value().isEmpty());
}

void SystemDataTest::commandScopeMoves()
{
    CommandFixture f;
    const auto command = "python3\0"_ba + f.bin + "tool\0"_ba;
    const auto tab = u"-spawn-01234567-1234-1234-1234-123456789abc.scope"_s;
    const auto named = f.slice + u"app-safe-41.scope"_s;
    f.add(40, "/bin/python3", command, false, 1, f.chromium);
    f.add(41, "/bin/python3", command, false, 1, named);
    f.add(42, "/bin/python3", command, false, 1, f.slice + u"vte"_s + tab);
    f.add(43, "/bin/python3", command, false, 1, f.slice + u"tmux"_s + tab);
    f.add(44, "/bin/python3", command, false, 1, f.session + u"-other"_s);
    f.add(45, "/bin/python3", command);
    f.add(46, "/bin/python3", command, false, 1, f.chromium);
    f.file(u"sys/fs/cgroup"_s + f.session + u"/cgroup.procs"_s, "45\n46\n");
    // Ordinary Plasma must not read any new scripts, mount info or commands.
    auto normal = f.paths;
    normal.sessionScope.clear();
    {
        const int fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
        QVERIFY(fd >= 0);
        const auto done = qScopeGuard([fd] { ::close(fd); });
        for (const auto &path : {u"proc/40/cmdline"_s, u"proc/self/mountinfo"_s, u"bin/bundle.asar"_s})
            QVERIFY(inotify_add_watch(fd, QFile::encodeName(f.dir.filePath(path)).constData(), IN_OPEN) >= 0);
        MemoryCollector collector(normal);
        QVERIFY(!collector.readProcessOwners().contains(40));
        QVERIFY(collector.scopedControlPids(u"script"_s, {{u"40"_s, f.chromium}}).value().isEmpty());
        pollfd watch{fd, POLLIN, 0};
        QCOMPARE(::poll(&watch, 1, 0), 0);
    }
    MemoryCollector collector(f.paths);
    QCOMPARE(collector.readProcessOwners(), (QHash<uint, QString>{{40, u"script"_s}, {41, u"safe"_s}, {45, u"script"_s}}));
    f.file(u"sys/fs/cgroup"_s + f.session + u"/cgroup.procs"_s, {});
    f.file(u"sys/fs/cgroup"_s + named + u"/cgroup.procs"_s, "41\n45\n");
    f.file(u"proc/45/cgroup"_s, "0::" + named.toUtf8() + '\n');
    QCOMPARE(collector.readProcessOwners().value(45), u"safe"_s);
    QVERIFY(collector.scopedControlPids(u"script"_s, {{u"45"_s, f.session}}).value().isEmpty());
}

// What an entry starts can change without the entry itself (#651). A collector
// that has been running has to say the same as a new one.
void SystemDataTest::changedStart_data()
{
    QTest::addColumn<QByteArray>("kind");
    QTest::addColumn<bool>("login");
    QTest::addColumn<bool>("watches");
    for (const auto *kind : {"edited", "replaced", "deleted", "second-script", "link", "folder-link", "path", "script-path",
                             "created", "mode", "path-folder", "relative", "path-dots",
                             "dots-forgotten", "relative-link",
                             "folder-swapped", "folder-recreated", "twice"}) {
        for (const bool login : {false, true})
            QTest::addRow("%s-%s", kind, login ? "login" : "plasma") << QByteArray(kind) << login << true;
        QTest::addRow("%s-no-watches", kind) << QByteArray(kind) << false << false;
    }
}

void SystemDataTest::changedStart()
{
    QFETCH(QByteArray, kind);
    QFETCH(bool, login);
    QFETCH(bool, watches);
    CommandFixture f;
    if (!login)
        f.paths.sessionScope.clear();
    const auto unit = f.slice + u"app-mail@1.service"_s;
    const auto usr = QFile::encodeName(f.dir.filePath(u"usr"_s));
    const auto browser = usr + "/lib/browser";
    const auto runs = [&](const char *program) { return "#!/bin/sh\nexec " + usr + "/lib/" + program + " \"$@\"\n"; };
    const auto put = [&](const QString &path, const QByteArray &text, bool replace = false) {
        const auto full = f.dir.filePath(path);
        if (replace) {
            f.file(path + u".new"_s, text);
            QFile::setPermissions(full + u".new"_s, QFile::permissions(full + u".new"_s) | QFile::ExeOwner | QFile::ExeUser);
            QCOMPARE(::rename(QFile::encodeName(full + u".new"_s).constData(), QFile::encodeName(full).constData()), 0);
        } else {
            f.file(path, text);
            QFile::setPermissions(full, QFile::permissions(full) | QFile::ExeOwner | QFile::ExeUser);
        }
    };
    const auto link = [&](const QByteArray &target, const QString &path) {
        const auto full = QFile::encodeName(f.dir.filePath(path));
        ::unlink(full.constData());
        QCOMPARE(::symlink(target.constData(), full.constData()), 0);
    };
    put(u"usr/lib/browser"_s, "binary");
    put(u"usr/lib/other"_s, "binary");
    put(u"usr/bin/mail"_s, runs("browser"));
    put(u"usr/share/new/mail"_s, runs("other"));
    if (kind != "path-folder")
        put(u"usr/early/keep"_s, "binary");
    const auto oldPath = qgetenv("PATH");
    const auto restore = qScopeGuard([&] { qputenv("PATH", oldPath); exhaustWatches = false; });
    qputenv("PATH", usr + "/early:" + usr + "/bin:" + oldPath);
    auto exec = usr + "/bin/mail";
    if (kind == "second-script") {
        put(u"usr/bin/mail"_s, "#!/bin/sh\nexec " + usr + "/bin/mail2 \"$@\"\n");
        put(u"usr/bin/mail2"_s, runs("browser"));
    } else if (kind == "link") {
        link("mail", u"usr/bin/mail-link"_s);
        exec = usr + "/bin/mail-link";
    } else if (kind == "folder-link") {
        link("bin", u"usr/current"_s);
        exec = usr + "/current/mail";
    } else if (kind == "path" || kind == "mode" || kind == "path-folder") {
        exec = "mail";
        if (kind == "mode") {
            put(u"usr/early/mail"_s, runs("other"));
            QFile::setPermissions(f.dir.filePath(u"usr/early/mail"_s), QFile::ReadOwner | QFile::WriteOwner);
        }
    } else if (kind == "relative") {
        // Not in the specification, but Qt looks for it in PATH.
        qputenv("PATH", usr + "/early:" + usr + ':' + oldPath);
        exec = "bin/mail";
    } else if (kind == "dots-forgotten") {
        // The folder before ".." decides where that leads (#697).
        put(u"usr/via/keep"_s, "binary");
        put(u"usr/share/bin/mail"_s, runs("other"));
        exec = usr + "/via/../bin/mail";
        f.desktop(u"unrelated"_s, "Unrelated", "Exec=" + usr + "/lib/other\n");
    } else if (kind == "relative-link") {
        // Qt follows the link to look for the file, but starts the shortened path (#698).
        put(u"usr/early/mail"_s, runs("other"));
        put(u"usr/else/deep/keep"_s, "binary");
        link("../else/deep", u"usr/early/sub"_s);
        put(u"usr/bin/sub/keep"_s, "binary");
        exec = "sub/../mail";
    } else if (kind == "path-dots") {
        // Qt shortens the text, it doesn't follow the folders.
        link("share/new", u"usr/elsewhere"_s);
        qputenv("PATH", usr + "/missing/../early:" + usr + "/elsewhere/../bin:" + oldPath);
        exec = "mail";
    } else if (kind == "script-path") {
        put(u"usr/bin/mail"_s, "#!/bin/sh\nexec start-mail \"$@\"\n");
        link("../lib/browser", u"usr/bin/start-mail"_s);
    } else if (kind == "created") {
        QFile::remove(f.dir.filePath(u"usr/bin/mail"_s));
    }
    f.desktop(u"mail"_s, "Mail", "Exec=" + exec + " --class=Mail %U\n");
    f.desktop(u"browser"_s, "Browser", "Exec=" + browser + " %U\n");
    f.add(10, browser, browser + "\0--class=Mail\0"_ba, false, 1, unit);

    struct Answer {
        QString processes, applications;
        bool mail, browser;
        bool operator==(const Answer &) const = default;
    };
    const auto ask = [&](MemoryCollector &apps, bool actionsFirst) {
        Answer answer{};
        const auto pages = [&] {
            answer.processes = apps.readProcessOwners().value(10);
            for (const auto &row : apps.read(u"System"_s).apps) {
                if (row.pids.contains(u"10"_s))
                    answer.applications = row.id;
            }
        };
        const auto actions = [&] {
            answer.mail = apps.scopedControlPids(u"mail"_s, {{u"10"_s, unit}}).value().contains(u"10"_s);
            answer.browser = apps.scopedControlPids(u"browser"_s, {{u"10"_s, unit}}).value().contains(u"10"_s);
        };
        actionsFirst ? (actions(), pages()) : (pages(), actions());
        return answer;
    };
    exhaustWatches = !watches;
    MemoryCollector first(f.paths), second(f.paths);
    const auto before = ask(first, false);
    QVERIFY(ask(second, true) == before);
    const bool created = kind == "created";
    QCOMPARE(before.processes, created ? u"browser"_s : u"mail"_s);

    if (kind == "edited") {
        put(u"usr/bin/mail"_s, runs("other"));
    } else if (kind == "replaced") {
        put(u"usr/bin/mail"_s, runs("other"), true);
    } else if (kind == "deleted") {
        QVERIFY(QFile::remove(f.dir.filePath(u"usr/bin/mail"_s)));
    } else if (kind == "second-script") {
        put(u"usr/bin/mail2"_s, runs("other"));
    } else if (kind == "link") {
        link("../share/new/mail", u"usr/bin/mail-link"_s);
    } else if (kind == "folder-link") {
        link("share/new", u"usr/current"_s);
    } else if (kind == "path" || kind == "path-folder") {
        put(u"usr/early/mail"_s, runs("other"));
    } else if (kind == "relative") {
        put(u"usr/early/bin/mail"_s, runs("other"));
    } else if (kind == "dots-forgotten") {
        QVERIFY(QFile::remove(f.dir.filePath(u"usr/share/applications/unrelated.desktop"_s)));
        QVERIFY(ask(first, false) == before);
        QVERIFY(ask(second, true) == before);
        QVERIFY(QDir(f.dir.filePath(u"usr/via"_s)).removeRecursively());
        link("share/new", u"usr/via"_s);
    } else if (kind == "relative-link") {
        put(u"usr/else/mail"_s, "binary");
    } else if (kind == "path-dots") {
        put(u"usr/early/mail"_s, runs("other"));
    } else if (kind == "script-path") {
        link("../lib/other", u"usr/early/start-mail"_s);
    } else if (created) {
        put(u"usr/bin/mail"_s, runs("browser"));
    } else if (kind == "mode") {
        QFile::setPermissions(f.dir.filePath(u"usr/early/mail"_s), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner | QFile::ReadUser | QFile::ExeUser);
    }
    if (kind.startsWith("folder-") && kind != "folder-link") {
        // As an update of a package with a folder of its own.
        const auto bin = f.dir.filePath(u"usr/bin"_s);
        if (kind == "folder-swapped") {
            put(u"usr/bin.new/mail"_s, runs("other"));
            QCOMPARE(::rename(QFile::encodeName(bin).constData(), (QFile::encodeName(bin) + ".old").constData()), 0);
            QCOMPARE(::rename((QFile::encodeName(bin) + ".new").constData(), QFile::encodeName(bin).constData()), 0);
        } else {
            QVERIFY(QDir(bin).removeRecursively());
            QVERIFY(ask(first, false).processes == u"browser"_s);
            put(u"usr/bin/mail"_s, runs("browser"));
            QVERIFY(ask(first, false) == before);
            put(u"usr/bin/mail"_s, runs("other"));
        }
    } else if (kind == "twice") {
        put(u"usr/bin/mail"_s, runs("other"));
        QVERIFY(ask(first, false).processes == u"browser"_s);
        put(u"usr/bin/mail"_s, runs("browser"));
        QVERIFY(ask(first, false) == before);
        put(u"usr/bin/mail"_s, runs("other"));
    }
    MemoryCollector cold(f.paths);
    const auto after = ask(cold, false);
    QCOMPARE(after.processes, created ? u"mail"_s : u"browser"_s);
    QCOMPARE(after.applications, after.processes);
    QCOMPARE(after.mail, created);
    QCOMPARE(after.browser, !created);
    QVERIFY(ask(first, false) == after);
    QVERIFY(ask(second, true) == after);
}

// Entries come and go for as long as the window is open. What was watched for
// them has to go as well, but not what another entry still needs.
void SystemDataTest::releasedWatches()
{
    CommandFixture f;
    f.paths.sessionScope.clear();
    const auto root = QFile::encodeName(f.dir.path());
    const auto watches = [] {
        qsizetype count = 0;
        for (const auto &fd : QDir(u"/proc/self/fdinfo"_s).entryList(QDir::Files)) {
            QFile info(u"/proc/self/fdinfo/"_s + fd);
            if (info.open(QIODevice::ReadOnly))
                count += info.readAll().count("inotify wd:");
        }
        return count;
    };
    MemoryCollector apps(f.paths);
    apps.windowNames({});
    const auto before = watches();
    f.file(u"own/lib/first"_s, "#!/bin/sh\nexec " + root + "/own/lib/program\n");
    f.file(u"own/lib/second"_s, "#!/bin/sh\nexec " + root + "/own/lib/program\n");
    f.file(u"own/lib/program"_s, "binary");
    f.file(u"own/lib/other"_s, "binary");
    qsizetype with = 0;
    for (int round = 0; round < 20; ++round) {
        f.desktop(u"first"_s, "First", "Exec=" + root + "/own/lib/first\n");
        f.desktop(u"second"_s, "Second", "Exec=" + root + "/own/lib/second\n");
        apps.windowNames({});
        QVERIFY(watches() > before);
        if (!round)
            with = watches();
        QCOMPARE(watches(), with);
        // The folder is still watched for the one that stays.
        QVERIFY(QFile::remove(f.dir.filePath(u"usr/share/applications/first.desktop"_s)));
        f.desktop(u"rival"_s, "Rival", "Exec=" + root + "/own/lib/program %U\n");
        if (!round)
            f.add(10, root + "/own/lib/program", root + "/own/lib/program\0"_ba, false, 1, f.slice + u"app-second@1.service"_s);
        QCOMPARE(apps.readProcessOwners().value(10), u"second"_s);
        f.file(u"own/lib/second"_s, "#!/bin/sh\nexec " + root + "/own/lib/other\n");
        QCOMPARE(apps.readProcessOwners().value(10), u"rival"_s);
        f.file(u"own/lib/second"_s, "#!/bin/sh\nexec " + root + "/own/lib/program\n");
        for (const auto &id : {u"second"_s, u"rival"_s})
            QVERIFY(QFile::remove(f.dir.filePath(u"usr/share/applications/%1.desktop"_s.arg(id))));
        apps.windowNames({});
        QCOMPARE(watches(), before);
    }
    // Also when every program has a folder of its own.
    for (int round = 0; round < 20; ++round) {
        f.file(u"trees/%1/lib/program"_s.arg(round), "binary");
        f.desktop(u"first"_s, "First", "Exec=" + root + "/trees/" + QByteArray::number(round) + "/lib/program\n");
        apps.windowNames({});
        QVERIFY(watches() > before);
        QVERIFY(QFile::remove(f.dir.filePath(u"usr/share/applications/first.desktop"_s)));
        apps.windowNames({});
        QCOMPARE(watches(), before);
    }
}

// A program that becomes a login shell no longer names an app, and back.
void SystemDataTest::changedShells()
{
    CommandFixture f;
    f.paths.sessionScope.clear();
    const auto tool = f.bin + "vault";
    f.file(u"etc/shells"_s, "/bin/sh\n");
    f.desktop(u"other"_s, "Other", "Exec=/bin/true\n");
    const auto unit = f.slice + u"app-other@1.service"_s;
    f.add(10, tool, tool, false, 1, unit);
    MemoryCollector apps(f.paths);
    QCOMPARE(apps.readProcessOwners().value(10), u"safe"_s);
    f.file(u"etc/shells"_s, "/bin/sh\n" + tool + '\n');
    QCOMPARE(apps.readProcessOwners().value(10), u"other"_s);
    f.file(u"etc/shells"_s, "/bin/sh\n");
    QCOMPARE(apps.readProcessOwners().value(10), u"safe"_s);
}

// The same for command lines in the login scope, which have an index of their own (#701).
void SystemDataTest::changedShellsInLogin()
{
    CommandFixture f;
    const auto tool = f.bin + "tool";
    f.file(u"etc/shells"_s, "/bin/sh\n");
    f.add(20, "/bin/python3", "python3\0"_ba + tool + '\0');
    MemoryCollector apps(f.paths);
    const auto same = [&](const QString &owner) {
        MemoryCollector cold(f.paths);
        for (auto *collector : {&apps, &cold}) {
            QCOMPARE(collector->readProcessOwners().value(20), owner);
            QCOMPARE(collector->scopedControlPids(u"script"_s, {{u"20"_s, f.session}}).value().contains(u"20"_s), !owner.isEmpty());
        }
    };
    same(u"script"_s);
    f.file(u"etc/shells"_s, "/bin/sh\n" + tool + '\n');
    same({});
    f.file(u"etc/shells"_s, "/bin/sh\n");
    same(u"script"_s);
}

// Without a single entry the login shells can still be remembered (#702).
void SystemDataTest::actionAfterLastEntry_data()
{
    QTest::addColumn<bool>("renamed");
    QTest::newRow("renamed") << true;
    QTest::newRow("gone-and-back") << false;
}

void SystemDataTest::actionAfterLastEntry()
{
    QFETCH(bool, renamed);
    CommandFixture f;
    const auto tool = f.bin + "tool";
    const auto entry = [&](const QString &id) { return f.dir.filePath(u"usr/share/applications/%1.desktop"_s.arg(id)); };
    for (const auto &id : {u"safe"_s, u"bundle"_s})
        QVERIFY(QFile::remove(entry(id)));
    f.file(u"etc/shells"_s, "/bin/sh\n");
    QCOMPARE(::link(QFile::encodeName(f.dir.filePath(u"etc/shells"_s)).constData(),
                    QFile::encodeName(f.dir.filePath(u"second-name"_s)).constData()), 0);
    f.add(20, "/bin/python3", "python3\0"_ba + tool + '\0');
    MemoryCollector apps(f.paths);
    QCOMPARE(apps.readProcessOwners().value(20), u"script"_s);
    const auto id = renamed ? u"other"_s : u"script"_s;
    if (renamed) {
        QVERIFY(QFile::rename(entry(u"script"_s), entry(id)));
    } else {
        QVERIFY(QFile::rename(entry(id), f.dir.filePath(u"hidden"_s)));
        apps.windowNames({});
        QVERIFY(QFile::rename(f.dir.filePath(u"hidden"_s), entry(id)));
    }
    f.file(u"second-name"_s, "/bin/sh\n" + tool + '\n');
    for (int i = 0; i < 2; ++i)
        QVERIFY(apps.scopedControlPids(id, {{u"20"_s, f.session}}).value().isEmpty());
    f.file(u"second-name"_s, "/bin/sh\n");
    QVERIFY(apps.scopedControlPids(id, {{u"20"_s, f.session}}).value().contains(u"20"_s));
}

// A reading can be cancelled while the index is built. The next one starts anew (#703).
void SystemDataTest::cancelledIndex()
{
    CommandFixture f;
    const auto tool = QFile::decodeName(f.bin + "tool"), rival = QFile::decodeName(f.bin + "rival");
    QCOMPARE(::symlink("tool", QFile::encodeName(rival).constData()), 0);
    f.add(20, "/bin/python3", "python3\0"_ba + QFile::encodeName(tool) + '\0');
    const QDir process(f.dir.filePath(u"proc/20"_s));
    CommandApps apps;
    apps.refresh(f.paths);
    const auto owner = [&] { return apps.owner(process, u"/bin/python3"_s, false, true); };
    const auto build = [&](const QSet<QString> &shells, const QStringList &ids, bool finish) {
        apps.beginIndex(shells);
        for (const auto &id : ids)
            apps.add(id, id == u"rival" ? rival : tool, true);
        if (finish)
            apps.finishIndex();
    };
    build({}, {u"script"_s}, true);
    QCOMPARE(owner(), u"script"_s);
    build({}, {u"script"_s}, false);
    build({tool}, {u"script"_s}, true); // It has become a login shell.
    QCOMPARE(owner(), QString());
    build({}, {u"script"_s, u"rival"_s}, false);
    build({}, {u"script"_s}, true); // The rival is gone.
    QCOMPARE(owner(), u"script"_s);
}

// A claim from a file that can't be read any more keeps a process from its app.
// It must not hand it to the app that started it either (#705).
void SystemDataTest::oldClaimAndParent_data()
{
    QTest::addColumn<QByteArray>("kind");
    QTest::addColumn<bool>("outside");
    for (const auto *kind : {"python", "electron", "shell"}) {
        QTest::addRow("%s", kind) << QByteArray(kind) << false;
        QTest::addRow("%s-outside-parent", kind) << QByteArray(kind) << true;
    }
}

void SystemDataTest::oldClaimAndParent()
{
    QFETCH(QByteArray, kind);
    QFETCH(bool, outside);
    CommandFixture f;
    const auto root = QFile::encodeName(f.dir.path());
    const auto put = [&](const QString &path, const QByteArray &text) {
        f.file(path, text);
        QFile::setPermissions(f.dir.filePath(path), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    };
    const auto unit = f.slice + u"app-parent@1.service"_s;
    put(u"lib/parent"_s, "binary");
    f.desktop(u"parent"_s, "Parent", "Exec=" + root + "/lib/parent %U\n");
    const bool electron = kind == "electron";
    if (electron) {
        put(u"new/start"_s, f.start);
        put(u"new/rival"_s, f.start);
    } else {
        put(u"new/start"_s, kind == "python" ? "#!/usr/bin/python3\n" : "#!/bin/sh\n");
        QVERIFY(QDir(f.dir.path()).mkdir(u"new/via"_s));
    }
    for (const auto &id : {u"script"_s, u"bundle"_s, u"safe"_s})
        QVERIFY(QFile::remove(f.dir.filePath(u"usr/share/applications/%1.desktop"_s.arg(id))));
    f.desktop(u"child"_s, "Child", "Exec=" + root + "/new/start %U\n");
    f.add(30, root + "/lib/parent", root + "/lib/parent\0"_ba, false, 1, outside ? unit : f.session);
    const auto program = electron ? "/lib/electron"_ba : kind == "python" ? "/bin/python3"_ba : "/bin/sh"_ba;
    QVERIFY(QDir(f.dir.path()).mkpath(u"proc/31"_s));
    QCOMPARE(::symlink("/", (root + "/proc/31/root").constData()), 0);
    f.add(31, program, program + '\0' + (electron ? f.bundle : root + "/new/start") + '\0', false, 30, f.session);
    f.add(32, root + "/lib/helper", root + "/lib/helper\0"_ba, false, 31, f.session); // Goes where 31 goes.

    MemoryCollector apps(f.paths);
    const QHash<QString, QString> scopes{{u"30"_s, outside ? unit : f.session}, {u"31"_s, f.session}, {u"32"_s, f.session}};
    const auto owned = [&](MemoryCollector &collector, const QString &parent, const QString &child, const QSet<QString> &forParent,
                           const QSet<QString> &forChild) {
        const auto owners = collector.readProcessOwners();
        QCOMPARE(owners.value(30), parent);
        QCOMPARE(owners.value(31), child);
        QCOMPARE(owners.value(32), child);
        for (int i = 0; i < 2; ++i) {
            QCOMPARE(collector.scopedControlPids(u"parent"_s, scopes).value(), forParent);
            QCOMPARE(collector.scopedControlPids(u"child"_s, scopes).value(), forChild);
        }
    };
    const QSet<QString> all{u"30"_s, u"31"_s, u"32"_s}, own{u"30"_s}, below{u"31"_s, u"32"_s};
    owned(apps, u"parent"_s, u"child"_s, own, below);
    // While two entries really share the program, it belongs to what started it.
    f.desktop(u"rival"_s, "Rival", "Exec=" + root + (electron ? "/new/rival %U\n" : "/new/via/../start %U\n"));
    owned(apps, u"parent"_s, u"parent"_s, all, {});
    if (electron)
        QCOMPARE(::chmod((root + "/new/rival").constData(), 0111), 0);
    else
        QCOMPARE(::rmdir((root + "/new/via").constData()), 0);
    owned(apps, u"parent"_s, QString(), own, {});
    QVERIFY(QFile::remove(f.dir.filePath(u"usr/share/applications/rival.desktop"_s)));
    owned(apps, u"parent"_s, u"child"_s, own, below);
}

// The script itself can stay as it is while the way to it breaks (#704).
void SystemDataTest::brokenCommandPath_data()
{
    QTest::addColumn<QByteArray>("kind");
    for (const auto *kind : {"dots-removed", "dots-linked", "dots-closed", "link-to-dots", "link-retargeted", "folder-link"})
        QTest::newRow(kind) << QByteArray(kind);
}

void SystemDataTest::brokenCommandPath()
{
    QFETCH(QByteArray, kind);
    CommandFixture f;
    const auto root = QFile::encodeName(f.dir.path());
    const auto put = [&](const QString &path) {
        f.file(path, "#!/usr/bin/python3\n");
        QFile::setPermissions(f.dir.filePath(path), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    };
    const auto link = [&](const char *target, const char *path) {
        ::unlink((root + path).constData());
        QCOMPARE(::symlink(target, (root + path).constData()), 0);
    };
    put(u"new/bin/vault"_s);
    put(u"new/else/bin/vault"_s);
    QVERIFY(QDir(f.dir.path()).mkdir(u"new/via"_s));
    const auto via = root + "/new/via";
    const auto dots = kind.startsWith("dots") || kind == "link-to-dots";
    auto exec = dots ? root + "/new/via/../bin/vault" : root + "/new/start";
    if (kind == "link-to-dots") {
        QVERIFY(QDir(f.dir.path()).mkdir(u"links"_s));
        link("../new/via/../bin/vault", "/links/start");
        exec = root + "/links/start";
    } else if (kind == "link-retargeted") {
        link("bin/vault", "/new/start");
    } else if (kind == "folder-link") {
        link("bin", "/new/current");
        exec = root + "/new/current/vault";
    }
    f.desktop(u"script"_s, "Script", "Exec=" + exec + " %U\n");
    f.add(20, "/bin/python3", "python3\0"_ba + root + "/new/bin/vault" + '\0');
    MemoryCollector apps(f.paths);
    const auto allowed = [&](MemoryCollector &collector) {
        return collector.scopedControlPids(u"script"_s, {{u"20"_s, f.session}}).value().contains(u"20"_s);
    };
    QVERIFY(allowed(apps));
    const auto closed = qScopeGuard([&] { ::chmod(via.constData(), 0700); });
    if (kind == "dots-removed" || kind == "link-to-dots") {
        QCOMPARE(::rmdir(via.constData()), 0);
    } else if (kind == "dots-linked") {
        QCOMPARE(::rmdir(via.constData()), 0);
        QVERIFY(QDir(f.dir.path()).mkdir(u"new/else/deep"_s));
        link("else/deep", "/new/via");
    } else if (kind == "dots-closed") {
        QCOMPARE(::chmod(via.constData(), 0), 0);
    } else if (kind == "link-retargeted") {
        link("else/bin/vault", "/new/start");
    } else {
        link("else/bin", "/new/current");
    }
    // The pages first, which rely on what they have seen.
    QVERIFY(apps.readProcessOwners().isEmpty());
    MemoryCollector fresh(f.paths);
    QVERIFY(!allowed(fresh));
    QVERIFY(!allowed(apps));
    QVERIFY(!allowed(apps));
}

// Whatever happened before, an action may only do what it could do right after a
// start. Files change under both of their names, entries come, go and change
// their ID, readings are cancelled halfway, and others look in between.
void SystemDataTest::actionsMatchNew_data()
{
    QTest::addColumn<bool>("login");
    QTest::addColumn<bool>("watches");
    QTest::addColumn<bool>("rivals");
    QTest::newRow("plasma") << false << true << false;
    QTest::newRow("plasma-no-watches") << false << false << false;
    QTest::newRow("login") << true << true << false;
    QTest::newRow("login-no-watches") << true << false << false;
    QTest::newRow("rivals") << true << true << true;
    QTest::newRow("rivals-no-watches") << true << false << true;
}

void SystemDataTest::actionsMatchNew()
{
    QFETCH(bool, rivals);
    QFETCH(bool, login);
    QFETCH(bool, watches);
    CommandFixture f;
    if (!login)
        f.paths.sessionScope.clear();
    exhaustWatches = !watches;
    const auto restore = qScopeGuard([] { exhaustWatches = false; stopAfterAdding = 0; });
    const auto root = QFile::encodeName(f.dir.path());
    for (const auto &id : {u"safe"_s, u"script"_s, u"bundle"_s})
        QVERIFY(QFile::remove(f.dir.filePath(u"usr/share/applications/%1.desktop"_s.arg(id))));
    // Few things, each of which decides: what the start script starts, whether
    // it's a login shell, and which entries use it.
    const auto start = root + "/bin/start";
    const auto unit = f.slice + u"app-mail@1.service"_s, steam = f.slice + u"app-steam@1.service"_s;
    f.file(u"lib/browser"_s, "binary");
    f.file(u"lib/other"_s, "binary");
    f.add(10, root + "/lib/browser", root + "/lib/browser\0"_ba, false, 1, unit);
    f.add(11, root + "/lib/browser", root + "/lib/browser\0"_ba, false, 1, steam);
    // With rivals two entries can name the script, and an app has started it.
    f.file(u"lib/parent"_s, "binary");
    if (rivals)
        f.desktop(u"parent"_s, "Parent", "Exec=" + root + "/lib/parent %U\n");
    f.add(30, root + "/lib/parent", root + "/lib/parent\0"_ba, false, 1, f.session);
    f.add(20, "/bin/python3", "python3\0"_ba + start + '\0', false, rivals ? 30 : 1, f.session);
    const QHash<QString, QString> scopes{{u"10"_s, unit}, {u"11"_s, steam}, {u"20"_s, f.session}, {u"30"_s, f.session}};
    const auto entry = [](const QString &id) { return u"usr/share/applications/%1.desktop"_s.arg(id); };
    f.desktop(u"browser"_s, "Browser", "Exec=" + root + "/lib/browser %U\n");

    quint32 seed = qEnvironmentVariableIsSet("PTM_SEED") ? qEnvironmentVariableIntValue("PTM_SEED") : 703; // For runs by hand.
    const int steps = qEnvironmentVariableIsSet("PTM_STEPS") ? qEnvironmentVariableIntValue("PTM_STEPS") : 400;
    const auto pick = [&seed](quint32 count) {
        seed = seed * 1664525u + 1013904223u;
        return (seed >> 16) % count;
    };
    // Each file has a second name. A change below that one is never reported.
    const auto write = [&](const QString &path, const QByteArray &text) {
        const auto second = u"names/"_s + QString(path).replace(u'/', u'-');
        if (!QFile::exists(f.dir.filePath(path))) {
            f.file(path, text);
            f.file(second, {});
            QVERIFY(QFile::remove(f.dir.filePath(second)));
            QCOMPARE(::link(QFile::encodeName(f.dir.filePath(path)).constData(), QFile::encodeName(f.dir.filePath(second)).constData()), 0);
        } else {
            f.file(pick(2) ? path : second, text);
        }
    };
    const auto writeScript = [&] {
        const auto kind = pick(login ? 4 : 2);
        write(u"bin/start"_s, kind == 0 ? "#!/bin/sh\nexec " + root + "/lib/other\n"
                             : kind == 1 ? "#!/bin/sh\nexec " + root + "/lib/browser\n" : "#!/usr/bin/python3\n"_ba);
        QFile::setPermissions(QFile::decodeName(start), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    };
    const auto writeShells = [&] { write(u"etc/shells"_s, "/bin/sh\n" + (pick(2) ? start + '\n' : QByteArray())); };
    // One of these at a time with a login scope, or they would be rivals.
    const QStringList ids = login ? QStringList{u"tool"_s, u"renamed"_s} : QStringList{u"mail"_s, u"steam"_s};
    // Several ways to the same script. Each can break without a change of it.
    const auto link = [&](const char *target, const char *path) {
        ::unlink((root + path).constData());
        QCOMPARE(::symlink(target, (root + path).constData()), 0);
    };
    QVERIFY(QDir(f.dir.path()).mkdir(u"via"_s));
    link("bin/start", "/link");
    link("bin", "/folder");
    f.file(u"lib/start"_s, "binary");
    const std::array<QByteArray, 6> ways{start, start, root + "/via/../bin/start", root + "/link", root + "/folder/start", root + "/lib/other"};
    const auto writeEntry = [&](const QString &id) {
        write(entry(id), "[Desktop Entry]\nType=Application\nName=App\nExec=" + ways[pick(ways.size())] + '\n');
    };
    const auto changeWay = [&] {
        switch (pick(3)) {
        case 0:
            if (::rmdir((root + "/via").constData()) != 0)
                QCOMPARE(::mkdir((root + "/via").constData(), 0700), 0);
            break;
        case 1: pick(2) ? link("bin/start", "/link") : link("lib/other", "/link"); break;
        case 2: pick(2) ? link("bin", "/folder") : link("lib", "/folder"); break;
        }
    };
    writeScript();
    writeShells();
    if (login && !rivals)
        writeEntry(ids[0]);
    else
        for (const auto &id : ids)
            writeEntry(id);

    MemoryCollector apps(f.paths);
    const auto look = [&] {
        switch (pick(5)) {
        case 0: apps.windowNames({}); break;
        case 1: apps.readProcessOwners(); break;
        case 2: listChanged(apps); break;
        case 3: apps.read(u"System"_s); break;
        case 4:
            stopIndex = {};
            stopAfterAdding = 1 + int(pick(2));
            apps.readProcessOwners(stopIndex.get_token());
            stopAfterAdding = 0;
            break;
        }
    };
    const auto move = [&](const QString &from, const QString &to) {
        return QFile::rename(f.dir.filePath(from), f.dir.filePath(to));
    };
    int answers[2]{}, errors = 0;
    const auto healthy = qScopeGuard([] { fault = {}; });
    for (int step = 0; step < steps; ++step) {
        for (int rounds = pick(4); rounds >= 0; --rounds) {
            switch (pick(6)) {
            case 5: changeWay(); break;
            case 0: writeScript(); break;
            case 1: writeShells(); break;
            case 2:
                for (const auto &id : ids) {
                    if (QFile::exists(f.dir.filePath(entry(id))))
                        writeEntry(id);
                }
                break;
            case 3: // Away for a moment, all of them.
                for (const auto &id : ids + QStringList{u"browser"_s})
                    move(entry(id), u"away-"_s + id);
                look();
                if (pick(2)) // Also an action without a single entry.
                    QVERIFY(apps.scopedControlPids(ids[pick(ids.size())], scopes).value().isEmpty());
                if (rivals && pick(2)) { // Or only one of them is gone for good.
                    QFile::remove(f.dir.filePath(u"away-"_s + ids[1]));
                    writeEntry(ids[1]);
                }
                for (const auto &id : ids + QStringList{u"browser"_s})
                    move(u"away-"_s + id, entry(id));
                break;
            case 4:
                if (login && !rivals) {
                    const bool first = QFile::exists(f.dir.filePath(entry(ids[0])));
                    QVERIFY(move(entry(ids[first ? 0 : 1]), entry(ids[first ? 1 : 0])));
                    move(u"names/"_s + entry(ids[first ? 0 : 1]).replace(u'/', u'-'), u"names/"_s + entry(ids[first ? 1 : 0]).replace(u'/', u'-'));
                }
                break;
            }
            if (pick(3))
                look();
        }
        if (!pick(5)) { // The drive gives errors for a while.
            const std::array<const char *, 5> places{"/bin/start", "/lib", "/etc/shells", "/usr/share/applications", "/usr/share/applications/browser.desktop"};
            fault = {root + places[pick(places.size())], EIO, Fault::Kind(pick(3))};
            // An error only counts where a new collector meets it, too: not in what
            // no entry needs any more. Steam's second check doesn't read contents.
            const auto id = ids[fault.kind == Fault::Any ? pick(ids.size()) : 0];
            const auto refused = apps.scopedControlPids(id, scopes), right = MemoryCollector(f.paths).scopedControlPids(id, scopes);
            QVERIFY2(refused.has_value() == right.has_value(), qPrintable(u"step %1, %2: %3 instead of %4, %5"_s.arg(step).arg(id).arg(refused.has_value()).arg(right.has_value())
                                                                               .arg(QString::fromUtf8(fault.path))));
            if (pick(2))
                look();
            fault = {};
            errors += !refused;
        }
        MemoryCollector fresh(f.paths);
        // One at a time: a check reads everything, which would hide what the
        // next one gets wrong. Steam's own second check is the exception.
        auto id = ids[pick(ids.size())];
        if (rivals)
            id = pick(2) ? u"parent"_s : id;
        else if (login)
            id = QFile::exists(f.dir.filePath(entry(ids[0]))) ? ids[0] : ids[1];
        const auto now = apps.scopedControlPids(id, scopes).value(), right = fresh.scopedControlPids(id, scopes).value();
        // A claim from a file that is gone may take something away.
        QVERIFY2(rivals ? right.contains(now) : now == right,
                 qPrintable(u"step %1, %2: %3 instead of %4"_s.arg(step).arg(id, QStringList(now.values()).join(u' '),
                                                                             QStringList(right.values()).join(u' '))));
        ++answers[now.contains(u"20"_s) || (!rivals && !now.isEmpty())];
    }
    QVERIFY(errors > steps / 20);
    // It has to go both ways often enough to say something.
    QVERIFY2(std::min(answers[0], answers[1]) > steps / 12, qPrintable(u"%1 no, %2 yes"_s.arg(answers[0]).arg(answers[1])));
}

// Not every change is reported: a file can have a second name, and network
// drives say nothing. The pages may be late then, but never an action (#699).
void SystemDataTest::actionsReadAgain_data()
{
    QTest::addColumn<bool>("entry");
    QTest::addColumn<QString>("id");
    for (const auto &id : {u"mail"_s, u"steam"_s}) {
        QTest::addRow("entry-%s", qPrintable(id)) << true << id;
        QTest::addRow("script-%s", qPrintable(id)) << false << id;
    }
}

void SystemDataTest::actionsReadAgain()
{
    QFETCH(bool, entry);
    QFETCH(QString, id);
    CommandFixture f;
    f.paths.sessionScope.clear();
    const auto root = QFile::encodeName(f.dir.path());
    const auto unit = f.slice + u"app-%1@1.service"_s.arg(id);
    const auto starts = [&](const char *program) { return "#!/bin/sh\nexec " + root + "/lib/" + program + "\n"; };
    const auto text = [&](const char *script) {
        return "[Desktop Entry]\nType=Application\nName=App\nExec=" + root + "/lib/" + script + " --app %U\n";
    };
    f.file(u"lib/browser"_s, "binary");
    f.file(u"lib/other"_s, "binary");
    f.file(u"lib/first"_s, starts("browser"));
    f.file(u"lib/second"_s, starts("other"));
    f.file(u"usr/share/applications/%1.desktop"_s.arg(id), text("first"));
    f.desktop(u"browser"_s, "Browser", "Exec=" + root + "/lib/browser %U\n");
    f.add(10, root + "/lib/browser", root + "/lib/browser\0"_ba, false, 1, unit);
    const auto file = root + (entry ? "/usr/share/applications/" + id.toLatin1() + ".desktop" : "/lib/first"_ba);
    QCOMPARE(::link(file.constData(), (root + "/second-name").constData()), 0);
    MemoryCollector apps(f.paths);
    const auto allowed = [&](const QString &app) { return apps.scopedControlPids(app, {{u"10"_s, unit}}).value().contains(u"10"_s); };
    for (int round = 0; round < 3; ++round) {
        f.file(u"second-name"_s, entry ? text("first") : starts("browser"));
        QVERIFY(allowed(id));
        QVERIFY(!allowed(u"browser"_s));
        f.file(u"second-name"_s, entry ? text("second") : starts("other"));
        QVERIFY(!allowed(id));
        QVERIFY(!allowed(id));
        QVERIFY(allowed(u"browser"_s));
        QCOMPARE(apps.readProcessOwners().value(10), u"browser"_s); // Now the pages know as well.
    }
    // Reading again without finding anything new is no change for Processes.
    listChanged(apps);
    QVERIFY(!allowed(id));
    QVERIFY(!listChanged(apps));
}

// One change of a script that two entries use is one change, and without
// watches Processes looks itself (#695).
void SystemDataTest::processesSeeOnce()
{
    for (const bool watches : {true, false}) {
        CommandFixture f;
        f.paths.sessionScope.clear();
        exhaustWatches = !watches;
        const auto restore = qScopeGuard([] { exhaustWatches = false; });
        const auto script = f.bin + "run";
        f.desktop(u"one"_s, "One", "Exec=" + script + " --one %U\n");
        f.desktop(u"two"_s, "Two", "Exec=" + script + " --two %U\n");
        MemoryCollector apps(f.paths);
        listChanged(apps);
        apps.windowNames({});
        listChanged(apps);
        QVERIFY(!listChanged(apps));
        f.file(u"bin/run"_s, "#!/bin/sh\nexec " + f.bin + "vault\n");
        QVERIFY(listChanged(apps));
        apps.windowNames({});
        QVERIFY(!listChanged(apps));
        QVERIFY(!listChanged(apps));
        f.desktop(u"one"_s, "New", "Exec=" + script + " --one %U\n");
        QVERIFY(listChanged(apps));
        apps.windowNames({});
        QVERIFY(!listChanged(apps));
    }
}

// What can't be tried with whole entries: PATH as Qt reads it, and more changes
// than the kernel keeps.
void SystemDataTest::programWatch()
{
    QTemporaryDir dir;
    const auto oldPath = qgetenv("PATH");
    const auto restore = qScopeGuard([&] { qputenv("PATH", oldPath); });
    const auto watches = [] {
        qsizetype count = 0;
        for (const auto &fd : QDir(u"/proc/self/fdinfo"_s).entryList(QDir::Files)) {
            QFile info(u"/proc/self/fdinfo/"_s + fd);
            if (info.open(QIODevice::ReadOnly))
                count += info.readAll().count("inotify wd:");
        }
        return count;
    };
    const auto before = watches();
    {
        ProgramWatch root;
        qputenv("PATH", "/");
        root.search(u"no-such-program"_s, u"a"_s);
        QCOMPARE(watches(), before + 1);
    }
    {
        ProgramWatch standard; // Without PATH Qt takes the one of the system.
        qunsetenv("PATH");
        QVERIFY(!QStandardPaths::findExecutable(u"sh"_s).isEmpty());
        standard.search(u"sh"_s, u"a"_s);
        QVERIFY(watches() > before + 1);
    }
    qputenv("PATH", {});
    QVERIFY(QStandardPaths::findExecutable(u"sh"_s).isEmpty());
    {
        // Linux follows 40 links. The one to the folder of PATH counts, so Qt
        // can't start the first program and takes the second.
        const auto base = QFile::encodeName(dir.path());
        for (const char *folder : {"/first", "/second"})
            QCOMPARE(::mkdir((base + folder).constData(), 0700), 0);
        QCOMPARE(::symlink("first", (base + "/link").constData()), 0);
        const auto program = [](const QByteArray &path) {
            QFile file(QFile::decodeName(path));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        };
        program(base + "/first/40");
        for (int i = 0; i < 40; ++i)
            QCOMPARE(::symlink(QByteArray::number(i + 1).constData(), (base + "/first/" + (i ? QByteArray::number(i) : "tool"_ba)).constData()), 0);
        program(base + "/second/tool");
        qputenv("PATH", base + "/link:" + base + "/second");
        QCOMPARE(QStandardPaths::findExecutable(u"tool"_s), dir.filePath(u"second/tool"_s));
        ProgramWatch links;
        links.search(u"tool"_s, u"a"_s);
        QVERIFY(links.changed().isEmpty());
        program(base + "/second/tool");
        QVERIFY(links.changed().contains(u"a"_s));
    }
    QFile file(QStringLiteral("/proc/sys/fs/inotify/max_queued_events"));
    QVERIFY(file.open(QIODevice::ReadOnly));
    const int limit = file.readAll().trimmed().toInt();
    if (limit > 100'000)
        QSKIP("This kernel keeps too many events");
    ProgramWatch watch;
    watch.follow(dir.filePath(u"program"_s), u"a"_s);
    QVERIFY(watch.changed().isEmpty());
    const auto names = std::array{QFile::encodeName(dir.filePath(u"x"_s)), QFile::encodeName(dir.filePath(u"y"_s))};
    for (int i = 0; i <= limit; ++i) {
        const int fd = ::open(names[i % 2].constData(), O_CREAT | O_WRONLY | O_CLOEXEC, 0600);
        QVERIFY(fd >= 0);
        ::close(fd);
    }
    QVERIFY(watch.changed().contains(QString())); // Everything is read again, with new watches (#700).
}

void SystemDataTest::scriptOnOverlay_data()
{
    QTest::addColumn<bool>("overlay");
    QTest::addColumn<bool>("launchesBrowser");
    QTest::newRow("ext4-browser") << false << true;
    QTest::newRow("overlay-browser") << true << true;
    QTest::newRow("ext4-other") << false << false;
    QTest::newRow("overlay-other") << true << false;
}

void SystemDataTest::scriptOnOverlay()
{
    QFETCH(bool, overlay);
    QFETCH(bool, launchesBrowser);
    CommandFixture f;
    const auto unit = f.slice + u"app-mail@1.service"_s;
    const auto usr = QFile::encodeName(f.dir.filePath(u"usr"_s));
    const auto browser = usr + "/lib/browser";
    f.file(u"usr/lib/browser"_s, "binary");
    f.file(u"usr/lib/other"_s, "binary");
    f.file(u"usr/bin/mail"_s, "#!/bin/sh\nexec " + (launchesBrowser ? browser : usr + "/lib/other") + " \"$@\"\n");
    f.desktop(u"mail"_s, "Mail", "Exec=" + usr + "/bin/mail --class=Mail %U\n");
    f.desktop(u"browser"_s, "Browser", "Exec=" + browser + " %U\n");
    f.file(u"proc/self/mountinfo"_s, "11 1 0:1 / / rw - ext4 /dev/a rw\n12 11 0:4 / "_ba
           + usr + " rw - " + (overlay ? "overlay overlay" : "ext4 /dev/b") + " rw\n");
    f.add(10, browser, browser + "\0--class=Mail\0"_ba, false, 1, unit);
    MemoryCollector collector(f.paths);
    const auto expected = launchesBrowser ? u"mail"_s : u"browser"_s;
    QCOMPARE(collector.readProcessOwners().value(10), expected);
    QStringList owners;
    for (const auto &row : collector.read(u"System"_s).apps) {
        if (row.pids.contains(u"10"_s))
            owners.append(row.id);
    }
    QCOMPARE(owners, QStringList{expected});
    const auto check = [&] {
        for (const auto &id : {u"mail"_s, u"browser"_s})
            QCOMPARE(collector.scopedControlPids(id, {{u"10"_s, unit}}).value().contains(u"10"_s), id == expected);
    };
    check();
    // A script update during confirmation cannot change a named unit's proof.
    f.file(u"bin/tool"_s, "#!/usr/bin/python3\n");
    check();
}

void SystemDataTest::commandMountGuard()
{
    CommandFixture f;
    f.add(20, "/lib/electron", "electron\0"_ba + f.bundle + '\0');
    f.file(u"share/start"_s, f.start);
    QVERIFY(QFile::remove(f.dir.filePath(u"bin/run"_s)));
    QVERIFY(QFile::link(u"../share/start"_s, f.dir.filePath(u"bin/run"_s)));
    const int fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    QVERIFY(fd >= 0);
    const auto done = qScopeGuard([fd] { ::close(fd); });
    QVERIFY(inotify_add_watch(fd, QFile::encodeName(f.dir.filePath(u"share/start"_s)).constData(), IN_OPEN | IN_CLOSE_NOWRITE) >= 0);
    // Count the legacy script reads on a desktop without command lookup.
    auto normal = f.paths;
    normal.sessionScope.clear();
    MemoryCollector(normal).scopedControlPids(u"bundle"_s, {{u"20"_s, f.session}}).value();
    char events[4096];
    const auto baseline = ::read(fd, events, sizeof(events));
    QVERIFY(baseline >= ssize_t(2 * sizeof(inotify_event)));
    for (auto type : {"nfs", "fuse.sshfs", "autofs", "overlay"}) {
        f.file(u"proc/self/mountinfo"_s, "11 1 0:1 / / rw - ext4 /dev/a rw\n12 11 0:4 / "_ba
               + QFile::encodeName(f.dir.filePath(u"share"_s)) + " rw - " + type + " server rw\n");
        MemoryCollector collector(f.paths);
        QVERIFY(collector.readProcessOwners().isEmpty());
        QCOMPARE(::read(fd, events, sizeof(events)), baseline);
        f.file(u"bin/tool"_s, "#!/usr/bin/python3\n");
        QVERIFY(collector.readProcessOwners().isEmpty());
        pollfd watch{fd, POLLIN, 0};
        QCOMPARE(::poll(&watch, 1, 0), 0);
        // An action reads the entries again, but no more than without commands.
        QVERIFY(collector.scopedControlPids(u"bundle"_s, {{u"20"_s, f.session}}).value().isEmpty());
        QCOMPARE(::read(fd, events, sizeof(events)), baseline);
        QCOMPARE(::poll(&watch, 1, 0), 0);
    }
}

void SystemDataTest::commandOwners()
{
    CommandFixture f;
    f.add(10, f.bin + "vault", f.bin + "vault\0"_ba, true);
    f.add(20, "/usr/bin/python3.14", "python3\0"_ba + f.bin + "tool\0"_ba);
    f.add(30, f.bin + "electron", f.bin + "electron\0"_ba + f.bundle + '\0', true, 1, f.chromium);
    f.add(31, "/lib/chrome-sandbox", "chrome-sandbox\0"_ba, false, 30);
    f.add(32, "/lib/electron", "/lib/electron\0--type=zygote\0"_ba, true, 31);
    f.add(33, "/lib/electron", "/lib/electron\0--type=renderer\0"_ba, false, 30);
    MemoryCollector collector(f.paths);
    QHash<uint, QString> expected{{10, u"safe"_s}, {20, u"script"_s}};
    for (uint pid = 30; pid <= 33; ++pid)
        expected.insert(pid, u"bundle"_s);
    QCOMPARE(collector.readProcessOwners(), expected);
    const auto apps = collector.read(u"System"_s).apps;
    f.verifyProcessOwners(collector, apps);
    for (const auto &row : apps) {
        if (!row.id.isEmpty())
            QCOMPARE(collector.scopedControlPids(row.id, row.scopes).value(), row.pids);
    }
    for (int pid : {10, 20, 31})
        QCOMPARE(collector.ordinarySessionApp(pid), true);
    f.file(u"proc/20/cmdline"_s, "python3\0other.py\0"_ba);
    QVERIFY(collector.scopedControlPids(u"script"_s, {{u"20"_s, f.session}}).value().isEmpty());
    f.file(u"proc/30/cmdline"_s, "/lib/electron\0/other.asar\0"_ba);
    QVERIFY(collector.scopedControlPids(u"bundle"_s, {{u"32"_s, f.session}}).value().isEmpty());
}

void SystemDataTest::commandRules_data()
{
    QTest::addColumn<QByteArray>("exe");
    QTest::addColumn<QByteArray>("words");
    QTest::addColumn<bool>("hidden");
    QTest::addColumn<QString>("owner");
    QTest::addColumn<bool>("rival");
    const auto python = "/bin/python3.14"_ba, electron = "/lib/electron39"_ba, electron43 = "/lib/electron43"_ba;
    const auto no = QString();
    QTest::newRow("hidden-runtime") << python << "@python3.14\0@tool\0"_ba << true << u"script"_s << false;
    QTest::newRow("second-script") << python << "python\0other.py\0@tool\0"_ba << false << no << false;
    QTest::newRow("module") << python << "python\0-m\0x\0@tool\0"_ba << false << no << false;
    QTest::newRow("node") << "/bin/node"_ba << "node\0--require\0@tool\0job\0"_ba << false << no << false;
    QTest::newRow("relative") << python << "python\0tool\0"_ba << false << no << false;
    QTest::newRow("wrong-runtime") << "/bin/perl"_ba << "perl\0@tool\0"_ba << false << no << false;
    QTest::newRow("flat") << python << "python @tool\0"_ba << false << no << false;
    QTest::newRow("cut") << python << ("python\0"_ba + QByteArray(4096, '/') + "@tool\0"_ba) << false << no << false;
    QTest::newRow("safe-options") << electron << "electron39\0--ozone-platform=wayland\0--no-sandbox\0@bundle.asar\0"_ba << false << u"bundle"_s << false;
    for (auto option : {"-r", "--require", "--type=utility", "--unknown"})
        QTest::newRow(option) << electron << ("electron39\0"_ba + option + "\0@bundle.asar\0"_ba) << false << no << false;
    QTest::newRow("later-helper") << electron << "electron39\0@bundle.asar\0--type=renderer\0"_ba << false << no << false;
    QTest::newRow("comm") << "/bin/other"_ba << "@vault\0"_ba << true << no << false;
    QTest::newRow("own-exe") << "/bin/exe"_ba << "/proc/self/exe\0"_ba << true << no << false;
    QTest::newRow("empty") << "/bin/vault"_ba << QByteArray() << true << no << false;
    // #666: Electron's space-joined single-string command for the main process.
    QTest::newRow("joined-electron") << electron43 << "/lib/electron43 @bundle.asar\0"_ba << false << u"bundle"_s << false;
    QTest::newRow("joined-electron-padded") << electron43 << "/lib/electron43 @bundle.asar\0\0\0"_ba << false << u"bundle"_s << false;
    QTest::newRow("joined-electron-options") << electron43 << "/lib/electron43 --ozone-platform=wayland --no-sandbox @bundle.asar\0"_ba << false << no << false;
    QTest::newRow("joined-trailing-arg") << electron43 << "/lib/electron43 @bundle.asar document\0"_ba << false << no << false;
    QTest::newRow("joined-electron-exe-space") << "/lib/my app/electron43"_ba << "/lib/my app/electron43 @bundle.asar\0"_ba << false << u"bundle"_s << false;
    QTest::newRow("joined-electron-helper-before") << electron43 << "/lib/electron43 --type=utility @bundle.asar\0"_ba << false << no << false;
    QTest::newRow("joined-electron-helper-after") << electron43 << "/lib/electron43 @bundle.asar --type=renderer\0"_ba << false << no << false;
    QTest::newRow("joined-electron-hidden") << "@electron"_ba << "@electron @bundle.asar\0"_ba << true << no << false;
    QTest::newRow("joined-electron-different-start") << electron43 << "/usr/bin/electron43 @bundle.asar\0"_ba << false << no << false;
    QTest::newRow("joined-electron-bare-start") << electron43 << "electron43 @bundle.asar\0"_ba << false << no << false;
    QTest::newRow("joined-electron-prefix-no-space") << "/lib/electron"_ba << "/lib/electron43 @bundle.asar\0"_ba << false << no << false;
    QTest::newRow("joined-electron-r") << electron43 << "/lib/electron43 -r /opt/init.js @bundle.asar\0"_ba << false << no << false;
    QTest::newRow("joined-electron-require") << electron43 << "/lib/electron43 --require=/opt/init.js @bundle.asar\0"_ba << false << no << false;
    QTest::newRow("joined-electron-unknown") << electron43 << "/lib/electron43 --unknown @bundle.asar\0"_ba << false << no << false;
    QTest::newRow("joined-electron-space-option") << electron43 << "/lib/electron43 --user-data-dir=/tmp/my dir @bundle.asar\0"_ba << false << no << false;
    QTest::newRow("joined-electron-space-bundle") << electron43 << "/lib/electron43 @my app/bundle.asar\0"_ba << false << no << false;
    QTest::newRow("joined-electron-rival") << electron43 << "/lib/electron43 @bundle.asar\0"_ba << false << no << true;
    QTest::newRow("joined-python") << python << "/bin/python3.14 @tool\0"_ba << false << no << false;
}

void SystemDataTest::commandRules()
{
    QFETCH(QByteArray, exe);
    QFETCH(QByteArray, words);
    QFETCH(bool, hidden);
    QFETCH(QString, owner);
    QFETCH(bool, rival);
    CommandFixture f;
    if (rival) {
        f.file(u"bin/run2"_s, f.start);
        f.desktop(u"bundle2"_s, "Bundle 2", "Exec=" + f.bin + "run2 %u\n");
    }
    if (words.contains("my app/bundle.asar")) {
        const auto spaced = f.bin + "my app/bundle.asar";
        f.file(u"bin/my app/bundle.asar"_s, "data");
        f.file(u"bin/run-spaced"_s, "#!/bin/sh\nexec electron43 \"" + spaced + "\" \"$@\"\n");
        f.desktop(u"spaced"_s, "Spaced", "Exec=" + f.bin + "run-spaced %u\n");
    }
    f.add(20, exe.replace("@", f.bin), words.replace("@", f.bin), hidden);
    MemoryCollector collector(f.paths);
    const auto apps = collector.read(u"System"_s).apps;
    f.verifyProcessOwners(collector, apps);
    QCOMPARE(collector.readProcessOwners().value(20), owner);
    QCOMPARE(collector.scopedControlPids(u"script"_s, {{u"20"_s, f.session}}).value().contains(u"20"_s), owner == u"script");
    QCOMPARE(collector.scopedControlPids(u"bundle"_s, {{u"20"_s, f.session}}).value().contains(u"20"_s), owner == u"bundle");
}

void SystemDataTest::scriptInPath()
{
    CommandFixture f;
    const auto path = qgetenv("PATH");
    const auto restore = qScopeGuard([&] { qputenv("PATH", path); });
    const auto local = QFile::encodeName(f.dir.filePath(u"local"_s));
    qputenv("PATH", local + ':' + f.bin.chopped(1));
    f.desktop(u"script"_s, "Script", "Exec=tool %U\n");
    f.desktop(u"pending"_s, "Pending", "Exec=pending %U\n");
    QCOMPARE(::chmod((f.bin + "tool").constData(), 0755), 0);
    f.add(20, "/lib/python3", "python3\0"_ba + f.bin + "tool\0"_ba);
    MemoryCollector collector(f.paths);
    const auto eligible = [&] { return collector.scopedControlPids(u"script"_s, {{u"20"_s, f.session}}).value().contains(u"20"_s); };
    const auto pending = [&] { return collector.scopedControlPids(u"pending"_s, {{u"21"_s, f.session}}).value().contains(u"21"_s); };
    f.add(21, "/lib/python3", "python3\0"_ba + f.bin + "pending\0"_ba);
    QVERIFY(!pending());
    f.file(u"bin/pending"_s, "#!/usr/bin/python3\n");
    QCOMPARE(::chmod((f.bin + "pending").constData(), 0755), 0);
    QVERIFY(pending());
    QCOMPARE(collector.readProcessOwners().value(21), u"pending"_s);
    QVERIFY(eligible());
    QCOMPARE(collector.readProcessOwners().value(20), u"script"_s);
    f.file(u"local/tool"_s, "#!/usr/bin/python3\n");
    QCOMPARE(::chmod((local + "/tool").constData(), 0755), 0);
    QVERIFY(!eligible());
    QVERIFY(!collector.readProcessOwners().contains(20));
    QVERIFY(QFile::remove(f.dir.filePath(u"local/tool"_s)));
    QVERIFY(eligible());
    // Repairing a dangling link changes neither the PATH directory nor
    // the previously selected script. Recheck even during confirmation.
    QVERIFY(QFile::link(u"../extra/tool"_s, f.dir.filePath(u"local/tool"_s)));
    QVERIFY(eligible());
    f.file(u"extra/tool"_s, "#!/usr/bin/python3\n");
    QCOMPARE(::chmod(QFile::encodeName(f.dir.filePath(u"extra/tool"_s)).constData(), 0755), 0);
    QVERIFY(!eligible());
    QVERIFY(QFile::remove(f.dir.filePath(u"local/tool"_s)));
    QVERIFY(eligible());
    QCOMPARE(::chmod((f.bin + "tool").constData(), 0), 0);
    QVERIFY(!eligible());
}

void SystemDataTest::scriptChanges()
{
    CommandFixture f;
    f.add(20, "/lib/electron", "electron\0"_ba + f.bundle + '\0');
    MemoryCollector collector(f.paths);
    const auto check = [&](bool match) {
        QCOMPARE(!collector.scopedControlPids(u"bundle"_s, {{u"20"_s, f.session}}).value().isEmpty(), match);
        QCOMPARE(collector.readProcessOwners().value(20) == u"bundle", match);
    };
    check(true);
    for (const auto &text : {f.start + "exec electron39 $file\n", "#!/bin/sh\n# exec electron39 " + f.bundle,
                             "#!/bin/sh\nexec electron39 --unknown " + f.bundle}) {
        f.file(u"bin/run"_s, text);
        check(false);
        f.file(u"bin/run"_s, f.start);
        check(true);
    }
    f.file(u"bin/other"_s, "#!/bin/sh\n");
    f.desktop(u"rival"_s, "Other", "Exec=" + f.bin + "other\n");
    check(true);
    f.file(u"bin/other"_s, f.start);
    check(false);
    f.file(u"bin/other"_s, "#!/bin/sh\n");
    check(true);
    QVERIFY(QFile::remove(f.dir.filePath(u"bin/run"_s)));
    check(false);
    QVERIFY(QFile::link(u"other"_s, f.dir.filePath(u"bin/run"_s)));
    check(false);
    f.file(u"bin/copy"_s, f.start);
    QVERIFY(QFile::remove(f.dir.filePath(u"bin/run"_s)));
    QVERIFY(QFile::link(u"copy"_s, f.dir.filePath(u"bin/run"_s)));
    check(true);
    for (auto type : {"overlay", "fuse", "nfs", "autofs"}) {
        f.file(u"proc/self/mountinfo"_s, "11 1 0:1 / / rw - ext4 /dev/a rw\n12 11 0:4 / "_ba
               + f.bin + "copy rw - " + type + " server rw\n");
        check(false);
    }
}

void SystemDataTest::windowNameCache()
{
    Fixture f;
    f.desktop(u"script"_s, "Script", "Exec=/opt/tool\nStartupWMClass=EarlyName\n");
    MemoryCollector apps(f.paths);
    QVERIFY(!apps.windowNames(u"script"_s).value().value(u"earlyname"_s).isEmpty());
    const int fd = ::inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    QVERIFY(fd >= 0);
    const auto done = qScopeGuard([fd] { ::close(fd); });
    const auto file = QFile::encodeName(f.dir.filePath(u"usr/share/applications/script.desktop"_s));
    QVERIFY(::inotify_add_watch(fd, file.constData(), IN_OPEN) >= 0);
    const auto names = apps.windowNames(u"script"_s).value();
    QVERIFY(!names.value(u"earlyname"_s).isEmpty());
    QCOMPARE(names.value(u"tool"_s), names.value(u"earlyname"_s));
    pollfd watch{fd, POLLIN, 0};
    QCOMPARE(::poll(&watch, 1, 0), 0);
    f.desktop(u"script"_s, "Script", "Exec=/opt/tool\nStartupWMClass=Renamed\n");
    const auto changed = apps.windowNames(u"script"_s).value();
    QVERIFY(!changed.contains(u"earlyname"_s));
    QCOMPARE(changed.value(u"renamed"_s), names.value(u"earlyname"_s));
}

void SystemDataTest::sessionInventory_data()
{
    QTest::addColumn<QStringList>("desktop");
    QTest::addColumn<bool>("session");
    QTest::addColumn<bool>("manager");
    QTest::newRow("labwc") << QStringList{"LXQt", "labwc"} << true << true;
    QTest::newRow("kwin") << QStringList{"LXQt", "kwin_wayland"} << true << true;
    QTest::newRow("plasma") << QStringList{"KDE"} << false << true;
    QTest::newRow("plasma-session") << QStringList{"KDE"} << true << true;
    QTest::newRow("no-manager") << QStringList{"LXQt"} << true << false;
}

void SystemDataTest::sessionInventory()
{
    QFETCH(QStringList, desktop);
    QFETCH(bool, session);
    QFETCH(bool, manager);
    Fixture f;
    f.paths.desktops = desktop;
    const auto base = u"/user.slice/user-%1.slice/"_s.arg(f.paths.uid);
    const auto scope = base + u"session-7.scope"_s;
    const auto slice = base + u"user@%1.service/app.slice/"_s.arg(f.paths.uid);
    if (session)
        f.paths.sessionScope = scope;
    f.mount(u"self"_s);
    const bool labwc = desktop.contains(u"labwc"_s);
    const auto old = qgetenv("XDG_SESSION_ID");
    const auto restore = qScopeGuard([&] {
        if (old.isNull())
            qunsetenv("XDG_SESSION_ID");
        else
            qputenv("XDG_SESSION_ID", old);
    });
    qputenv("XDG_SESSION_ID", "9");
    f.file(u"proc/self/cgroup"_s, "0::" + base.toUtf8() + "session-8.scope\n");
    QHash<QString, QByteArray> members;
    QHash<uint, QString> expected;
    const auto add = [&](int pid, int parent, const QString &name, const QString &unit, const QString &owner = {}) {
        f.appProcess(pid, parent, u"/fixture/"_s + name, name == u"bwrap" ? "mnt:[2]" : "mnt:[1]");
        f.file(u"proc/%1/cgroup"_s.arg(pid), "0::" + unit.toUtf8() + '\n');
        members[unit] += QByteArray::number(pid) + '\n';
        if (!owner.isEmpty() && manager && (session || unit.startsWith(slice)))
            expected.insert(pid, owner);
    };
    for (const QByteArray name : {"firefox", "kcalc", "konsole", "kwi", "kwrite", "pcmanfm-qt",
                                  "dolphin", "ladybird", "platinum", "htop"})
        f.desktop(QString::fromLatin1(name), name, "Exec=/fixture/" + name + '\n');
    add(20, 1, u"lxqt-session"_s, scope);
    add(21, 20, u"lxqt-panel"_s, scope);
    add(22, 20, u"lxqt-runner"_s, scope);
    add(23, 20, labwc ? u"labwc"_s : u"kwin_wayland_wrapper"_s, scope);
    if (!labwc)
        add(24, 23, u"kwin_wayland"_s, scope);
    add(25, 20, u"orphan"_s, scope);
    add(30, 20, u"kcalc"_s, scope, u"kcalc"_s);
    add(31, 20, u"kwrite"_s, scope + u"/child"_s, u"kwrite"_s);
    add(32, 20, u"pcmanfm-qt"_s, scope, u"pcmanfm-qt"_s);
    add(33, 20, u"platinum"_s, scope, u"platinum"_s);
    if (manager) {
        add(40, 20, u"konsole"_s, slice + u"app-konsole-40.scope/main.scope"_s, u"konsole"_s);
        add(41, 40, u"bash"_s, scope, u"konsole"_s);
        add(42, 20, u"kwi"_s, scope, u"kwi"_s);
        add(43, 42, u"fish"_s, slice + u"app-kwi-42.scope"_s, u"kwi"_s);
        f.cgroup(u"app-konsole-40.scope"_s, {});
    }
    add(50, 20, u"firefox"_s, scope, u"firefox"_s);
    for (int i = 1; i < (labwc ? 10 : 15); ++i)
        add(50 + i, 50, i == 1 ? u"bwrap"_s : u"content"_s, scope, u"firefox"_s);
    if (labwc) {
        add(70, 20, u"dolphin"_s, scope, u"dolphin"_s);
        add(71, 20, u"ladybird"_s, scope, u"ladybird"_s);
        for (int i = 72; i <= 76; ++i)
            add(i, 71, u"helper"_s, scope, u"ladybird"_s);
    }
    for (int i : {8, 9, 10}) // SSH, second desktop and text login.
        add(80 + i, 1, u"htop"_s, base + u"session-%1.scope"_s.arg(i));
    const int fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    QVERIFY(fd >= 0);
    const auto closeFd = qScopeGuard([&] { ::close(fd); });
    for (auto it = members.cbegin(); it != members.cend(); ++it) {
        const auto dir = u"sys/fs/cgroup"_s + it.key();
        f.file(dir + u"/cgroup.procs"_s, it.value());
        if (!it.key().startsWith(slice) && !(session && manager && it.key().startsWith(scope)))
            QVERIFY(inotify_add_watch(fd, QFile::encodeName(f.dir.filePath(dir)).constData(), IN_OPEN) >= 0);
    }
    MemoryCollector collector(f.paths);
    const auto apps = collector.read(u"System"_s).apps;
    f.verifyProcessOwners(collector, apps);
    QCOMPARE(collector.readProcessOwners(), expected);
    for (int i : {8, 9, 10}) {
        const auto other = base + u"session-%1.scope"_s.arg(i);
        QVERIFY(collector.scopedControlPids(u"htop"_s, {{QString::number(80 + i), other}}).value().isEmpty());
    }
    for (const auto &row : apps) {
        if (!row.id.isEmpty())
            QCOMPARE(collector.scopedControlPids(row.id, row.scopes).value(), row.pids);
        QCOMPARE(row.pids.size(), row.scopes.size());
        for (const auto &pid : row.pids)
            QCOMPARE(expected.take(pid.toUInt()), row.id);
    }
    QVERIFY(expected.isEmpty());
    char events[4096];
    QCOMPARE(::read(fd, events, sizeof(events)), -1);
    QCOMPARE(errno, EAGAIN);
    QFile control(f.paths.path(u"sys/fs/cgroup"_s + base + u"session-8.scope/cgroup.procs"_s));
    QVERIFY(control.open(QIODevice::ReadOnly));
    QVERIFY(::read(fd, events, sizeof(events)) > 0);
}

void SystemDataTest::duplicateUnits()
{
    Fixture f;
    f.mount(u"self"_s);
    f.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor\n");
    f.appProcess(42, 1, u"/fixture/editor"_s);
    f.appProcess(43, 42, u"/fixture/helper"_s);
    const auto base = u"/user.slice/user-%1.slice/"_s.arg(f.paths.uid);
    const auto slice = base + u"user@%1.service/app.slice/"_s.arg(f.paths.uid);
    const auto named = slice + u"app-editor-42.scope"_s;
    f.paths.sessionScope = base + u"session-8.scope"_s;
    const auto write = [&](const QString &unit, const QByteArray &pids) {
        f.file(u"sys/fs/cgroup"_s + unit + u"/cgroup.procs"_s, pids);
    };
    MemoryCollector collector(f.paths);
    for (const auto &other : {slice + u"app-aaa-1.scope"_s, slice + u"app-zzz-1.scope"_s,
                              slice + u"app-editor-2.scope"_s, f.paths.sessionScope}) {
        for (const bool reverse : {false, true}) {
            const auto first = reverse ? other : named, second = reverse ? named : other;
            write(first, "42\n43\n");
            write(second, "42\n");
            for (const auto &actual : {first, second, u"/elsewhere"_s}) {
                f.file(u"proc/42/cgroup"_s, "0::" + actual.toUtf8() + '\n');
                const auto apps = collector.read(u"System"_s).apps;
                for (const auto &row : apps)
                    QVERIFY(!row.pids.contains(u"42"_s));
                QVERIFY(!collector.readProcessOwners().contains(42));
                QVERIFY(collector.scopedControlPids(u"editor"_s, {{u"42"_s, {}}}).value().isEmpty());
                // A previous selection can still name an unnamed unit. The
                // fresh inventory used for that action sees the move too.
                if (!other.contains(u"app-editor"))
                    QVERIFY(collector.scopedControlPids(u"editor"_s, {{u"42"_s, other}}).value().isEmpty());
            }
            write(second, {});
            const QHash<uint, QString> both{{42, u"editor"_s}, {43, u"editor"_s}};
            QCOMPARE(collector.readProcessOwners(), both);
            f.verifyProcessOwners(collector, collector.read(u"System"_s).apps);
            write(first, {});
        }
    }
}

void SystemDataTest::sessionNumber()
{
    Fixture f;
    f.mount(u"self"_s);
    f.paths.sessionScope = u"/user.slice/user-%1.slice/session-100.scope"_s.arg(f.paths.uid);
    f.desktop(u"vault"_s, "Vault", "Exec=/fixture/vault\n");
    f.appProcess(100, 1, u"/fixture/electron"_s);
    f.appProcess(101, 100, u"/fixture/electron"_s);
    f.file(u"proc/101/cmdline"_s, "/fixture/electron\0--type=zygote\0"_ba);
    f.cgroup(u"app-vault@1.service"_s, "101\n");
    f.file(u"sys/fs/cgroup"_s + f.paths.sessionScope + u"/cgroup.procs"_s, "100\n");
    MemoryCollector collector(f.paths);
    const QHash<uint, QString> helperOnly{{101, u"vault"_s}};
    QCOMPARE(collector.readProcessOwners(), helperOnly);
    f.verifyProcessOwners(collector, collector.read(u"System"_s).apps);
}

void SystemDataTest::launcherPrefixes_data()
{
    QTest::addColumn<QString>("unit");
    QTest::addColumn<QStringList>("entries");
    QTest::addColumn<QString>("expected");
    QTest::newRow("scope") << u"app-gnome-shell-firefox-1234.scope"_s
        << QStringList{u"firefox"_s} << u"firefox"_s;
    QTest::newRow("service") << u"app-gnome-shell-firefox@id.service"_s
        << QStringList{u"firefox"_s} << u"firefox"_s;
    QTest::newRow("exact-id-first") << u"app-gnome-shell-firefox-1234.scope"_s
        << QStringList{u"firefox"_s, u"shell-firefox"_s, u"gnome-shell-firefox"_s} << u"gnome-shell-firefox"_s;
    QTest::newRow("longest-suffix-first") << u"app-gnome-shell-firefox-1234.scope"_s
        << QStringList{u"firefox"_s, u"shell-firefox"_s} << u"shell-firefox"_s;
    QTest::newRow("escaped-id") << u"app-gnome-shell-my\\x2dfirefox-1234.scope"_s
        << QStringList{u"firefox"_s, u"my-firefox"_s} << u"my-firefox"_s;
    QTest::newRow("escaped-dash-is-not-a-prefix") << u"app-my\\x2dfirefox-1234.scope"_s
        << QStringList{u"firefox"_s} << QString();
}

void SystemDataTest::launcherPrefixes()
{
    QFETCH(QString, unit);
    QFETCH(QStringList, entries);
    QFETCH(QString, expected);
    Fixture fixture;
    for (const auto &id : entries) {
        fixture.desktop(id, id.toUtf8(), "Exec=/fixture/launcher-wrapper\n");
    }
    fixture.proc(101, 1, u"/fixture/browser"_s);
    fixture.pss(101, 1200);
    fixture.cgroup(unit, "101\n");

    const auto apps = readMemory(fixture.paths, u"System"_s).apps;
    fixture.verifyProcessOwners(apps);
    QCOMPARE(apps.size(), expected.isEmpty() ? 1 : 2);
    if (!expected.isEmpty()) {
        const auto row = std::ranges::find(apps, expected, &AppMemory::id);
        QVERIFY(row != apps.end());
        QCOMPARE(row->kib, 1200);
    }
}

void SystemDataTest::splitApplication()
{
    Fixture fixture;
    fixture.desktop(u"c++"_s, "C++");
    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor\n");
    fixture.cgroup(u"app-c\\x2b\\x2b@123.service"_s, "100\n");
    fixture.cgroup(u"app-editor@abc.service"_s, "101\n");
    fixture.cgroup(u"app-org.chromium.Chromium-200.scope"_s, "200\n201\n202\n");
    fixture.proc(101, 200, u"/fixture/editor"_s);
    fixture.proc(200, 1, u"/fixture/editor"_s);
    fixture.proc(201, 200, u"/fixture/helper"_s);
    fixture.proc(202, 1, u"/fixture/other"_s);
    fixture.pss(100, 300);
    fixture.pss(101, 200);
    fixture.pss(200, 400);
    fixture.pss(201, 100);
    fixture.pss(202, 700);
    const auto apps = readMemory(fixture.paths, u"Linux"_s).apps;
    fixture.verifyProcessOwners(apps);
    QCOMPARE(apps.size(), 3);
    QCOMPARE(apps[0].id, u"c++"_s);
    QCOMPARE(apps[0].kib, 300);
    QCOMPARE(apps[1].id, u"editor"_s);
    QCOMPARE(apps[1].kib, 700);
}

void SystemDataTest::chatGptScope_data()
{
    QTest::addColumn<bool>("chromiumInstalled");
    QTest::newRow("unmatched") << false;
    QTest::newRow("chromium-installed") << true;
}

void SystemDataTest::chatGptScope()
{
    QFETCH(bool, chromiumInstalled);
    Fixture fixture;
    const auto scope = u"app-org.chromium.Chromium-200.scope"_s;
    fixture.desktop(u"chatgpt"_s, "ChatGPT", "Exec=/fixture/chatgpt/ChatGPT\n");
    fixture.mount(u"self"_s);
    fixture.cgroup(u"app-chatgpt@uuid.service"_s, "101\n");
    fixture.cgroup(scope, "200\n201\n202\n203\n204\n205\n206\n");
    fixture.appProcess(101, 200, u"/fixture/zygote"_s);
    fixture.appProcess(200, 1, u"/fixture/chatgpt/ChatGPT"_s);
    fixture.appProcess(201, 200, u"/fixture/chatgpt/ChatGPT"_s);
    fixture.appProcess(202, 201, u"/fixture/chatgpt/ChatGPT"_s);
    fixture.appProcess(203, 200, u"/fixture/chatgpt/resources/codex"_s);
    fixture.appProcess(204, 203, u"/fixture/chatgpt/resources/codex"_s);
    fixture.appProcess(205, 200, u"/fixture/plasma-browser-integration-host"_s);
    fixture.appProcess(206, 204, u"/fixture/chromium/bin/node"_s);
    if (chromiumInstalled) {
        fixture.desktop(u"org.chromium.Chromium"_s, "Chromium", "Exec=/fixture/chromium/chromium\n");
        fixture.cgroup(u"app-org.chromium.Chromium-300.scope"_s, "300\n");
        fixture.appProcess(300, 1, u"/fixture/chromium/chromium"_s);
    }

    const auto apps = readMemory(fixture.paths, u"System"_s).apps;
    fixture.verifyProcessOwners(apps);
    QCOMPARE(apps.size(), chromiumInstalled ? 3 : 2);
    QCOMPARE(apps[0].id, u"chatgpt"_s);
    QCOMPARE(apps[0].kib, 800);
    const QSet<QString> expected{u"101"_s, u"200"_s, u"201"_s, u"202"_s, u"203"_s, u"204"_s, u"205"_s, u"206"_s};
    QCOMPARE(apps[0].pids, expected);
    QCOMPARE(apps[0].scopes.size(), expected.size());
    for (const auto &pid : expected) {
        QVERIFY(apps[0].scopes.value(pid).endsWith(pid == u"101"_s ? u"app-chatgpt@uuid.service"_s : scope));
    }
    if (chromiumInstalled) {
        QCOMPARE(apps[1].id, u"org.chromium.Chromium"_s);
        QCOMPARE(apps[1].pids, QSet<QString>{u"300"_s});
    }
}

void SystemDataTest::singleExecutableScope_data()
{
    QTest::addColumn<int>("count");
    QTest::newRow("single-process") << 1;
    QTest::newRow("single-executable") << 3;
}

void SystemDataTest::singleExecutableScope()
{
    QFETCH(int, count);
    Fixture fixture;
    fixture.mount(u"self"_s);
    fixture.desktop(u"chatgpt"_s, "ChatGPT", "Exec=/fixture/chatgpt/ChatGPT\n");
    fixture.desktop(u"org.chromium.Chromium"_s, "Chromium", "Exec=/fixture/chromium/chromium\n");
    fixture.desktop(u"other"_s, "Other", "Exec=/fixture/other-launcher\n");
    fixture.desktop(u"terminal"_s, "Terminal", "Exec=/fixture/terminal\n");
    const auto scope = u"app-org.chromium.Chromium-200.scope"_s;
    QSet<QString> chatGpt;
    QByteArray members;
    for (int pid = 200; pid < 200 + count; ++pid) {
        fixture.appProcess(pid, pid == 200 ? 1 : 200, u"/fixture/chatgpt/ChatGPT"_s);
        members += QByteArray::number(pid) + '\n';
        chatGpt.insert(QString::number(pid));
    }
    fixture.cgroup(scope, members);
    fixture.cgroup(u"app-org.chromium.Chromium-300.scope"_s, "300\n");
    fixture.appProcess(300, 1, u"/fixture/chromium/chromium"_s);
    fixture.cgroup(u"app-other-400.scope"_s, "400\n");
    fixture.appProcess(400, 1, u"/fixture/unclaimed"_s);
    const auto terminalScope = u"app-terminal-500.scope"_s;
    fixture.cgroup(terminalScope, "500\n501\n");
    fixture.appProcess(500, 1, u"/fixture/terminal"_s);
    fixture.appProcess(501, 500, u"/fixture/terminal"_s);

    AttributionReads reads;
    attributionReads = &reads;
    const auto reset = qScopeGuard([] { attributionReads = nullptr; });
    MemoryCollector collector(fixture.paths);
    MemoryCollector attribution(fixture.paths);
    const auto read = [&] {
        const auto apps = collector.read(u"System"_s, {}, MemoryCollector::PssMode::Scheduled).apps;
        fixture.verifyProcessOwners(attribution, apps);
        return apps;
    };
    const auto first = read();
    QCOMPARE(first.size(), 5);
    QCOMPARE(first[0].id, u"chatgpt"_s);
    QCOMPARE(first[0].pids, chatGpt);
    QCOMPARE(first[0].kib, count * 100);
    QCOMPARE(first[0].scopes.size(), count);
    for (const auto &pid : chatGpt) {
        QVERIFY(first[0].scopes.value(pid).endsWith(scope));
    }
    QCOMPARE(first[1].id, u"org.chromium.Chromium"_s);
    QCOMPARE(first[1].pids, QSet<QString>{u"300"_s});
    QCOMPARE(first[2].id, u"other"_s);
    QCOMPARE(first[2].pids, QSet<QString>{u"400"_s});
    QCOMPARE(first[4].id, u"terminal"_s);
    const QSet<QString> terminal{u"500"_s, u"501"_s};
    QCOMPARE(first[4].pids, terminal);
    QCOMPARE(reads.executables, count + 4);
    QCOMPARE(reads.namespaces, count + 2); // self, each foreign match and Chromium itself

    reads = {};
    const auto steady = read();
    QCOMPARE(steady.size(), 5);
    QCOMPARE(steady[0].pids, chatGpt);
    QCOMPARE(steady[4].pids, terminal);
    QCOMPARE(reads.executables, 0);
    QCOMPARE(reads.namespaces, 0);

    fixture.appProcess(502, 500, u"/fixture/terminal"_s);
    fixture.cgroup(terminalScope, "500\n501\n502\n");
    QCOMPARE(read()[4].pids, terminal | QSet<QString>{u"502"_s});
    QCOMPARE(reads.executables, 1);
    QCOMPARE(reads.namespaces, 0);
}

void SystemDataTest::scopedControlPids()
{
    Fixture f;
    f.mount(u"self"_s);
    f.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor\n");
    f.desktop(u"terminal"_s, "Terminal", "Exec=/fixture/terminal\n");
    f.desktop(u"rival"_s, "Rival", "Exec=/fixture/rival\n");
    const auto unit = u"app-terminal-10.scope"_s;
    const auto other = u"app-editor@20.service"_s;
    const auto unmatched = u"app-missing-40.scope"_s;
    const auto unrelated = u"app-rival-30.scope"_s;
    const auto prefix = u"/user.slice/user-%1.slice/user@%1.service/app.slice/"_s.arg(f.paths.uid);
    const auto process = [&](int pid, int parent, const QString &exe, const QString &inUnit, const char *ns = "mnt:[1]") {
        f.appProcess(pid, parent, exe, ns);
        f.file(u"proc/%1/cgroup"_s.arg(pid), "0::" + (prefix + inUnit).toUtf8() + '\n');
    };

    f.cgroup(unit, "10\n11\n12\n13\n");
    f.cgroup(other, "20\n");
    f.cgroup(unmatched, "40\n41\n");
    f.cgroup(unrelated, "30\n");
    process(10, 1, u"/fixture/terminal"_s, unit);
    process(11, 10, u"/fixture/editor"_s, unit);
    process(12, 11, u"/fixture/helper"_s, unit);
    process(13, 11, u"/fixture/editor"_s, unit, "mnt:[2]");
    process(20, 1, u"/fixture/editor"_s, other);
    process(40, 1, u"/fixture/editor"_s, unmatched);
    process(41, 40, u"/fixture/helper"_s, unmatched);
    process(30, 1, u"/fixture/rival"_s, unrelated);
    f.file(u"proc/stat"_s, "cpu 100 0 0 900 0 0 0 0\n");
    f.file(u"sys/fs/cgroup"_s + prefix + unit + u"/cpu.stat"_s, "usage_usec 1000\n");

    MemoryCollector collector(f.paths);
    const auto snapshot = collector.read(u"System"_s);
    const auto editor = std::ranges::find(snapshot.apps, u"editor"_s, &AppMemory::id);
    QVERIFY(editor != snapshot.apps.end());
    const QSet<QString> attributed{u"11"_s, u"12"_s, u"20"_s, u"40"_s, u"41"_s};
    QCOMPARE(editor->pids, attributed);

    const int events = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    QVERIFY(events >= 0);
    const auto closeEvents = qScopeGuard([&] { close(events); });
    const QStringList unwatchedByControl{
        u"proc/11/smaps_rollup"_s, u"proc/stat"_s, u"proc/30/stat"_s,
        u"sys/fs/cgroup"_s + prefix + unit + u"/cpu.stat"_s,
        u"sys/fs/cgroup"_s + prefix + unrelated + u"/cgroup.procs"_s
    };
    for (const auto &file : unwatchedByControl)
        QVERIFY(inotify_add_watch(events, QFile::encodeName(f.dir.filePath(file)).constData(), IN_OPEN) >= 0);
    // Units that name an app are checked by themselves. Only others need the
    // rest of the units, and nothing needs memory or CPU.
    auto named = editor->scopes;
    named.remove(u"40"_s);
    named.remove(u"41"_s);
    const QSet<QString> inNamed{u"11"_s, u"12"_s, u"20"_s};
    QCOMPARE(collector.scopedControlPids(editor->id, named).value(), inNamed);
    QCOMPARE(collector.scopedControlPids(u"terminal"_s, {{u"13"_s, prefix + unit}}).value(), QSet<QString>{u"13"_s});
    char buffer[4096];
    QCOMPARE(read(events, buffer, sizeof(buffer)), -1);
    QCOMPARE(errno, EAGAIN);
    const int never = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    QVERIFY(never >= 0);
    const auto closeNever = qScopeGuard([&] { close(never); });
    for (int i : {0, 1, 3})
        QVERIFY(inotify_add_watch(never, QFile::encodeName(f.dir.filePath(unwatchedByControl[i])).constData(), IN_OPEN) >= 0);
    QCOMPARE(collector.scopedControlPids(editor->id, editor->scopes).value(), attributed);

    // exec keeps the cached start time and comm here, but it now places
    // the parent and its helper in a different row of the same unit.
    const auto link = f.dir.filePath(u"proc/11/exe"_s);
    QVERIFY(QFile::remove(link));
    QVERIFY(QFile::link(u"/fixture/rival"_s, link));
    const QSet<QString> survivors{u"20"_s, u"40"_s, u"41"_s};
    QCOMPARE(collector.scopedControlPids(editor->id, editor->scopes).value(), survivors);
    const QSet<QString> moved{u"11"_s, u"12"_s};
    QCOMPARE(collector.scopedControlPids(u"rival"_s, {{u"11"_s, prefix + unit}, {u"12"_s, prefix + unit}}).value(), moved);

    f.file(u"proc/20/cgroup"_s, "0::" + (prefix + unrelated).toUtf8() + '\n');
    const QSet<QString> unmoved{u"40"_s, u"41"_s};
    QCOMPARE(collector.scopedControlPids(editor->id, editor->scopes).value(), unmoved);
    QCOMPARE(read(never, buffer, sizeof(buffer)), -1);
    QCOMPARE(errno, EAGAIN);
}

void SystemDataTest::scopedControlLocked()
{
    Fixture f;
    f.mount(u"self"_s);
    f.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor\n");
    f.desktop(u"terminal"_s, "Terminal", "Exec=/fixture/terminal\n");
    f.desktop(u"rival"_s, "Rival", "Exec=/fixture/rival\n");
    f.desktop(u"long"_s, "Long", "Exec=/fixture/a-very-long-name\n");
    // Installed, the app doing the check has an entry too.
    f.desktop(u"checker"_s, "Checker", "Exec=\"" + QCoreApplication::applicationFilePath().toUtf8() + "\"\n");
    const auto prefix = u"/user.slice/user-%1.slice/user@%1.service/app.slice/"_s.arg(f.paths.uid);
    QHash<QString, QByteArray> members;
    const auto process = [&](int pid, int parent, const QString &exe, const QString &unit) {
        f.appProcess(pid, parent, exe);
        f.file(u"proc/%1/cgroup"_s.arg(pid), "0::" + (prefix + unit).toUtf8() + '\n');
        members[unit] += QByteArray::number(pid) + '\n';
        f.cgroup(unit, members[unit]);
    };
    const auto locked = [&](int pid, int parent, const QString &unit, const QByteArray &program, const QByteArray &comm) {
        process(pid, parent, u"/fixture/hidden"_s, unit);
        f.file(u"proc/%1/locked"_s.arg(pid), {});
        f.file(u"proc/%1/cmdline"_s.arg(pid), program + '\0' + "--option" + '\0');
        f.file(u"proc/%1/comm"_s.arg(pid), comm + '\n');
    };

    // The app's own locked process, and its readable and locked helpers.
    const auto own = u"app-editor-50.scope"_s;
    locked(50, 1, own, "/fixture/editor", "editor");
    process(51, 50, u"/fixture/helper"_s, own);
    locked(52, 50, own, "worker", "worker");
    locked(53, 50, own, "editor", "renamed");
    // Chromium's helpers. The path is theirs, not that of this process.
    locked(54, 50, own, "/proc/self/exe", "editor");
    locked(55, 54, own, "/proc/thread-self/exe", "ThreadPoolForeg");
    process(56, 54, u"/fixture/helper"_s, own);
    // Other apps started from a terminal. Their rows can't be told apart from
    // the terminal's, so ending the terminal has to leave them alone.
    const auto shared = u"app-terminal-60.scope"_s;
    process(60, 1, u"/fixture/terminal"_s, shared);
    locked(61, 60, shared, "/fixture/rival", "rival");
    process(62, 61, u"/fixture/helper"_s, shared);
    locked(63, 60, shared, "worker", "rival");
    locked(64, 60, shared, "rival", "worker");
    locked(65, 60, shared, "/fixture/rival", "terminal");
    locked(66, 60, shared, "worker", "a-very-long-nam");
    locked(67, 60, shared, "worker", "worker");
    // No command to go by, and a link that is missing instead of refused.
    locked(68, 60, shared, "worker", "worker");
    QVERIFY(QFile::remove(f.dir.filePath(u"proc/68/comm"_s)));
    process(69, 60, u"/fixture/helper"_s, shared);
    QVERIFY(QFile::remove(f.dir.filePath(u"proc/69/exe"_s)));
    f.file(u"proc/69/cmdline"_s, "worker\0"_ba);
    f.file(u"proc/69/comm"_s, "worker\n");
    // The unit names no installed app. Its first process does.
    const auto unmatched = u"app-missing-70.scope"_s;
    process(70, 1, u"/fixture/editor"_s, unmatched);
    locked(71, 70, unmatched, "worker", "worker");
    locked(72, 70, unmatched, "/fixture/rival", "rival");
    process(73, 72, u"/fixture/helper"_s, unmatched);
    // Here nothing readable names an app, so the hidden process can't either.
    const auto unnamed = u"app-missing-80.scope"_s;
    process(80, 1, u"/fixture/shell"_s, unnamed);
    locked(81, 80, unnamed, "/fixture/rival", "rival");
    process(82, 81, u"/fixture/helper"_s, unnamed);

    MemoryCollector collector(f.paths);
    const auto apps = collector.read(u"System"_s).apps;
    const auto control = [&](const QString &id) {
        const auto row = std::ranges::find(apps, id, &AppMemory::id);
        return row == apps.end() ? QSet<QString>{u"no row"_s} : collector.scopedControlPids(id, row->scopes).value();
    };
    const auto terminal = std::ranges::find(apps, u"terminal"_s, &AppMemory::id);
    QVERIFY(terminal != apps.end());
    QCOMPARE(terminal->pids.size(), 10);
    QCOMPARE(control(u"terminal"_s), (QSet<QString>{u"60"_s, u"67"_s}));
    QCOMPARE(control(u"editor"_s), (QSet<QString>{u"50"_s, u"51"_s, u"52"_s, u"53"_s, u"54"_s, u"55"_s, u"56"_s, u"70"_s, u"71"_s}));
    // A command alone never adds a process to another app's row.
    QHash<QString, QString> named;
    for (const int pid : {60, 61, 62, 63, 64, 65, 67})
        named.insert(QString::number(pid), prefix + shared);
    for (const int pid : {72, 73})
        named.insert(QString::number(pid), prefix + unmatched);
    for (const int pid : {80, 81, 82})
        named.insert(QString::number(pid), prefix + unnamed);
    QCOMPARE(collector.scopedControlPids(u"rival"_s, named).value(), QSet<QString>{});
}

void SystemDataTest::movedMainProcess_data()
{
    QTest::addColumn<bool>("hidden");
    QTest::newRow("readable") << false;
    QTest::newRow("hidden") << true;
}

// Several apps can run on one shared Electron. Each main process moves to a
// scope named for Chromium and its own PID, and its helpers stay behind.
void SystemDataTest::movedMainProcess()
{
    QFETCH(bool, hidden);
    Fixture f;
    f.mount(u"self"_s);
    f.desktop(u"vault"_s, "Vault", "Exec=/fixture/vault\n");
    f.desktop(u"notes"_s, "Notes", "Exec=/fixture/notes\n");
    f.desktop(u"rival"_s, "Rival", "Exec=/fixture/rival\n");
    f.desktop(u"org.sandbox.App"_s, "Sandboxed", "Exec=/usr/bin/flatpak run org.sandbox.App\n");
    const auto prefix = u"/user.slice/user-%1.slice/user@%1.service/app.slice/"_s.arg(f.paths.uid);
    QHash<QString, QByteArray> members;
    QList<MemoryCollector::OwnerProcess> capture;
    const auto process = [&](int pid, int parent, const QString &unit, const QString &exe = u"/fixture/electron"_s) {
        capture.append({uint(pid), uint(parent), 10, 0, hidden ? QString() : exe, false, hidden ? QByteArray() : "mnt:[1]"_ba});
        f.appProcess(pid, parent, exe);
        f.file(u"proc/%1/cgroup"_s.arg(pid), "0::" + (prefix + unit).toUtf8() + '\n');
        // Only helpers name their kind. 401 is an app of its own.
        const bool helper = parent != 1 && exe == u"/fixture/electron"_s && pid != 401;
        const auto space = pid == 201 ? " "_ba : "\0"_ba; // Some rewrite it with spaces.
        f.file(u"proc/%1/cmdline"_s.arg(pid), exe.toUtf8() + space
                   + (helper ? "--type=zygote" + space + "--more" : "/opt/app.asar"_ba) + '\0');
        f.file(u"proc/%1/comm"_s.arg(pid), QFileInfo(exe).fileName().toUtf8() + '\n');
        if (hidden)
            f.file(u"proc/%1/locked"_s.arg(pid), {});
        members[unit] += QByteArray::number(pid) + '\n';
        f.cgroup(unit, members[unit]);
    };
    const auto chromium = [](int pid) { return u"app-org.chromium.Chromium-%1.scope"_s.arg(pid); };

    const auto vault = u"app-vault@1.service"_s;
    process(100, 1, chromium(100));
    process(101, 100, vault);
    process(102, 101, vault);
    process(103, 100, chromium(100), u"/fixture/server"_s); // Started after the move.
    // Another app started from that one keeps its row. Hidden, it can't be
    // told apart for the row, but it's still left alone.
    process(104, 103, chromium(100), u"/fixture/rival"_s);
    process(105, 104, chromium(100), u"/fixture/worker"_s);
    const auto notes = u"app-notes@1.service"_s;
    process(200, 1, chromium(200));
    process(201, 200, notes);
    // Named after process 1300, so nothing says that this one moved.
    process(300, 1, u"app-org.chromium.Chromium-1300.scope"_s);
    process(301, 300, vault);
    // This one only started another app on the same Electron.
    process(400, 1, chromium(400));
    process(401, 400, u"app-rival-401.scope"_s);
    // Children in two apps' units prove nothing.
    process(500, 1, chromium(500));
    process(501, 500, vault);
    process(502, 500, notes);
    // Nor does one in a sandbox.
    process(600, 1, chromium(600));
    process(601, 600, u"app-flatpak-org.sandbox.App-1.scope"_s);

    MemoryCollector collector(f.paths);
    const auto apps = collector.read(u"System"_s).apps;
    const auto pids = [&](const QString &id) {
        const auto row = std::ranges::find(apps, id, &AppMemory::id);
        return row == apps.end() ? QSet<QString>{} : row->pids;
    };
    const auto control = [&](const QString &id) {
        const auto row = std::ranges::find(apps, id, &AppMemory::id);
        return row == apps.end() ? QSet<QString>{} : collector.scopedControlPids(id, row->scopes).value();
    };
    const QSet<QString> vaultPids{u"100"_s, u"101"_s, u"102"_s, u"103"_s, u"301"_s, u"501"_s};
    const QSet<QString> started{u"104"_s, u"105"_s};
    QCOMPARE(pids(u"vault"_s), hidden ? vaultPids | started : vaultPids);
    QCOMPARE(control(u"vault"_s), vaultPids);
    const QSet<QString> notesPids{u"200"_s, u"201"_s, u"502"_s};
    QCOMPARE(pids(u"notes"_s), notesPids);
    QCOMPARE(control(u"notes"_s), notesPids);
    const auto rivalPids = hidden ? QSet<QString>{u"401"_s} : started | QSet<QString>{u"401"_s};
    QCOMPARE(pids(u"rival"_s), rivalPids);
    QCOMPARE(control(u"rival"_s), rivalPids);
    QCOMPARE(pids(u"org.sandbox.App"_s), QSet<QString>{u"601"_s});
    if (!hidden)
        f.verifyProcessOwners(apps);
    // The Processes page asks with what it has read itself.
    QHash<uint, QString> owners;
    for (const auto &app : apps) {
        for (const auto &pid : app.pids)
            owners.insert(pid.toUInt(), app.id);
    }
    const QByteArray hostMount = "mnt:[1]";
    QCOMPARE(collector.readProcessOwners({}, &capture, &hostMount), owners);

    // The proof is read again before an action, not taken from the row. So it
    // doesn't matter which of the app's processes are asked about.
    const QString moved = prefix + chromium(100);
    QCOMPARE(collector.scopedControlPids(u"vault"_s, {{u"100"_s, moved}}).value(), QSet<QString>{u"100"_s});
    QCOMPARE(collector.scopedControlPids(u"notes"_s, {{u"100"_s, moved}, {u"201"_s, prefix + notes}}).value(), QSet<QString>{u"201"_s});
    QCOMPARE(collector.scopedControlPids(u"rival"_s, {{u"400"_s, prefix + chromium(400)}, {u"401"_s, prefix + u"app-rival-401.scope"_s}}).value(),
             QSet<QString>{u"401"_s});
    QCOMPARE(collector.scopedControlPids(u"vault"_s, {{u"300"_s, prefix + u"app-org.chromium.Chromium-1300.scope"_s},
                                                      {u"301"_s, prefix + vault}}).value(), QSet<QString>{u"301"_s});
    f.file(u"proc/101/cgroup"_s, "0::" + (prefix + notes).toUtf8() + '\n');
    QCOMPARE(collector.scopedControlPids(u"vault"_s, {{u"100"_s, moved}, {u"101"_s, prefix + vault}, {u"102"_s, prefix + vault}}).value(),
             QSet<QString>{});
}

// The only app is started through D-Bus and names no program.
void SystemDataTest::movedWithoutLaunchers()
{
    Fixture f;
    f.mount(u"self"_s);
    f.desktop(u"vault"_s, "Vault", "DBusActivatable=true\n");
    const auto prefix = u"/user.slice/user-%1.slice/user@%1.service/app.slice/"_s.arg(f.paths.uid);
    const auto moved = u"app-org.chromium.Chromium-100.scope"_s, unit = u"app-vault@1.service"_s;
    f.cgroup(moved, "100\n102\n");
    f.cgroup(unit, "101\n");
    for (const auto &[pid, parent] : {std::pair{100, 1}, {101, 100}, {102, 100}}) {
        f.appProcess(pid, parent, u"/fixture/electron"_s);
        f.file(u"proc/%1/cgroup"_s.arg(pid), "0::" + (prefix + (pid == 101 ? unit : moved)).toUtf8() + '\n');
        f.file(u"proc/%1/cmdline"_s.arg(pid), "/fixture/electron\0"_ba + (pid == 101 ? "--type=zygote" : "/opt/app.asar") + '\0');
    }
    MemoryCollector collector(f.paths);
    const auto apps = collector.read(u"System"_s).apps;
    const auto vault = std::ranges::find(apps, u"vault"_s, &AppMemory::id);
    QVERIFY(vault != apps.end());
    const QSet<QString> all{u"100"_s, u"101"_s, u"102"_s};
    QCOMPARE(vault->pids, all);
    QCOMPARE(collector.scopedControlPids(vault->id, vault->scopes).value(), all);
}

// A process that is just ending can still show its parent and its program.
void SystemDataTest::incompleteStat()
{
    for (const char *nameSpace : {"mnt:[1]", "mnt:[2]"}) {
        Fixture f;
        f.mount(u"self"_s);
        f.desktop(u"vault"_s, "Vault", "Exec=/fixture/vault\n");
        f.cgroup(u"app-missing-100.scope"_s, "100\n");
        f.proc(100, 1, u"/fixture/vault"_s);
        f.mount(u"100"_s, nameSpace);
        f.pss(100, 100);
        MemoryCollector collector(f.paths);
        const auto apps = collector.read(u"System"_s).apps;
        QCOMPARE(std::ranges::find(apps, u"vault"_s, &AppMemory::id) != apps.end(), std::strcmp(nameSpace, "mnt:[1]") == 0);
    }
}

void SystemDataTest::generalPrograms_data()
{
    QTest::addColumn<QByteArray>("exec");
    QTest::addColumn<QString>("program");
    QTest::addColumn<bool>("own");
    // What runs is named by an argument, so the program says nothing.
    QTest::newRow("shell") << "sh -c \"backup --all\""_ba << u"sh"_s << false;
    QTest::newRow("script") << "env LANG=C python3 -u /opt/tool/tool.py %F"_ba << u"python3"_s << false;
    QTest::newRow("flatpak") << "flatpak run --branch=stable org.tool.Tool @@u %U @@"_ba << u"flatpak"_s << false;
    QTest::newRow("java") << "java -jar /opt/tool/tool.jar"_ba << u"java"_s << false;
    QTest::newRow("in-terminal") << "xterm -title Tool -e tool"_ba << u"xterm"_s << false;
    QTest::newRow("percent") << "launch /opt/100%%/tool"_ba << u"launch"_s << false;
    QTest::newRow("web-app") << "browser --profile-directory=Default --app-id=abc"_ba << u"browser"_s << false;
    // A runtime runs whatever its options or files say.
    QTest::newRow("runtime-field") << "python3 %f"_ba << u"python3"_s << false;
    QTest::newRow("runtime-module") << "python3 -mhttp.server"_ba << u"python3"_s << false;
    QTest::newRow("runtime-version") << "node-22 %F"_ba << u"node-22"_s << false;
    QTest::newRow("runtime-in-name") << "nodeeditor %F"_ba << u"nodeeditor"_s << true;
    QTest::newRow("runtime-build") << "python3.14t %f"_ba << u"python3.14t"_s << false;
    QTest::newRow("runtime-qt") << "qml-qt6 %f"_ba << u"qml-qt6"_s << false;
    QTest::newRow("opener") << "xdg-open %u"_ba << u"xdg-open"_s << false;
    // An option can say it too.
    QTest::newRow("path-in-option") << "launch -e/usr/bin/htop"_ba << u"launch"_s << false;
    QTest::newRow("profile-folder") << "browser --class=Mail --profile=/srv/mail"_ba << u"browser"_s << false;
    // Only the name would be left to compare, and any folder can have one.
    QTest::newRow("not-found") << "tool %U"_ba << u"lib/tool"_s << false;
    // A login shell runs everything in a terminal.
    QTest::newRow("login-shell") << "nu"_ba << u"nu"_s << false;
    // Options and files to open are fine.
    QTest::newRow("plain") << "tool %U"_ba << u"tool"_s << true;
    QTest::newRow("options") << "tool --started-from-file --name=x -- %f \"\""_ba << u"tool"_s << true;
}

// Everything in a terminal must stay with it, even if some entry starts its own
// program through the same tool.
void SystemDataTest::generalPrograms()
{
    QFETCH(QByteArray, exec);
    QFETCH(QString, program);
    QFETCH(bool, own);
    Fixture f;
    f.mount(u"self"_s);
    f.file(u"etc/shells"_s, "# comment\n/bin/sh\n" + f.dir.filePath(u"bin/nu"_s).toUtf8() + "\n");
    const auto path = f.dir.filePath(u"bin/"_s + program);
    f.file(u"bin/"_s + program, "binary");
    QVERIFY(QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::ExeOwner));
    // The first word without its folder has to be found in PATH.
    const auto before = qgetenv("PATH");
    const auto restore = qScopeGuard([&] { qputenv("PATH", before); });
    qputenv("PATH", f.dir.filePath(u"bin"_s).toUtf8());
    f.desktop(u"terminal"_s, "Terminal", "Exec=/fixture/terminal\n");
    f.desktop(u"tool"_s, "Tool", "Exec=" + exec + "\n");
    f.cgroup(u"app-terminal-10.scope"_s, "10\n11\n12\n");
    f.appProcess(10, 1, u"/fixture/terminal"_s);
    f.appProcess(11, 10, QFileInfo(path).canonicalFilePath());
    f.appProcess(12, 11, u"/fixture/work"_s);
    for (const int pid : {10, 11, 12})
        f.file(u"proc/%1/cgroup"_s.arg(pid), "0::/user.slice/user-%1.slice/user@%1.service/app.slice/app-terminal-10.scope\n"_ba
                   .replace("%1", QByteArray::number(f.paths.uid)));
    MemoryCollector collector(f.paths);
    const auto apps = collector.read(u"System"_s).apps;
    const auto terminal = std::ranges::find(apps, u"terminal"_s, &AppMemory::id);
    QVERIFY(terminal != apps.end());
    const auto all = own ? QSet<QString>{u"10"_s} : QSet<QString>{u"10"_s, u"11"_s, u"12"_s};
    QCOMPARE(terminal->pids, all);
    QCOMPARE(collector.scopedControlPids(terminal->id, terminal->scopes).value(), all);
    QCOMPARE(std::ranges::find(apps, u"tool"_s, &AppMemory::id) != apps.end(), own);
}

// Some launchers start an app in a scope made for it, with a random name. That
// says nothing about the launcher, or ending the app would end the launcher.
void SystemDataTest::unitMadeForChild_data()
{
    QTest::addColumn<QString>("launcher");
    QTest::addColumn<QString>("browser");
    QTest::addColumn<int>("hidden");
    QTest::addColumn<QByteArray>("argument");
    QTest::addColumn<QString>("unit");
    QTest::addColumn<QByteArray>("nameSpace");
    const QByteArray plain = "/opt/browser.asar", zygote = "--type=zygote", host = "mnt:[1]";
    const auto electron = u"/fixture/electron"_s, other = u"/fixture/browser"_s;
    const auto a = u"/fixture/a/client"_s, b = u"/fixture/b/client"_s, made = u"app-browser-1a2b3c4d.scope"_s;
    QTest::newRow("other-program") << electron << other << 0 << plain << made << host;
    QTest::newRow("other-program-type") << electron << other << 0 << zygote << made << host;
    // Hidden programs can only be compared by their short names.
    QTest::newRow("launcher-hides") << a << b << 100 << plain << made << host;
    QTest::newRow("launcher-hides-type") << electron << other << 100 << zygote << made << host;
    QTest::newRow("app-hides") << a << b << 101 << plain << made << host;
    QTest::newRow("app-hides-type") << electron << other << 101 << zygote << made << host;
    // Only a main process hides on its own, never just the helper.
    QTest::newRow("app-hides-same-name") << a << b << 101 << zygote << made << host;
    // Two apps can share one Electron.
    QTest::newRow("same-program") << electron << electron << 0 << plain << made << host;
    QTest::newRow("same-program-hidden") << electron << electron << 101 << plain << made << host;
    // Anything can have such an option or such a text in a file name.
    QTest::newRow("other-kind") << electron << electron << 0 << "--type=viewer"_ba << made << host;
    QTest::newRow("in-file-name") << electron << electron << 0 << "/srv/report --type=zygote"_ba << made << host;
    QTest::newRow("longer-kind") << electron << electron << 0 << "--type=zygote.pdf"_ba << made << host;
    QTest::newRow("later-option") << electron << electron << 0 << "--new-window\0--type=zygote"_ba << made << host;
    QTest::newRow("after-file") << electron << electron << 0 << "/srv/app.asar\0--type=zygote"_ba << made << host;
    // In one string, a file can look like a part of the program's path.
    QTest::newRow("joined-file") << electron << electron << 0 << " /srv/report --type=zygote"_ba << made << host;
    QTest::newRow("joined-file-hidden") << electron << electron << -1 << " /srv/report --type=zygote"_ba << made << host;
    QTest::newRow("joined-empty") << electron << electron << 0 << "  --type=zygote"_ba << made << host;
    // A helper never gets a unit of its own.
    QTest::newRow("own-unit") << electron << electron << 0 << zygote << u"app-browser-101.scope"_s << host;
    // The same path in a container is another program.
    QTest::newRow("other-mount") << electron << electron << 0 << zygote << made << "mnt:[2]"_ba;
}

void SystemDataTest::unitMadeForChild()
{
    QFETCH(QString, launcher);
    QFETCH(QString, browser);
    QFETCH(int, hidden);
    QFETCH(QByteArray, argument);
    QFETCH(QString, unit);
    QFETCH(QByteArray, nameSpace);
    Fixture f;
    f.mount(u"self"_s);
    f.desktop(u"browser"_s, "Browser", "Exec=/fixture/start-browser\n");
    const auto prefix = u"/user.slice/user-%1.slice/user@%1.service/app.slice/"_s.arg(f.paths.uid);
    const auto moved = u"app-org.chromium.Chromium-100.scope"_s;
    f.cgroup(moved, "100\n");
    f.cgroup(unit, "101\n102\n");
    const auto add = [&](int pid, int parent, const QString &exe, const QByteArray &argument) {
        f.appProcess(pid, parent, exe, pid == 100 ? "mnt:[1]" : nameSpace.constData());
        const auto root = u"proc/%1/"_s.arg(pid);
        f.file(root + u"cgroup"_s, "0::" + (prefix + (pid == 100 ? moved : unit)).toUtf8() + '\n');
        f.file(root + u"comm"_s, QFileInfo(exe).fileName().toUtf8() + '\n');
        f.file(root + u"cmdline"_s, exe.toUtf8() + (argument.startsWith(' ') ? ""_ba : "\0"_ba) + argument + '\0');
        if (pid == hidden || hidden < 0) // All of them.
            f.file(root + u"locked"_s, {});
    };
    add(100, 1, launcher, "/opt/launcher.asar");
    add(101, 100, browser, argument);
    add(102, 101, browser, "--type=zygote");
    MemoryCollector collector(f.paths);
    const auto apps = collector.read(u"System"_s).apps;
    const auto row = std::ranges::find(apps, u"browser"_s, &AppMemory::id);
    QVERIFY(row != apps.end());
    const QSet<QString> own{u"101"_s, u"102"_s};
    QCOMPARE(row->pids, own);
    auto asked = row->scopes;
    asked.insert(u"100"_s, prefix + moved);
    QCOMPARE(collector.scopedControlPids(row->id, asked).value(), own);
}

// Started from a terminal, a helper stays in the terminal's unit but belongs to
// its own app. So does its main process, even if that one hides its program.
void SystemDataTest::helperOfOtherApp()
{
    Fixture f;
    f.mount(u"self"_s);
    f.desktop(u"terminal"_s, "Terminal", "Exec=/fixture/terminal\n");
    f.desktop(u"vault"_s, "Vault", "Exec=/fixture/vault\n");
    const auto prefix = u"/user.slice/user-%1.slice/user@%1.service/app.slice/"_s.arg(f.paths.uid);
    const auto moved = u"app-org.chromium.Chromium-100.scope"_s, unit = u"app-terminal@1.service"_s;
    f.cgroup(unit, "90\n101\n");
    f.cgroup(moved, "100\n");
    const auto add = [&](int pid, int parent, const QString &exe, const QString &in, const QByteArray &argument) {
        f.appProcess(pid, parent, exe);
        const auto root = u"proc/%1/"_s.arg(pid);
        f.file(root + u"cgroup"_s, "0::" + (prefix + in).toUtf8() + '\n');
        f.file(root + u"comm"_s, QFileInfo(exe).fileName().toUtf8() + '\n');
        f.file(root + u"cmdline"_s, exe.toUtf8() + '\0' + argument + '\0');
    };
    add(90, 1, u"/fixture/terminal"_s, unit, "--window");
    add(100, 90, u"/fixture/vault"_s, moved, "--unlock");
    f.file(u"proc/100/locked"_s, {});
    add(101, 100, u"/fixture/vault"_s, unit, "--type=zygote");
    MemoryCollector collector(f.paths);
    const auto apps = collector.read(u"System"_s).apps;
    const auto row = [&](const QString &id) { return std::ranges::find(apps, id, &AppMemory::id); };
    const auto terminal = row(u"terminal"_s), vault = row(u"vault"_s);
    QVERIFY(terminal != apps.end() && vault != apps.end());
    const QSet<QString> shell{u"90"_s}, own{u"100"_s, u"101"_s};
    QCOMPARE(terminal->pids, shell);
    QCOMPARE(vault->pids, own);
    QCOMPARE(collector.scopedControlPids(vault->id, vault->scopes).value(), own);
    auto asked = terminal->scopes;
    asked.insert(u"100"_s, prefix + moved);
    QCOMPARE(collector.scopedControlPids(terminal->id, asked).value(), shell);
}

void SystemDataTest::helperBeforeExec_data()
{
    QTest::addColumn<QByteArray>("command");
    QTest::newRow("zygote") << "/fixture/electron\0--type=zygote\0--no-zygote-sandbox\0"_ba;
    QTest::newRow("gpu") << "/fixture/electron\0--type=gpu-process\0"_ba;
    QTest::newRow("renderer") << "/proc/self/exe --type=renderer\0"_ba;
    QTest::newRow("utility") << "/proc/self/exe --type=utility --lang=en\0\0\0"_ba;
    QTest::newRow("space-in-path") << "@/my app/electron --type=utility\0\0"_ba;
}

// A helper is a copy of its main process until it runs its own command. For a
// hidden app nothing else changes then, so the first look must not stick.
void SystemDataTest::helperBeforeExec()
{
    QFETCH(QByteArray, command);
    Fixture f;
    f.mount(u"self"_s);
    f.desktop(u"vault"_s, "Vault", "DBusActivatable=true\n");
    const auto prefix = u"/user.slice/user-%1.slice/user@%1.service/app.slice/"_s.arg(f.paths.uid);
    const auto moved = u"app-org.chromium.Chromium-100.scope"_s, unit = u"app-vault@1.service"_s;
    f.cgroup(moved, "100\n");
    f.cgroup(unit, "101\n");
    for (const auto &[pid, parent] : {std::pair{100, 1}, {101, 100}}) {
        const auto root = u"proc/%1/"_s.arg(pid);
        f.appProcess(pid, parent, u"/fixture/electron"_s);
        f.file(root + u"cgroup"_s, "0::" + (prefix + (pid == 101 ? unit : moved)).toUtf8() + '\n');
        f.file(root + u"comm"_s, "electron\n");
        f.file(root + u"cmdline"_s, "/fixture/electron\0/opt/app.asar\0"_ba);
        f.file(root + u"locked"_s, {});
    }
    MemoryCollector collector(f.paths);
    const auto pids = [&] {
        const auto apps = collector.read(u"System"_s).apps;
        const auto row = std::ranges::find(apps, u"vault"_s, &AppMemory::id);
        return row == apps.end() ? QSet<QString>{} : row->pids;
    };
    QCOMPARE(pids(), QSet<QString>{u"101"_s});
    f.file(u"my app/electron"_s, "binary");
    f.file(u"proc/101/cmdline"_s, command.startsWith('@') ? f.dir.path().toUtf8() + command.sliced(1) : command);
    const QSet<QString> both{u"100"_s, u"101"_s};
    QCOMPARE(pids(), both);
    // What it says now counts, not what it said once.
    f.file(u"proc/101/cmdline"_s, "/fixture/electron\0/opt/other.asar\0"_ba);
    QCOMPARE(pids(), QSet<QString>{u"101"_s});
}

void SystemDataTest::joinedCommandOfOtherApp_data()
{
    QTest::addColumn<QByteArray>("arguments");
    QTest::addColumn<QString>("place");
    for (const auto &[tag, place] : {std::pair{"dash", u"opt/App - Pro"_s}, {"space-and-dash", u"opt/My App - Pro"_s}, {"spaces", u"opt/a  b"_s}}) {
        QTest::addRow("%s", tag) << QByteArray() << place;
        QTest::addRow("%s-options", tag) << " --type=utility --flag\0"_ba << place;
        QTest::addRow("%s-file", tag) << " /srv/data"_ba << place;
    }
    const auto space = u"opt/rival app"_s;
    QTest::newRow("options") << " --type=utility --profile=/srv/data"_ba << space;
    // The space that a longer command had stays behind as zeros.
    QTest::newRow("padded") << " --type=utility --profile=/srv/data\0"_ba << space;
    QTest::newRow("padded-more") << " --type=utility --profile=/srv/data"_ba + QByteArray(16, '\0') << space;
    QTest::newRow("file") << " /srv/data"_ba << space;
    QTest::newRow("file-and-option") << " /srv/data --verbose"_ba << space;
    QTest::newRow("nothing") << "\0\0"_ba << space;
}

// A hidden helper of another app can have its whole command in one string. The
// program in it still has to keep it out of an action.
void SystemDataTest::joinedCommandOfOtherApp()
{
    QFETCH(QByteArray, arguments);
    QFETCH(QString, place);
    Fixture f;
    f.mount(u"self"_s);
    f.file(place + u"/worker"_s, "binary");
    const auto folder = QFileInfo(f.dir.filePath(place)).canonicalFilePath();
    f.desktop(u"vault"_s, "Vault", "Exec=/fixture/vault\n");
    f.desktop(u"rival"_s, "Rival", "Exec=\"" + folder.toUtf8() + "/worker\"\n");
    const auto prefix = u"/user.slice/user-%1.slice/user@%1.service/app.slice/"_s.arg(f.paths.uid);
    const auto unit = u"app-vault@1.service"_s;
    f.cgroup(unit, "100\n101\n102\n");
    const auto add = [&](int pid, int parent, const QString &exe, const QByteArray &command, bool hidden) {
        const auto root = u"proc/%1/"_s.arg(pid);
        f.appProcess(pid, parent, exe);
        f.file(root + u"cgroup"_s, "0::" + (prefix + unit).toUtf8() + '\n');
        f.file(root + u"comm"_s, pid == 100 ? "vault\n" : "utility\n"); // A thread's name says nothing.
        f.file(root + u"cmdline"_s, command + '\0');
        if (hidden)
            f.file(root + u"locked"_s, {});
    };
    add(100, 1, u"/fixture/vault"_s, "/fixture/vault", false);
    add(101, 100, folder + u"/worker"_s, folder.toUtf8() + "/worker" + arguments, true);
    // Its own helper can name anything in its options.
    add(102, 100, u"/fixture/vault"_s, "/fixture/vault --type=utility --log=/srv/worker", true);
    MemoryCollector collector(f.paths);
    const auto apps = collector.read(u"System"_s).apps;
    const auto vault = std::ranges::find(apps, u"vault"_s, &AppMemory::id);
    QVERIFY(vault != apps.end());
    const QSet<QString> expected{u"100"_s, u"102"_s};
    QCOMPARE(collector.scopedControlPids(vault->id, vault->scopes).value(), expected);
}

void SystemDataTest::sharedProgram_data()
{
    QTest::addColumn<QByteArray>("exec");
    QTest::addColumn<bool>("moved");
    QTest::addColumn<bool>("hidden");
    const QByteArray profile = "/fixture/browser --profile=/srv/mail", webApp = "/fixture/browser --app-id=mail";
    QTest::newRow("profile") << profile << false << false;
    QTest::newRow("profile-hidden") << profile << false << true;
    QTest::newRow("web-app") << webApp << false << false;
    // Chromium's main process leaves the unit.
    QTest::newRow("moved") << profile << true << false;
    QTest::newRow("moved-hidden") << profile << true << true;
}

// An entry for a profile runs the same program as the browser's own one. It
// identifies nothing elsewhere, but in its own unit the program is its own.
void SystemDataTest::sharedProgram()
{
    QFETCH(QByteArray, exec);
    QFETCH(bool, moved);
    QFETCH(bool, hidden);
    Fixture f;
    f.mount(u"self"_s);
    f.desktop(u"browser"_s, "Browser", "Exec=/fixture/browser %U\n");
    f.desktop(u"mail"_s, "Mail", "Exec=" + exec + "\n");
    f.desktop(u"rival"_s, "Rival", "Exec=/fixture/rival\n");
    const auto prefix = u"/user.slice/user-%1.slice/user@%1.service/app.slice/"_s.arg(f.paths.uid);
    const auto unit = u"app-mail@1.service"_s, other = u"app-browser@1.service"_s;
    const auto main = moved ? u"app-org.chromium.Chromium-100.scope"_s : unit;
    QHash<QString, QByteArray> members;
    const auto add = [&](int pid, int parent, const QString &exe, const QString &in, const QByteArray &argument) {
        const auto root = u"proc/%1/"_s.arg(pid);
        f.appProcess(pid, parent, exe);
        f.file(root + u"cgroup"_s, "0::" + (prefix + in).toUtf8() + '\n');
        f.file(root + u"comm"_s, QFileInfo(exe).fileName().toUtf8() + '\n');
        f.file(root + u"cmdline"_s, exe.toUtf8() + '\0' + argument + '\0');
        if (hidden && (pid == 100 || pid == 101))
            f.file(root + u"locked"_s, {});
        members[in] += QByteArray::number(pid) + '\n';
        f.cgroup(in, members[in]);
    };
    const auto browser = u"/fixture/browser"_s;
    add(100, 1, browser, main, "--profile=/srv/mail");
    add(101, 100, browser, unit, "--type=zygote");
    add(102, 100, browser, main, "--type=utility");
    add(103, 102, u"/fixture/worker"_s, main, "--work");
    add(104, 103, u"/fixture/rival"_s, main, "--rival");
    add(200, 1, browser, other, "--new-window");
    add(201, 200, browser, other, "--type=zygote");
    // One in a scope of its own is a browser of its own, whoever started it.
    const auto separate = u"app-org.chromium.Chromium-300.scope"_s;
    add(300, 103, browser, separate, "--new-window");
    MemoryCollector collector(f.paths);
    const auto apps = collector.read(u"System"_s).apps;
    const std::array<std::pair<QString, QSet<QString>>, 3> expected{{
        {u"mail"_s, {u"100"_s, u"101"_s, u"102"_s, u"103"_s}}, {u"browser"_s, {u"200"_s, u"201"_s, u"300"_s}}, {u"rival"_s, {u"104"_s}}}};
    for (const auto &[id, pids] : expected) {
        const auto row = std::ranges::find(apps, id, &AppMemory::id);
        QVERIFY2(row != apps.end(), qPrintable(id));
        QCOMPARE(row->pids, pids);
        auto asked = row->scopes;
        asked.insert(u"300"_s, prefix + separate);
        QCOMPARE(collector.scopedControlPids(id, asked).value(), pids);
    }
    if (!hidden)
        f.verifyProcessOwners(apps);
}

// That holds only for programs that identify another app. A runtime that a
// browser starts belongs to the browser, even in the unit of a script.
void SystemDataTest::runtimeBelowOtherApp()
{
    Fixture f;
    f.mount(u"self"_s);
    f.desktop(u"tool"_s, "Tool", "Exec=/fixture/python3 /opt/tool.py\n");
    f.desktop(u"browser"_s, "Browser", "Exec=/fixture/browser %U\n");
    f.cgroup(u"app-tool@1.service"_s, "10\n11\n12\n");
    f.appProcess(10, 1, u"/fixture/python3"_s);
    f.appProcess(11, 10, u"/fixture/browser"_s);
    f.appProcess(12, 11, u"/fixture/python3"_s);
    for (const int pid : {10, 11, 12})
        f.file(u"proc/%1/cgroup"_s.arg(pid), "0::/user.slice/user-%1.slice/user@%1.service/app.slice/app-tool@1.service\n"_ba
                   .replace("%1", QByteArray::number(f.paths.uid)));
    MemoryCollector collector(f.paths);
    const auto apps = collector.read(u"System"_s).apps;
    const auto browser = std::ranges::find(apps, u"browser"_s, &AppMemory::id);
    QVERIFY(browser != apps.end());
    const QSet<QString> expected{u"11"_s, u"12"_s};
    QCOMPARE(browser->pids, expected);
    QCOMPARE(collector.scopedControlPids(browser->id, browser->scopes).value(), expected);
}

void SystemDataTest::startScripts_data()
{
    QTest::addColumn<QString>("place");
    QTest::addColumn<QByteArray>("script");
    QTest::addColumn<bool>("own");
    // @ is the fixture's folder.
    QTest::newRow("path") << u"bin/mail"_s << "exec @/lib/browser \"$@\"\n"_ba << true;
    QTest::newRow("quoted-with-options") << u"bin/mail"_s << "  exec \"@/lib/browser\" --class=Mail \"$@\" # start\n"_ba << true;
    QTest::newRow("own-folder") << u"lib/start"_s << "HERE=\"$(dirname \"$0\")\"\nexec < /dev/null\nexec -a \"$0\" \"$HERE/browser\" \"$@\"\n"_ba << true;
    QTest::newRow("own-folder-braces") << u"lib/start"_s << "if x; then\n  exec \"${dir}/missing\"\nfi\nexec \"${dir}/browser\" \"$@\"\n"_ba << true;
    QTest::newRow("name") << u"bin/mail"_s << "exec browser-link --class=Mail\n"_ba << true;
    QTest::newRow("through-another") << u"bin/mail"_s << "exec @/bin/second \"$@\"\n"_ba << true;
    QTest::newRow("loop") << u"bin/mail"_s << "exec @/bin/mail\n"_ba << false;
    QTest::newRow("comment") << u"bin/mail"_s << "# exec @/lib/browser\nrun\n"_ba << false;
    QTest::newRow("unknown") << u"bin/mail"_s << "exec $BROWSER \"$@\"\n"_ba << false;
}

// Many entries start a script that only starts the real program. In its own
// unit the program belongs to the entry, even if it alone names another app.
void SystemDataTest::startScripts()
{
    QFETCH(QString, place);
    QFETCH(QByteArray, script);
    QFETCH(bool, own);
    for (const bool hidden : {false, true}) {
        Fixture f;
        f.mount(u"self"_s);
        const auto root = QFileInfo(f.dir.path()).canonicalFilePath();
        const auto program = [&](const QString &name, const QByteArray &content) {
            f.file(name, content);
            QVERIFY(QFile::setPermissions(f.dir.filePath(name), QFileDevice::ReadOwner | QFileDevice::ExeOwner));
        };
        program(u"lib/browser"_s, "\x7f" "ELF");
        program(u"bin/second"_s, "#!/bin/sh\nexec " + root.toUtf8() + "/lib/browser \"$@\"\n");
        QVERIFY(QFile::link(root + u"/lib/browser"_s, root + u"/bin/browser-link"_s));
        program(place, "#!/bin/sh\n" + QByteArray(script).replace('@' + "/"_ba, root.toUtf8() + '/'));
        const auto before = qgetenv("PATH");
        const auto restore = qScopeGuard([&] { qputenv("PATH", before); });
        qputenv("PATH", (root + u"/bin"_s).toUtf8());
        f.desktop(u"browser"_s, "Browser", "Exec=" + root.toUtf8() + "/lib/browser %U\n");
        f.desktop(u"mail"_s, "Mail", "Exec=" + (root + u'/' + place).toUtf8() + " --class=Mail %U\n");
        const auto prefix = u"/user.slice/user-%1.slice/user@%1.service/app.slice/"_s.arg(f.paths.uid);
        const auto unit = u"app-mail@1.service"_s;
        f.cgroup(unit, "10\n11\n");
        for (const auto &[pid, parent] : {std::pair{10, 1}, {11, 10}}) {
            const auto process = u"proc/%1/"_s.arg(pid);
            f.appProcess(pid, parent, root + u"/lib/browser"_s);
            f.file(process + u"cgroup"_s, "0::" + (prefix + unit).toUtf8() + '\n');
            f.file(process + u"comm"_s, "browser\n");
            f.file(process + u"cmdline"_s, pid == 10 ? root.toUtf8() + "/lib/browser\0--class=Mail\0"_ba : "/proc/self/exe\0--type=utility\0"_ba);
            if (hidden)
                f.file(process + u"locked"_s, {});
        }
        MemoryCollector collector(f.paths);
        const auto apps = collector.read(u"System"_s).apps;
        const auto mail = std::ranges::find(apps, u"mail"_s, &AppMemory::id);
        const QSet<QString> both{u"10"_s, u"11"_s};
        QCOMPARE(mail != apps.end() && mail->pids == both, own || hidden);
        // Hidden ones stay in the unit's row, but only a match makes them targets.
        QCOMPARE(collector.scopedControlPids(u"mail"_s, {{u"10"_s, prefix + unit}, {u"11"_s, prefix + unit}}).value(), own ? both : QSet<QString>{});
    }
}

void SystemDataTest::severalEntries_data()
{
    QTest::addColumn<QByteArrayList>("options");
    QTest::addColumn<QString>("owner");
    using L = QByteArrayList;
    QTest::newRow("one") << L{"%U"} << u"app0"_s;
    QTest::newRow("one-with-option") << L{"-b %U"} << u"app0"_s;
    QTest::newRow("one-runs-other") << L{"-e/usr/bin/htop"} << u"terminal"_s;
    // The plain one is the program's own.
    QTest::newRow("plain-and-profile") << L{"%U", "--profile-directory=Work"} << u"app0"_s;
    QTest::newRow("plain-and-several") << L{"--writer %U", "--calc %U", "\"\" -- @@u %U @@"} << u"app2"_s;
    QTest::newRow("two-plain") << L{"%U", ""} << u"terminal"_s;
    QTest::newRow("no-plain") << L{"--ozone-platform=wayland %U", "--profile-directory=Work"} << u"terminal"_s;
}

void SystemDataTest::severalEntries()
{
    QFETCH(QByteArrayList, options);
    QFETCH(QString, owner);
    Fixture f;
    f.mount(u"self"_s);
    f.desktop(u"terminal"_s, "Terminal", "Exec=/fixture/terminal\n");
    for (int i = 0; i < options.size(); ++i)
        f.desktop(u"app%1"_s.arg(i), "App " + QByteArray::number(i), "Exec=/fixture/program " + options[i] + '\n');
    const auto prefix = u"/user.slice/user-%1.slice/user@%1.service/app.slice/"_s.arg(f.paths.uid);
    f.cgroup(u"app-terminal-10.scope"_s, "10\n11\n");
    const auto last = u"app%1"_s.arg(options.size() - 1), unit = u"app-%1@1.service"_s.arg(last);
    f.cgroup(unit, "20\n");
    f.appProcess(10, 1, u"/fixture/terminal"_s);
    f.appProcess(11, 10, u"/fixture/program"_s);
    f.appProcess(20, 1, u"/fixture/program"_s);
    for (const int pid : {10, 11, 20})
        f.file(u"proc/%1/cgroup"_s.arg(pid), "0::" + (prefix + (pid == 20 ? unit : u"app-terminal-10.scope"_s)).toUtf8() + '\n');
    MemoryCollector collector(f.paths);
    const auto apps = collector.read(u"System"_s).apps;
    const auto ownerOf = [&](const QString &pid) {
        const auto row = std::ranges::find_if(apps, [&](const auto &app) { return app.pids.contains(pid); });
        return row == apps.end() ? QString() : row->id;
    };
    QCOMPARE(ownerOf(u"11"_s), owner);
    QCOMPARE(ownerOf(u"20"_s), last); // In its own unit each one counts.
    const auto terminal = std::ranges::find(apps, u"terminal"_s, &AppMemory::id);
    QVERIFY(terminal != apps.end());
    QCOMPARE(collector.scopedControlPids(u"terminal"_s, {{u"10"_s, prefix + u"app-terminal-10.scope"_s}, {u"11"_s, prefix + u"app-terminal-10.scope"_s}}).value().contains(u"11"_s),
             owner == u"terminal");
}

// A script in a package's own folder also stands for the programs next to it,
// but never for one that has an entry itself.
void SystemDataTest::sameFolder()
{
    Fixture f;
    f.mount(u"self"_s);
    const auto root = QFileInfo(f.dir.path()).canonicalFilePath(), folder = root + u"/usr/lib/suite/"_s;
    f.file(u"usr/lib/suite/start"_s, "#!/bin/sh\nrun\n");
    f.desktop(u"terminal"_s, "Terminal", "Exec=/fixture/terminal\n");
    f.desktop(u"suite"_s, "Suite", "Exec=" + folder.toUtf8() + "start %U\n");
    f.desktop(u"writer"_s, "Writer", "Exec=" + folder.toUtf8() + "start --writer %U\n");
    f.desktop(u"tool"_s, "Tool", "Exec=" + folder.toUtf8() + "tool\n");
    f.desktop(u"twin1"_s, "Twin 1", "Exec=" + folder.toUtf8() + "twin\n");
    f.desktop(u"twin2"_s, "Twin 2", "Exec=" + folder.toUtf8() + "twin\n");
    const auto prefix = u"/user.slice/user-%1.slice/user@%1.service/app.slice/"_s.arg(f.paths.uid);
    QHash<QString, QByteArray> members;
    const auto add = [&](int pid, int parent, const QString &exe, const QString &unit) {
        f.appProcess(pid, parent, exe);
        f.file(u"proc/%1/cgroup"_s.arg(pid), "0::" + (prefix + unit).toUtf8() + '\n');
        members[unit] += QByteArray::number(pid) + '\n';
        f.cgroup(unit, members[unit]);
    };
    const auto writer = u"app-writer@1.service"_s, shell = u"app-terminal-30.scope"_s;
    add(10, 1, folder + u"program"_s, writer);
    add(11, 10, folder + u"tool"_s, writer);
    add(12, 10, u"/fixture/helper"_s, writer);
    add(30, 1, u"/fixture/terminal"_s, shell);
    add(31, 30, folder + u"program"_s, shell);
    add(32, 30, folder + u"twin"_s, shell);
    MemoryCollector collector(f.paths);
    const auto apps = collector.read(u"System"_s).apps;
    const std::array<std::pair<QString, QSet<QString>>, 4> expected{{
        {u"writer"_s, {u"10"_s, u"12"_s}}, {u"tool"_s, {u"11"_s}}, {u"terminal"_s, {u"30"_s, u"32"_s}}, {u"suite"_s, {u"31"_s}}}};
    for (const auto &[id, pids] : expected) {
        const auto row = std::ranges::find(apps, id, &AppMemory::id);
        QVERIFY2(row != apps.end(), qPrintable(id));
        QCOMPARE(row->pids, pids);
        QCOMPARE(collector.scopedControlPids(id, row->scopes).value(), pids);
    }
    f.verifyProcessOwners(apps);
}

void SystemDataTest::terminalTabs_data()
{
    QTest::addColumn<QString>("server");
    QTest::addColumn<QString>("tab");
    QTest::addColumn<QByteArray>("extra"); // For the terminal's entry.
    QTest::addColumn<QStringList>("terminal"); // Its row.
    QTest::addColumn<QStringList>("targets"); // What of it an action may reach.
    QTest::addColumn<bool>("browser"); // Whether the app in the tab has its own row.
    using L = QStringList;
    const auto id = u"0f0e0d0c-1111-2222-3333-444455556666.scope"_s, vte = u"vte-spawn-"_s + id, tmux = u"tmux-spawn-"_s + id;
    const auto unit = u"app-term@1.service"_s, slice = u"app-term.slice/"_s;
    QTest::newRow("same-unit") << unit << unit << ""_ba << L{u"10"_s, u"11"_s} << L{u"10"_s, u"11"_s} << true;
    // GNOME Terminal has a slice with its name for everything.
    QTest::newRow("slice") << slice + u"gnome-terminal-server.service"_s << slice + vte << ""_ba << L{u"10"_s, u"11"_s} << L{u"10"_s, u"11"_s} << true;
    QTest::newRow("slice-instance") << u"app-gnome-term@5.slice/a.service"_s << u"app-gnome-term@5.slice/inner.slice/"_s + vte << ""_ba
                                    << L{u"10"_s, u"11"_s} << L{u"10"_s, u"11"_s} << true;
    QTest::newRow("slice-hidden-entry") << slice + u"a.service"_s << slice + vte << "NoDisplay=true\n"_ba << L{} << L{} << false;
    // In other terminals the tab's unit names nobody. What started it is above,
    // but that isn't enough to end it.
    QTest::newRow("tab") << unit << vte << ""_ba << L{u"10"_s, u"11"_s} << L{u"10"_s} << true;
    QTest::newRow("tab-in-unknown-slice") << unit << u"app-other.slice/"_s + vte << ""_ba << L{u"10"_s, u"11"_s} << L{u"10"_s} << true;
    // A tmux session can move to another terminal. Its server doesn't.
    QTest::newRow("tmux") << unit << tmux << ""_ba << L{u"10"_s} << L{u"10"_s} << true;
    QTest::newRow("tmux-in-slice") << slice + u"a.service"_s << slice + tmux << ""_ba << L{u"10"_s} << L{u"10"_s} << true;
    // Services stay with the system.
    QTest::newRow("dbus") << unit << slice + u"dbus-:1.2-org.example.Helper@0.service"_s << ""_ba << L{u"10"_s} << L{u"10"_s} << false;
    QTest::newRow("dbus-slice") << unit << u"app-dbus\\x2d:1.2\\x2dorg.example.slice/"_s + vte << ""_ba << L{u"10"_s} << L{u"10"_s} << false;
    QTest::newRow("autostart") << unit << slice + u"app-helper@autostart.service"_s << ""_ba << L{u"10"_s} << L{u"10"_s} << false;
    QTest::newRow("other-service") << unit << u"other.service"_s << ""_ba << L{u"10"_s} << L{u"10"_s} << false;
    QTest::newRow("no-uuid") << unit << u"vte-spawn-1.scope"_s << ""_ba << L{u"10"_s} << L{u"10"_s} << false;
}

// Terminals can give every tab a unit of its own. An app started there is still
// that app, and the rest belongs to the terminal.
void SystemDataTest::terminalTabs()
{
    QFETCH(QString, server);
    QFETCH(QString, tab);
    QFETCH(QByteArray, extra);
    QFETCH(QStringList, terminal);
    QFETCH(QStringList, targets);
    QFETCH(bool, browser);
    Fixture f;
    f.mount(u"self"_s);
    f.desktop(u"term"_s, "Terminal", "Exec=/fixture/term\n" + extra);
    f.desktop(u"browser"_s, "Browser", "Exec=/fixture/browser %U\n");
    const auto prefix = u"/user.slice/user-%1.slice/user@%1.service/app.slice/"_s.arg(f.paths.uid);
    QHash<QString, QByteArray> members;
    const auto add = [&](int pid, int parent, const QString &exe, const QString &unit) {
        f.appProcess(pid, parent, exe);
        f.file(u"proc/%1/cgroup"_s.arg(pid), "0::" + (prefix + unit).toUtf8() + '\n');
        members[unit] += QByteArray::number(pid) + '\n';
        f.cgroup(unit, members[unit]);
    };
    // GNOME Terminal's own program isn't the one in its entry.
    add(10, 1, u"/fixture/term-server"_s, server);
    add(11, 10, u"/fixture/bash"_s, tab);
    add(12, 11, u"/fixture/browser"_s, tab);
    add(13, 12, u"/fixture/helper"_s, tab);
    MemoryCollector collector(f.paths);
    const auto apps = collector.read(u"System"_s).apps;
    const auto check = [&](const QString &id, const QStringList &pids, const QStringList &control) {
        const auto row = std::ranges::find(apps, id, &AppMemory::id);
        QCOMPARE(row == apps.end() ? QSet<QString>{} : row->pids, QSet(pids.cbegin(), pids.cend()));
        QHash<QString, QString> every;
        for (const int pid : {10, 11, 12, 13})
            every.insert(QString::number(pid), prefix + (pid == 10 ? server : tab));
        QCOMPARE(collector.scopedControlPids(id, every).value(), QSet(control.cbegin(), control.cend()));
    };
    check(u"term"_s, terminal, targets);
    const auto own = browser ? QStringList{u"12"_s, u"13"_s} : QStringList{};
    check(u"browser"_s, own, own);
    f.verifyProcessOwners(apps);
}

// An entry can change between two reads of one action. What the rows remember
// must follow.
void SystemDataTest::entryChangesDuringAction()
{
    Fixture f;
    f.mount(u"self"_s);
    f.desktop(u"vault"_s, "Vault", "Exec=/fixture/vault\n");
    f.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor\n");
    const auto prefix = u"/user.slice/user-%1.slice/user@%1.service/app.slice/"_s.arg(f.paths.uid);
    const auto unit = u"app-missing-9.scope"_s;
    f.cgroup(unit, "10\n");
    f.appProcess(10, 1, u"/fixture/vault"_s);
    f.file(u"proc/10/cgroup"_s, "0::" + (prefix + unit).toUtf8() + '\n');
    MemoryCollector collector(f.paths);
    const auto owner = [&] {
        for (const auto &app : collector.read(u"System"_s).apps) {
            if (app.pids.contains(u"10"_s))
                return app.id;
        }
        return QString();
    };
    QCOMPARE(owner(), u"vault"_s);
    bool changed = false;
    onReadlink = [&](std::string_view path) {
        if (!path.ends_with("/10/exe") || std::exchange(changed, true))
            return;
        f.desktop(u"vault"_s, "Vault", "Exec=/fixture/elsewhere\n");
        f.desktop(u"editor"_s, "Editor", "Exec=/fixture/vault\n");
    };
    const auto reset = qScopeGuard([] { onReadlink = {}; });
    collector.scopedControlPids(u"vault"_s, {{u"10"_s, prefix + unit}});
    onReadlink = {};
    QVERIFY(changed);
    QCOMPARE(owner(), u"editor"_s);
}

void SystemDataTest::proofLostBetweenSignals_data()
{
    QTest::addColumn<bool>("login");
    QTest::addColumn<int>("number");
    for (const bool login : {false, true}) {
        for (const int number : {SIGTERM, SIGKILL})
            QTest::addRow("%s-%d", login ? "login" : "plasma", number) << login << number;
    }
}

// Ownership is checked once, before the first signal. A process that ends can
// take the proof for its children with it (#545), so a check between two
// signals would leave them running. Here they lose it after any first signal.
void SystemDataTest::proofLostBetweenSignals()
{
    QFETCH(bool, login);
    QFETCH(int, number);
    CommandFixture f;
    if (!login)
        f.paths.sessionScope.clear();
    f.file(u"bin/browser"_s, "binary");
    f.file(u"bin/helper"_s, "binary");
    f.desktop(u"browser"_s, "Browser", "Exec=" + f.bin + "browser %U\n");
    const auto unit = login ? f.session : f.slice + u"app-missing-9.scope"_s;
    f.add(10, f.bin + "browser", f.bin + "browser\0"_ba, false, 1, unit);
    f.add(11, f.bin + "helper", f.bin + "helper\0"_ba, false, 10, unit);
    f.add(12, f.bin + "helper", f.bin + "helper\0"_ba, false, 10, unit);
    const auto apps = std::make_shared<MemoryCollector>(f.paths);
    AppMemory row;
    row.id = u"browser"_s;
    for (const auto &pid : {u"10"_s, u"11"_s, u"12"_s}) {
        QCOMPARE(apps->readProcessOwners().value(pid.toUInt()), row.id);
        row.pids.insert(pid);
        row.scopes.insert(pid, unit);
    }
    int sent = 0;
    const auto targets = f.prepare(row, apps, sent, [&] {
        for (const int child : {11, 12})
            f.stat(child, 1, 0, 10, "helper");
        QVERIFY(!apps->readProcessOwners().contains(11)); // Not its app's any more.
        f.desktop(u"new"_s, "New", "Exec=" + f.bin + "vault --new\n");
    });
    QCOMPARE(endTargetCount(*targets), 3);
    QCOMPARE(signalTargets(*targets, number).ended, 3);
    QCOMPARE(sent, 3);
}

// A script that changes while an action reads can give a program to another app
// without any difference in the entries. Nobody else may miss that.
void SystemDataTest::claimChangesDuringAction()
{
    CommandFixture f;
    const auto other = f.bin + "other.asar";
    f.file(u"bin/other.asar"_s, "data");
    f.file(u"bin/electron39"_s, "binary");
    f.add(20, f.bin + "electron39", f.bin + "electron39\0"_ba + f.bundle + '\0');
    MemoryCollector apps(f.paths);
    listChanged(apps);
    QCOMPARE(apps.readProcessOwners().value(20), u"bundle"_s);
    listChanged(apps);
    QVERIFY(!listChanged(apps));
    apps.scopedControlPids(u"safe"_s, {{u"20"_s, f.session}});
    QVERIFY(!listChanged(apps)); // Nothing has changed.
    bool changed = false;
    onProgramWatch = [&] {
        if (!std::exchange(changed, true))
            f.file(u"bin/run"_s, "#!/bin/sh\nexec electron39 " + other + " \"$@\"\n");
    };
    const auto reset = qScopeGuard([] { onProgramWatch = {}; });
    apps.scopedControlPids(u"safe"_s, {{u"20"_s, f.session}});
    QVERIFY(changed);
    QVERIFY(listChanged(apps));
    QVERIFY(apps.readProcessOwners().value(20).isEmpty());
}

namespace
{
// Mail starts Browser's program through a script. Only the script and the entry
// say that process 10 is Mail's.
struct DriveFixture : CommandFixture {
    const QByteArray root = QFile::encodeName(dir.path());
    const QString unit = slice + u"app-mail@1.service"_s;
    const QHash<QString, QString> scopes{{u"10"_s, unit}};
    const QByteArray oldPath = qgetenv("PATH");
    explicit DriveFixture(bool login)
    {
        if (!login)
            paths.sessionScope.clear();
        qputenv("PATH", root + "/net/bin:" + root + "/lib");
        file(u"lib/browser"_s, "binary");
        for (const auto &path : {u"lib/browser"_s, u"net/bin/unused"_s, u"lib/tool"_s, u"net/start"_s, u"usr/share/applications/sub/more.desktop"_s, u"net/linked.desktop"_s})
            file(path, path.endsWith(u"desktop") ? "[Desktop Entry]\nType=Application\nName=More\nExec=/none\n"_ba : "binary"_ba);
        file(u"net/start"_s, "#!/bin/sh\nexec " + root + "/lib/browser \"$@\"\n");
        for (const auto *path : {"/lib/browser", "/lib/tool", "/net/start", "/net/bin/unused"})
            ::chmod((root + path).constData(), 0755);
        file(u"etc/shells"_s, "/bin/sh\n/bin/bash\n");
        desktop(u"mail"_s, "Mail", "Exec=" + root + "/net/start %U\n");
        desktop(u"browser"_s, "Browser", "Exec=" + root + "/lib/browser %U\n");
        desktop(u"tool"_s, "Tool", "Exec=tool\n");
        QFile::link(dir.filePath(u"net/linked.desktop"_s), dir.filePath(u"usr/share/applications/linked.desktop"_s));
        add(10, root + "/lib/browser", root + "/lib/browser\0"_ba, false, 1, unit);
    }
    ~DriveFixture()
    {
        // The thread of a reader that is gone can still be in its last read.
        QVERIFY(About::Detached::finished(5s));
        qputenv("PATH", oldPath);
        fault = {};
        openFolders.clear();
        clockOffset = {};
    }
    void fail(const char *path, Fault::Kind kind = Fault::Any, int error = EIO) { fault = {root + path, error, kind}; }
};
}

void SystemDataTest::driveErrors_data()
{
    QTest::addColumn<QByteArray>("path");
    QTest::addColumn<int>("kind");
    QTest::addColumn<int>("error");
    QTest::addColumn<bool>("login");
    QTest::addColumn<bool>("warm");
    const std::tuple<const char *, const char *, Fault::Kind> cases[]{
        {"script", "/net/start", Fault::Any}, {"script-open", "/net/start", Fault::Open}, {"script-read", "/net/start", Fault::Read},
        {"entry", "/usr/share/applications/mail.desktop", Fault::Any}, {"entry-open", "/usr/share/applications/mail.desktop", Fault::Open},
        {"entry-read", "/usr/share/applications/mail.desktop", Fault::Read}, {"folder", "/usr/share/applications", Fault::Any},
        {"folder-open", "/usr/share/applications", Fault::Open}, {"folder-read", "/usr/share/applications", Fault::Read},
        {"below-open", "/usr/share/applications/sub", Fault::Open}, {"link", "/usr/share/applications/linked.desktop", Fault::Any},
        {"program", "/lib/browser", Fault::Any}, {"path", "/net/bin", Fault::Any}, {"path-program", "/lib/tool", Fault::Any},
        {"shells", "/etc/shells", Fault::Open}, {"shells-read", "/etc/shells", Fault::Read}, {"drive", "/net", Fault::Any}};
    for (const auto &[name, path, kind] : cases) {
        for (const int error : {EIO, ENOTCONN, ESTALE, ENXIO, ENODEV}) {
            for (const bool login : {false, true}) {
                for (const bool warm : {false, true})
                    QTest::addRow("%s-%d-%s-%s", name, error, login ? "login" : "plasma", warm ? "warm" : "cold")
                        << QByteArray(path) << int(kind) << error << login << warm;
            }
        }
    }
}

// An error is never the same as a missing file (#714, #715). No app may get the
// process of another one, and nothing may be ended.
void SystemDataTest::driveErrors()
{
    QFETCH(QByteArray, path);
    QFETCH(int, kind);
    QFETCH(int, error);
    QFETCH(bool, login);
    QFETCH(bool, warm);
    DriveFixture f(login);
    const auto apps = std::make_shared<MemoryCollector>(f.paths);
    if (warm) {
        QCOMPARE(apps->readProcessOwners().value(10), u"mail"_s);
        QCOMPARE(apps->appInfo(), AppInfo());
        QVERIFY(apps->ticket());
    }
    f.fail(path, Fault::Kind(kind), error);
    for (const auto &app : {u"browser"_s, u"mail"_s, u"tool"_s, u"steam"_s})
        QVERIFY2(!apps->scopedControlPids(app, f.scopes), qPrintable(app));
    QVERIFY(fault.met > 0);
    QVERIFY(!apps->ticket());
    QVERIFY(apps->unreadableFile().startsWith(QFile::decodeName(f.root + path)));
    QVERIFY(!apps->windowNames(u"mail"_s));
    // The pages keep the last complete list, or have nothing at all.
    QCOMPARE(apps->readProcessOwners().value(10), warm ? u"mail"_s : QString());
    QCOMPARE(apps->appInfo().state, warm ? AppInfo::Old : AppInfo::Missing);
    QVERIFY(!apps->appInfo().file.isEmpty());
    f.file(u"proc/meminfo"_s, "MemTotal: 1000 kB\nMemAvailable: 500 kB\n");
    const auto page = apps->read(u"System"_s);
    QCOMPARE(page.appsKnown, warm);
    QCOMPARE(page.total, 1000);
    QVERIFY(std::ranges::none_of(page.apps, [&](const AppMemory &app) { return app.id == u"browser" && app.pids.contains(u"10"_s); }));
    QVERIFY(!apps->ticket());
    AppMemory row;
    row.id = u"browser"_s;
    row.pids.insert(u"10"_s);
    row.scopes = f.scopes;
    int sent = 0;
    const auto targets = f.prepare(row, apps, sent);
    QCOMPARE(endTargetCount(*targets), 0);
    QVERIFY(!targetsAvailable(*targets));
    // The drive is back, and no file has another stamp. The next action sees it.
    fault = {};
    QVERIFY(apps->scopedControlPids(u"browser"_s, f.scopes).value().isEmpty());
    QVERIFY(apps->scopedControlPids(u"mail"_s, f.scopes).value().contains(u"10"_s));
    QVERIFY(apps->ticket());
    QCOMPARE(apps->readProcessOwners().value(10), u"mail"_s);
    QCOMPARE(apps->appInfo(), AppInfo());
    QVERIFY(apps->read(u"System"_s).appsKnown);
}

void SystemDataTest::driveMissing_data()
{
    QTest::addColumn<QByteArray>("path");
    QTest::addColumn<int>("error");
    for (const auto *path : {"/net/start", "/net/bin", "/usr/share/applications/sub", "/usr/share/applications/linked.desktop", "/etc/shells"}) {
        for (const int error : {ENOENT, ENOTDIR, ELOOP, ENAMETOOLONG, EACCES, EPERM})
            QTest::addRow("%s-%d", path, error) << QByteArray(path) << error;
    }
}

// These happen on healthy computers and must not block anything (#717).
void SystemDataTest::driveMissing()
{
    QFETCH(QByteArray, path);
    QFETCH(int, error);
    DriveFixture f(false);
    f.fail(path, Fault::Any, error);
    MemoryCollector apps(f.paths);
    QVERIFY(!apps.readProcessOwners().isEmpty());
    QCOMPARE(apps.appInfo(), AppInfo());
    QVERIFY(apps.scopedControlPids(u"browser"_s, f.scopes));
    QVERIFY(apps.ticket());
}

// Nobody tells that a drive is back. The pages look again after a while.
void SystemDataTest::driveRetry()
{
    for (const bool warm : {false, true}) {
        DriveFixture f(false);
        MemoryCollector apps(f.paths);
        if (warm) {
            listChanged(apps);
            QCOMPARE(apps.readProcessOwners().value(10), u"mail"_s);
            QVERIFY(!listChanged(apps));
        }
        f.fail("/net/start", Fault::Open);
        f.desktop(u"new"_s, "New", "Exec=/none\n"); // So that the script is read again.
        ::utimensat(AT_FDCWD, (f.root + "/net/start").constData(), nullptr, 0);
        for (int i = 0; i < 3; ++i) {
            QCOMPARE(listChanged(apps), !warm); // Without names it has to ask each time.
            apps.readProcessOwners();
        }
        QCOMPARE(apps.readProcessOwners().value(10), warm ? u"mail"_s : QString());
        QCOMPARE(apps.appInfo().state, warm ? AppInfo::Old : AppInfo::Missing);
        fault.met = 0;
        clockOffset += std::chrono::seconds(29);
        apps.readProcessOwners();
        QCOMPARE(fault.met, 0); // Not at every update.
        clockOffset += std::chrono::seconds(2);
        apps.readProcessOwners();
        QVERIFY(fault.met > 0);
        fault = {};
        apps.readProcessOwners();
        QCOMPARE(apps.appInfo().state, warm ? AppInfo::Old : AppInfo::Missing);
        clockOffset += std::chrono::seconds(31);
        QVERIFY(listChanged(apps)); // Processes notices it without any other change.
        QCOMPARE(apps.readProcessOwners().value(10), u"mail"_s);
        QCOMPARE(apps.appInfo(), AppInfo());
        QVERIFY(apps.ticket());
        QVERIFY(!listChanged(apps));
    }
}

void SystemDataTest::driveProcess_data()
{
    QTest::addColumn<QByteArray>("kind");
    for (const auto *kind : {"hidden", "joined", "helper", "rivals", "root"})
        QTest::newRow(kind) << QByteArray(kind);
}

// The path that a process names is on the drive, and every entry is local. The
// error of one process can change the app of its parent (#719).
void SystemDataTest::driveProcess()
{
    QFETCH(QByteArray, kind);
    const bool root = kind == "root";
    DriveFixture f(root);
    const auto moved = f.slice + u"app-org.chromium.Chromium-20.scope"_s;
    QString app = u"terminal"_s, expected, pid = u"21"_s, scope = f.unit;
    f.desktop(u"terminal"_s, "Terminal", "Exec=" + f.root + "/lib/terminal\n");
    f.file(u"lib/terminal"_s, "binary");
    f.file(u"net/my tool"_s, "binary");
    f.file(u"net/launch"_s, "binary");
    if (kind == "hidden" || kind == "joined") {
        // A hidden process in Terminal's unit. Only its path says that it's Tool.
        scope = f.slice + u"app-terminal@1.service"_s;
        f.add(20, f.root + "/lib/terminal", f.root + "/lib/terminal\0"_ba, false, 1, scope);
        QVERIFY(QFile::remove(f.dir.filePath(u"net/launch"_s)) && QFile::remove(f.dir.filePath(u"net/my tool"_s)));
        QVERIFY(QFile::link(f.dir.filePath(u"lib/tool"_s), f.dir.filePath(u"net/launch"_s)));
        QVERIFY(QFile::link(f.dir.filePath(u"lib/tool"_s), f.dir.filePath(u"net/my tool"_s)));
        f.add(21, "/x/launch", f.root + (kind == "joined" ? "/net/my tool --flag\0"_ba : "/net/launch\0--flag\0"_ba), true, 20, scope);
    } else if (root) {
        // In a login scope a script belongs to its entry only with our own root.
        app = u"terminal"_s;
        expected = u"script"_s;
        scope = f.session;
        f.add(20, f.root + "/lib/terminal", f.root + "/lib/terminal\0"_ba, false, 1, scope);
        f.file(u"bin/tool"_s, "#!/bin/sh\n");
        f.file(u"bin/sh"_s, "shell");
        f.add(21, f.bin + "sh", "sh\0"_ba + f.bin + "tool" + '\0', false, 20, scope);
        QVERIFY(QFile::link(u"/"_s, f.dir.filePath(u"proc/21/root"_s)));
    } else {
        // The main process moved. Its helper's command says where it was started.
        app = expected = u"mail"_s;
        pid = u"20"_s;
        scope = moved;
        const auto helper = f.root + "/net/my tool --type=zygote\0"_ba;
        f.add(20, f.root + "/net/my tool", f.root + "/net/my tool\0"_ba, false, 1, moved);
        f.desktop(u"mail"_s, "Mail", "Exec=" + f.root + "/net/start %U\n");
        f.file(u"net/start"_s, "#!/bin/sh\nexec '" + f.root + "/net/my tool'\n");
        f.add(21, f.root + "/net/my tool", helper, false, 20, f.unit);
        if (kind == "rivals")
            f.add(22, f.root + "/net/my tool", helper, false, 20, f.slice + u"app-tool@1.service"_s);
    }
    MemoryCollector apps(f.paths);
    const QHash<QString, QString> scopes{{pid, scope}};
    const auto owner = apps.readProcessOwners().value(pid.toUInt());
    const auto allowed = apps.scopedControlPids(app, scopes).value();
    if (kind == "hidden" || kind == "joined" || root)
        QVERIFY(allowed.isEmpty());
    const auto path = root ? "/proc/21/root"_ba : kind == "hidden" ? "/net/launch"_ba : "/net/my tool"_ba;
    f.fail(path.constData(), Fault::Any, ENOTCONN);
    QVERIFY(!apps.scopedControlPids(app, scopes));
    QVERIFY(fault.met > 0);
    QVERIFY(!apps.ticket());
    MemoryCollector fresh(f.paths);
    QVERIFY(!fresh.scopedControlPids(app, scopes));
    // Whatever an update shows, it's the same as before or nothing.
    const auto shown = apps.readProcessOwners().value(pid.toUInt());
    QVERIFY2(shown == owner || shown.isEmpty(), qPrintable(shown));
    if (apps.appInfo().state == AppInfo::Missing) {
        // The next update is right again, also without an action. Nothing of
        // the one with the error is remembered.
        QVERIFY(listChanged(apps));
        fault = {};
        listChanged(apps);
        QCOMPARE(apps.readProcessOwners().value(pid.toUInt()), owner);
        QVERIFY(apps.ticket());
    }
    QVERIFY(!root || shown.isEmpty());
    fault = {};
    QCOMPARE(apps.scopedControlPids(app, scopes).value(), allowed);
    QCOMPARE(apps.readProcessOwners().value(pid.toUInt()), owner);
    if (!expected.isEmpty() && kind != "rivals" && kind != "helper")
        QCOMPARE(owner, expected);
    QCOMPARE(apps.appInfo(), AppInfo());
}

// The check builds the rows only when it needs them, after some processes have
// already been approved. An error there counts, too.
void SystemDataTest::driveDuringCheck()
{
    DriveFixture f(false);
    const auto other = f.slice + u"app-missing-9.scope"_s;
    f.add(30, f.root + "/lib/tool", f.root + "/lib/tool\0"_ba, false, 1, other);
    MemoryCollector apps(f.paths);
    auto scopes = f.scopes;
    scopes.insert(u"30"_s, other);
    QVERIFY(apps.scopedControlPids(u"tool"_s, scopes).value().contains(u"30"_s));
    const auto reset = qScopeGuard([] { onReadlink = {}; });
    onReadlink = [&](std::string_view path) {
        if (!path.ends_with("/30/exe") || fault.error)
            return;
        f.fail("/net/start", Fault::Open);
        f.desktop(u"late"_s, "Late", "Exec=" + f.root + "/net/start --late\n"); // A new entry is read by the rows.
    };
    QVERIFY(!apps.scopedControlPids(u"tool"_s, scopes));
    QVERIFY(fault.met > 0);
    QVERIFY(!apps.ticket());
}

// Only something certain may weaken the warning of End Process.
void SystemDataTest::driveWarning()
{
    DriveFixture f(true);
    f.add(40, f.root + "/lib/tool", f.root + "/lib/tool\0"_ba);
    MemoryCollector apps(f.paths);
    QCOMPARE(apps.ordinarySessionApp(40), true);
    for (const auto *path : {"/net/start", "/usr/share/applications", "/usr/share/applications/browser.desktop"}) {
        f.fail(path, Fault::Open);
        QVERIFY2(!apps.ordinarySessionApp(40).has_value(), path);
        fault = {};
        QCOMPARE(apps.ordinarySessionApp(40), true);
    }
    // Also with an error about another process.
    f.file(u"bin/sh"_s, "shell");
    f.file(u"bin/tool"_s, "#!/bin/sh\n");
    f.add(41, f.bin + "sh", "sh\0"_ba + f.bin + "tool" + '\0');
    QVERIFY(QFile::link(u"/"_s, f.dir.filePath(u"proc/41/root"_s)));
    QCOMPARE(apps.ordinarySessionApp(40), true);
    f.fail("/proc/41/root", Fault::Any, ENOTCONN);
    QVERIFY(!apps.ordinarySessionApp(40).has_value());
}

namespace
{
// On LXQt a script belongs to its entry, not to the app that started it.
void addScript(DriveFixture &f, const QByteArray &program = "sh")
{
    f.add(20, f.bin + "vault", f.bin + "vault\0"_ba);
    f.file(u"bin/sh"_s, "shell");
    if (program == "sh")
        f.file(u"bin/tool"_s, "#!/bin/sh\n");
    f.add(21, f.bin + program, program + '\0' + f.bin + "tool" + '\0', false, 20);
    if (!QFile::link(u"/"_s, f.dir.filePath(u"proc/21/root"_s)))
        qFatal("fixture");
}
AppMemory rowOf(const QString &id, const QString &pid, const QString &scope)
{
    AppMemory row;
    row.id = id;
    row.pids.insert(pid);
    row.scopes.insert(pid, scope);
    return row;
}
}

void SystemDataTest::driveCommands_data()
{
    QTest::addColumn<QByteArray>("path");
    QTest::addColumn<int>("kind");
    QTest::addColumn<QByteArray>("program");
    QTest::newRow("stat") << "/bin/tool"_ba << int(Fault::Stat) << "python3.14"_ba;
    QTest::newRow("any") << "/bin/tool"_ba << int(Fault::Any) << "python3.14"_ba;
    QTest::newRow("folder") << "/bin"_ba << int(Fault::Stat) << "python3.14"_ba;
    QTest::newRow("link") << "/bin/also"_ba << int(Fault::Link) << "python3.14"_ba;
    QTest::newRow("access") << "/lib/named"_ba << int(Fault::Access) << "python3.14"_ba;
    QTest::newRow("host-root") << "/"_ba << int(Fault::Any) << "sh"_ba;
    QTest::newRow("hidden") << "/bin/other"_ba << int(Fault::Any) << "python3.14"_ba;
}

// Every call that decides about a command, both ways of looking at a path, and
// the last look at a hidden process (#715).
void SystemDataTest::driveCommands()
{
    QFETCH(QByteArray, path);
    QFETCH(int, kind);
    QFETCH(QByteArray, program);
    const bool hidden = path == "/bin/other", root = path == "/";
    // The fast way only works on the mount of the root folder.
    struct stat top{}, there{};
    const auto old = qgetenv("TMPDIR");
    const auto restore = qScopeGuard([&] { old.isNull() ? qunsetenv("TMPDIR") : qputenv("TMPDIR", old); });
    const bool possible = ::stat("/", &top) == 0 && ::stat("/var/tmp", &there) == 0 && top.st_dev == there.st_dev;
    for (const bool fast : {false, true}) {
        if (fast && !possible)
            continue;
        if (fast)
            qputenv("TMPDIR", "/var/tmp");
        DriveFixture f(true);
        addScript(f, program);
        QString owner = u"script"_s;
        if (path == "/bin/also") { // Named through a link.
            QVERIFY(QFile::link(u"tool"_s, f.dir.filePath(u"bin/also"_s)));
            f.file(u"proc/21/cmdline"_s, program + '\0' + f.bin + "also" + '\0');
        } else if (path == "/lib/named") { // Found in PATH.
            f.file(u"lib/named"_s, "#!/usr/bin/python3\n");
            ::chmod((f.root + "/lib/named").constData(), 0755);
            f.desktop(u"named"_s, "Named", "Exec=named\n");
            f.file(u"proc/21/cmdline"_s, program + '\0' + f.root + "/lib/named" + '\0');
            owner = u"named"_s;
        } else if (hidden) {
            f.file(u"bin/other"_s, "text");
            f.file(u"proc/21/locked"_s, {});
            f.file(u"proc/21/cmdline"_s, f.bin + program + '\0' + f.bin + "other" + '\0');
            owner = u"safe"_s;
        }
        const auto apps = std::make_shared<MemoryCollector>(f.paths);
        QCOMPARE(apps->readProcessOwners().value(21), owner);
        int reads = 0;
        const auto breakIt = [&] {
            fault = {root ? path : f.root + path, EIO, hidden && fast ? Fault::Stat : Fault::Kind(kind)};
            fault.exact = true;
        };
        const auto reset = qScopeGuard([] { onReadlink = {}; });
        if (hidden) { // Only the last look at it.
            onReadlink = [&](std::string_view file) {
                if (file.ends_with("/21/exe") && ++reads == 2)
                    breakIt();
            };
        } else {
            breakIt();
        }
        const auto allowed = apps->scopedControlPids(u"safe"_s, {{u"21"_s, f.session}});
        QVERIFY2(fault.met > 0, fast ? "fast" : "slow");
        QVERIFY(!allowed);
        QVERIFY(!apps->ticket());
        onReadlink = {};
        if (!hidden) {
            MemoryCollector fresh(f.paths);
            QVERIFY(!fresh.readProcessOwners().contains(21));
            QVERIFY(!fresh.ticket());
        }
        int sent = 0;
        endTask(*f.prepare(rowOf(u"safe"_s, u"21"_s, f.session), apps, sent));
        QCOMPARE(sent, 0);
        fault = {};
        QCOMPARE(apps->scopedControlPids(u"safe"_s, {{u"21"_s, f.session}}).value().size(), int(hidden));
        QCOMPARE(apps->readProcessOwners().value(21), owner);
    }
}

void SystemDataTest::driveInterrupted_data()
{
    QTest::addColumn<QByteArray>("path");
    QTest::addColumn<int>("kind");
    for (const auto *path : {"/net/start", "/usr/share/applications", "/usr/share/applications/mail.desktop",
                             "/usr/share/applications/linked.desktop", "/etc/shells", "/bin/tool", "/proc/21/root"}) {
        for (const auto &[name, kind] : {std::pair{"any", Fault::Any}, {"open", Fault::Open}, {"read", Fault::Read}, {"stat", Fault::Stat}})
            QTest::addRow("%s-%s", path, name) << QByteArray(path) << int(kind);
    }
}

// A signal can interrupt any call. That's no error of a drive (#717).
void SystemDataTest::driveInterrupted()
{
    QFETCH(QByteArray, path);
    QFETCH(int, kind);
    DriveFixture f(true);
    addScript(f);
    const auto expected = MemoryCollector(f.paths).readProcessOwners();
    for (int skipped = 0; skipped < 12; ++skipped) { // Each of the calls once.
        MemoryCollector apps(f.paths);
        f.fail(path, Fault::Kind(kind), EINTR);
        fault.times = 1 + skipped; // Several times in a row, too.
        QCOMPARE(apps.readProcessOwners(), expected);
        QVERIFY(apps.ticket());
        QCOMPARE(apps.scopedControlPids(u"mail"_s, f.scopes).value().size(), 1);
        fault = {};
    }
}

// A failed reading must not forget which file a rival had. Afterwards it's still
// a veto, as without the error (#722).
void SystemDataTest::driveRollback()
{
    for (const bool broken : {false, true}) {
        DriveFixture f(true);
        f.add(21, f.bin + "python3.14", "python3\0"_ba + f.bin + "tool" + '\0');
        QVERIFY(QFile::link(u"tool"_s, f.dir.filePath(u"bin/also"_s)));
        f.desktop(u"rival"_s, "Other", "Exec=" + f.bin + "also\n", u"user-data"_s);
        const auto apps = std::make_shared<MemoryCollector>(f.paths);
        QVERIFY(!apps->readProcessOwners().contains(21)); // Two entries, so nobody's.
        if (broken) {
            f.fail("/user-data/applications", Fault::Any);
            QVERIFY(!apps->scopedControlPids(u"script"_s, {{u"21"_s, f.session}}));
            QVERIFY(fault.met > 0);
            fault = {};
        }
        QVERIFY(QFile::remove(f.dir.filePath(u"bin/also"_s)));
        for (int i = 0; i < 3; ++i) {
            int sent = 0;
            endTask(*f.prepare(rowOf(u"script"_s, u"21"_s, f.session), apps, sent));
            QCOMPARE(sent, 0);
            QVERIFY(!apps->readProcessOwners().contains(21));
        }
    }
}

void SystemDataTest::driveOtherProcess_data()
{
    QTest::addColumn<QByteArray>("end");
    QTest::addColumn<bool>("action");
    QTest::addColumn<QByteArray>("lookup");
    for (const auto *lookup : {"root", "stat", "helper", "hidden"}) {
        for (const auto *end : {"back", "ended"}) {
            for (const bool action : {false, true}) {
                if (action || qstrcmp(lookup, "hidden") != 0) // Pages don't look at that one.
                    QTest::addRow("%s-%s-%s", lookup, end, action ? "action" : "page") << QByteArray(end) << action << QByteArray(lookup);
            }
        }
    }
}

// Mail's own unit says enough about its process. But as long as another one
// can't be looked at, nothing is ended at all (#723).
void SystemDataTest::driveOtherProcess()
{
    QFETCH(QByteArray, end);
    QFETCH(bool, action);
    QFETCH(QByteArray, lookup);
    if (::getuid() == 0)
        QSKIP("Nothing is unreadable for root");
    // Looking at a file the fast way needs the mount of the root folder.
    const auto old = qgetenv("TMPDIR");
    const auto restore = qScopeGuard([&] { old.isNull() ? qunsetenv("TMPDIR") : qputenv("TMPDIR", old); });
    if (lookup == "stat")
        qputenv("TMPDIR", "/var/tmp");
    DriveFixture f(true);
    if (lookup == "stat" || lookup == "root")
        addScript(f, lookup == "stat" ? "python3.14" : "sh");
    QString app = u"safe"_s, scope = f.session;
    QByteArray path = "/proc/21/root";
    auto kind = Fault::Any;
    if (lookup == "stat") { // A file that no entry names. Looking at its name works.
        f.file(u"bin/other"_s, "text");
        f.file(u"proc/21/cmdline"_s, "python3\0"_ba + f.bin + "other" + '\0');
        path = "/bin/other";
        kind = Fault::Stat;
    } else if (lookup == "helper") {
        app = u"browser"_s;
        scope = f.slice + u"app-org.chromium.Chromium-20.scope"_s;
        f.file(u"net/my tool"_s, "binary");
        f.add(20, f.root + "/net/my tool", f.root + "/net/my tool\0"_ba, false, 1, scope);
        f.add(21, f.root + "/net/my tool", f.root + "/net/my tool --type=zygote\0"_ba, false, 20, f.slice + u"app-browser@1.service"_s);
        path = "/net/my tool";
    } else if (lookup == "hidden") {
        app = u"browser"_s;
        scope = f.slice + u"app-browser@1.service"_s;
        f.file(u"net/launch"_s, "binary");
        f.add(20, f.root + "/lib/browser", f.root + "/lib/browser\0"_ba, false, 1, scope);
        f.add(21, "/x/launch", f.root + "/net/launch\0"_ba, true, 20, scope);
        path = "/net/launch";
    }
    const QString pid = lookup == "helper" ? u"20"_s : u"21"_s;
    const auto apps = std::make_shared<MemoryCollector>(f.paths);
    const auto tryMail = [&] {
        int sent = 0;
        const auto targets = f.prepare(rowOf(u"mail"_s, u"10"_s, f.unit), apps, sent);
        const bool available = targetsAvailable(*targets);
        endTask(*targets);
        return std::pair(available, sent);
    };
    QCOMPARE(tryMail(), std::pair(true, 1));
    f.fail(path.constData(), kind, ENOTCONN);
    if (action)
        QVERIFY(!apps->scopedControlPids(app, {{pid, scope}}));
    else
        QVERIFY(apps->readProcessOwners().isEmpty());
    if (lookup == "stat" && !fault.met)
        QSKIP("Not on the mount of the root folder");
    QVERIFY(fault.met > 0);
    QVERIFY(!apps->ticket());
    for (int i = 0; i < 2; ++i) {
        const int met = fault.met;
        QCOMPARE(tryMail(), std::pair(false, 0));
        QVERIFY(fault.met > met); // By trying the same again.
        QVERIFY(!apps->scopedControlPids(u"mail"_s, f.scopes));
        QVERIFY(!apps->windowNames(u"mail"_s));
        listChanged(*apps);
        QVERIFY(!apps->ticket());
    }
    // A lookup that doesn't even get to the file says nothing.
    for (const auto &name : {u"cmdline"_s, u"comm"_s}) {
        const auto needed = QFile::encodeName(f.dir.filePath(u"proc/21/"_s + name));
        QCOMPARE(::chmod(needed.constData(), 0), 0);
        QCOMPARE(tryMail(), std::pair(false, 0));
        QCOMPARE(::chmod(needed.constData(), 0600), 0);
    }
    // An update that is stopped while it meets the error doesn't hide it either.
    const auto reset = qScopeGuard([] { onFault = {}; });
    for (const bool applications : {false, true}) {
        if (lookup == "hidden")
            break;
        MemoryCollector fresh(f.paths);
        std::stop_source stop;
        onFault = [&] { stop.request_stop(); };
        const int met = fault.met;
        if (applications)
            fresh.read(u"System"_s, stop.get_token());
        else
            fresh.readProcessOwners(stop.get_token());
        onFault = {};
        QVERIFY(fault.met > met && stop.stop_requested());
        QVERIFY(!fresh.ticket());
    }
    if (end == "back")
        fault = {};
    else {
        // Its folder can't be looked at for a moment. That's not the end of it.
        if (lookup == "root") {
            const auto before = std::exchange(fault, {f.root + "/proc/21", EIO, Fault::Any});
            QCOMPARE(tryMail(), std::pair(false, 0));
            fault = before;
        }
        QVERIFY(QDir(f.dir.filePath(u"proc/21"_s)).removeRecursively());
    }
    QCOMPARE(tryMail(), std::pair(true, 1));
    apps->readProcessOwners();
    QVERIFY(apps->ticket());
    QCOMPARE(apps->appInfo(), AppInfo());
}

// Two processes with an error. That one of them can be looked at again says
// nothing about the other.
void SystemDataTest::driveTwoProcesses()
{
    DriveFixture f(false);
    const auto unit = f.slice + u"app-browser@1.service"_s;
    f.add(20, f.root + "/lib/browser", f.root + "/lib/browser\0"_ba, false, 1, unit);
    const auto locked = [&](int pid) {
        f.file(u"far/launch%1"_s.arg(pid), "binary");
        f.add(pid, "/x/launch", f.root + "/far/launch" + QByteArray::number(pid) + '\0', true, 20, unit);
    };
    locked(21);
    locked(22);
    MemoryCollector apps(f.paths);
    const auto check = [&](int pid) { return apps.scopedControlPids(u"browser"_s, {{QString::number(pid), unit}}).has_value(); };
    QVERIFY(check(21) && check(22));
    f.fail("/far");
    QVERIFY(!check(21));
    // The first one is known to be unknown, so the second needs another check.
    fault.path = f.root + "/far/launch22";
    QVERIFY(!check(22));
    QVERIFY(!apps.ticket());
    QVERIFY(!check(20) && !apps.scopedControlPids(u"mail"_s, f.scopes));
    fault.path = f.root + "/far/launch21"; // Now only the first.
    QVERIFY(check(20));
    QVERIFY(!check(21));
    QVERIFY(!check(20));
    // Both in one check. Each of them alone is enough to go on refusing.
    for (const auto *left : {"/far/launch21", "/far/launch22"}) {
        fault = {};
        QVERIFY(check(20)); // Otherwise the next check refuses before it looks at both.
        f.fail("/far");
        QVERIFY(!apps.scopedControlPids(u"browser"_s, {{u"21"_s, unit}, {u"22"_s, unit}}));
        fault.path = f.root + left;
        QVERIFY2(!check(20), left);
    }
    fault = {};
    QVERIFY(check(20) && check(21) && check(22));
    QVERIFY(apps.ticket());
}

// An error between the check and the question for its number (#720).
void SystemDataTest::drivePrepareGap()
{
    DriveFixture f(false);
    const auto apps = std::make_shared<MemoryCollector>(f.paths);
    quint64 first = 0, later = 0;
    QVERIFY(apps->scopedControlPids(u"mail"_s, f.scopes, &first));
    QCOMPARE(apps->ticket(), first);
    f.fail("/net/start", Fault::Open);
    QVERIFY(!apps->scopedControlPids(u"mail"_s, f.scopes, &later));
    fault = {};
    QVERIFY(apps->scopedControlPids(u"mail"_s, f.scopes, &later));
    QVERIFY(first != later);
    // The drive fails and is back between the check and what is done with it.
    const auto row = rowOf(u"mail"_s, u"10"_s, f.unit);
    for (const int after : {1, 2}) {
        int delivered = 0, seen = 0;
        f.onAttribution = [&] {
            if (++seen != after)
                return;
            f.fail("/net/start", Fault::Open);
            QVERIFY(!apps->scopedControlPids(u"mail"_s, f.scopes));
            fault = {};
            QVERIFY(apps->scopedControlPids(u"mail"_s, f.scopes));
        };
        const auto prepared = f.prepare(row, apps, delivered);
        QCOMPARE(targetsAvailable(*prepared), after == 2);
        QVERIFY(endTask(*prepared).unavailable || after == 1);
        QCOMPARE(delivered, 0);
    }
    f.onAttribution = {};
    // The numbers of preparing, of each further check and of now have to agree.
    int sent = 0, checks = 0, other = 0;
    f.file(u"proc/10/environ"_s, {});
    EndTaskSource source;
    source.procRoot = f.dir.filePath(u"proc"_s);
    source.uid = f.paths.uid;
    source.graphicalSessions = [] { return 1; };
    source.openPidfd = [](int) { return eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK); };
    source.sendSignal = [&](int, int) { return ++sent, 0; };
    source.ticket = [&] { return std::optional<quint64>(5); };
    source.attributedPids = [&](const QString &, const auto &) {
        return Attribution({u"10"_s}, checks++ == other ? 4 : 5);
    };
    QVERIFY(!targetsAvailable(*prepareEndTask(row, {}, source)));
    checks = 0;
    other = 1;
    auto targets = prepareEndTask(row, {}, source);
    QVERIFY(targetsAvailable(*targets));
    QVERIFY(recheckWindowPids(*targets).isEmpty());
    checks = 1;
    QVERIFY(endTask(*targets).unavailable);
    QCOMPARE(sent, 0);
    checks = 2;
    QCOMPARE(endTask(*targets).ended, 1);
}

// Steam's second check within a second only compares stamps. It needs a complete
// check before it, whatever failed in between.
void SystemDataTest::driveSteam()
{
    for (const bool process : {false, true}) {
        DriveFixture f(true);
        addScript(f);
        f.file(u"bin/steam"_s, "binary");
        f.desktop(u"steam"_s, "Steam", "Exec=" + f.bin + "steam\n");
        const auto unit = f.slice + u"app-steam@1.service"_s;
        f.add(22, f.bin + "steam", f.bin + "steam\0"_ba, false, 1, unit);
        const QHash<QString, QString> scopes{{u"22"_s, unit}};
        MemoryCollector apps(f.paths);
        apps.readProcessOwners();
        QCOMPARE(apps.scopedControlPids(u"steam"_s, scopes).value().size(), 1);
        if (process) {
            f.fail("/proc/21/root");
            apps.readProcessOwners();
        } else {
            f.fail("/net/start", Fault::Open);
            QVERIFY(!apps.scopedControlPids(u"mail"_s, f.scopes));
        }
        QVERIFY(!apps.ticket());
        fault = {};
        QVERIFY(apps.scopedControlPids(u"mail"_s, f.scopes));
        f.fail("/net/start", Fault::Open);
        QVERIFY(!apps.scopedControlPids(u"steam"_s, scopes));
        QVERIFY(fault.met > 0);
    }
}

// An error of a file that no entry uses any more says nothing.
void SystemDataTest::driveUnused()
{
    for (const auto &app : {QString(), u"mail"_s, u"steam"_s}) {
        DriveFixture f(false);
        MemoryCollector apps(f.paths);
        QCOMPARE(apps.readProcessOwners().value(10), u"mail"_s);
        QVERIFY(apps.scopedControlPids(u"steam"_s, f.scopes)); // The next one is the short check.
        f.desktop(u"mail"_s, "Mail", "Exec=" + f.root + "/lib/tool\n");
        f.fail("/net/start");
        if (app.isEmpty())
            apps.readProcessOwners();
        else
            QVERIFY2(apps.scopedControlPids(app, f.scopes), qPrintable(app));
        QVERIFY(apps.ticket());
        QCOMPARE(apps.readProcessOwners().value(10), u"browser"_s);
        QCOMPARE(apps.appInfo(), AppInfo());
    }
}

// Nothing but a regular file is ever opened for reading (#725).
void SystemDataTest::drivePipe()
{
    DriveFixture f(false);
    const auto pipe = f.root + "/net/pipe";
    QCOMPARE(::mkfifo(pipe.constData(), 0700), 0);
    f.desktop(u"pipe"_s, "Pipe", "Exec=" + pipe + "\n");
    const int watch = ::inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    const auto close = qScopeGuard([&] { ::close(watch); });
    QVERIFY(::inotify_add_watch(watch, pipe.constData(), IN_OPEN) >= 0);
    MemoryCollector apps(f.paths);
    QCOMPARE(apps.readProcessOwners().value(10), u"mail"_s);
    QVERIFY(apps.scopedControlPids(u"mail"_s, f.scopes));
    QVERIFY(apps.ticket());
    char events[256];
    QCOMPARE(::read(watch, events, sizeof(events)), -1);
    QCOMPARE(errno, EAGAIN);
    // Also when it takes the place of a menu entry right after a look at it.
    const auto entry = f.root + "/usr/share/applications/mail.desktop";
    f.desktop(u"mail"_s, "Mail", "Exec=" + f.root + "/net/start %F\n");
    bool replaced = false;
    onStat = [&](QByteArrayView path) {
        if (path != entry || std::exchange(replaced, true))
            return;
        QVERIFY(::unlink(entry.constData()) == 0 && ::mkfifo(entry.constData(), 0600) == 0);
        QVERIFY(::inotify_add_watch(watch, entry.constData(), IN_OPEN) >= 0);
    };
    const auto reset = qScopeGuard([] { onStat = {}; });
    apps.scopedControlPids(u"mail"_s, f.scopes);
    QVERIFY(replaced);
    QCOMPARE(::read(watch, events, sizeof(events)), -1);
    QVERIFY(apps.ticket());
}

void SystemDataTest::driveDuringAction_data()
{
    QTest::addColumn<int>("number");
    QTest::addColumn<bool>("recovered");
    QTest::addColumn<int>("when");
    for (const int number : {SIGTERM, SIGKILL}) {
        for (const bool recovered : {false, true}) {
            for (const auto &[name, when] : {std::pair{"before", 0}, {"between", 1}, {"identity", 2}})
                QTest::addRow("%d-%s-%s", number, recovered ? "recovered" : "gone", name) << number << recovered << when;
        }
    }
}

// An action doesn't survive an error, even if the drive is back by the time that
// the question is answered (#712, #720).
void SystemDataTest::driveDuringAction()
{
    QFETCH(int, number);
    QFETCH(bool, recovered);
    QFETCH(int, when);
    const bool between = when == 1;
    DriveFixture f(false);
    f.add(11, f.root + "/lib/browser", f.root + "/lib/browser\0"_ba, false, 10, f.unit);
    const auto apps = std::make_shared<MemoryCollector>(f.paths);
    AppMemory row;
    row.id = u"mail"_s;
    for (const auto &pid : {u"10"_s, u"11"_s}) {
        row.pids.insert(pid);
        row.scopes.insert(pid, f.unit);
    }
    const auto breakDrive = [&] {
        f.fail("/net/start", Fault::Open);
        f.desktop(u"new"_s, "New", "Exec=" + f.root + "/net/start --new\n");
        apps->readProcessOwners(); // A page meets it.
        QVERIFY(fault.met > 0);
        if (recovered) {
            fault = {};
            clockOffset += std::chrono::seconds(31);
            apps->readProcessOwners();
            QVERIFY(apps->ticket());
        }
    };
    int sent = 0;
    const auto targets = f.prepare(row, apps, sent, [&] {
        if (between && sent == 1)
            breakDrive();
    });
    QCOMPARE(endTargetCount(*targets), 2);
    QVERIFY(targetsAvailable(*targets));
    QCOMPARE(recheckWindowPids(*targets).size(), 2);
    if (when == 2) { // While the first process is looked at for the last time.
        int looks = 0;
        onReadlink = [&](std::string_view path) {
            // Once for its app and once for its program.
            if (path.ends_with("/exe") && ++looks == 3)
                breakDrive();
        };
        const auto reset = qScopeGuard([] { onReadlink = {}; });
        const auto result = signalTargets(*targets, number);
        QVERIFY(looks >= 3);
        QVERIFY(result.unavailable);
        QCOMPARE(sent, 0);
        return;
    }
    if (!between) {
        breakDrive();
        QVERIFY(!targetsAvailable(*targets));
        QVERIFY(recheckWindowPids(*targets).isEmpty());
    }
    const auto result = signalTargets(*targets, number);
    QVERIFY(result.unavailable);
    QCOMPARE(sent, int(between));
    QCOMPARE(result.ended, int(between));
    // A new action can work at once.
    fault = {};
    sent = 0;
    const auto next = f.prepare(row, apps, sent);
    QCOMPARE(signalTargets(*next, number).ended, 2);
}

// The parser gets a copy of what was read. It has to understand it like the file
// itself, whatever is in it, and never look at the file (#724, #727).
void SystemDataTest::entryTexts()
{
    DriveFixture f(false);
    const auto path = f.root + "/entry.desktop";
    const auto check = [&](const QByteArray &text) {
        f.file(u"entry.desktop"_s, text);
        const KDesktopFile file(QFile::decodeName(path));
        const auto group = file.desktopGroup();
        Evidence evidence;
        const auto read = evidence.read(QFile::decodeName(path), 16 * 1024 * 1024);
        QVERIFY(read && *read == text);
        EntryParser parser({u"KDE"_s});
        ::unlink(path.constData()); // From here on there is only the copy.
        for (int again = 0; again < 2; ++again) {
            const auto entry = parser.parse(path, *read, evidence);
            QVERIFY(!evidence.failed());
            QCOMPARE(entry.name, file.readName());
            QCOMPARE(entry.icon, file.readIcon());
            QCOMPARE(entry.exec, group.readEntry("Exec"));
            QCOMPARE(entry.startupClass, group.readEntry("StartupWMClass"));
            QCOMPARE(entry.visible, text.contains("=Application") && !file.readName().isEmpty() && !text.contains("Hidden=true")
                                        && !text.contains("NoDisplay=true") && !text.contains("=LXQt") && !text.contains("NotShowIn=KDE"));
        }
        // Another text at the same place is another entry.
        QCOMPARE(parser.parse(path, "[Desktop Entry]\nType=Application\nName=Else\nExec=else\n", evidence).exec, u"else"_s);
        // Even with the same length.
        QCOMPARE(parser.parse(path, "[Desktop Entry]\nType=Application\nName=Else\nExec=elsa\n", evidence).exec, u"elsa"_s);
        // The copy can't be read any more. That says nothing about the entry, and is forgotten.
        const auto other = "[Desktop Entry]\nType=Application\nName=Other\nExec=other\n"_ba;
        onCopy = [](const char *copy) { ::unlink(copy); };
        QVERIFY(!parser.parse(path, other, evidence).visible);
        onCopy = {};
        QVERIFY(evidence.failed());
        evidence.clear();
        QCOMPARE(parser.parse(path, other, evidence).exec, u"other"_s);
        QVERIFY(!evidence.failed());
        parser.closeCopy();
    };
    const auto reset = qScopeGuard([] { onCopy = {}; });
    const auto begin = "[Desktop Entry]\nType=Application\nName=A\n"_ba;
    for (const auto *end : {"Exec=/some/path/start %U", "Exec=/some\\s%U", "Exec=sh -c \"a\\\\sb\"", "Exec=a\\x20b", "Exec[$e]=$HOME/start",
                            "Exec=a\nComment=Caf\xe9", "Name=Caf\xe9\nExec=a", "Name[de]=B\nName[en_US]=C\nExec=a", "Hidden=true", "NoDisplay=true",
                            "OnlyShowIn=LXQt;", "OnlyShowIn=GNOME;KDE;", "NotShowIn=KDE;", "StartupWMClass=x\nIcon=y", "Exec=a\r\nIcon=b\r", "", "\\", "=", "Exec"})
        check(begin + end + '\n');
    for (const auto &text : {""_ba, "[Other]\nA=1\n"_ba, "[Desktop Entry]\nType=Link\nName=A\n"_ba, "[Desktop Entry]\nType=Application\n"_ba,
                             "\xef\xbb\xbf[Desktop Entry]\nType=Application\nName=A\n"_ba, begin + "Exec=a"_ba, begin + QByteArray(100000, 'x') + '\n'})
        check(text);
    // The text of an old encoding is no error of a drive.
    f.desktop(u"old"_s, "Old", "Exec=/none\nComment=Caf\xe9\n");
    MemoryCollector apps(f.paths);
    QVERIFY(apps.scopedControlPids(u"mail"_s, f.scopes));
    QVERIFY(apps.ticket());
}

// Without room in the first folder the copy goes to the next one (#730).
void SystemDataTest::entryFull()
{
    QTemporaryDir run, temp;
    const auto oldRun = qgetenv("XDG_RUNTIME_DIR"), oldTemp = qgetenv("TMPDIR");
    DriveFixture f(false);
    const auto restore = qScopeGuard([&] {
        fullFolder.clear();
        oldRun.isNull() ? qunsetenv("XDG_RUNTIME_DIR") : qputenv("XDG_RUNTIME_DIR", oldRun);
        oldTemp.isNull() ? qunsetenv("TMPDIR") : qputenv("TMPDIR", oldTemp);
    });
    qputenv("XDG_RUNTIME_DIR", QFile::encodeName(run.path()));
    qputenv("TMPDIR", QFile::encodeName(temp.path()));
    const auto folder = QFile::encodeName(run.path());
    for (const bool warm : {false, true}) { // Full from the start, or later.
        fullFolder = warm ? QByteArray() : folder;
        MemoryCollector apps(f.paths);
        QCOMPARE(apps.readProcessOwners().value(10), u"mail"_s);
        fullFolder = folder;
        for (int i = 0; i < 2; ++i) {
            f.desktop(u"new"_s, "New", "Exec=/none" + QByteArray::number(i + 2 * warm) + '\n');
            QVERIFY(apps.scopedControlPids(u"mail"_s, f.scopes).value().contains(u"10"_s));
            QVERIFY(apps.ticket());
        }
        // It gets full while several entries are read.
        fullFolder.clear();
        int copies = 0;
        const auto reset = qScopeGuard([] { onCopy = {}; }); // Also when a check fails.
        onCopy = [&](const char *) {
            if (++copies == 1)
                fullFolder = folder;
        };
        for (const auto &id : {u"new"_s, u"newer"_s, u"newest"_s})
            f.desktop(id, "New", "Exec=/several" + QByteArray::number(warm) + '\n');
        QVERIFY(apps.scopedControlPids(u"mail"_s, f.scopes));
        onCopy = {};
        QCOMPARE(copies, 3);
        fullFolder = "/"; // Nowhere is room.
        f.desktop(u"new"_s, "New", "Exec=/other" + QByteArray::number(warm) + '\n');
        QVERIFY(!apps.scopedControlPids(u"mail"_s, f.scopes));
        fullFolder.clear();
        QVERIFY(apps.scopedControlPids(u"mail"_s, f.scopes));
        QVERIFY(QDir(run.path()).isEmpty() && QDir(temp.path()).isEmpty());
    }
}

// The message names a file that can't be read now, not one that has recovered (#729).
void SystemDataTest::driveFileName()
{
    DriveFixture f(false);
    const auto unit = f.slice + u"app-browser@1.service"_s;
    f.add(20, f.root + "/lib/browser", f.root + "/lib/browser\0"_ba, false, 1, unit);
    for (const int pid : {21, 22}) {
        f.file(u"far/launch%1"_s.arg(pid), "binary");
        f.add(pid, "/x/launch", f.root + "/far/launch" + QByteArray::number(pid) + '\0', true, 20, unit);
    }
    MemoryCollector apps(f.paths);
    const QHash<QString, QString> both{{u"21"_s, unit}, {u"22"_s, unit}};
    QVERIFY(apps.scopedControlPids(u"browser"_s, both));
    f.fail("/far");
    QVERIFY(!apps.scopedControlPids(u"browser"_s, both));
    for (const auto *left : {"/far/launch22", "/far/launch21"}) {
        // An entry fails as well for a moment, and its name was the last.
        fault.path = f.root;
        QVERIFY(!apps.scopedControlPids(u"mail"_s, f.scopes));
        fault.path = f.root + "/far";
        QVERIFY(!apps.scopedControlPids(u"mail"_s, f.scopes));
        QVERIFY2(apps.unreadableFile().contains(u"/far/launch"_s), qPrintable(apps.unreadableFile()));
        if (left == QByteArrayView("/far/launch21"))
            break;
        fault.path = f.root + left; // Only one of the two is left.
        QVERIFY(!apps.scopedControlPids(u"mail"_s, f.scopes));
        QCOMPARE(apps.unreadableFile(), QFile::decodeName(f.root + left));
    }
    // By now one of them names another file.
    f.file(u"proc/21/cmdline"_s, f.root + "/far/launch3" + '\0');
    f.file(u"proc/22/cmdline"_s, f.root + "/far/launch3" + '\0');
    QVERIFY(!apps.scopedControlPids(u"mail"_s, f.scopes));
    QCOMPARE(apps.unreadableFile(), f.dir.filePath(u"far/launch3"_s));
    // Now an entry fails, too, and it's the one that stays.
    const auto entry = f.root + "/usr/share/applications/mail.desktop";
    fault.path = f.root;
    QVERIFY(!apps.scopedControlPids(u"mail"_s, f.scopes));
    QVERIFY(!apps.windowNames({})); // Looks at the processes again, not at the entries.
    fault.path = entry;
    for (int i = 0; i < 3; ++i) { // Entries aren't read again at once.
        QVERIFY(!apps.windowNames({}));
        QVERIFY(!apps.ticket());
        QVERIFY2(!apps.unreadableFile().contains(u"/far/"_s), qPrintable(apps.unreadableFile()));
    }
    QVERIFY(!apps.scopedControlPids(u"mail"_s, f.scopes));
    QCOMPARE(apps.unreadableFile(), QFile::decodeName(entry));
}

// While one entry can't be read, others come and go. What was known about those
// that have gone isn't kept forever (#731).
void SystemDataTest::driveForgets()
{
    DriveFixture f(false);
    MemoryCollector apps(f.paths);
    QVERIFY(apps.scopedControlPids(u"mail"_s, f.scopes));
    const auto name = [](int i) { return u"passing%1"_s.arg(i); };
    const auto file = [&](int i) { return f.dir.filePath(u"usr/share/applications/%1.desktop"_s.arg(name(i))); };
    int parsed = 0;
    const auto reset = qScopeGuard([] { onCopy = {}; });
    onCopy = [&](const char *) { ++parsed; };
    f.fail("/net/start", Fault::Open);
    for (int i = 0; i < 150; ++i) {
        f.desktop(name(i), "Passing", "Exec=/none\n");
        QVERIFY(!apps.scopedControlPids(u"mail"_s, f.scopes));
        QVERIFY(QFile::remove(file(i)));
    }
    QCOMPARE(parsed, 150); // Each of them once.
    f.desktop(name(0), "Passing", "Exec=/none\n");
    QVERIFY(!apps.scopedControlPids(u"mail"_s, f.scopes));
    QVERIFY(parsed > 150); // And the first one again.
}

// A drive that has been mounted since is known before an action reads anything.
void SystemDataTest::driveMounted()
{
    DriveFixture f(true);
    addScript(f, "python3.14");
    QVERIFY(QFile::link(u"tool"_s, f.dir.filePath(u"bin/also"_s)));
    f.desktop(u"script"_s, "Script", "Exec=" + f.bin + "also\n");
    MemoryCollector apps(f.paths);
    QCOMPARE(apps.readProcessOwners().value(21), u"script"_s);
    f.file(u"proc/self/mountinfo"_s, "11 1 0:1 / / rw - ext4 /dev/a rw\n12 11 0:4 / " + f.bin.chopped(1) + " rw - nfs server rw\n");
    f.fail("/bin/also", Fault::Link); // Only the lookup of commands follows it this way.
    QVERIFY(apps.scopedControlPids(u"script"_s, {{u"21"_s, f.session}}).value().isEmpty());
    QCOMPARE(fault.met, 0);
}

// What comes last can decide, too. So an entry is read to its end or not at all (#728).
void SystemDataTest::entrySize()
{
    constexpr qsizetype most = 16 * 1024 * 1024;
    for (const auto *last : {"Hidden=true\n", "Exec=/none\n"}) {
        for (const qsizetype size : {most - 1, most, most + 1, most + 5000}) {
            DriveFixture f(false);
            auto text = "[Desktop Entry]\nType=Application\nName=Mail\nExec=" + f.root + "/net/start\n#";
            text += QByteArray(size - text.size() - qsizetype(qstrlen(last)) - 1, 'x') + '\n' + last;
            QCOMPARE(text.size(), size);
            f.file(u"usr/share/applications/mail.desktop"_s, text);
            MemoryCollector apps(f.paths);
            const auto allowed = apps.scopedControlPids(u"mail"_s, f.scopes);
            QCOMPARE(allowed.has_value(), size <= most);
            QVERIFY(!allowed || allowed->isEmpty()); // Never without what comes last.
            QCOMPARE(apps.ticket().has_value(), size <= most);
            if (size > most)
                QVERIFY(apps.unreadableFile().endsWith(u"mail.desktop"_s));
        }
    }
}

// Without a place for the copy nothing is known. Otherwise it leaves nothing behind.
void SystemDataTest::entryCopy()
{
    DriveFixture f(false);
    QTemporaryDir run;
    const auto oldRun = qgetenv("XDG_RUNTIME_DIR"), oldTemp = qgetenv("TMPDIR");
    const auto restore = qScopeGuard([&] {
        oldRun.isNull() ? qunsetenv("XDG_RUNTIME_DIR") : qputenv("XDG_RUNTIME_DIR", oldRun);
        oldTemp.isNull() ? qunsetenv("TMPDIR") : qputenv("TMPDIR", oldTemp);
    });
    QVERIFY(QFile::setPermissions(run.path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
    qputenv("XDG_RUNTIME_DIR", QFile::encodeName(run.path()));
    MemoryCollector apps(f.paths);
    QCOMPARE(apps.readProcessOwners().value(10), u"mail"_s);
    QVERIFY(QDir(run.path()).isEmpty());
    qputenv("TMPDIR", "/nowhere");
    qputenv("XDG_RUNTIME_DIR", "/proc/nowhere");
    QVERIFY(apps.scopedControlPids(u"mail"_s, f.scopes)); // Same texts, so no copy.
    f.desktop(u"new"_s, "New", "Exec=/none\n");
    QVERIFY(!apps.scopedControlPids(u"mail"_s, f.scopes));
    QVERIFY(!apps.ticket());
}

void SystemDataTest::terminalScope()
{
    Fixture fixture;
    fixture.mount(u"self"_s);
    fixture.desktop(u"terminal"_s, "Terminal", "Exec=/fixture/terminal\n");
    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor\n");
    const auto unit = u"app-terminal-10.scope"_s;
    fixture.cgroup(unit, "10\n11\n20\n21\n");
    fixture.appProcess(10, 1, u"/fixture/terminal"_s);
    fixture.appProcess(11, 10, u"/fixture/bash"_s);
    fixture.appProcess(20, 11, u"/fixture/editor"_s);
    fixture.appProcess(21, 20, u"/fixture/helper"_s);
    fixture.file(u"proc/meminfo"_s, "MemTotal: 10000 kB\nMemAvailable: 5000 kB\n");
    fixture.file(u"proc/stat"_s, "cpu 1000 0 0 9000 0 0 0 0\n");
    const auto cpuFile = u"sys/fs/cgroup/user.slice/user-%1.slice/user@%1.service/app.slice/%2/cpu.stat"_s
        .arg(fixture.paths.uid).arg(unit);
    fixture.file(cpuFile, "usage_usec 10000000\n");
    MemoryCollector collector(fixture.paths);
    collector.read(u"System"_s, {}, MemoryCollector::PssMode::Refresh);

    fixture.file(u"proc/stat"_s, "cpu 1200 0 0 9800 0 0 0 0\n");
    fixture.stat(10, 1, 10);
    fixture.stat(11, 10, 20);
    fixture.stat(20, 11, 40);
    fixture.stat(21, 20, 10);
    fixture.file(cpuFile, "usage_usec 11000000\n");
    const auto rows = collector.read(u"System"_s, {}, MemoryCollector::PssMode::Scheduled).apps;
    fixture.verifyProcessOwners(rows);
    QCOMPARE(rows.size(), 3);
    QCOMPARE(rows[0].id, u"editor"_s);
    const QSet<QString> editor{u"20"_s, u"21"_s};
    const QSet<QString> terminal{u"10"_s, u"11"_s};
    QCOMPARE(rows[0].pids, editor);
    QCOMPARE(rows[2].pids, terminal);
    QCOMPARE(rows[0].scopes.size(), 2);
    QVERIFY(rows[0].scopes.value(u"21"_s).endsWith(unit));
    QCOMPARE(rows[0].kib, 200);
    QCOMPARE(rows[2].kib, 200);
    QCOMPARE(rows[1].kib, 4960);
    QCOMPARE(rows[0].cpuPercent, 5.0);
    QCOMPARE(rows[2].cpuPercent, 3.0);
    QCOMPARE(rows[1].cpuPercent, 12.0);

    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor\nHidden=true\n");
    const auto unsplit = collector.read(u"System"_s).apps;
    fixture.verifyProcessOwners(unsplit);
    QCOMPARE(unsplit.size(), 2);
    QCOMPARE(unsplit[1].pids, editor | terminal);
    QCOMPARE(unsplit[1].kib, *rows[0].kib + *rows[2].kib);
    QCOMPARE(unsplit[0].kib, rows[1].kib);

    // A second visible launcher with the same Exec makes the match ambiguous.
    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor\n");
    fixture.desktop(u"alias"_s, "Alias", "Exec=/fixture/editor\n");
    QCOMPARE(collector.read(u"System"_s).apps[1].pids, editor | terminal);
    QVERIFY(QFile::remove(fixture.dir.filePath(u"usr/share/applications/alias.desktop"_s)));
    QCOMPARE(collector.read(u"System"_s).apps[0].pids, editor);
}

void SystemDataTest::steamService()
{
    Fixture fixture;
    fixture.mount(u"self"_s);
    fixture.desktop(u"steam"_s, "Steam", "Exec=/fixture/steam/steam-launcher\n");
    fixture.cgroup(u"app-steam@uuid.service"_s, "100\n101\n102\n103\n104\n105\n");
    fixture.appProcess(100, 1, u"/usr/bin/bash"_s);
    fixture.appProcess(101, 100, u"/fixture/steam/steam"_s);
    fixture.appProcess(102, 101, u"/fixture/steam/steam"_s);
    fixture.appProcess(103, 102, u"/fixture/steam/runtime/pv-adverb"_s);
    fixture.appProcess(104, 103, u"/fixture/steam/runtime/steamwebhelper"_s);
    fixture.appProcess(105, 102, u"/fixture/games/game"_s);

    const auto apps = readMemory(fixture.paths, u"System"_s).apps;
    fixture.verifyProcessOwners(apps);
    QCOMPARE(apps.size(), 2);
    QCOMPARE(apps[0].id, u"steam"_s);
    const QSet<QString> expected{u"100"_s, u"101"_s, u"102"_s, u"103"_s, u"104"_s, u"105"_s};
    QCOMPARE(apps[0].pids, expected);
    QCOMPARE(apps[0].kib, 600);
}

void SystemDataTest::sandboxedScopes()
{
    Fixture fixture;
    fixture.mount(u"self"_s);
    fixture.desktop(u"org.example.Flat"_s, "Flatpak", "Exec=flatpak run org.example.Flat\n");
    fixture.desktop(u"package_app"_s, "Snap", "Exec=snap run package.app\n");
    fixture.desktop(u"terminal"_s, "Terminal", "Exec=/fixture/terminal\n");
    fixture.desktop(u"host"_s, "Host", "Exec=/fixture/host\n");
    fixture.cgroup(u"app-flatpak-org.example.Flat-1.scope"_s, "10\n11\n");
    fixture.cgroup(u"snap.package.app.74e84b05-cf8b-46f6-938a-eae575c215a9.scope"_s, "20\n21\n");
    fixture.cgroup(u"app-terminal-30.scope"_s, "30\n31\n32\n33\n");
    for (int leader : {10, 20, 30}) {
        fixture.appProcess(leader, 1, u"/fixture/terminal"_s);
        fixture.appProcess(leader + 1, leader, u"/fixture/host"_s, leader == 30 ? "mnt:[2]" : "mnt:[1]");
    }
    fixture.appProcess(32, 30, u"/fixture/host"_s);
    fixture.appProcess(33, 32, u"/fixture/helper"_s, "mnt:[2]");
    const auto apps = readMemory(fixture.paths, u"System"_s).apps;
    fixture.verifyProcessOwners(apps);
    QCOMPARE(apps.size(), 5);
    const QSet<QString> flatpak{u"10"_s, u"11"_s};
    const QSet<QString> snap{u"20"_s, u"21"_s};
    const QSet<QString> terminal{u"30"_s, u"31"_s, u"33"_s};
    QCOMPARE(apps[0].pids, flatpak);
    QCOMPARE(apps[1].id, u"host"_s);
    QCOMPARE(apps[1].pids, QSet<QString>{u"32"_s});
    QCOMPARE(apps[2].pids, snap);
    QCOMPARE(apps[4].pids, terminal);
}

void SystemDataTest::loginApplications()
{
    Fixture fixture;
    fixture.desktop(u"login-app"_s, "Login", "OnlyShowIn=KDE;\n");
    fixture.desktop(u"nodisplay"_s, "No display", "NoDisplay=true\n");
    fixture.desktop(u"hidden"_s, "Hidden", "Hidden=true\n");
    fixture.desktop(u"other-desktop"_s, "Other desktop", "OnlyShowIn=GNOME;\n");
    fixture.desktop(u"excluded-desktop"_s, "Excluded desktop", "NotShowIn=KDE;\n");
    fixture.desktop(u"dbus-app"_s, "D-Bus", "Exec=/fixture/login\n");
    fixture.cgroup(u"app-login\\x2dapp@autostart.service"_s, "100\n");
    fixture.cgroup(u"app-nodisplay@autostart.service"_s, "101\n");
    fixture.cgroup(u"app-hidden@autostart.service"_s, "102\n");
    fixture.cgroup(u"app-other\\x2ddesktop@autostart.service"_s, "103\n");
    fixture.cgroup(u"app-excluded\\x2ddesktop@autostart.service"_s, "104\n");
    fixture.cgroup(u"app-dbus-app@autostart.service"_s, "105\n");
    fixture.cgroup(u"app-missing-login\\x2dapp@autostart.service"_s, "106\n");
    for (int pid = 100; pid <= 106; ++pid) {
        fixture.appProcess(pid, 1, u"/fixture/login"_s);
    }
    fixture.file(u"proc/meminfo"_s, "MemTotal: 10000 kB\nMemAvailable: 5000 kB\n");
    const auto apps = readMemory(fixture.paths, u"System"_s).apps;
    fixture.verifyProcessOwners(apps);
    QCOMPARE(apps.size(), 2);
    QCOMPARE(apps[0].id, u"login-app"_s);
    QCOMPARE(apps[0].pids, QSet<QString>{u"100"_s});
    QCOMPARE(apps[0].kib, 100);
    QVERIFY(apps[1].id.isEmpty());
    QCOMPARE(apps[1].kib, 4990);
}

void SystemDataTest::attributionCache()
{
    Fixture fixture;
    fixture.mount(u"self"_s);
    fixture.desktop(u"terminal"_s, "Terminal", "Exec=/fixture/terminal\n");
    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor\n");
    const auto scope = u"app-terminal-10.scope"_s;
    fixture.cgroup(scope, "10\n20\n");
    fixture.appProcess(10, 1, u"/fixture/terminal"_s);
    fixture.appProcess(20, 10, u"/fixture/editor"_s);
    AttributionReads reads;
    attributionReads = &reads;
    const auto reset = qScopeGuard([] { attributionReads = nullptr; });
    MemoryCollector collector(fixture.paths);
    MemoryCollector attribution(fixture.paths);
    const auto read = [&] {
        const auto apps = collector.read(u"System"_s, {}, MemoryCollector::PssMode::Scheduled).apps;
        fixture.verifyProcessOwners(attribution, apps);
        return apps;
    };
    QCOMPARE(read().size(), 3);
    QCOMPARE(reads.executables, 2);
    QCOMPARE(reads.namespaces, 2); // self and the editor
    reads = {};
    QCOMPARE(read().size(), 3);
    QCOMPARE(reads.executables, 0);
    QCOMPARE(reads.namespaces, 0);
    fixture.appProcess(21, 20, u"/fixture/helper"_s);
    fixture.cgroup(scope, "10\n20\n21\n");
    const QSet<QString> withChild{u"20"_s, u"21"_s};
    QCOMPARE(read()[0].pids, withChild);
    QCOMPARE(reads.executables, 1);
    QCOMPARE(reads.namespaces, 1);
    reads = {};
    QVERIFY(QFile::remove(fixture.dir.filePath(u"proc/21/exe"_s)));
    fixture.proc(21, 10, u"/fixture/terminal"_s);
    fixture.stat(21, 10, 0, 11);
    QCOMPARE(read()[0].pids, QSet<QString>{u"20"_s});
    QCOMPARE(reads.executables, 1);
    QCOMPARE(reads.namespaces, 0);
    reads = {};
    QVERIFY(QFile::remove(fixture.dir.filePath(u"proc/21/exe"_s)));
    fixture.proc(21, 10, u"/fixture/editor"_s);
    fixture.stat(21, 10, 0, 11, "Editor");
    QCOMPARE(read()[0].pids, withChild);
    QCOMPARE(reads.executables, 1);
    QCOMPARE(reads.namespaces, 1);
}

void SystemDataTest::attributionOnlyReads()
{
    Fixture fixture;
    fixture.mount(u"self"_s);
    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor\n");
    const auto unit = u"app-editor-10.scope"_s;
    fixture.cgroup(unit, "10\n");
    fixture.appProcess(10, 1, u"/fixture/editor"_s);
    QFile cpu(fixture.paths.path(u"sys/fs/cgroup/user.slice/user-%1.slice/user@%1.service/app.slice/%2/cpu.stat"_s
                                  .arg(fixture.paths.uid).arg(unit)));
    QVERIFY(cpu.open(QIODevice::WriteOnly));
    QVERIFY(cpu.write("usage_usec 20\n") > 0);
    cpu.close();
    fixture.file(u"proc/swaps"_s, SwapHeader);
    fixture.file(u"proc/stat"_s, "cpu 1 0 0 1\n");
    fixture.file(u"proc/meminfo"_s, "MemTotal: 50000 kB\nMemAvailable: 10000 kB\n");
    MemoryCollector collector(fixture.paths);
    const auto applicationRows = collector.read(u"System"_s).apps;
    QCOMPARE(applicationRows.size(), 2);

    const int watch = ::inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    QVERIFY(watch >= 0);
    const auto close = qScopeGuard([watch] { ::close(watch); });
    for (const auto &path : {cpu.fileName(), fixture.paths.path(u"proc/swaps"_s),
                             fixture.paths.path(u"proc/10/smaps_rollup"_s),
                             fixture.paths.path(u"proc/stat"_s), fixture.paths.path(u"proc/meminfo"_s)}) {
        QVERIFY(::inotify_add_watch(watch, QFile::encodeName(path).constData(), IN_OPEN) >= 0);
    }
    AttributionReads links;
    attributionReads = &links;
    const auto reset = qScopeGuard([] { attributionReads = nullptr; });
    const QHash<uint, QString> expected{{10, u"editor"_s}};
    QCOMPARE(collector.readProcessOwners(), expected);
    QCOMPARE(links.executables, 0);
    QCOMPARE(links.namespaces, 0);
    char events[4096];
    QCOMPARE(::read(watch, events, sizeof(events)), -1);
    QCOMPARE(errno, EAGAIN);

    // Positive control for the I/O sentinel.
    collector.read(u"System"_s);
    QVERIFY(::read(watch, events, sizeof(events)) > 0);
    QVERIFY(::inotify_add_watch(watch, QFile::encodeName(fixture.paths.path(u"proc/10/stat"_s)).constData(),
                               IN_OPEN) >= 0);
    const QList<MemoryCollector::OwnerProcess> capture{{10, 1, 10, qHash(QByteArrayView("worker")),
                                                        u"/fixture/editor"_s, false}};
    QCOMPARE(collector.readProcessOwners({}, &capture), expected);
    QCOMPARE(::read(watch, events, sizeof(events)), -1);
    QCOMPARE(errno, EAGAIN);
}

void SystemDataTest::sharedExecutableAttribution()
{
    Fixture fixture;
    fixture.desktop(u"terminal"_s, "Terminal", "Exec=/fixture/terminal\n");
    fixture.cgroup(u"app-terminal-100.scope"_s, "100\n101\n");
    fixture.cgroup(u"arch-update-notification.service"_s, "200\n201\n");
    fixture.cgroup(u"app-unknown-300.scope"_s, "300\n301\n");
    fixture.proc(100, 1, u"/fixture/terminal"_s);
    fixture.proc(101, 100, u"/usr/bin/bash"_s);
    fixture.proc(200, 1, u"/usr/bin/bash"_s);
    fixture.proc(201, 200, u"/usr/bin/sleep"_s);
    fixture.proc(300, 1, u"/usr/bin/bash"_s);
    // A child split into another app scope still belongs to the terminal.
    fixture.proc(301, 101, u"/usr/bin/bash"_s);
    fixture.pss(100, 1000);
    fixture.pss(101, 100);
    fixture.pss(200, 3000);
    fixture.pss(201, 5000);
    fixture.pss(300, 2000);
    fixture.pss(301, 100);
    const auto apps = readMemory(fixture.paths, u"Linux"_s).apps;
    fixture.verifyProcessOwners(apps);
    QCOMPARE(apps.size(), 2);
    QCOMPARE(apps[1].id, u"terminal"_s);
    QCOMPARE(apps[1].kib, 1200);
}

void SystemDataTest::excludesDbusSubtree_data()
{
    QTest::addColumn<bool>("matchedAppScope");
    QTest::newRow("systemd-matching") << true;
    QTest::newRow("systemd-unmatched-only") << false;
}

void SystemDataTest::excludesDbusSubtree()
{
    QFETCH(bool, matchedAppScope);
    Fixture fixture;
    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor\n");
    fixture.desktop(u"helper"_s, "Helper", "Exec=/fixture/helper\n");
    const auto dbus = u"nested.slice/app-dbus\\x2d:1.2\\x2dorg.example.Helper.slice/"_s;
    fixture.cgroup(dbus + u"dbus-:1.2-org.example.Helper@0.service"_s, "200\n");
    fixture.cgroup(dbus + u"nested.slice/app-helper-201.scope"_s, "201\n");
    fixture.cgroup(u"app-unknown-202.scope"_s, "202\n");
    if (matchedAppScope) {
        fixture.cgroup(u"app-editor-100.scope"_s, "100\n");
    }
    fixture.proc(100, 1, u"/fixture/editor"_s);
    fixture.proc(200, 1, u"/fixture/helper"_s);
    fixture.proc(201, 200, u"/fixture/helper"_s);
    fixture.proc(202, 200, u"/fixture/editor"_s);
    fixture.pss(100, 1200);
    fixture.pss(200, 3000);
    fixture.pss(201, 5000);
    fixture.pss(202, 2000);
    const auto apps = readMemory(fixture.paths, u"Linux"_s).apps;
    fixture.verifyProcessOwners(apps);
    QCOMPARE(apps.size(), matchedAppScope ? 2 : 1);
    if (matchedAppScope) {
        QCOMPARE(apps[0].id, u"editor"_s);
        QCOMPARE(apps[0].kib, 1200);
    }
}

void SystemDataTest::zombieAndCache()
{
    Fixture fixture;
    fixture.desktop(u"app"_s, "Old");
    fixture.cgroup(u"app-app-123.scope"_s, "100\n101\n");
    fixture.pss(100, 100);
    fixture.file(u"proc/101/stat"_s, "101 (child) Z 100 0 0\n");
    fixture.file(u"proc/101/smaps_rollup"_s, {});
    MemoryCollector collector(fixture.paths);
    const auto first = collector.read(u"Linux"_s).apps;
    QCOMPARE(first.size(), 2);
    QVERIFY(!first[0].partial);
    QVERIFY(!first[1].partial);
    QCOMPARE(first[1].name, u"Old"_s);
    fixture.desktop(u"app"_s, "Renamed application");
    const auto second = collector.read(u"Linux"_s).apps;
    QCOMPARE(second[1].name, u"Renamed application"_s);
}

void SystemDataTest::directoryCacheAndParser()
{
    Fixture fixture;
    // Exercise CRLF, extra trailing tokens, overflow, and negative values.
    fixture.file(u"proc/meminfo"_s,
                 "MemTotal: 10000 kB\r\n"
                 "MemAvailable: 6000 kB\r\n"
                 "Bogus: 10 kB extra\n"
                 "Negative: -5 kB\n");
    fixture.cgroup(u"app-later-100.scope"_s, "100\n");
    fixture.pss(100, 400);
    MemoryCollector collector(fixture.paths);
    // First read: applications directory does not exist yet.
    const auto before = collector.read(u"Linux"_s);
    fixture.verifyProcessOwners(before.apps);
    QCOMPARE(before.total, 10000);
    QCOMPARE(before.available, 6000);
    QCOMPARE(before.apps.size(), 1);

    // Create applications directory and add a desktop file: cache must notice immediately.
    fixture.desktop(u"later"_s, "Later App", "Exec=/fixture/later\n");
    const auto afterAdd = collector.read(u"Linux"_s);
    fixture.verifyProcessOwners(afterAdd.apps);
    QCOMPARE(afterAdd.apps.size(), 2);
    QCOMPARE(afterAdd.apps[0].id, u"later"_s);
    QCOMPARE(afterAdd.apps[0].kib, 400);

    // Also add a desktop file in a subdirectory and a process matching via cached launcher index.
    fixture.desktop(u"sub/tool"_s, "Sub Tool", "Exec=/fixture/subtool\n");
    fixture.cgroup(u"app-unknown-200.scope"_s, "200\n");
    fixture.proc(200, 1, u"/fixture/subtool"_s);
    fixture.file(u"proc/200/smaps_rollup"_s, "Pss: 300 kB\r\nPss_File: 500 kB\r\n");
    const auto afterSub = collector.read(u"Linux"_s);
    fixture.verifyProcessOwners(afterSub.apps);
    QCOMPARE(afterSub.apps.size(), 3);
    QCOMPARE(afterSub.apps[2].id, u"sub-tool"_s);
    QCOMPARE(afterSub.apps[2].kib, 300);

    // Remove the desktop file: cache must drop it on the next read.
    QVERIFY(QFile::remove(fixture.dir.filePath(u"usr/share/applications/later.desktop"_s)));
    const auto afterRemove = collector.read(u"Linux"_s);
    fixture.verifyProcessOwners(afterRemove.apps);
    QCOMPARE(afterRemove.apps.size(), 2);
    QCOMPARE(afterRemove.apps[1].id, u"sub-tool"_s);
}

void SystemDataTest::launcherMetadataChanges()
{
    Fixture fixture;
    fixture.file(u"proc/meminfo"_s, "MemTotal: 10000 kB\nMemAvailable: 5000 kB\n");
    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor-old\n");
    fixture.cgroup(u"app-unknown-100.scope"_s, "100\n");
    fixture.proc(100, 1, u"/fixture/editor-old"_s);
    fixture.pss(100, 400);

    MemoryCollector collector(fixture.paths);
    const auto verifyVisible = [&] {
        const auto apps = collector.read(u"System"_s).apps;
        fixture.verifyProcessOwners(apps);
        QCOMPARE(apps.size(), 2);
        QCOMPARE(apps[0].id, u"editor"_s);
        QCOMPARE(apps[0].name, u"Editor"_s);
        QCOMPARE(apps[0].kib, 400);
        QCOMPARE(apps[1].kib, 4690);
    };
    verifyVisible();

    // Modify the desktop file in place, with no change to its directory.
    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor-replacement\n");
    QVERIFY(QFile::remove(fixture.dir.filePath(u"proc/100/exe"_s)));
    fixture.proc(100, 1, u"/fixture/editor-replacement"_s);
    verifyVisible();

    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor-replacement\nHidden=true\n");
    const auto hidden = collector.read(u"System"_s).apps;
    fixture.verifyProcessOwners(hidden);
    QCOMPARE(hidden.size(), 1);
    QVERIFY(hidden[0].id.isEmpty());
    QCOMPARE(hidden[0].kib, 5000);

    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor-replacement\n");
    verifyVisible();
}

void SystemDataTest::desktopLinkTargets_data()
{
    QTest::addColumn<bool>("lowerPriorityEntry");
    QTest::newRow("only-link") << false;
    QTest::newRow("with-system-entry") << true;
}

void SystemDataTest::desktopLinkTargets()
{
    QFETCH(bool, lowerPriorityEntry);
    Fixture fixture;
    const auto link = fixture.dir.filePath(u"user-data/applications/link.desktop"_s);
    const auto target = fixture.dir.filePath(u"external/target.desktop"_s);
    QVERIFY(QDir().mkpath(QFileInfo(link).absolutePath()));
    QVERIFY(QFile::link(target, link));
    if (lowerPriorityEntry) {
        fixture.desktop(u"link"_s, "Lower priority");
    }
    fixture.cgroup(u"app-link-100.scope"_s, "100\n");
    fixture.pss(100, 400);

    MemoryCollector collector(fixture.paths);
    const auto verifyUnavailable = [&] {
        const auto apps = collector.read(u"System"_s).apps;
        fixture.verifyProcessOwners(apps);
        QCOMPARE(apps.size(), lowerPriorityEntry ? 2 : 1);
        if (lowerPriorityEntry) {
            QCOMPARE(apps[0].id, u"link"_s);
            QCOMPARE(apps[0].name, u"Lower priority"_s);
        }
    };
    verifyUnavailable();

    fixture.file(u"external/target.desktop"_s, "[Desktop Entry]\nType=Application\nName=Higher priority\n");
    const auto available = collector.read(u"System"_s).apps;
    fixture.verifyProcessOwners(available);
    QCOMPARE(available.size(), 2);
    QCOMPARE(available[0].id, u"link"_s);
    QCOMPARE(available[0].name, u"Higher priority"_s);
    QCOMPARE(available[0].kib, 400);

    QVERIFY(QFile::remove(target));
    verifyUnavailable();
}

void SystemDataTest::desktopOfSession_data()
{
    QTest::addColumn<QString>("session"); // XDG_CURRENT_DESKTOP
    QTest::addColumn<QStringList>("links"); // "link target", and "stale" if the target is missing.
    QTest::addColumn<QString>("expected");
    const QStringList none, arch{u"usr/lib/liblxqt.so.2 liblxqt.so.2.5.1"_s};
    // Plasma is installed in every row.
    QTest::newRow("plasma") << u"KDE"_s << none << u"KDE Plasma 6.8.3"_s;
    QTest::newRow("plasma, LXQt installed") << u"KDE"_s << arch << u"KDE Plasma 6.8.3"_s;
    QTest::newRow("plasma after another name") << u"wlroots:KDE"_s << arch << u"KDE Plasma 6.8.3"_s;
    QTest::newRow("LXQt") << u"LXQt"_s << arch << u"LXQt 2.5.1"_s;
    QTest::newRow("LXQt on labwc") << u"LXQt:labwc:wlroots"_s << arch << u"LXQt 2.5.1"_s;
    QTest::newRow("LXQt on KWin") << u"LXQt:kwin_wayland"_s << arch << u"LXQt 2.5.1"_s;
    QTest::newRow("LXQt after another name") << u"wlroots:LXQt"_s << arch << u"LXQt 2.5.1"_s;
    QTest::newRow("Debian") << u"LXQt"_s << QStringList{u"usr/lib/x86_64-linux-gnu/liblxqt.so.2 liblxqt.so.2.1.0"_s} << u"LXQt 2.1.0"_s;
    QTest::newRow("Fedora") << u"LXQt"_s << QStringList{u"usr/lib64/liblxqt.so.2 liblxqt.so.2.5.0"_s} << u"LXQt 2.5.0"_s;
    QTest::newRow("no library") << u"LXQt"_s << none << u"LXQt"_s;
    QTest::newRow("stale link") << u"LXQt"_s << QStringList{u"usr/lib/liblxqt.so.2 liblxqt.so.2.1.0 stale"_s} << u"LXQt"_s;
    QTest::newRow("stale link before the library") << u"LXQt"_s
        << QStringList{u"usr/lib64/liblxqt.so.2 liblxqt.so.2.1.0 stale"_s, arch.first()} << u"LXQt 2.5.1"_s;
    QTest::newRow("only the major version") << u"LXQt"_s << QStringList{u"usr/lib/liblxqt.so.2 real/liblxqt.so.2"_s} << u"LXQt"_s;
    QTest::newRow("no version") << u"LXQt"_s << QStringList{u"usr/lib/liblxqt.so.2 liblxqt.so.old"_s} << u"LXQt"_s;
    QTest::newRow("half a version") << u"LXQt"_s << QStringList{u"usr/lib/liblxqt.so.2 liblxqt.so.2.9.old"_s} << u"LXQt"_s;
    QTest::newRow("another library") << u"LXQt"_s << QStringList{u"usr/lib/liblxqt.so.2 other.so.7.7.7"_s} << u"LXQt"_s;
    QTest::newRow("another desktop") << u"sway:wlroots"_s << arch << QString();
    QTest::newRow("similar names") << u"KDE4:NotLXQt:lxqt:kde"_s << arch << QString();
    QTest::newRow("no session") << QString() << arch << QString();
}

void SystemDataTest::desktopOfSession()
{
    QFETCH(QString, session);
    QFETCH(QStringList, links);
    QFETCH(QString, expected);
    Fixture fixture;
    fixture.paths.desktops = session.split(u':', Qt::SkipEmptyParts);
    fixture.file(u"usr/share/wayland-sessions/plasma.desktop"_s,
                 "[Desktop Entry]\nName=Plasma\nX-KDE-PluginInfo-Version=6.8.3\n");
    for (const auto &entry : links) {
        const auto parts = entry.split(u' ');
        const auto directory = QFileInfo(parts[0]).path() + u'/';
        if (parts.size() == 2)
            fixture.file(directory + parts[1], {});
        QVERIFY(QDir().mkpath(fixture.dir.filePath(directory)));
        QVERIFY(QFile::link(parts[1], fixture.dir.filePath(parts[0])));
    }
    QCOMPARE(desktop(fixture.paths), expected);
}

void SystemDataTest::cancelVersion()
{
    Fixture fixture;
    fixture.file(u"plasmashell"_s, "#!/bin/sh\nexec sleep 10\n");
    fixture.paths.plasmaShell = fixture.dir.filePath(u"plasmashell"_s);
    QVERIFY(QFile::setPermissions(fixture.paths.plasmaShell, QFileDevice::ReadOwner | QFileDevice::ExeOwner));
    using namespace std::chrono_literals;
    for (const bool cancel : {false, true}) {
        QElapsedTimer elapsed;
        elapsed.start();
        std::stop_source stop;
        std::jthread cancelThread;
        if (cancel) {
            cancelThread = std::jthread([&] { std::this_thread::sleep_for(80ms); stop.request_stop(); });
        }
        QCOMPARE(desktop(fixture.paths, stop.get_token()), u"KDE Plasma"_s);
        QVERIFY(elapsed.elapsed() < (cancel ? 800 : 1000));
    }
}

void SystemDataTest::unavailableMemory()
{
    Fixture fixture;
    fixture.file(u"proc/meminfo"_s, "MemTotal: 10 GB\nMemAvailable: unknown kB\n");
    const auto memory = readMemory(fixture.paths, u"Linux"_s);
    QVERIFY(!memory.total);
    QVERIFY(!memory.available);
    QVERIFY(!memory.swaps);
    QCOMPARE(memory.apps.size(), 1);
    QVERIFY(!memory.apps.front().kib);
}

void SystemDataTest::plasmaFallback()
{
    Fixture fixture;
    const auto path = u"plasmashell"_s;
    fixture.file(path, "#!/bin/sh\n[ \"$1\" = --version ] && printf 'plasmashell 6.8.3\\n'\n");
    fixture.paths.plasmaShell = fixture.dir.filePath(path);
    QVERIFY(QFile::setPermissions(fixture.paths.plasmaShell, QFileDevice::ReadOwner | QFileDevice::ExeOwner));
    QCOMPARE(desktop(fixture.paths), u"KDE Plasma 6.8.3"_s);
}

void SystemDataTest::cpuModel()
{
    {
        Fixture f;
        f.file(u"proc/cpuinfo"_s,
               "processor\t: 0\nvendor_id\t: GenuineIntel\nmodel name\t: Intel(R) Core(TM) Ultra 7 270K Plus\n\n"
               "processor\t: 1\nmodel name\t: Should Not Be Read\n");
        const auto info = readMachineInfo(f.paths);
        QCOMPARE(info.cpuModel, u"Intel Core Ultra 7 270K Plus"_s);
        QCOMPARE(info.cpuRawModel, u"Intel(R) Core(TM) Ultra 7 270K Plus"_s);
    }
    {
        Fixture f;
        f.file(u"proc/cpuinfo"_s, "processor\t: 0\nmodel name\t: AMD Ryzen 9 5950X 16-Core Processor\n");
        QCOMPARE(readMachineInfo(f.paths).cpuModel, u"AMD Ryzen 9 5950X"_s);
    }
    {
        Fixture f;
        f.file(u"proc/cpuinfo"_s, "processor\t: 0\nmodel name\t: Intel(R) Core(TM) i7-8700 CPU @ 3.20GHz\n");
        QCOMPARE(readMachineInfo(f.paths).cpuModel, u"Intel Core i7-8700"_s);
    }
    {
        Fixture f;
        f.file(u"proc/cpuinfo"_s, "processor\t: 0\nmodel name\t: AMD Ryzen 7 5700G with Radeon Graphics\n");
        QCOMPARE(readMachineInfo(f.paths).cpuModel, u"AMD Ryzen 7 5700G"_s);
    }
    {
        Fixture f;
        f.file(u"proc/cpuinfo"_s, "processor\t: 0\nmodel name\t: AMD Ryzen 5 4600H w/ Radeon Vega Graphics\n");
        QCOMPARE(readMachineInfo(f.paths).cpuModel, u"AMD Ryzen 5 4600H"_s);
    }
    {
        Fixture f;
        f.file(u"proc/cpuinfo"_s, "processor\t: 0\nmodel name\t:   Intel(R)   Core(tm)  i5-12400   Processor  \n");
        QCOMPARE(readMachineInfo(f.paths).cpuModel, u"Intel Core i5-12400"_s);
    }
    {
        // Arm without model name: never fall back to devicetree board model or generic Processor/Hardware (#11).
        Fixture f;
        f.file(u"proc/cpuinfo"_s,
               "Processor\t: AArch64 Processor rev 4 (aarch64)\n"
               "CPU implementer\t: 0x41\n"
               "Hardware\t: BCM2712\n");
        f.file(u"sys/firmware/devicetree/base/model"_s, "Raspberry Pi 5 Model B Rev 1.0\0");
        const auto info = readMachineInfo(f.paths);
        QCOMPARE(info.cpuModel, u"Unknown processor"_s);
        QVERIFY(info.cpuRawModel.isEmpty());
    }
    {
        // Missing cpuinfo.
        Fixture f;
        const auto info = readMachineInfo(f.paths);
        QCOMPARE(info.cpuModel, u"Unknown processor"_s);
        QVERIFY(info.cpuRawModel.isEmpty());
    }
    {
        // Pre-cancelled stop token stops reading early.
        Fixture f;
        f.file(u"proc/cpuinfo"_s, "processor\t: 0\nmodel name\t: Intel(R) Core(TM) Ultra 7 270K Plus\n");
        f.file(u"sys/devices/system/cpu/online"_s, "0-3\n");
        std::stop_source stop;
        stop.request_stop();
        const auto info = readMachineInfo(f.paths, stop.get_token());
        QVERIFY(info.cpuRawModel.isEmpty());
        QVERIFY(!info.cpuThreads);
        QVERIFY(info.gpus.isEmpty());
    }
}

void SystemDataTest::cpuTopology()
{
    const auto writeFlatCores = [](Fixture &f, int count, const QString &file = u"core_cpus_list"_s) {
        f.file(u"sys/devices/system/cpu/online"_s, QByteArray("0-") + QByteArray::number(count - 1) + "\n");
        f.file(u"sys/devices/system/cpu/present"_s, QByteArray("0-") + QByteArray::number(count - 1) + "\n");
        for (int i = 0; i < count; ++i) {
            f.file(u"sys/devices/system/cpu/cpu%1/topology/%2"_s.arg(i).arg(file),
                   QByteArray::number(i) + "\n");
        }
    };

    // 1. This machine: 8 P + 16 E, 24 threads, capacities 1024/1012/768.
    {
        Fixture f;
        writeFlatCores(f, 24);
        f.file(u"sys/devices/cpu_core/cpus"_s, "0-7\n");
        f.file(u"sys/devices/cpu_atom/cpus"_s, "8-23\n");
        for (int i = 0; i < 24; ++i) {
            const QByteArray cap = (i == 1 || i == 4) ? "1024\n" : (i < 8 ? "1012\n" : "768\n");
            f.file(u"sys/devices/system/cpu/cpu%1/cpu_capacity"_s.arg(i), cap);
        }
        const auto info = readMachineInfo(f.paths);
        QCOMPARE(info.cpuCores, std::optional<int>(24));
        QCOMPARE(info.cpuThreads, std::optional<int>(24));
        QCOMPARE(info.performanceCores, std::optional<int>(8));
        QCOMPARE(info.efficiencyCores, std::optional<int>(16));
        QCOMPARE(info.offlineCpus, std::optional<int>(0));
    }

    // 2. Alder Lake style: 8 P (2 threads each: 0-15) + 8 E (16-23) = 16 cores, 24 threads.
    {
        Fixture f;
        f.file(u"sys/devices/system/cpu/online"_s, "0-23\n");
        f.file(u"sys/devices/system/cpu/present"_s, "0-23\n");
        for (int p = 0; p < 8; ++p) {
            const auto pair = QByteArray::number(2 * p) + "," + QByteArray::number(2 * p + 1) + "\n";
            f.file(u"sys/devices/system/cpu/cpu%1/topology/core_cpus_list"_s.arg(2 * p), pair);
            f.file(u"sys/devices/system/cpu/cpu%1/topology/core_cpus_list"_s.arg(2 * p + 1), pair);
        }
        for (int e = 16; e < 24; ++e) {
            f.file(u"sys/devices/system/cpu/cpu%1/topology/core_cpus_list"_s.arg(e), QByteArray::number(e) + "\n");
        }
        f.file(u"sys/devices/cpu_core/cpus"_s, "0-15\n");
        f.file(u"sys/devices/cpu_atom/cpus"_s, "16-23\n");
        const auto info = readMachineInfo(f.paths);
        QCOMPARE(info.cpuCores, std::optional<int>(16));
        QCOMPARE(info.cpuThreads, std::optional<int>(24));
        QCOMPARE(info.performanceCores, std::optional<int>(8));
        QCOMPARE(info.efficiencyCores, std::optional<int>(8));
    }

    // 3. Plain SMT (8 cores, 16 threads) using legacy thread_siblings_list fallback.
    {
        Fixture f;
        f.file(u"sys/devices/system/cpu/online"_s, "0-15\n");
        for (int c = 0; c < 8; ++c) {
            const auto pair = QByteArray::number(c) + "," + QByteArray::number(c + 8) + "\n";
            f.file(u"sys/devices/system/cpu/cpu%1/topology/thread_siblings_list"_s.arg(c), pair);
            f.file(u"sys/devices/system/cpu/cpu%1/topology/thread_siblings_list"_s.arg(c + 8), pair);
        }
        const auto info = readMachineInfo(f.paths);
        QCOMPARE(info.cpuCores, std::optional<int>(8));
        QCOMPARE(info.cpuThreads, std::optional<int>(16));
        QVERIFY(!info.performanceCores);
        QVERIFY(!info.efficiencyCores);
    }

    // 4. No SMT (8 cores, 8 threads) with favored capacities (1024/1012) and no PMU masks -> no P/E split (#7).
    {
        Fixture f;
        writeFlatCores(f, 8);
        for (int i = 0; i < 8; ++i) {
            f.file(u"sys/devices/system/cpu/cpu%1/cpu_capacity"_s.arg(i), i < 2 ? "1024\n" : "1012\n");
        }
        const auto info = readMachineInfo(f.paths);
        QCOMPARE(info.cpuCores, std::optional<int>(8));
        QCOMPARE(info.cpuThreads, std::optional<int>(8));
        QVERIFY(!info.performanceCores);
        QVERIFY(!info.efficiencyCores);
    }

    // 5. Invalid PMU masks: overlap, missing CPU, and splitting SMT siblings -> no P/E split.
    for (int mode = 0; mode < 3; ++mode) {
        Fixture f;
        f.file(u"sys/devices/system/cpu/online"_s, "0-3\n");
        f.file(u"sys/devices/system/cpu/cpu0/topology/core_cpus_list"_s, "0,1\n");
        f.file(u"sys/devices/system/cpu/cpu1/topology/core_cpus_list"_s, "0,1\n");
        f.file(u"sys/devices/system/cpu/cpu2/topology/core_cpus_list"_s, "2\n");
        f.file(u"sys/devices/system/cpu/cpu3/topology/core_cpus_list"_s, "3\n");
        if (mode == 0) { // overlap
            f.file(u"sys/devices/cpu_core/cpus"_s, "0-2\n");
            f.file(u"sys/devices/cpu_atom/cpus"_s, "2-3\n");
        } else if (mode == 1) { // miss CPU 3
            f.file(u"sys/devices/cpu_core/cpus"_s, "0-1\n");
            f.file(u"sys/devices/cpu_atom/cpus"_s, "2\n");
        } else { // split SMT siblings 0 and 1
            f.file(u"sys/devices/cpu_core/cpus"_s, "0,2\n");
            f.file(u"sys/devices/cpu_atom/cpus"_s, "1,3\n");
        }
        const auto info = readMachineInfo(f.paths);
        QCOMPARE(info.cpuCores, std::optional<int>(3));
        QCOMPARE(info.cpuThreads, std::optional<int>(4));
        QVERIFY(!info.performanceCores);
        QVERIFY(!info.efficiencyCores);
    }

    // 6. Offline CPUs = present - online (not possible); PMU masks intersected with online.
    {
        Fixture f;
        f.file(u"sys/devices/system/cpu/possible"_s, "0-63\n");
        f.file(u"sys/devices/system/cpu/present"_s, "0-7\n");
        f.file(u"sys/devices/system/cpu/online"_s, "0-5\n");
        for (int i = 0; i < 6; ++i) {
            f.file(u"sys/devices/system/cpu/cpu%1/topology/core_cpus_list"_s.arg(i), QByteArray::number(i) + "\n");
        }
        f.file(u"sys/devices/cpu_core/cpus"_s, "0-3\n");
        f.file(u"sys/devices/cpu_atom/cpus"_s, "4-7\n");
        const auto info = readMachineInfo(f.paths);
        QCOMPARE(info.cpuCores, std::optional<int>(6));
        QCOMPARE(info.cpuThreads, std::optional<int>(6));
        QCOMPARE(info.performanceCores, std::optional<int>(4));
        QCOMPARE(info.efficiencyCores, std::optional<int>(2));
        QCOMPARE(info.offlineCpus, std::optional<int>(2));
    }

    // 7. Missing topology files -> core count unknown.
    {
        Fixture f;
        f.file(u"sys/devices/system/cpu/online"_s, "0-3\n");
        const auto info = readMachineInfo(f.paths);
        QCOMPARE(info.cpuThreads, std::optional<int>(4));
        QVERIFY(!info.cpuCores);
    }
}

void SystemDataTest::cpuTopologyDetails()
{
    Fixture f;
    f.file(u"proc/cpuinfo"_s, "vendor_id : GenuineIntel\n");
    f.file(u"sys/devices/system/cpu/present"_s, "0-31\n");
    f.file(u"sys/devices/system/cpu/online"_s, "0-30\n");
    f.file(u"sys/devices/cpu_core/cpus"_s, "0-7,16-23\n");
    f.file(u"sys/devices/cpu_atom/cpus"_s, "8-15,24-31\n");
    for (int cpu = 0; cpu < 32; ++cpu) {
        const auto base = u"sys/devices/system/cpu/cpu%1/"_s.arg(cpu);
        const int low = cpu % 16;
        const bool p = low < 8;
        const bool favored = p && (low == 1 || low == 4);
        const QByteArray members = p ? QByteArray::number(low + 16) + ',' + QByteArray::number(low)
                                     : QByteArray::number(cpu);
        f.file(base + u"topology/core_cpus_list"_s, members + '\n');
        f.file(base + u"topology/physical_package_id"_s, "0\n");
        f.file(base + u"topology/core_id"_s, QByteArray::number(p ? low : cpu) + '\n');
        if (p) {
            f.file(base + u"acpi_cppc/highest_perf"_s, favored ? "88\n" : "87\n");
        }
        if (cpu != 31) {
            f.file(base + u"cpufreq/cpuinfo_max_freq"_s, favored ? "5500000\n" : p ? "5400000\n" : "4700000\n");
            f.file(base + u"cpufreq/base_frequency"_s, p ? "3700000\n" : "3200000\n");
        }
    }
    const auto info = readMachineInfo(f.paths);
    QCOMPARE(info.cpuThreads, 31);
    QCOMPARE(info.performanceCores, 8);
    QCOMPARE(info.efficiencyCores, 15);
    QCOMPARE(info.cpuTopology.size(), 32);
    const auto &low = info.cpuTopology[1];
    const auto &high = info.cpuTopology[17];
    QCOMPARE(low.kind, CpuKind::Performance);
    QCOMPARE(low.packageId, 0);
    QCOMPARE(low.coreId, 1);
    QCOMPARE(low.siblingIndex, 1);
    QCOMPARE(high.siblingIndex, 0);
    QCOMPARE(low.siblingLeader, 17);
    QCOMPARE(high.siblingLeader, 17);
    QVERIFY(low.favored && high.favored);
    QCOMPARE(low.maxKHz, 5500000u);
    QCOMPARE(low.baseKHz, 3700000u);
    const auto &offline = info.cpuTopology[31];
    QCOMPARE(offline.cpu, 31);
    QCOMPARE(offline.online, false);
    QCOMPARE(offline.kind, CpuKind::Efficiency);
    QVERIFY(!offline.maxKHz && !offline.baseKHz);
    QCOMPARE(info.favoredPClocks.maxKHz, 5500000u);
    QCOMPARE(info.otherPClocks.maxKHz, 5400000u);
    QCOMPARE(info.eClocks.maxKHz, 4700000u);
    QCOMPARE(info.eClocks.baseKHz, 3200000u);

    Fixture plain;
    plain.file(u"sys/devices/system/cpu/present"_s, "0-1\n");
    plain.file(u"sys/devices/system/cpu/online"_s, "1\n");
    plain.file(u"sys/devices/system/cpu/cpu1/cpufreq/cpuinfo_max_freq"_s, "4600000\n");
    const auto missing = readMachineInfo(plain.paths);
    QCOMPARE(missing.cpuTopology.size(), 2);
    QCOMPARE(missing.cpuTopology[0].online, false);
    QCOMPARE(missing.cpuTopology[1].online, true);
    QCOMPARE(missing.cpuTopology[1].kind, CpuKind::Plain);
    QVERIFY(!missing.cpuTopology[1].coreId && !missing.cpuTopology[1].siblingIndex);
    QCOMPARE(missing.plainClocks.maxKHz, 4600000u);
}

void SystemDataTest::favoredCores()
{
    const auto makeIntelHybrid = [](Fixture &f) {
        f.file(u"proc/cpuinfo"_s,
               "processor\t: 0\nvendor_id\t: GenuineIntel\n"
               "model name\t: Intel(R) Core(TM) Ultra 7 270K Plus\n"
               "flags\t\t: fpu sse hwp hwp_epp\n");
        f.file(u"sys/devices/system/cpu/online"_s, "0-23\n");
        f.file(u"sys/devices/system/cpu/present"_s, "0-23\n");
        for (int i = 0; i < 24; ++i) {
            f.file(u"sys/devices/system/cpu/cpu%1/topology/core_cpus_list"_s.arg(i), QByteArray::number(i) + "\n");
        }
        f.file(u"sys/devices/cpu_core/cpus"_s, "0-7\n");
        f.file(u"sys/devices/cpu_atom/cpus"_s, "8-23\n");
    };

    // 1. This machine: CPPC highest_perf 88 on CPUs 1 & 4, 87 on other P-cores, 66 on E-cores.
    {
        Fixture f;
        makeIntelHybrid(f);
        for (int i = 0; i < 24; ++i) {
            const QByteArray perf = (i == 1 || i == 4) ? "88\n" : (i < 8 ? "87\n" : "66\n");
            f.file(u"sys/devices/system/cpu/cpu%1/acpi_cppc/highest_perf"_s.arg(i), perf);
        }
        const auto info = readMachineInfo(f.paths);
        QVERIFY(info.favoredCores.has_value());
        QCOMPARE(info.favoredCores->count, 2);
        QCOMPARE(info.favoredCores->cpus, (QList<int>{1, 4}));
        QCOMPARE(info.favoredCores->source, FavoredCpuInfo::Source::Cppc);
        QCOMPARE(info.favoredCores->highestValue, quint64(88));
        QCOMPARE(info.favoredCores->otherMaxValue, quint64(87));
        QVERIFY(info.favoredCores->fromPerformanceCores);
    }

    // 2. Fallback to cpuinfo_max_freq under intel_pstate + HWP when CPPC is absent.
    {
        Fixture f;
        makeIntelHybrid(f);
        for (int i = 0; i < 24; ++i) {
            f.file(u"sys/devices/system/cpu/cpu%1/cpufreq/scaling_driver"_s.arg(i), "intel_pstate\n");
            const QByteArray freq = (i == 1 || i == 4) ? "5500000\n" : (i < 8 ? "5400000\n" : "4700000\n");
            f.file(u"sys/devices/system/cpu/cpu%1/cpufreq/cpuinfo_max_freq"_s.arg(i), freq);
        }
        const auto info = readMachineInfo(f.paths);
        QVERIFY(info.favoredCores.has_value());
        QCOMPARE(info.favoredCores->count, 2);
        QCOMPARE(info.favoredCores->cpus, (QList<int>{1, 4}));
        QCOMPARE(info.favoredCores->source, FavoredCpuInfo::Source::MaxFreq);
        QCOMPARE(info.favoredCores->highestValue, quint64(5500000));
        QCOMPARE(info.favoredCores->otherMaxValue, quint64(5400000));
    }

    // 3. Hybrid with all P-cores equal (87) and lower E-cores (66) -> none, not 8!
    {
        Fixture f;
        makeIntelHybrid(f);
        for (int i = 0; i < 24; ++i) {
            f.file(u"sys/devices/system/cpu/cpu%1/acpi_cppc/highest_perf"_s.arg(i), i < 8 ? "87\n" : "66\n");
        }
        QVERIFY(!readMachineInfo(f.paths).favoredCores.has_value());
    }

    // 4. Intel hybrid with PMU masks removed (and no /sys/devices/cpu) -> none!
    {
        Fixture f;
        makeIntelHybrid(f);
        QVERIFY(QFile::remove(f.dir.filePath(u"sys/devices/cpu_core/cpus"_s)));
        QVERIFY(QFile::remove(f.dir.filePath(u"sys/devices/cpu_atom/cpus"_s)));
        QVERIFY(QDir(f.dir.filePath(u"sys/devices/cpu_core"_s)).removeRecursively());
        QVERIFY(QDir(f.dir.filePath(u"sys/devices/cpu_atom"_s)).removeRecursively());
        for (int i = 0; i < 24; ++i) {
            f.file(u"sys/devices/system/cpu/cpu%1/acpi_cppc/highest_perf"_s.arg(i), i < 8 ? "87\n" : "66\n");
        }
        QVERIFY(!readMachineInfo(f.paths).favoredCores.has_value());
    }

    // 5. AMD Zen 5 + Zen 5c and dual-CCD X3D -> none (#14).
    for (const bool x3d : {false, true}) {
        Fixture f;
        f.file(u"proc/cpuinfo"_s,
               x3d ? "processor\t: 0\nvendor_id\t: AuthenticAMD\nmodel name\t: AMD Ryzen 9 9950X3D 16-Core Processor\n"
                   : "processor\t: 0\nvendor_id\t: AuthenticAMD\nmodel name\t: AMD Ryzen AI 9 HX 370 w/ Radeon 890M\n");
        const int n = x3d ? 16 : 12;
        f.file(u"sys/devices/system/cpu/online"_s, QByteArray("0-") + QByteArray::number(n - 1) + "\n");
        QVERIFY(QDir().mkpath(f.dir.filePath(u"sys/devices/cpu"_s)));
        for (int i = 0; i < n; ++i) {
            f.file(u"sys/devices/system/cpu/cpu%1/topology/core_cpus_list"_s.arg(i), QByteArray::number(i) + "\n");
            const bool fast = x3d ? (i < 8) : (i < 4);
            f.file(u"sys/devices/system/cpu/cpu%1/acpi_cppc/highest_perf"_s.arg(i), fast ? "196\n" : "130\n");
            f.file(u"sys/devices/system/cpu/cpu%1/cpufreq/scaling_driver"_s.arg(i), "amd-pstate-epp\n");
            f.file(u"sys/devices/system/cpu/cpu%1/cpufreq/cpuinfo_max_freq"_s.arg(i), fast ? "5750000\n" : "3300000\n");
        }
        QVERIFY(!readMachineInfo(f.paths).favoredCores.has_value());
    }

    // 6. Non-hybrid Intel (/sys/devices/cpu exists, no cpu_core/cpu_atom) with SMT favored cores -> counted as cores!
    {
        Fixture f;
        f.file(u"proc/cpuinfo"_s,
               "processor\t: 0\nvendor_id\t: GenuineIntel\nmodel name\t: Intel(R) Core(TM) i9-10900K CPU @ 3.70GHz\n"
               "flags\t\t: fpu hwp\n");
        f.file(u"sys/devices/system/cpu/online"_s, "0-7\n");
        QVERIFY(QDir().mkpath(f.dir.filePath(u"sys/devices/cpu"_s)));
        for (int c = 0; c < 4; ++c) {
            const auto pair = QByteArray::number(2 * c) + "," + QByteArray::number(2 * c + 1) + "\n";
            const QByteArray perf = (c < 2) ? "53\n" : "51\n";
            for (int t : {2 * c, 2 * c + 1}) {
                f.file(u"sys/devices/system/cpu/cpu%1/topology/core_cpus_list"_s.arg(t), pair);
                f.file(u"sys/devices/system/cpu/cpu%1/acpi_cppc/highest_perf"_s.arg(t), perf);
            }
        }
        const auto info = readMachineInfo(f.paths);
        QVERIFY(info.favoredCores.has_value());
        QCOMPARE(info.favoredCores->count, 2);
        QCOMPARE(info.favoredCores->cpus, (QList<int>{0, 1, 2, 3}));
        QVERIFY(!info.favoredCores->fromPerformanceCores);
    }

    // 7. Missing CPPC on one core -> none (and must not fall back to cpuinfo_max_freq!).
    {
        Fixture f;
        makeIntelHybrid(f);
        for (int i = 0; i < 8; ++i) {
            f.file(u"sys/devices/system/cpu/cpu%1/cpufreq/scaling_driver"_s.arg(i), "intel_pstate\n");
            f.file(u"sys/devices/system/cpu/cpu%1/cpufreq/cpuinfo_max_freq"_s.arg(i), i == 1 ? "5500000\n" : "5400000\n");
            if (i != 3) {
                f.file(u"sys/devices/system/cpu/cpu%1/acpi_cppc/highest_perf"_s.arg(i), i == 1 ? "88\n" : "87\n");
            }
        }
        QVERIFY(!readMachineInfo(f.paths).favoredCores.has_value());
    }

    // 8. SMT siblings disagreeing -> none.
    {
        Fixture f;
        f.file(u"proc/cpuinfo"_s, "processor\t: 0\nvendor_id\t: GenuineIntel\nflags\t\t: hwp\n");
        f.file(u"sys/devices/system/cpu/online"_s, "0-3\n");
        QVERIFY(QDir().mkpath(f.dir.filePath(u"sys/devices/cpu"_s)));
        f.file(u"sys/devices/system/cpu/cpu0/topology/core_cpus_list"_s, "0,1\n");
        f.file(u"sys/devices/system/cpu/cpu1/topology/core_cpus_list"_s, "0,1\n");
        f.file(u"sys/devices/system/cpu/cpu2/topology/core_cpus_list"_s, "2,3\n");
        f.file(u"sys/devices/system/cpu/cpu3/topology/core_cpus_list"_s, "2,3\n");
        f.file(u"sys/devices/system/cpu/cpu0/acpi_cppc/highest_perf"_s, "88\n");
        f.file(u"sys/devices/system/cpu/cpu1/acpi_cppc/highest_perf"_s, "87\n");
        f.file(u"sys/devices/system/cpu/cpu2/acpi_cppc/highest_perf"_s, "87\n");
        f.file(u"sys/devices/system/cpu/cpu3/acpi_cppc/highest_perf"_s, "87\n");
        QVERIFY(!readMachineInfo(f.paths).favoredCores.has_value());
    }

    // 9. acpi-cpufreq without CPPC -> none.
    {
        Fixture f;
        makeIntelHybrid(f);
        for (int i = 0; i < 8; ++i) {
            f.file(u"sys/devices/system/cpu/cpu%1/cpufreq/scaling_driver"_s.arg(i), "acpi-cpufreq\n");
            f.file(u"sys/devices/system/cpu/cpu%1/cpufreq/cpuinfo_max_freq"_s.arg(i), i == 1 ? "5500000\n" : "5400000\n");
        }
        QVERIFY(!readMachineInfo(f.paths).favoredCores.has_value());
    }

    // 10. Flat turbo-disabled cpuinfo_max_freq -> none.
    {
        Fixture f;
        makeIntelHybrid(f);
        for (int i = 0; i < 8; ++i) {
            f.file(u"sys/devices/system/cpu/cpu%1/cpufreq/scaling_driver"_s.arg(i), "intel_pstate\n");
            f.file(u"sys/devices/system/cpu/cpu%1/cpufreq/cpuinfo_max_freq"_s.arg(i), "3600000\n");
        }
        QVERIFY(!readMachineInfo(f.paths).favoredCores.has_value());
    }

    // 11. CPPC 255 (0xff, "not provided") on a favored core (#16): never ranked
    //     as a number; intel_pstate uses HWP, so cpuinfo_max_freq ranks all cores.
    {
        Fixture f;
        makeIntelHybrid(f);
        for (int i = 0; i < 24; ++i) {
            f.file(u"sys/devices/system/cpu/cpu%1/acpi_cppc/highest_perf"_s.arg(i),
                   i == 4 ? "255\n" : (i == 1 ? "88\n" : (i < 8 ? "87\n" : "66\n")));
            f.file(u"sys/devices/system/cpu/cpu%1/cpufreq/scaling_driver"_s.arg(i), "intel_pstate\n");
            const QByteArray freq = (i == 1 || i == 4) ? "5500000\n" : (i < 8 ? "5400000\n" : "4700000\n");
            f.file(u"sys/devices/system/cpu/cpu%1/cpufreq/cpuinfo_max_freq"_s.arg(i), freq);
        }
        const auto info = readMachineInfo(f.paths);
        QVERIFY(info.favoredCores.has_value());
        QCOMPARE(info.favoredCores->source, FavoredCpuInfo::Source::MaxFreq);
        QCOMPARE(info.favoredCores->cpus, (QList<int>{1, 4}));
    }
    // ... and with 255 but no usable fallback: none, never "the 255 core".
    {
        Fixture f;
        makeIntelHybrid(f);
        for (int i = 0; i < 24; ++i) {
            f.file(u"sys/devices/system/cpu/cpu%1/acpi_cppc/highest_perf"_s.arg(i),
                   i == 2 ? "255\n" : (i < 8 ? "87\n" : "66\n"));
        }
        QVERIFY(!readMachineInfo(f.paths).favoredCores.has_value());
    }

    // 12. CPPC only on each core's second thread (#16): incomplete CPPC, so no
    //     count, and no silent switch to cpuinfo_max_freq. A sentinel does not
    //     override missing, invalid or conflicting readings elsewhere (#22).
    {
        Fixture f;
        f.file(u"proc/cpuinfo"_s, "processor\t: 0\nvendor_id\t: GenuineIntel\nflags\t\t: hwp\n");
        f.file(u"sys/devices/system/cpu/online"_s, "0-3\n");
        QVERIFY(QDir().mkpath(f.dir.filePath(u"sys/devices/cpu"_s)));
        for (int t = 0; t < 4; ++t) {
            f.file(u"sys/devices/system/cpu/cpu%1/topology/core_cpus_list"_s.arg(t), t < 2 ? "0,1\n" : "2,3\n");
            f.file(u"sys/devices/system/cpu/cpu%1/cpufreq/scaling_driver"_s.arg(t), "intel_pstate\n");
            f.file(u"sys/devices/system/cpu/cpu%1/cpufreq/cpuinfo_max_freq"_s.arg(t), t < 2 ? "5300000\n" : "5100000\n");
        }
        f.file(u"sys/devices/system/cpu/cpu1/acpi_cppc/highest_perf"_s, "53\n");
        f.file(u"sys/devices/system/cpu/cpu3/acpi_cppc/highest_perf"_s, "51\n");
        QVERIFY(!readMachineInfo(f.paths).favoredCores.has_value());

        f.file(u"sys/devices/system/cpu/cpu1/acpi_cppc/highest_perf"_s, "255\n");
        QVERIFY(!readMachineInfo(f.paths).favoredCores.has_value());
        f.file(u"sys/devices/system/cpu/cpu0/acpi_cppc/highest_perf"_s, "53\n");
        const auto secondCoreSibling = u"sys/devices/system/cpu/cpu2/acpi_cppc/highest_perf"_s;
        for (const char *reading : {"bad\n", "0\n", "52\n"}) {
            f.file(secondCoreSibling, reading);
            QVERIFY2(!readMachineInfo(f.paths).favoredCores.has_value(), reading);
        }
        f.file(secondCoreSibling, "51\n");
        const auto info = readMachineInfo(f.paths);
        QVERIFY(info.favoredCores.has_value());
        QCOMPARE(info.favoredCores->source, FavoredCpuInfo::Source::MaxFreq);
        QCOMPARE(info.favoredCores->cpus, (QList<int>{0, 1}));
    }
}

void SystemDataTest::gpusAndNames()
{
    const auto addPciCard = [](Fixture &f, const QString &card, const QString &bdf, const QString &driver,
                               const QByteArray &vendor, const QByteArray &device, const QByteArray &rev,
                               const QByteArray &pciClass = "0x030000\n", const QByteArray &bootVga = "0\n") {
        const auto devRel = u"sys/devices/pci/%1"_s.arg(bdf);
        f.file(devRel + u"/vendor"_s, vendor);
        f.file(devRel + u"/device"_s, device);
        if (!rev.isEmpty()) { // Empty: no revision file (#18).
            f.file(devRel + u"/revision"_s, rev);
        }
        f.file(devRel + u"/class"_s, pciClass);
        f.file(devRel + u"/boot_vga"_s, bootVga);
        if (!driver.isEmpty()) {
            const auto drvDir = f.dir.filePath(u"sys/bus/pci/drivers/"_s + driver);
            QVERIFY(QDir().mkpath(drvDir));
            QVERIFY(QFile::link(drvDir, f.dir.filePath(devRel + u"/driver"_s)));
        }
        const auto cardDir = f.dir.filePath(u"sys/class/drm/"_s + card);
        QVERIFY(QDir().mkpath(cardDir));
        QVERIFY(QFile::link(f.dir.filePath(devRel), cardDir + u"/device"_s));
    };
    const auto addPlatformCard = [](Fixture &f, const QString &card, const QString &devName, const QString &driver) {
        const auto devRel = u"sys/devices/platform/"_s + devName;
        QVERIFY(QDir().mkpath(f.dir.filePath(devRel)));
        if (!driver.isEmpty()) {
            const auto drvDir = f.dir.filePath(u"sys/bus/platform/drivers/"_s + driver);
            QVERIFY(QDir().mkpath(drvDir));
            QVERIFY(QFile::link(drvDir, f.dir.filePath(devRel + u"/driver"_s)));
        }
        const auto cardDir = f.dir.filePath(u"sys/class/drm/"_s + card);
        QVERIFY(QDir().mkpath(cardDir));
        QVERIFY(QFile::link(f.dir.filePath(devRel), cardDir + u"/device"_s));
    };

    // 1. This machine's two cards + connectors/renderD/vgem/vkms/simpledrm to skip.
    {
        Fixture f;
        addPciCard(f, u"card1"_s, u"0000:00:02.0"_s, u"i915"_s, "0x8086\n", "0x7d67\n", "0x06\n", "0x030000\n", "0\n");
        addPciCard(f, u"card2"_s, u"0000:04:00.0"_s, u"amdgpu"_s, "0X1002\n", "0x7550\n", "0xc0\n", "0x030000\n", "1\n");
        addPlatformCard(f, u"card3"_s, u"vgem"_s, u"vgem"_s);
        addPlatformCard(f, u"card4"_s, u"vkms"_s, u"vkms"_s);
        // Real bindings (#17): simpledrm -> simple-framebuffer, efidrm -> efi-framebuffer.
        addPlatformCard(f, u"card5"_s, u"simple-framebuffer.0"_s, u"simple-framebuffer"_s);
        addPlatformCard(f, u"card7"_s, u"efi-framebuffer.0"_s, u"efi-framebuffer"_s);
        addPciCard(f, u"card6"_s, u"0000:00:10.0"_s, u"other"_s, "0x8086\n", "0x1234\n", "0x00\n", "0x060000\n", "0\n");
        QVERIFY(QDir().mkpath(f.dir.filePath(u"sys/class/drm/card1-DP-1"_s)));
        QVERIFY(QDir().mkpath(f.dir.filePath(u"sys/class/drm/renderD128"_s)));
        f.file(u"usr/share/libdrm/amdgpu.ids"_s, "# comment\n1.0.0\n7550,\tC0,\tAMD Radeon RX 9070 XT\n");
        f.file(u"run/udev/data/+pci:0000:00:02.0"_s,
               "E:ID_VENDOR_FROM_DATABASE=Intel Corporation\n"
               "E:ID_MODEL_FROM_DATABASE=Arrow Lake-S [Intel Graphics]\n");
        f.file(u"run/udev/data/+pci:0000:04:00.0"_s,
               "E:ID_VENDOR_FROM_DATABASE=Advanced Micro Devices, Inc. [AMD/ATI]\n"
               "E:ID_MODEL_FROM_DATABASE=Navi 48 [Radeon RX 9070/9070 XT/9070 GRE]\n");

        const auto gpus = readMachineInfo(f.paths).gpus;
        QCOMPARE(gpus.size(), 2);
        QCOMPARE(gpus[0].name, u"AMD Radeon RX 9070 XT"_s);
        QCOMPARE(gpus[0].pciAddress, u"0000:04:00.0"_s);
        QVERIFY(gpus[0].bootVga);
        QCOMPARE(gpus[1].name, u"Intel Graphics (Arrow Lake-S)"_s);
        QCOMPARE(gpus[1].rawName, u"Arrow Lake-S [Intel Graphics]"_s);
        QCOMPARE(gpus[1].pciAddress, u"0000:00:02.0"_s);
        QVERIFY(!gpus[1].bootVga);
    }

    // 2. vgem/vkms alone -> excluded (0 GPUs); simpledrm alone -> listed!
    {
        Fixture f;
        addPlatformCard(f, u"card0"_s, u"vgem"_s, u"vgem"_s);
        addPlatformCard(f, u"card1"_s, u"vkms"_s, u"vkms"_s);
        QVERIFY(readMachineInfo(f.paths).gpus.isEmpty());
    }
    {
        Fixture f;
        addPlatformCard(f, u"card0"_s, u"simple-framebuffer.0"_s, u"simple-framebuffer"_s);
        const auto gpus = readMachineInfo(f.paths).gpus;
        QCOMPARE(gpus.size(), 1);
        QCOMPARE(gpus[0].name, u"simple-framebuffer"_s);
        QVERIFY(!gpus[0].hasPciIds);
    }

    // 3. No GPUs at all.
    {
        Fixture f;
        QVERIFY(readMachineInfo(f.paths).gpus.isEmpty());
    }

    // 3b. Missing revision (#18): never treated as 00, so a revision-00 amdgpu.ids
    //     entry for the same device must not match; udev names it instead.
    {
        Fixture f;
        addPciCard(f, u"card0"_s, u"0000:05:00.0"_s, u"amdgpu"_s, "0x1002\n", "0x9830\n", {});
        f.file(u"usr/share/libdrm/amdgpu.ids"_s, "9830,\t00,\tAMD Radeon HD 8400 / R3 Series\n");
        f.file(u"run/udev/data/+pci:0000:05:00.0"_s,
               "E:ID_VENDOR_FROM_DATABASE=Advanced Micro Devices, Inc. [AMD/ATI]\n"
               "E:ID_MODEL_FROM_DATABASE=Kabini [Radeon HD 8400 / R3 Series]\n");
        const auto gpus = readMachineInfo(f.paths).gpus;
        QCOMPARE(gpus.size(), 1);
        QVERIFY(!gpus[0].revision.has_value());
        QCOMPARE(gpus[0].rawName, u"Kabini [Radeon HD 8400 / R3 Series]"_s);
        // "/" in the bracket reads as several models, so it stays as is (plan rule).
        QCOMPARE(gpus[0].name, u"AMD Kabini [Radeon HD 8400 / R3 Series]"_s);
    }

    // 4. amdgpu.ids miss (multi-model bracket), NVIDIA udev, pci.ids single-pass fallback, last resort, non-PCI ordering.
    {
        Fixture f;
        // Two boot_vga=1 cards tie-broken by PCI order; non-PCI cards last in numeric card order.
        addPciCard(f, u"card0"_s, u"0000:05:00.0"_s, u"amdgpu"_s, "0x1002\n", "0x7550\n", "0xc3\n", "0x030000\n", "1\n");
        addPciCard(f, u"card1"_s, u"0000:01:00.0"_s, u"nvidia"_s, "0x10de\n", "0x2204\n", "0xa1\n", "0x030000\n", "1\n");
        addPciCard(f, u"card2"_s, u"0000:03:00.0"_s, u"nouveau"_s, "0x1234\n", "0x5678\n", "0x01\n", "0x030200\n", "0\n");
        addPciCard(f, u"card3"_s, u"0000:06:00.0"_s, u"amdgpu"_s, "0x1002\n", "0x9999\n", "0x00\n", "0x030000\n", "0\n");
        addPlatformCard(f, u"card10"_s, u"gpu-b"_s, u"msm"_s);
        addPlatformCard(f, u"card4"_s, u"gpu-a"_s, u"panfrost"_s);
        f.file(u"usr/share/libdrm/amdgpu.ids"_s, "7550,\tC0,\tAMD Radeon RX 9070 XT\n"); // C3 misses
        f.file(u"run/udev/data/+pci:0000:01:00.0"_s,
               "E:ID_VENDOR_FROM_DATABASE=NVIDIA Corporation\n"
               "E:ID_MODEL_FROM_DATABASE=GA102 [GeForce RTX 3090]\n");
        f.file(u"usr/share/hwdata/pci.ids"_s,
               "# pci.ids test\n"
               "1002  Advanced Micro Devices, Inc. [AMD/ATI]\n"
               "\t7550  Navi 48 [Radeon RX 9070/9070 XT/9070 GRE]\n"
               "\t\t1043 057f  Subsystem Ignored\n"
               "1234  Acme Graphics Corporation, Inc. [Test]\n"
               "\t5678  WonderChip [Turbo 3D]\n"
               "C 00  Unclassified device\n");

        const auto gpus = readMachineInfo(f.paths).gpus;
        QCOMPARE(gpus.size(), 6);
        // Boot GPUs first, in PCI order: 01:00.0 then 05:00.0.
        QCOMPARE(gpus[0].pciAddress, u"0000:01:00.0"_s);
        QCOMPARE(gpus[0].name, u"NVIDIA GeForce RTX 3090 (GA102)"_s);
        QCOMPARE(gpus[1].pciAddress, u"0000:05:00.0"_s);
        QCOMPARE(gpus[1].name, u"AMD Navi 48 [Radeon RX 9070/9070 XT/9070 GRE]"_s);
        // Non-boot PCI GPUs in PCI order: 03:00.0 then 06:00.0.
        QCOMPARE(gpus[2].pciAddress, u"0000:03:00.0"_s);
        QCOMPARE(gpus[2].name, u"Acme Graphics Turbo 3D (WonderChip)"_s);
        QCOMPARE(gpus[3].pciAddress, u"0000:06:00.0"_s);
        QCOMPARE(gpus[3].name, u"Graphics device 1002:9999 (amdgpu)"_s);
        // Non-PCI cards last, in numeric card order: card4 before card10.
        QCOMPARE(gpus[4].drmCard, u"card4"_s);
        QCOMPARE(gpus[4].name, u"panfrost"_s);
        QCOMPARE(gpus[5].drmCard, u"card10"_s);
        QCOMPARE(gpus[5].name, u"msm"_s);
    }

    // 5. Malformed and oversized amdgpu.ids / pci.ids are capped and don't crash.
    {
        Fixture f;
        addPciCard(f, u"card0"_s, u"0000:04:00.0"_s, u"amdgpu"_s, "0x1002\n", "0x7550\n", "0xc0\n");
        f.file(u"usr/share/libdrm/amdgpu.ids"_s, QByteArray("garbage line\n").repeated(50000));
        f.file(u"usr/share/pci.ids"_s, QByteArray("bad\n").repeated(20000));
        const auto gpus = readMachineInfo(f.paths).gpus;
        QCOMPARE(gpus.size(), 1);
        QCOMPARE(gpus[0].name, u"Graphics device 1002:7550 (amdgpu)"_s);
    }
}

void SystemDataTest::gpuNoWakeSentinels()
{
    // Every forbidden driver/power path is a READABLE sentinel watched with inotify IN_OPEN (#10, #15).
    Fixture f;
    const auto devRel = u"sys/devices/pci/0000:04:00.0"_s;
    f.file(devRel + u"/vendor"_s, "0x1002\n");
    f.file(devRel + u"/device"_s, "0x7550\n");
    f.file(devRel + u"/revision"_s, "0xc0\n");
    f.file(devRel + u"/class"_s, "0x030000\n");
    f.file(devRel + u"/boot_vga"_s, "1\n");
    const auto drvDir = f.dir.filePath(u"sys/bus/pci/drivers/amdgpu"_s);
    QVERIFY(QDir().mkpath(drvDir));
    QVERIFY(QFile::link(drvDir, f.dir.filePath(devRel + u"/driver"_s)));
    const auto cardDir = f.dir.filePath(u"sys/class/drm/card2"_s);
    QVERIFY(QDir().mkpath(cardDir));
    QVERIFY(QFile::link(f.dir.filePath(devRel), cardDir + u"/device"_s));
    f.file(u"usr/share/libdrm/amdgpu.ids"_s, "7550,\tC0,\tAMD Radeon RX 9070 XT\n");
    // An NVIDIA card on the proprietary driver, so the NVIDIA proc sentinel sits
    // at a matching BDF and a vendor/driver-gated read would be caught (#21).
    const auto nvRel = u"sys/devices/pci/0000:01:00.0"_s;
    f.file(nvRel + u"/vendor"_s, "0x10de\n");
    f.file(nvRel + u"/device"_s, "0x2204\n");
    f.file(nvRel + u"/revision"_s, "0xa1\n");
    f.file(nvRel + u"/class"_s, "0x030000\n");
    f.file(nvRel + u"/boot_vga"_s, "0\n");
    const auto nvDrv = f.dir.filePath(u"sys/bus/pci/drivers/nvidia"_s);
    QVERIFY(QDir().mkpath(nvDrv));
    QVERIFY(QFile::link(nvDrv, f.dir.filePath(nvRel + u"/driver"_s)));
    const auto nvCard = f.dir.filePath(u"sys/class/drm/card1"_s);
    QVERIFY(QDir().mkpath(nvCard));
    QVERIFY(QFile::link(f.dir.filePath(nvRel), nvCard + u"/device"_s));
    f.file(u"run/udev/data/+pci:0000:01:00.0"_s,
           "E:ID_VENDOR_FROM_DATABASE=NVIDIA Corporation\nE:ID_MODEL_FROM_DATABASE=GA102 [GeForce RTX 3090]\n");

    const QStringList sentinels = {
        nvRel + u"/power/runtime_status"_s,
        devRel + u"/mem_info_vram_total"_s,
        devRel + u"/subsystem_vendor"_s,
        devRel + u"/subsystem_device"_s,
        devRel + u"/power/runtime_status"_s,
        devRel + u"/power/control"_s,
        u"proc/driver/nvidia/gpus/0000:01:00.0/information"_s,
        u"proc/driver/nvidia/gpus/0000:04:00.0/information"_s,
    };
    for (const auto &rel : sentinels) {
        f.file(rel, "sentinel\n");
    }

    const int inotifyFd = ::inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    QVERIFY(inotifyFd >= 0);
    const auto closeFd = qScopeGuard([inotifyFd] { ::close(inotifyFd); });
    QHash<int, QString> watches;
    for (const auto &rel : sentinels) {
        const QByteArray path = QFile::encodeName(f.dir.filePath(rel));
        const int wd = ::inotify_add_watch(inotifyFd, path.constData(), IN_OPEN);
        QVERIFY2(wd >= 0, path.constData());
        watches.insert(wd, rel);
    }

    const auto drainOpened = [&] {
        QStringList opened;
        alignas(inotify_event) char buf[4096];
        for (;;) {
            const ssize_t n = ::read(inotifyFd, buf, sizeof(buf));
            if (n <= 0) {
                break;
            }
            for (ssize_t off = 0; off < n;) {
                const auto *ev = reinterpret_cast<const inotify_event *>(buf + off);
                if (ev->mask & IN_OPEN) {
                    opened.append(watches.value(ev->wd));
                }
                off += ssize_t(sizeof(inotify_event) + ev->len);
            }
        }
        return opened;
    };

    const auto info = readMachineInfo(f.paths);
    QCOMPARE(info.gpus.size(), 2);
    QCOMPARE(info.gpus[0].name, u"AMD Radeon RX 9070 XT"_s);
    QCOMPARE(info.gpus[1].name, u"NVIDIA GeForce RTX 3090 (GA102)"_s);
    QCOMPARE(drainOpened(), QStringList());

    // Negative control: deliberately opening a sentinel MUST trigger IN_OPEN.
    QFile probe(f.dir.filePath(sentinels.front()));
    QVERIFY(probe.open(QIODevice::ReadOnly));
    probe.close();
    const auto triggered = drainOpened();
    QVERIFY(triggered.contains(sentinels.front()));
}

void SystemDataTest::appCpuDeltaAndSystem_data()
{
    QTest::addColumn<bool>("shared");
    QTest::newRow("own-aggregate") << false;
    QTest::newRow("shared-aggregate") << true;
}

void SystemDataTest::appCpuDeltaAndSystem()
{
    QFETCH(bool, shared);
    using Mode = MemoryCollector::PssMode;
    Fixture fixture;
    const auto setProcStat = [&](quint64 user, quint64 nice, quint64 sys, quint64 idle,
                                 quint64 iowait, quint64 irq, quint64 softirq, quint64 steal,
                                 quint64 guest = 0, quint64 guestNice = 0) {
        fixture.file(u"proc/stat"_s,
                     QByteArray("cpu  ")
                         + QByteArray::number(user) + ' ' + QByteArray::number(nice) + ' '
                         + QByteArray::number(sys) + ' ' + QByteArray::number(idle) + ' '
                         + QByteArray::number(iowait) + ' ' + QByteArray::number(irq) + ' '
                         + QByteArray::number(softirq) + ' ' + QByteArray::number(steal) + ' '
                         + QByteArray::number(guest) + ' ' + QByteArray::number(guestNice) + "\n"
                         + "cpu0 100 0 100 1000 0 0 0 0 0 0\n");
    };
    const auto setPidStat = [&](int pid, const QByteArray &comm, quint64 utime, quint64 stime, quint64 startTime) {
        // Fields: 1=pid 2=(comm) 3=state 4..13=(10 zeros) 14=utime 15=stime 16..21=(6 zeros) 22=starttime
        fixture.file(u"proc/%1/stat"_s.arg(pid),
                     QByteArray::number(pid) + " (" + comm + ") S"
                         + QByteArray(" 0").repeated(10) + ' '
                         + QByteArray::number(utime) + ' ' + QByteArray::number(stime)
                         + QByteArray(" 0").repeated(6) + ' '
                         + QByteArray::number(startTime) + " 0\n");
    };

    fixture.file(u"proc/meminfo"_s, "MemTotal: 10000 kB\nMemAvailable: 5000 kB\n");
    fixture.desktop(u"browser"_s, "Browser");
    fixture.desktop(u"idle"_s, "Idle App");
    fixture.cgroup(u"app-browser-1.scope"_s, "10\n11\n");
    fixture.cgroup(u"app-idle-2.scope"_s, "20\n");
    fixture.pss(10, 400);
    fixture.pss(11, 200);
    fixture.pss(20, 100);

    // Sample 1: baseline only — CPU % must never come from a single sample.
    setProcStat(1000, 100, 500, 8000, 200, 50, 50, 100, /*guest=*/500, /*guestNice=*/50);
    setPidStat(10, "Web ) Content", 300, 50, 1001);
    setPidStat(11, "browser", 100, 20, 1002);
    setPidStat(20, "idle", 500, 100, 1003);

    MemoryCollector collector(fixture.paths);
    CpuCollector cpu(fixture.paths, MachineInfo{});
    MemoryCollector::ReadSystemCpu source;
    if (shared)
        source = [&cpu](std::stop_token stop) { return cpu.captureStat(stop); };
    const auto first = collector.read(u"System"_s, {}, Mode::Refresh, source);
    QCOMPARE(first.apps.size(), 3);
    for (const auto &app : first.apps) {
        QVERIFY(!app.cpuPercent.has_value());
    }

    // Sample 2 (Scheduled, hits cached PSS fast path):
    // deltaTotal = 1000 (user+200, nice+0, sys+100, idle+600, iowait+50, irq+20, softirq+20, steal+10).
    // guest (+100) and guest_nice (+10) are already included in user/nice and must NOT inflate total.
    // deltaBusy = 200 + 0 + 100 + 20 + 20 + 10 = 350 (35.0% total CPU).
    // Browser: PID 10 (+120u +30s = 150) + PID 11 (+40u +10s = 50) = 200 ticks -> 20.0%.
    // Idle App: PID 20 (+0) -> 0.0%.
    // System: 350 - 200 = 150 ticks -> 15.0%.
    setProcStat(1200, 100, 600, 8600, 250, 70, 70, 110, /*guest=*/600, /*guestNice=*/60);
    setPidStat(10, "Web ) Content", 420, 80, 1001);
    setPidStat(11, "browser", 140, 30, 1002);
    setPidStat(20, "idle", 500, 100, 1003);

    const auto second = collector.read(u"System"_s, {}, Mode::Scheduled, source);
    QCOMPARE(second.apps.size(), 3);
    QCOMPARE(second.apps[0].id, u"browser"_s);
    QVERIFY(second.apps[0].cpuPercent.has_value());
    QCOMPARE(*second.apps[0].cpuPercent, 20.0);
    QCOMPARE(second.apps[1].id, u"idle"_s);
    QVERIFY(second.apps[1].cpuPercent.has_value());
    QCOMPARE(*second.apps[1].cpuPercent, 0.0);
    QVERIFY(second.apps[2].id.isEmpty());
    QVERIFY(second.apps[2].cpuPercent.has_value());
    QCOMPARE(*second.apps[2].cpuPercent, 15.0);

    // Sample 3 with PssMode::Refresh (resume after hide/minimize) resets the CPU baseline.
    setProcStat(2200, 100, 600, 9600, 250, 70, 70, 110);
    setPidStat(10, "Web ) Content", 920, 80, 1001);
    const auto resumed = collector.read(u"System"_s, {}, Mode::Refresh, source);
    QCOMPARE(resumed.apps.size(), 3);
    for (const auto &app : resumed.apps) {
        QVERIFY(!app.cpuPercent.has_value());
    }

    // Sample 4 after resume computes a fresh delta from Sample 3 (not Sample 2).
    // deltaTotal = 500 (user+50, idle+450), deltaBusy = 50 (10.0%).
    // Browser: PID 10 (+25) -> 5.0%, Idle: 0.0%, System: 5.0%.
    setProcStat(2250, 100, 600, 10050, 250, 70, 70, 110);
    setPidStat(10, "Web ) Content", 945, 80, 1001);
    const auto afterResume = collector.read(u"System"_s, {}, Mode::Scheduled, source);
    QCOMPARE(*afterResume.apps[0].cpuPercent, 5.0);
    QCOMPARE(*afterResume.apps[1].cpuPercent, 0.0);
    QCOMPARE(*afterResume.apps[2].cpuPercent, 5.0);
}

void SystemDataTest::appCpuEdgeCases()
{
    Fixture fixture;
    const auto setProcStat = [&](const QByteArray &line) {
        fixture.file(u"proc/stat"_s, line + '\n');
    };
    const auto setPidStat = [&](int pid, quint64 utime, quint64 stime, quint64 startTime, char state = 'S') {
        fixture.file(u"proc/%1/stat"_s.arg(pid),
                     QByteArray::number(pid) + " (app) " + state
                         + QByteArray(" 0").repeated(10) + ' '
                         + QByteArray::number(utime) + ' ' + QByteArray::number(stime)
                         + QByteArray(" 0").repeated(6) + ' '
                         + QByteArray::number(startTime) + " 0\n");
    };

    fixture.file(u"proc/meminfo"_s, "MemTotal: 10000 kB\nMemAvailable: 5000 kB\n");
    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor\n");
    fixture.cgroup(u"app-unknown-42.scope"_s, "42\n");
    fixture.proc(42, 1, u"/fixture/editor"_s);
    fixture.pss(42, 300);

    // 1. Baseline + PID reuse (starttime changes) must NOT emit a bogus delta.
    setProcStat("cpu  100 0 100 800 0 0 0 0");
    setPidStat(42, 500, 50, 1000);
    MemoryCollector collector(fixture.paths);
    const auto s1 = collector.read(u"System"_s);
    QCOMPARE(s1.apps.size(), 2);
    QVERIFY(!s1.apps[0].cpuPercent.has_value());
    QVERIFY(!s1.apps[1].cpuPercent.has_value());

    setProcStat("cpu  200 0 100 1700 0 0 0 0"); // deltaTotal=1000, deltaBusy=100
    setPidStat(42, 10, 0, 2000); // New starttime (PID reused)
    const auto s2 = collector.read(u"System"_s);
    QVERIFY(!s2.apps[0].cpuPercent.has_value());
    QCOMPARE(*s2.apps[1].cpuPercent, 10.0);

    // Next sample uses the reused PID's new baseline accurately.
    setProcStat("cpu  250 0 100 2150 0 0 0 0"); // deltaTotal=500, deltaBusy=50
    setPidStat(42, 35, 0, 2000); // +25 ticks -> 5.0%
    const auto s3 = collector.read(u"System"_s);
    QCOMPARE(*s3.apps[0].cpuPercent, 5.0);
    QCOMPARE(*s3.apps[1].cpuPercent, 5.0);

    // 2. Per-PID counter wrap / backward jump -> nullopt (never wrap to huge %), recovers next tick.
    setProcStat("cpu  300 0 100 2600 0 0 0 0"); // deltaTotal=500, deltaBusy=50
    setPidStat(42, 5, 0, 2000); // Backward from 35 to 5
    const auto s4 = collector.read(u"System"_s);
    QVERIFY(!s4.apps[0].cpuPercent.has_value());
    QCOMPARE(*s4.apps[1].cpuPercent, 10.0);

    // 3. System /proc/stat zero delta and counter wrap -> all nullopt, then recovers cleanly.
    const auto s5 = collector.read(u"System"_s); // Same /proc/stat -> deltaTotal=0
    QVERIFY(!s5.apps[0].cpuPercent.has_value());
    QVERIFY(!s5.apps[1].cpuPercent.has_value());

    setProcStat("cpu  10 0 10 80 0 0 0 0"); // Wrapped backward below previous total=3000
    setPidStat(42, 20, 0, 2000);
    const auto s6 = collector.read(u"System"_s);
    QVERIFY(!s6.apps[0].cpuPercent.has_value());
    QVERIFY(!s6.apps[1].cpuPercent.has_value());

    // 4. CPUs going offline (smaller interval) and read skew (app ticks > busy ticks).
    setProcStat("cpu  60 0 10 130 0 0 0 0"); // deltaTotal=100 (e.g., fewer online CPUs), deltaBusy=50
    setPidStat(42, 170, 0, 2000); // +150 exceeds the entire system's 50 busy ticks.
    const auto s7 = collector.read(u"System"_s);
    QCOMPARE(*s7.apps[0].cpuPercent, 50.0);
    QCOMPARE(*s7.apps[1].cpuPercent, 0.0);

    // 5. Missing / malformed /proc/stat invalidates baseline so recovery doesn't diff against stale sample.
    setProcStat("not-cpu 1 2 3 4");
    const auto s8 = collector.read(u"System"_s);
    QVERIFY(!s8.apps[0].cpuPercent.has_value());
    QVERIFY(!s8.apps[1].cpuPercent.has_value());

    setProcStat("cpu  1000 0 0 9000 0 0 0 0");
    setPidStat(42, 200, 0, 2000);
    fixture.file(u"proc/uptime"_s, "30.00 120.00\n");
    const auto s9 = collector.read(u"System"_s); // Fresh baseline after outage
    QVERIFY(!s9.apps[0].cpuPercent.has_value());
    QVERIFY(!s9.apps[1].cpuPercent.has_value());

    // 6. A proven newborn app gets its lifetime ticks. An older PID newly
    //    discovered during this interval does not get lifetime ticks.
    fixture.desktop(u"music"_s, "Music", "Exec=/fixture/music\n");
    fixture.cgroup(u"app-unknown-42.scope"_s, "42\n43\n44\n");
    fixture.proc(43, 1, u"/fixture/music"_s);
    fixture.pss(43, 200);
    fixture.desktop(u"old"_s, "Old App", "Exec=/fixture/old\n");
    fixture.proc(44, 1, u"/fixture/old"_s);
    fixture.pss(44, 200);
    setProcStat("cpu  1200 0 0 9800 0 0 0 0"); // deltaTotal=1000, deltaBusy=200
    const auto hz = quint64(::sysconf(_SC_CLK_TCK));
    fixture.file(u"proc/uptime"_s, "32.00 128.00\n");
    setPidStat(42, 250, 0, 2000); // +50 -> 5.0%
    setPidStat(43, 80, 0, 31 * hz); // Born between the two samples: 8.0%.
    setPidStat(44, 800, 0, 15 * hz); // Predates the baseline.
    const auto s10 = collector.read(u"System"_s);
    QCOMPARE(s10.apps.size(), 4);
    QCOMPARE(s10.apps[0].id, u"editor"_s);
    QCOMPARE(*s10.apps[0].cpuPercent, 5.0);
    QCOMPARE(s10.apps[1].id, u"music"_s);
    QCOMPARE(*s10.apps[1].cpuPercent, 8.0);
    QVERIFY(!s10.apps[2].cpuPercent.has_value());
    QCOMPARE(*s10.apps[3].cpuPercent, 7.0);

    setProcStat("cpu  1400 0 0 10600 0 0 0 0"); // deltaTotal=1000, deltaBusy=200
    setPidStat(42, 300, 0, 2000); // +50 -> 5.0%
    setPidStat(43, 180, 0, 31 * hz); // +100 -> 10.0%
    const auto s11 = collector.read(u"System"_s);
    QCOMPARE(*s11.apps[0].cpuPercent, 5.0);
    QCOMPARE(*s11.apps[1].cpuPercent, 10.0);
    QCOMPARE(*s11.apps[2].cpuPercent, 0.0);
    QCOMPARE(*s11.apps[3].cpuPercent, 5.0);

    setProcStat("cpu 1400 0 0 10600 500 0 0 0");
    collector.read(u"System"_s);
    setProcStat("cpu 1600 0 0 11400 100 0 0 0"); // Ignore the negative iowait delta.
    setPidStat(42, 340, 0, 2000);
    const auto iowait = collector.read(u"System"_s);
    QCOMPARE(*iowait.apps[0].cpuPercent, 4.0);
    QCOMPARE(*iowait.apps[3].cpuPercent, 16.0);

    setProcStat("cpu 1590 0 0 12400 100 0 0 0"); // Busy rolled back even though total grew.
    const auto rollback = collector.read(u"System"_s);
    for (const auto &app : rollback.apps) {
        QVERIFY(!app.cpuPercent.has_value());
    }
}

void SystemDataTest::appCpuScopeAccounting()
{
    Fixture fixture;
    const auto proc = [&](int pid, int ticks) {
        fixture.file(u"proc/%1/stat"_s.arg(pid),
                     QByteArray::number(pid) + " (app) S" + QByteArray(" 0").repeated(10)
                         + ' ' + QByteArray::number(ticks) + " 0" + QByteArray(" 0").repeated(6) + " 10\n");
        fixture.pss(pid, 100);
    };
    const auto scopeFile = [&](const QString &unit) {
        return u"sys/fs/cgroup/user.slice/user-%1.slice/user@%1.service/app.slice/%2/cpu.stat"_s
            .arg(fixture.paths.uid).arg(unit);
    };
    const auto primary = u"app-browser-1.scope"_s;
    const auto secondary = u"app-browser-2.scope"_s;
    const auto stat = [&](const QString &unit, quint64 ticks) {
        const auto usec = ticks * 1000000 / quint64(::sysconf(_SC_CLK_TCK));
        fixture.file(scopeFile(unit), "usage_usec " + QByteArray::number(usec) + "\nuser_usec 12\n");
    };

    fixture.desktop(u"browser"_s, "Browser");
    fixture.cgroup(primary, "10\n");
    fixture.cgroup(secondary, "11\n");
    proc(10, 100);
    proc(11, 200);
    stat(primary, 500);
    stat(secondary, 500);
    fixture.file(u"proc/stat"_s, "cpu 1000 0 0 8000 0 0 0 0\n");
    MemoryCollector collector(fixture.paths);
    collector.read(u"System"_s, {}, MemoryCollector::PssMode::Refresh);

    // The second scope is empty after its last worker exits. Both scopes'
    // deltas belong to Browser, even though only PID 10 is still visible.
    fixture.cgroup(secondary, "");
    proc(10, 140);
    stat(primary, 600); // Includes 60 ticks from an exited worker.
    stat(secondary, 550); // Includes 50 ticks from the last worker.
    fixture.file(u"proc/stat"_s, "cpu 1200 0 0 8800 0 0 0 0\n");
    const auto scoped = collector.read(u"System"_s);
    QCOMPARE(scoped.apps.size(), 2);
    QCOMPARE(scoped.apps[0].pids, QSet<QString>{u"10"_s});
    QCOMPARE(*scoped.apps[0].cpuPercent, 15.0);
    QCOMPARE(*scoped.apps[1].cpuPercent, 5.0);

    // Replacing cpu.stat at the same path is a different scope generation.
    // Use the PID delta, plus the unchanged secondary scope's valid delta.
    const auto oldPath = fixture.dir.filePath(scopeFile(primary));
    QVERIFY(QFile::rename(oldPath, oldPath + u".old"_s));
    proc(10, 180);
    stat(primary, 1100);
    stat(secondary, 560);
    fixture.file(u"proc/stat"_s, "cpu 1400 0 0 9600 0 0 0 0\n");
    const auto recreated = collector.read(u"System"_s);
    QCOMPARE(*recreated.apps[0].cpuPercent, 5.0);
    QCOMPARE(*recreated.apps[1].cpuPercent, 15.0);

    fixture.file(scopeFile(primary), "usage_usec unavailable\n");
    proc(10, 210);
    fixture.file(u"proc/stat"_s, "cpu 1600 0 0 10400 0 0 0 0\n");
    const auto unreadable = collector.read(u"System"_s);
    QCOMPARE(*unreadable.apps[0].cpuPercent, 3.0);
    QCOMPARE(*unreadable.apps[1].cpuPercent, 17.0);
}

void SystemDataTest::appCpuSampleBeforePss_data()
{
    appCpuDeltaAndSystem_data();
}

void SystemDataTest::appCpuSampleBeforePss()
{
    QFETCH(bool, shared);
    Fixture fixture;
    const auto stat = [&](int pid, int ticks) {
        fixture.file(u"proc/%1/stat"_s.arg(pid),
                     QByteArray::number(pid) + " (app) S" + QByteArray(" 0").repeated(10)
                         + ' ' + QByteArray::number(ticks) + " 0" + QByteArray(" 0").repeated(6) + " 10\n");
    };
    for (const auto &id : {u"blocker"_s, u"worker"_s}) {
        const int pid = id == u"blocker"_s ? 10 : 20;
        fixture.desktop(id, id.toUtf8());
        fixture.cgroup(u"app-%1-1.scope"_s.arg(id), QByteArray::number(pid) + '\n');
        stat(pid, 0);
        fixture.pss(pid, 200);
    }
    fixture.file(u"proc/stat"_s, "cpu 1000 0 0 5000 0 0 0 0\n");
    MemoryCollector collector(fixture.paths);
    CpuCollector cpuCollector(fixture.paths, MachineInfo{});
    MemoryCollector::ReadSystemCpu source;
    if (shared)
        source = [&cpuCollector](std::stop_token stop) { return cpuCollector.captureStat(stop); };
    const auto read = [&] { return collector.read(u"System"_s, {}, MemoryCollector::PssMode::Uncached, source); };
    read();
    fixture.file(u"proc/stat"_s, "cpu 1100 0 0 5900 0 0 0 0\n");

    const auto fifo = QFile::encodeName(fixture.dir.filePath(u"proc/10/smaps_rollup"_s));
    QVERIFY(QFile::remove(QFile::decodeName(fifo)));
    QCOMPARE(::mkfifo(fifo, 0600), 0);
    const int writer = ::open(fifo, O_RDWR | O_CLOEXEC);
    QVERIFY(writer >= 0);
    auto closeWriter = qScopeGuard([writer] { ::close(writer); });
    const int watch = ::inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    QVERIFY(watch >= 0);
    const auto closeWatch = qScopeGuard([watch] { ::close(watch); });
    QVERIFY(::inotify_add_watch(watch, fifo, IN_OPEN) >= 0);

    MemorySnapshot first;
    std::jthread reader([&] { first = read(); });
    pollfd events{watch, POLLIN, 0};
    const bool reachedPss = ::poll(&events, 1, 3000) == 1 && (events.revents & POLLIN);
    if (reachedPss) {
        // Worker runs after Blocker's PSS read begins. Its ticks belong to the next interval.
        stat(20, 300);
        fixture.file(u"proc/stat"_s, "cpu 1400 0 0 6600 0 0 0 0\n");
    }
    const QByteArray contents = "Pss: 200 kB\n";
    const auto written = ::write(writer, contents.constData(), contents.size());
    if (!reachedPss) {
        ::unlink(fifo);
    }
    closeWriter.dismiss();
    ::close(writer);
    reader.join();
    QVERIFY(reachedPss);
    QCOMPARE(written, contents.size());
    const auto cpu = [](const MemorySnapshot &sample, const QString &id) {
        const auto row = std::ranges::find(sample.apps, id, &AppMemory::id);
        return row != sample.apps.end() ? row->cpuPercent.value_or(-1) : -1;
    };
    QCOMPARE(first.apps.size(), 3);
    QCOMPARE(cpu(first, {}), 10.0);
    QCOMPARE(cpu(first, u"worker"_s), 0.0);

    QVERIFY(QFile::remove(QFile::decodeName(fifo)));
    fixture.pss(10, 200);
    const auto next = read();
    QCOMPARE(cpu(next, {}), 0.0);
    QCOMPARE(cpu(next, u"worker"_s), 30.0);
}

namespace
{
// A page and an action that ask an AppReader, with a drive that stops answering.
struct Asking {
    AppReader &apps;
    std::stop_source page;

    AppReader::Wait wait() { return {Limits::now() + Limits::values.whole, {}, page.get_token()}; }
    void moved(std::chrono::milliseconds by)
    {
        moveClock(by);
        apps.reader().clockMoved();
    }
    // Runs until the barrier holds it up for more than two seconds. The question
    // is one that reads everything anew.
    void stall(const Barrier &barrier, const QString &app, const QHash<QString, QString> &scopes)
    {
        auto answer = std::async(std::launch::async, [&] { return apps.scopedControlPids(app, scopes); });
        QVERIFY(barrier.reached());
        moved(1900ms);
        QVERIFY(apps.ticket() || !barrier.waiting());
        moved(200ms);
        QCOMPARE(answer.wait_for(5s), std::future_status::ready);
        QVERIFY(!answer.get());
        QVERIFY(!apps.ticket());
    }
    // Until the thread has nothing to do any more, however much it would read.
    void idle()
    {
        for (int i = 0; i < 50000 && apps.reader().now().busy; ++i)
            std::this_thread::sleep_for(100us);
        QVERIFY(!apps.reader().now().busy);
    }
    // The first update after the read has come back starts the check.
    void recover()
    {
        QTest::qWait(20);
        QVERIFY(!apps.ticket());
        QVERIFY(!apps.version(wait()).value);
        QVERIFY(QTest::qWaitFor([&] { return apps.reader().available(); }, 5000));
    }
    AppReader::Answer<AppReader::Owners> owners(const SystemPaths &paths)
    {
        // As Processes gives them.
        OwnerCapture capture;
        ProcessPaths process;
        process.root = QFile::encodeName(paths.path(u"proc"_s));
        ProcessCollector collector(process);
        if (collector.sample({}, ProcessCollector::Sweep::Full))
            capture = collector.ownerCapture().value();
        return apps.owners(wait(), capture);
    }
};

// Tool hides in Terminal's unit. Only the path in its command tells whose it is.
void addHidden(DriveFixture &f, const QByteArray &path = "/net/launch")
{
    const auto scope = f.slice + u"app-terminal@1.service"_s;
    f.desktop(u"terminal"_s, "Terminal", "Exec=" + f.root + "/lib/terminal\n");
    f.file(u"lib/terminal"_s, "binary");
    QFile::link(f.dir.filePath(u"lib/tool"_s), f.dir.filePath(QFile::decodeName(path.sliced(1))));
    f.add(20, f.root + "/lib/terminal", f.root + "/lib/terminal\0"_ba, false, 1, scope);
    f.add(21, "/x/launch", f.root + path + "\0--flag\0"_ba, true, 20, scope);
}
}

void SystemDataTest::stalls_data()
{
    QTest::addColumn<QByteArray>("what");
    QTest::addColumn<QByteArray>("path");
    QTest::addColumn<int>("kind");
    QTest::newRow("script") << "read"_ba << "/net/start"_ba << 0;
    QTest::newRow("entry") << "open"_ba << "/applications/mail.desktop"_ba << 0;
    QTest::newRow("folder") << "list"_ba << "/usr/share/applications"_ba << 0;
    QTest::newRow("PATH") << "look"_ba << "/net/bin"_ba << 0;
    QTest::newRow("command") << "follow"_ba << "/net/launch"_ba << 1;
    QTest::newRow("root") << "follow"_ba << "/21/root"_ba << 2;
}

// Whatever it is that waits: nobody waits longer than two seconds, there is no
// app information meanwhile, and all is back after it with another ticket.
void SystemDataTest::stalls()
{
    QFETCH(QByteArray, what);
    QFETCH(QByteArray, path);
    QFETCH(int, kind);
    DriveFixture f(kind == 2);
    QString app = u"mail"_s;
    auto scopes = f.scopes;
    if (kind == 1) {
        addHidden(f);
        app = u"terminal"_s;
        scopes = {{u"21"_s, f.slice + u"app-terminal@1.service"_s}};
    } else if (kind == 2) {
        f.file(u"bin/tool"_s, "#!/bin/sh\n");
        f.file(u"bin/sh"_s, "shell");
        f.add(21, f.bin + "sh", "sh\0"_ba + f.bin + "tool" + '\0', false, 1, f.session);
        QVERIFY(QFile::link(u"/"_s, f.dir.filePath(u"proc/21/root"_s)));
        app = u"script"_s;
        scopes = {{u"21"_s, f.session}};
    }
    AppReader reader(f.paths);
    Asking ask{reader, {}};
    const auto allowed = reader.scopedControlPids(app, scopes);
    QVERIFY(allowed);
    const auto owners = ask.owners(f.paths);
    QVERIFY(owners.value && !owners.value->apps.isEmpty());
    const auto version = ask.apps.version(ask.wait()).value;
    QCOMPARE(version, std::optional(owners.value->version));
    const auto ticket = reader.ticket();
    QVERIFY(ticket);
    {
        Barrier barrier(what, path);
        ask.stall(barrier, app, scopes);
        // All at once now, and no message names a file.
        QElapsedTimer time;
        time.start();
        QCOMPARE(ask.owners(f.paths).info, (AppInfo{AppInfo::Stalled, {}}));
        QCOMPARE(reader.version(ask.wait()).info.state, AppInfo::Stalled);
        QVERIFY(!reader.windowNames(app) && !reader.sessionScope() && !reader.ordinarySessionApp(ask.wait(), 10));
        QVERIFY(reader.unreadableFile().isEmpty());
        QVERIFY(time.elapsed() < 1000);
        QCOMPARE(barrier.waiting(), 1); // One stuck thread, whoever asks.
        const int visits = barrier.visits();
        barrier.open();
        ask.recover();
        QVERIFY(barrier.visits() > visits); // The check has met it again.
    }
    QVERIFY(reader.ticket() && reader.ticket() != ticket);
    // Processes sees that it has to ask again, although no entry has changed.
    const auto after = reader.version(ask.wait());
    QVERIFY(after.value && after.value != version);
    QCOMPARE(after.info, AppInfo());
    QCOMPARE(ask.owners(f.paths).value->apps, owners.value->apps);
    QCOMPARE(reader.scopedControlPids(app, scopes), allowed);
}

// The page is left before each single read of the check, one after another. Not
// one more is begun, whatever kind it would be (#763).
void SystemDataTest::leaveAtEveryRead()
{
    DriveFixture f(true);
    f.file(u"bin/tool"_s, "#!/bin/sh\n");
    f.file(u"bin/sh"_s, "shell");
    f.add(21, f.bin + "sh", "sh\0"_ba + f.bin + "tool" + '\0', false, 1, f.session);
    QVERIFY(QFile::link(u"/"_s, f.dir.filePath(u"proc/21/root"_s)));
    f.add(22, "/x/launch", f.root + "/net/start\0--flag\0"_ba, true, 1, f.session);
    AppReader reader(f.paths);
    Asking ask{reader, {}};
    QVERIFY(ask.owners(f.paths).value);
    {
        // The check asks this again, too. It looks at a hidden process, whose command
        // is read twice, with its program in between.
        auto scopes = f.scopes;
        scopes.insert(u"22"_s, f.session);
        Barrier barrier("read", "/net/start");
        ask.stall(barrier, u"mail"_s, scopes);
    }
    QTest::qWait(20);
    int reads = 0;
    for (;; ++reads) {
        ask.page = std::stop_source();
        Barrier barrier({}, {}, reads);
        // Either it gets there, or the check has fewer reads than that.
        QVERIFY(QTest::qWaitFor([&] {
            if (barrier.waiting() || reader.reader().available())
                return true;
            reader.version(ask.wait()); // The one before can still be ending.
            return false;
        }, 5000));
        if (!barrier.waiting())
            break;
        ask.page.request_stop();
        const int visits = barrier.visits();
        // Also an access that says nothing. Except for a command or a root, /proc never waits.
        QSet<QByteArray> seen;
        fault.path = f.root;
        fault.seen = &seen;
        barrier.open();
        ask.idle();
        QVERIFY(!reader.reader().available());
        QVERIFY2(barrier.visits() == visits, qPrintable(u"after read %1"_s.arg(reads)));
        seen.removeIf([&](const QByteArray &path) {
            return path.startsWith(f.root + "/proc/") && !path.endsWith("/cmdline") && !path.endsWith("/root");
        });
        QVERIFY2(seen.size() <= 1, qPrintable(u"after read %1: "_s.arg(reads) + QString::fromUtf8(QByteArrayList(seen.values()).join(' '))));
        fault = {};
    }
    QVERIFY2(reads > 50, qPrintable(QString::number(reads)));
    QCOMPARE(reader.reader().stalls(), 1u);
    QCOMPARE(ask.owners(f.paths).info, AppInfo());
}

// A message only names a file that can't be read now (#750, #769).
void SystemDataTest::noFileAfterRecovery()
{
    DriveFixture f(false);
    AppReader reader(f.paths);
    Asking ask{reader, {}};
    QVERIFY(ask.owners(f.paths).value && reader.unreadableFile().isEmpty());
    f.fail("/net/start", Fault::Open);
    QVERIFY(!reader.scopedControlPids(u"mail"_s, f.scopes));
    QCOMPARE(reader.unreadableFile(), f.dir.filePath(u"net/start"_s));
    fault = {};
    QVERIFY(reader.scopedControlPids(u"mail"_s, f.scopes));
    QVERIFY(reader.ticket() && reader.unreadableFile().isEmpty());
    {
        Barrier barrier("list", "/usr/share/applications");
        ask.stall(barrier, u"mail"_s, f.scopes);
        barrier.open();
        ask.recover();
    }
    QVERIFY(reader.ticket() && reader.unreadableFile().isEmpty());
}

// The drive comes back with an error. That has rules and a message of its own.
void SystemDataTest::stallThenError()
{
    DriveFixture f(false);
    AppReader reader(f.paths);
    Asking ask{reader, {}};
    QVERIFY(ask.owners(f.paths).value);
    {
        Barrier barrier("read", "/net/start");
        ask.stall(barrier, u"mail"_s, f.scopes);
        f.fail("/net/start", Fault::Open);
        barrier.open();
        ask.recover();
    }
    const auto answer = ask.owners(f.paths);
    QCOMPARE(answer.info, (AppInfo{AppInfo::Old, f.dir.filePath(u"net/start"_s)}));
    QVERIFY(answer.value && !reader.ticket());
    QCOMPARE(reader.unreadableFile(), f.dir.filePath(u"net/start"_s));
}

// The check reads the processes as they are now. One with the number of another
// that waited leaves no error behind (#747).
void SystemDataTest::stallAndReusedPid()
{
    DriveFixture f(false);
    addHidden(f);
    AppReader reader(f.paths);
    Asking ask{reader, {}};
    const auto scope = f.slice + u"app-terminal@1.service"_s;
    QVERIFY(ask.owners(f.paths).value);
    {
        Barrier barrier("follow", "/net/launch");
        ask.stall(barrier, u"terminal"_s, {{u"21"_s, scope}});
        QVERIFY(QDir(f.dir.filePath(u"proc/21"_s)).removeRecursively());
        f.add(21, f.root + "/lib/tool", f.root + "/lib/tool\0"_ba, false, 1, f.slice + u"app-tool@1.service"_s);
        f.file(u"sys/fs/cgroup"_s + scope + u"/cgroup.procs"_s, "20\n");
        f.stat(21, 1, 0, 99, "tool");
        f.fail("/net", Fault::Any, ENOTCONN); // Whoever asks for the old path meets this.
        const int visits = barrier.visits();
        barrier.open();
        ask.idle();
        fault = {};
        ask.recover();
        QCOMPARE(barrier.visits(), visits);
    }
    QVERIFY(reader.ticket());
    const auto owners = ask.owners(f.paths);
    QCOMPARE(owners.value->apps.value(21), u"tool"_s);
    QCOMPARE(owners.info, AppInfo());
}

// A stall comes and goes after an action has begun, but before it asks about
// apps. The answer is newer than the stall, the action isn't (#760).
void SystemDataTest::stallWhilePreparing()
{
    DriveFixture f(false);
    const auto apps = std::make_shared<MemoryCollector>(f.paths);
    AppMemory row;
    row.id = u"mail"_s;
    row.pids.insert(u"10"_s);
    row.scopes.insert(u"10"_s, f.unit);
    int sent = 0;
    f.onOpen = [&](AppReader &reader) {
        Barrier barrier("read", "/net/start");
        Asking ask{reader, {}};
        ask.stall(barrier, u"mail"_s, f.scopes);
        barrier.open();
        ask.recover();
        QVERIFY(reader.ticket());
    };
    const auto targets = f.prepare(row, apps, sent);
    QVERIFY(!targetsAvailable(*targets));
    QCOMPARE(signalTargets(*targets, SIGKILL).ended, 0);
    QCOMPARE(sent, 0);
    f.onOpen = {};
    const auto next = f.prepare(row, apps, sent); // A new one can.
    QVERIFY(targetsAvailable(*next));
    QCOMPARE(signalTargets(*next, SIGKILL).ended, 1);
}

void SystemDataTest::stallBeforeSignal_data()
{
    QTest::addColumn<bool>("recovered");
    QTest::addColumn<int>("number");
    for (const bool recovered : {false, true}) {
        for (const int number : {SIGTERM, SIGKILL})
            QTest::addRow("%s-%d", recovered ? "recovered" : "stuck", number) << recovered << number;
    }
}

// Between the last check of a process and its signal (#712).
void SystemDataTest::stallBeforeSignal()
{
    QFETCH(bool, recovered);
    QFETCH(int, number);
    DriveFixture f(false);
    f.add(11, f.root + "/lib/browser", f.root + "/lib/browser\0"_ba, false, 10, f.unit);
    const auto apps = std::make_shared<MemoryCollector>(f.paths);
    AppMemory row;
    row.id = u"mail"_s;
    for (const auto &pid : {u"10"_s, u"11"_s}) {
        row.pids.insert(pid);
        row.scopes.insert(pid, f.unit);
    }
    int sent = 0, gates = 0;
    std::unique_ptr<Barrier> barrier;
    f.beforeGate = [&](AppReader &reader) {
        if (++gates != 2)
            return;
        barrier = std::make_unique<Barrier>("read", "/net/start");
        Asking ask{reader, {}};
        ask.stall(*barrier, u"mail"_s, f.scopes);
        if (recovered) {
            barrier->open();
            ask.recover();
            QVERIFY(reader.ticket());
        }
    };
    const auto targets = f.prepare(row, apps, sent);
    QCOMPARE(endTargetCount(*targets), 2);
    SignalGuard guard({});
    const auto result = signalTargets(*targets, number, &guard);
    QCOMPARE(gates, 2);
    QVERIFY(result.unavailable && !targetsAvailable(*targets));
    QCOMPARE(sent, 1);
    QCOMPARE(guard.sent().ended, 1);
    f.beforeGate = {};
    barrier.reset();
    QVERIFY(signalTargets(*targets, number).unavailable); // A new action can start, not this one.
    QCOMPARE(sent, 1);
}

// "Not available" isn't "no". It has a collector of its own, which counts, too.
void SystemDataTest::stallOfWarning()
{
    DriveFixture f(true);
    f.add(40, f.root + "/lib/tool", f.root + "/lib/tool\0"_ba);
    f.add(41, f.root + "/lib/unknown", f.root + "/lib/unknown\0"_ba);
    AppReader reader(f.paths);
    Asking ask{reader, {}};
    QCOMPARE(reader.ordinarySessionApp(ask.wait(), 40), std::optional(true));
    QCOMPARE(reader.ordinarySessionApp(ask.wait(), 41), std::optional(false));
    Barrier barrier("read", "/net/start");
    auto answer = std::async(std::launch::async, [&] { return reader.ordinarySessionApp(ask.wait(), 40); });
    QVERIFY(barrier.reached());
    ask.moved(2100ms);
    QCOMPARE(answer.wait_for(5s), std::future_status::ready);
    QCOMPARE(answer.get(), std::nullopt);
    const int visits = barrier.visits();
    barrier.open();
    ask.recover();
    QVERIFY(barrier.visits() > visits);
    QCOMPARE(reader.ordinarySessionApp(ask.wait(), 40), std::optional(true));
}

void SystemDataTest::errorInWarning_data()
{
    QTest::addColumn<bool>("recovered");
    QTest::addColumn<int>("number");
    for (const bool recovered : {false, true}) {
        for (const int number : {SIGTERM, SIGKILL})
            QTest::addRow("%s-%d", recovered ? "recovered" : "failing", number) << recovered << number;
    }
}

// The warning for a process on Processes meets an error while an action on
// Applications is open. That ends the action, also if the file can be read again
// by then (#775).
void SystemDataTest::errorInWarning()
{
    QFETCH(bool, recovered);
    QFETCH(int, number);
    DriveFixture f(true);
    f.add(40, f.root + "/lib/tool", f.root + "/lib/tool\0"_ba);
    f.add(41, f.root + "/lib/unknown", f.root + "/lib/unknown\0"_ba);
    const auto apps = std::make_shared<MemoryCollector>(f.paths);
    AppMemory row;
    row.id = u"mail"_s;
    row.pids.insert(u"10"_s);
    row.scopes.insert(u"10"_s, f.unit);
    int sent = 0, gates = 0;
    f.beforeGate = [&](AppReader &reader) {
        if (++gates > 1)
            return;
        Asking ask{reader, {}};
        const auto ticket = reader.ticket();
        QVERIFY(ticket);
        // Any answer, and none because its time is over, say nothing about a file.
        QCOMPARE(reader.ordinarySessionApp(ask.wait(), 40), std::optional(true));
        QCOMPARE(reader.ordinarySessionApp(ask.wait(), 41), std::optional(false));
        QCOMPARE(reader.ordinarySessionApp({Limits::now()}, 40), std::nullopt);
        QCOMPARE(reader.ticket(), ticket);
        f.fail("/net/start", Fault::Open);
        QCOMPARE(reader.ordinarySessionApp(ask.wait(), 40), std::nullopt);
        QVERIFY(fault.met > 0);
        if (recovered) {
            fault = {};
            QCOMPARE(reader.ordinarySessionApp(ask.wait(), 40), std::optional(true));
        }
        QVERIFY(reader.ticket() != ticket);
    };
    const auto targets = f.prepare(row, apps, sent);
    QCOMPARE(endTargetCount(*targets), 1);
    const auto result = signalTargets(*targets, number);
    QCOMPARE(gates, 1);
    QVERIFY(result.unavailable && !targetsAvailable(*targets));
    QCOMPARE(sent, 0);
    fault = {};
    const auto next = f.prepare(row, apps, sent); // A new one can.
    QCOMPARE(signalTargets(*next, number).ended, 1);
    QCOMPARE(sent, 1);
}

void SystemDataTest::actionGivenUp_data()
{
    QTest::addColumn<int>("kind");
    QTest::newRow("targets") << 0;
    QTest::newRow("warning") << 1;
    QTest::newRow("windows") << 2;
}

// An action is over before each single read of its question, one after another. Not
// one more is begun, so none of them can get stuck for everybody else. It isn't an
// error either, and nothing half read is used afterwards (#776).
void SystemDataTest::actionGivenUp()
{
    QFETCH(int, kind);
    DriveFixture f(true);
    f.add(22, "/x/launch", f.root + "/net/start\0--flag\0"_ba, true, 1, f.session);
    f.add(40, f.root + "/lib/tool", f.root + "/lib/tool\0"_ba);
    auto scopes = f.scopes;
    scopes.insert(u"22"_s, f.session);
    AppReader reader(f.paths);
    Asking ask{reader, {}};
    const auto owners = ask.owners(f.paths);
    QVERIFY(owners.value);
    const auto allowed = reader.scopedControlPids(u"mail"_s, scopes);
    QVERIFY(allowed && !allowed->isEmpty());
    const auto question = [&](const Limits::Wait &wait) -> bool {
        const Limits::Step step(wait);
        return kind == 0 ? reader.scopedControlPids(u"mail"_s, scopes).has_value()
            : kind == 1 ? reader.ordinarySessionApp(wait, 40).has_value() : reader.windowNames(u"mail"_s).has_value();
    };
    int reads = 0;
    for (;; ++reads) {
        const auto ticket = reader.ticket();
        QVERIFY(ticket);
        const auto version = reader.version(ask.wait()).value;
        QVERIFY(version);
        // Every third time an entry has changed, which the action is the first to see.
        const bool changed = reads % 3 == 2;
        const auto name = "Mail " + QByteArray::number(reads);
        if (changed)
            f.desktop(u"mail"_s, name, "Exec=" + f.root + "/net/start %U\n");
        std::stop_source action;
        {
            Barrier barrier({}, {}, reads);
            auto answer = std::async(std::launch::async, [&] { return question({Limits::now() + 1s, action.get_token()}); });
            while (!barrier.waiting() && answer.wait_for(0s) != std::future_status::ready)
                std::this_thread::sleep_for(100us);
            if (!barrier.waiting()) {
                QVERIFY(answer.get());
                break;
            }
            if (reads % 2)
                action.request_stop();
            else
                ask.moved(1100ms); // Its time is over, and that of the reader isn't.
            QCOMPARE(answer.wait_for(5s), std::future_status::ready);
            QVERIFY(!answer.get());
            const int visits = barrier.visits();
            barrier.open();
            ask.idle();
            QVERIFY2(barrier.visits() == visits, qPrintable(u"after read %1"_s.arg(reads)));
        }
        QCOMPARE(reader.ticket(), ticket);
        QVERIFY(reader.unreadableFile().isEmpty());
        // The page goes on with the right list, and sees what has changed.
        const auto after = ask.owners(f.paths);
        QCOMPARE(after.info, AppInfo());
        QVERIFY(after.value);
        QCOMPARE(after.value->apps, owners.value->apps);
        QCOMPARE(after.value->version != *version, changed);
        if (changed)
            QCOMPARE(after.value->names.value(u"mail"_s).name, QString::fromUtf8(name));
    }
    QVERIFY2(reads > (kind == 2 ? 0 : 40), qPrintable(QString::number(reads)));
    QCOMPARE(reader.reader().stalls(), 0u);
    QCOMPARE(reader.scopedControlPids(u"mail"_s, scopes), allowed);

    // The read that had begun is another matter: if that doesn't come back, it's stuck.
    std::stop_source action;
    {
        Barrier barrier({});
        auto answer = std::async(std::launch::async, [&] { return question({Limits::now() + 1s, action.get_token()}); });
        QVERIFY(barrier.reached());
        action.request_stop();
        QCOMPARE(answer.wait_for(5s), std::future_status::ready);
        QVERIFY(!answer.get() && reader.ticket());
        ask.moved(2100ms);
        QVERIFY(!reader.ticket());
        QCOMPARE(reader.reader().stalls(), 1u);
        barrier.open();
        ask.recover();
    }
    QCOMPARE(ask.owners(f.paths).value->apps, owners.value->apps);
}

// What an earlier error blocks stays blocked, whenever an action is given up (#776).
void SystemDataTest::givenUpAfterError()
{
    DriveFixture f(true);
    addHidden(f);
    AppReader reader(f.paths);
    Asking ask{reader, {}};
    const QHash<QString, QString> scopes{{u"21"_s, f.slice + u"app-terminal@1.service"_s}};
    const auto allowed = reader.scopedControlPids(u"terminal"_s, scopes);
    QVERIFY(allowed && ask.owners(f.paths).value);
    // First one that a process names, then one of an entry.
    for (const char *path : {"/net/launch", "/net/start"}) {
        f.fail(path);
        QVERIFY(!reader.scopedControlPids(u"terminal"_s, scopes) && !reader.ticket());
        const auto file = f.dir.filePath(QString::fromLatin1(path + 1));
        QCOMPARE(reader.unreadableFile(), file);
        const auto info = ask.owners(f.paths).info;
        int reads = 0;
        for (;; ++reads) {
            std::stop_source action;
            Barrier barrier({}, {}, reads);
            auto answer = std::async(std::launch::async, [&] {
                const Limits::Step step({Limits::now() + 1s, action.get_token()});
                return reader.scopedControlPids(u"terminal"_s, scopes).has_value();
            });
            while (!barrier.waiting() && answer.wait_for(0s) != std::future_status::ready)
                std::this_thread::sleep_for(100us);
            QVERIFY(barrier.waiting() || !answer.get());
            if (!barrier.waiting())
                break;
            action.request_stop();
            QVERIFY(!answer.get());
            barrier.open();
            ask.idle();
            QVERIFY2(!reader.ticket(), qPrintable(u"%1, after read %2"_s.arg(file).arg(reads)));
            QCOMPARE(reader.unreadableFile(), file);
        }
        QVERIFY2(reads > 3, qPrintable(QString::number(reads)));
        QCOMPARE(ask.owners(f.paths).info, info);
        fault = {};
        QCOMPARE(reader.scopedControlPids(u"terminal"_s, scopes), allowed);
        QVERIFY(reader.ticket());
    }
}

void SystemDataTest::noRoomForWatches_data()
{
    QTest::addColumn<int>("reason");
    QTest::newRow("all taken") << ENOSPC;
    QTest::newRow("no memory") << ENOMEM;
    QTest::newRow("not allowed") << EACCES;
}

// A healthy computer can have no watch left for us. That is no error of a folder, and
// changes are still seen (#777).
void SystemDataTest::noRoomForWatches()
{
    QFETCH(int, reason);
    noWatch = reason;
    const auto back = qScopeGuard([] { noWatch = 0; });
    DriveFixture f(false);
    AppReader reader(f.paths);
    Asking ask{reader, {}};
    const auto owners = ask.owners(f.paths);
    QCOMPARE(owners.info, AppInfo());
    QVERIFY(owners.value && owners.value->apps.contains(10));
    QVERIFY(reader.ticket() && reader.scopedControlPids(u"mail"_s, f.scopes));
    f.desktop(u"mail"_s, "Letters", "Exec=" + f.root + "/net/start %U\n");
    QCOMPARE(ask.owners(f.paths).value->names.value(u"mail"_s).name, u"Letters"_s);
    QCOMPARE(ask.owners(f.paths).info, AppInfo());
}

void SystemDataTest::errorWhileGivenUp_data()
{
    QTest::addColumn<int>("kind");
    QTest::addColumn<bool>("one");
    for (const bool one : {false, true}) {
        const char *where = one ? ", one mount" : "";
        QTest::addRow("targets%s", where) << 0 << one;
        QTest::addRow("warning%s", where) << 1 << one;
        QTest::addRow("windows%s", where) << 2 << one;
    }
}

// An action is over while one of its calls is still going on, and that one gives an
// error. Whichever call it is, the error has been met and counts for every action
// that is open. No other call may be needed to find out (#777).
void SystemDataTest::errorWhileGivenUp()
{
    QFETCH(int, kind);
    QFETCH(bool, one);
    oneMount = one;
    const auto back = qScopeGuard([] { oneMount = false; });
    DriveFixture f(true);
    // Programs and commands that need every way to look at a file.
    f.file(u"bin/tool"_s, "#!/bin/sh\n");
    f.file(u"bin/sh"_s, "shell");
    f.add(21, f.bin + "sh", "sh\0"_ba + f.bin + "tool" + '\0', false, 1, f.session);
    QVERIFY(QFile::link(u"/"_s, f.dir.filePath(u"proc/21/root"_s)));
    f.add(22, "/x/launch", f.root + "/net/start\0--flag\0"_ba, true, 1, f.session);
    f.add(40, f.root + "/lib/tool", f.root + "/lib/tool\0"_ba);
    QVERIFY(QFile::link(f.dir.filePath(u"lib/tool"_s), f.dir.filePath(u"net/bin/other"_s)));
    f.desktop(u"other"_s, "Other", "Exec=other\n");
    auto scopes = f.scopes;
    scopes.insert(u"22"_s, f.session);
    AppReader reader(f.paths);
    Asking ask{reader, {}};
    const auto owners = ask.owners(f.paths);
    QVERIFY(owners.value);
    const auto allowed = reader.scopedControlPids(u"mail"_s, scopes);
    QVERIFY(allowed && !allowed->isEmpty());
    const auto question = [&](const Limits::Wait &wait) -> bool {
        const Limits::Step step(wait);
        return kind == 0 ? reader.scopedControlPids(u"mail"_s, scopes).has_value()
            : kind == 1 ? reader.ordinarySessionApp(wait, 40).has_value() : reader.windowNames(u"mail"_s).has_value();
    };
    QSet<QByteArray> met;
    for (int call = 0;; ++call) {
        const auto ticket = reader.ticket();
        QVERIFY(ticket);
        if (kind == 2) { // It only reads what has changed.
            f.desktop(u"mail"_s, "Mail " + QByteArray::number(call), "Exec=" + f.root + "/net/start %U\n");
            f.desktop(u"other"_s, "Other " + QByteArray::number(call), "Exec=other\n");
        }
        QByteArray held;
        int errors = 0;
        {
            std::stop_source action;
            Barrier barrier({}, {}, call);
            auto answer = std::async(std::launch::async, [&] { return question({Limits::now() + 5s, action.get_token()}); });
            while (!barrier.waiting() && answer.wait_for(0s) != std::future_status::ready)
                std::this_thread::sleep_for(100us);
            if (!barrier.waiting()) {
                QVERIFY(answer.get());
                break;
            }
            held = barrier.held();
            action.request_stop();
            QVERIFY(!answer.get());
            const auto what = held.first(held.indexOf(' '));
            if (what != "command") { // That is about a process, and never an error of a file.
                fault.error = EIO;
                fault.kind = Fault::Next;
                fault.times = 1;
            }
            barrier.open();
            ask.idle();
            errors = std::exchange(fault, {}).met;
            if (errors)
                met.insert(what);
            // All the others are made right after they say so. This one can need a walk first.
            QVERIFY2(errors || what == "command" || what == "follow", held.constData());
        }
        if (errors) {
            QVERIFY2(reader.ticket() != ticket, held.constData());
            QVERIFY2(reader.ticket() || !reader.unreadableFile().isEmpty(), held.constData());
        } else {
            QCOMPARE(reader.ticket(), ticket);
        }
        // A new action can, and the page has the right apps.
        QCOMPARE(reader.scopedControlPids(u"mail"_s, scopes), allowed);
        const auto after = ask.owners(f.paths);
        QCOMPARE(after.info, AppInfo());
        QCOMPARE(after.value->apps, owners.value->apps);
    }
    QCOMPARE(reader.reader().stalls(), 0u);
    auto expected = QSet<QByteArray>{"follow", "link", "look", "open", "read", "status", "watch", "list", "names"};
    if (kind == 2) // No folder has changed. And it looks at the folders of links, not at the links.
        expected -= {"list", "names", "link"};
    expected -= met;
    QVERIFY2(expected.isEmpty(), QByteArrayList(expected.values()).join(' ').constData());
}

// The CPU function belongs to the window. It never runs after giving up.
void SystemDataTest::readsOnlyWhileWanted()
{
    DriveFixture f(false);
    AppReader reader(f.paths);
    Asking ask{reader, {}};
    std::atomic_int reads = 0;
    const auto cpu = [&](std::stop_token) -> std::optional<MemoryCollector::SystemCpuSample> { ++reads; return std::nullopt; };
    Barrier barrier("list", "/usr/share/applications");
    auto answer = std::async(std::launch::async, [&] { return reader.read(ask.wait(), {}, MemoryCollector::PssMode::Refresh, cpu); });
    QVERIFY(barrier.reached());
    ask.moved(2100ms);
    QCOMPARE(answer.wait_for(5s), std::future_status::ready);
    QCOMPARE(answer.get().info.state, AppInfo::Stalled);
    barrier.open();
    ask.recover();
    QCOMPARE(reads.load(), 0);
    QVERIFY(reader.read(ask.wait(), {}, MemoryCollector::PssMode::Refresh, cpu).value);
    QCOMPARE(reads.load(), 1);
}

QTEST_GUILESS_MAIN(SystemDataTest)
#include "systemdata-test.moc"
