// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QHash>
#include <QList>
#include <QMap>
#include <QSet>
#include <QStringList>
#include <QVarLengthArray>

#include <array>
#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <vector>

class QDir;

namespace About
{
struct SystemPaths {
    QString root = QStringLiteral("/");
    QStringList dataDirs;
    QStringList desktops;
    uint uid = 0;
    QString plasmaShell; // Its path, or a name to look for in PATH.
    QByteArray waylandSocket{}; // Supplied by the application, consumed once on the worker.
    QString sessionPeer{}; // Wayland socket owner at session discovery.
    QString sessionScope{}; // Absolute cgroup path of the display owner, empty on standard Plasma.

    QString path(const QString &relative) const;
    // LXQt shares one file manager process between the desktop and file windows.
    bool drawsDesktop(const QString &app) const
    {
        return app == u"pcmanfm-qt" && desktops.contains(QStringLiteral("LXQt"));
    }
};

struct GpuInfo {
    QString name;
    QString rawName;
    QString vendor;
    QString driver;
    QString pciAddress;
    QString drmCard;
    quint16 vendorId = 0;
    quint16 deviceId = 0;
    std::optional<quint8> revision; // Unset when unreadable: never guess 00 (#18).
    bool hasPciIds = false;
    bool bootVga = false;
};

struct FavoredCpuInfo {
    enum class Source { Cppc, MaxFreq };

    int count = 0;
    QList<int> cpus;
    Source source = Source::Cppc;
    quint64 highestValue = 0;
    quint64 otherMaxValue = 0;
    bool fromPerformanceCores = false;
};

enum class CpuKind { Plain, Performance, Efficiency };

struct CpuTopology {
    int cpu = 0;
    std::optional<bool> online; // sysfs online mask at discovery.
    std::optional<int> packageId, coreId; // sysfs physical_package_id and core_id.
    std::optional<int> siblingIndex, siblingLeader; // First CPU and thread order in core_cpus_list.
    CpuKind kind = CpuKind::Plain;
    bool favored = false;
    std::optional<quint64> maxKHz, baseKHz; // cpufreq cpuinfo_max_freq and base_frequency.
};

struct CpuClockLimits {
    std::optional<quint64> maxKHz, baseKHz; // Highest reported value in this group.
};

struct MachineInfo {
    QString bannerName;
    QString prettyName;
    QString kernelRelease;
    QString cpuModel;
    QString cpuRawModel;
    std::optional<int> cpuCores;
    std::optional<int> cpuThreads;
    std::optional<int> performanceCores;
    std::optional<int> efficiencyCores;
    std::optional<int> offlineCpus;
    std::optional<FavoredCpuInfo> favoredCores;
    QList<GpuInfo> gpus;
    QList<CpuTopology> cpuTopology; // Present CPUs, sorted by CPU number.
    CpuClockLimits plainClocks, favoredPClocks, otherPClocks, eClocks;
};

struct SwapDevice {
    QString path;
    QString type;
    quint64 kib = 0;
    std::optional<quint64> usedKib;
};

// Swap usage changes between samples. Keep ordinary tables in value storage
// so each snapshot can retain its own counters. Larger tables grow on the heap.
using SwapDevices = QVarLengthArray<SwapDevice, 8>;

struct AppMemory {
    QString id;
    QString name;
    QString icon;
    std::optional<quint64> kib;
    // Percentage (0-100) of total online CPU capacity over the previous sample interval.
    // Uses aggregate /proc/stat and either cgroup cpu.stat usage_usec or /proc/<pid>/stat utime + stime.
    std::optional<double> cpuPercent;
    bool partial = false;
    QSet<QString> pids;
    QHash<QString, QString> scopes;
    QHash<QString, QString> controlExecutables; // Verified executable by PID for unscoped processes.
    // How much of kib is estimated, because processes refuse their exact memory.
    // Small is less than 1 %. For the system, Part says that this holds for an app.
    enum class Estimate { None, Small, Part, All };
    Estimate estimate = Estimate::None;
    bool approximate() const { return estimate >= Estimate::Part; }
};

struct MemorySnapshot {
    std::optional<quint64> total;
    std::optional<quint64> available;
    // A missing value means the swap table was unreadable.
    std::optional<SwapDevices> swaps;
    QList<AppMemory> apps;
    quint64 cpuSeries = 0; // Another one after a stall. Older CPU figures say nothing then.
    bool appsKnown = true; // Without it apps is empty, but that says nothing.
    std::optional<quint64> free; // MemFree, for the Memory history fallback.
};

int unixSocketPeer(const QByteArray &address, bool abstract = false, std::optional<uint> uid = {});
QString normalizedProcessExe(QString target);
bool processInScope(const QDir &process, const QString &scope);
SystemPaths systemPaths();
std::optional<QSet<int>> readCpuMask(const QString &path);
MachineInfo readMachineInfo(const SystemPaths &paths, std::stop_token stop = {});
// The desktop of this session, whatever else is installed: KDE Plasma or LXQt,
// empty for others. LXQt on KWin calls itself LXQt:kwin_wayland.
QString desktopName(const SystemPaths &paths);
// Its version, or empty. Looks into PATH and other folders that can be on a
// drive that doesn't answer, so it's for a thread that nobody waits for.
QString desktopVersion(const SystemPaths &paths, std::stop_token stop = {});
MemorySnapshot readMemory(const SystemPaths &paths, const QString &prettyName, std::stop_token stop = {});

class MemoryReaders;
class CommandApps;
inline bool steamGame(QStringView id) { return id.startsWith(u"steam/"); }
bool steamClientId(QStringView id);
QString steamWindow(QStringView name);
bool commandRuntime(const QString &path);
bool commandScope(const QString &scope, const QString &session);

class ProgramWatch;
class Evidence;
class EntryParser;
// What is known about the installed apps, for the pages.
struct AppInfo {
    enum State {
        Current,
        Old, // A file can't be read. The apps are from the last complete list.
        Missing, // There is no list, or an update without an answer.
        Stalled, // Something doesn't answer. No file, because nobody knows which.
    } state = Current;
    QString file; // The first one that can't be read.
    bool operator==(const AppInfo &) const = default;
};

class MemoryCollector;
struct OwnerCapture;

// Not for the window or an action, which ask through an AppReader.
class MemoryCollector
{
public:
    enum class PssMode { Uncached, Refresh, Scheduled };
    using SystemCpuSample = std::array<quint64, 8>;
    using ReadSystemCpu = std::function<std::optional<SystemCpuSample>(std::stop_token)>;
    static constexpr auto SampleInterval = std::chrono::seconds(2);
    static constexpr auto PssInterval = 2 * SampleInterval;

    explicit MemoryCollector(SystemPaths paths);
    ~MemoryCollector();
    MemoryReaders &memoryReaders();
    MemoryCollector(const MemoryCollector &) = delete;
    MemoryCollector &operator=(const MemoryCollector &) = delete;
    MemorySnapshot read(const QString &prettyName, std::stop_token stop = {}, PssMode pssMode = PssMode::Uncached,
                        const ReadSystemCpu &sharedCpu = {});
    // A process already sampled by the Processes collector.
    struct OwnerProcess {
        uint pid, parent;
        quint64 startTime;
        size_t nameHash;
        QString executable;
        bool terminal;
        QByteArray mountNamespace{};
        bool denied = false;
    };
    struct ProcessApplication {
        QString name, icon;
    };
    // Looks for changed entries and says which version of the list that is. The
    // collector can't know what a page has, because an answer can come too late (#748).
    quint64 refreshList();
    quint64 listVersion() const { return m_desktopVersion; } // On the same thread only.
    QString sessionDirectory();
    QString sessionScope();
    // Nothing if it can't be told.
    std::optional<bool> ordinarySessionApp(int pid);
    // After a stall: forgets everything about processes, and reads all entries anew.
    void readAgain(std::stop_token stop);
    void forgetCpu(); // The next update has no CPU figures, like the first one.
    // Applications attribution without memory, swap or CPU sampling. A capture
    // limits ownership to its verified processes and supplies their stat and exe.
    QHash<uint, QString> readProcessOwners(std::stop_token stop = {}, const QList<OwnerProcess> *capture = nullptr,
                                          const QByteArray *hostMount = nullptr,
                                          QHash<QString, ProcessApplication> *applications = nullptr);
    // Both are empty if a file that decides about apps can't be read (#714).
    std::optional<QHash<QString, QString>> windowNames(const QString &row);
    // The ticket is the one that belongs to the answer. Asking for it later could
    // give the number after an error that has gone again (#720).
    std::optional<QSet<QString>> scopedControlPids(const QString &app, const QHash<QString, QString> &targetScopes,
                                                   quint64 *ticket = nullptr);
    // The same number as before means that app information has been complete all
    // the time. Nothing while it isn't. Never waits.
    std::optional<quint64> ticket() const;
    // Changes with every reading or check without a result, whether or not there is a ticket.
    quint64 number() const;
    // Runs it if the ticket is still that one, before any other can be given. It must not wait.
    bool whileTicket(quint64 ticket, const std::function<void()> &work) const;
    AppInfo appInfo() const; // Of the last update of a page. Never waits.
    QString unreadableFile() const; // Why there is no ticket. Empty with one.

private:
    void resolveSession();
    struct AppAttribution;
    bool readAppInventory(AppAttribution &data, std::stop_token stop);
    bool resolveAppAttribution(AppAttribution &data, std::stop_token stop);
    void pruneProcessIdentities(const AppAttribution &data);

    struct FileStamp {
        qint64 mtimeSec = 0;
        qint64 mtimeNsec = 0;
        qint64 ctimeSec = 0;
        qint64 ctimeNsec = 0;
        qint64 size = 0;
        quint64 ino = 0;
        quint64 device = 0;
        bool operator==(const FileStamp &) const = default;
    };

    struct DesktopEntry {
        QByteArray nativePath;
        FileStamp stamp;
        QString name;
        QString icon;
        QString exe;
        QString wrapperDir;
        QString word{}; // Exec before searching PATH or following links.
        QString startupClass{};
        QString shortcut{};
        QString target{}; // What the start script in exe starts.
        bool identifies = false; // The program alone can name this app.
        bool plain = false; // It starts without options.
        bool commandCandidate = false; // Recheck the program itself after a link or PATH change.
        bool operator==(const DesktopEntry &) const = default;
    };

    struct WatchedDir {
        QByteArray nativePath;
        bool exists = false;
        qint64 mtimeSec = 0;
        qint64 mtimeNsec = 0;
        qint64 ctimeSec = 0;
        qint64 ctimeNsec = 0;
        quint64 ino = 0;
        quint64 nlink = 0;
    };

    struct WatchedLink {
        QByteArray nativePath;
        std::optional<FileStamp> target;
    };

    struct CachedPss {
        QHash<QString, quint64> startTimes;
        quint64 kib;
        quint64 nonFileKib;
    };

    struct CachedCpuTime {
        quint64 startTime = 0;
        quint64 ticks = 0; // utime + stime in clock ticks
        QString app;
        QString scope;
    };

    struct CachedProcessIdentity {
        quint64 startTime;
        size_t nameHash;
        QString executable;
        std::optional<QString> launcher;
        std::optional<QByteArray> mountNamespace;
        std::optional<bool> ownedByUser;
        std::optional<QByteArray> comm;
        bool denied = false;
        std::optional<QString> byCommand{};
        bool loginCommand = false;
        bool oldClaim = false; // See CommandApps::owner().
    };
    using ProcessIdentities = QHash<QString, CachedProcessIdentity>;

    struct ScopeCpuTime {
        quint64 device;
        quint64 inode;
        quint64 usageUsec;
        QString app;
    };

    std::optional<FileStamp> desktopFileStamp(const QByteArray &nativePath);
    // Reads what has changed, or everything. A list with an error is dropped, and
    // the last complete one stays. False without any, or when told to stop.
    bool refreshEntries(std::stop_token stop, bool look = false, bool fresh = false);
    bool finishRead(bool page); // True if nothing was unknown.
    enum class LookupKind { Owner, LoginOwner, Program, Helper };
    struct UnknownLookup {
        QString process; // Its folder in /proc.
        LookupKind kind;
        std::function<void(Evidence &)> again;
        QString file; // Which one can't be read.
    };
    template<class Lookup>
    auto processLookup(const QString &process, LookupKind kind, Lookup lookup, std::function<void(Evidence &)> again);
    void repeatLookups(std::stop_token stop = {}); // Before every update and check.
    std::optional<QString> readCommandOwner(const QDir &process, const QString &exe, bool denied, bool login = false);
    void dropEntries();
    // The login scope of the display, and what is needed only with one. True if
    // that is new.
    bool updateSession();
    bool desktopFilesChanged(bool lookAtPrograms = false);
    void refreshDesktopFiles();
    void refreshDesktopEntry(const QString &id, const QByteArray &nativePath);
    bool ensureProcessIndex(std::stop_token stop, bool look = false);
    bool readEntriesForAction(const QString &app);
    CachedProcessIdentity &processIdentity(const QString &pid, const QDir &process, quint64 startTime,
                                           size_t nameHash, const QString *currentExe = nullptr,
                                           ProcessIdentities *own = nullptr, bool denied = false);
    std::optional<QString> commandOwner(CachedProcessIdentity &identity, const QDir &process, bool login);
    const DesktopEntry *displayEntry(const QString &id, const AppAttribution &data);
    bool steamClient(const QString &exe) const;
    const QString &identityLauncher(CachedProcessIdentity &identity);
    bool startsProgram(const QString &app, const QString &executable) const;
    QString launcherInUnit(CachedProcessIdentity &identity, const QString &unitApp);
    const QByteArray &selfMountNamespace();
    QString controlExecutable(const DesktopEntry &entry, const QString &executable, const QDir &process,
                              const std::optional<QByteArray> &nameSpace = {});
    bool commandNamesOtherApp(const QDir &process, const QString &rowApp);
    std::optional<SystemCpuSample> readSystemCpu();
    std::optional<ScopeCpuTime> readScopeCpu(const QString &path);

    SystemPaths m_paths;
    std::mutex m_collectionMutex; // Sampling and on-demand attribution share the identity and launcher caches.
    QList<WatchedDir> m_watchedDirs;
    QList<WatchedLink> m_watchedLinks;
    QSet<int> m_desktopWatchIds;
    QMap<QString, QByteArray> m_files;
    QHash<QString, DesktopEntry> m_entries;
    struct Game {
        QString id, unit;
        quint64 start;
        DesktopEntry entry;
    };
    std::vector<Game> m_games;
    QHash<QString, QSet<QString>> m_launchers;
    std::optional<QSet<QString>> m_loginShells;
    QHash<QString, QSet<QString>> m_wrapperDirs;
    QByteArray m_readBuffer;
    std::unique_ptr<MemoryReaders> m_memoryReaders;
    int m_procStatFd = -1;
    int m_desktopWatchFd = -1;
    QHash<QString, CachedPss> m_recentPss;
    std::optional<SystemCpuSample> m_previousSystemCpu;
    quint64 m_cpuSeries = 0;
    std::optional<quint64> m_previousCpuBootTicks;
    QHash<QString, CachedCpuTime> m_previousCpu;
    QHash<QString, CachedProcessIdentity> m_processIdentities;
    std::optional<QByteArray> m_mountNamespace;
    QHash<QString, ScopeCpuTime> m_previousScopeCpu;
    std::chrono::steady_clock::time_point m_previousSample;
    std::unique_ptr<CommandApps> m_commands;
    std::unique_ptr<ProgramWatch> m_programs;
    std::optional<std::chrono::steady_clock::time_point> m_steamRead;
    quint64 m_desktopVersion = 0; // Counts every change of an entry.
    // The last list without any error. The other members can be half read.
    struct CompleteEntries;
    std::unique_ptr<CompleteEntries> m_complete;
    // Errors about entries, and about the paths that processes name.
    std::unique_ptr<EntryParser> m_parser;
    std::unique_ptr<Evidence> m_entryEvidence, m_processEvidence;
    std::optional<std::chrono::steady_clock::time_point> m_retryEntries; // Only after an error.
    bool m_readAnew = false; // The last reading was for an action that is over (#776).
    std::vector<UnknownLookup> m_unknownLookups; // Empty on a healthy system.
    mutable std::mutex m_stateMutex; // Only for these four. Never held while reading.
    quint64 m_ticket = 0;
    bool m_available = true;
    AppInfo m_appInfo;
    QString m_unreadable;
    bool m_filesLoaded = false;
    bool m_desktopWatchesComplete = false;
    bool m_indexValid = false;
};

// The processes that Processes shows, with what is needed to find their apps.
struct OwnerCapture {
    QList<MemoryCollector::OwnerProcess> processes;
    QByteArray hostMount;
};
}
