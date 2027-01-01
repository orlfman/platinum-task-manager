// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "appcontrol.h"
#include "data/progress_p.h"

#include <QDir>
#include <QFileInfo>
#include <QUrl>
#include <QFile>

#include <algorithm>
#include <cerrno>
#include <climits>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <utility>
#include <vector>

using namespace Qt::StringLiterals;

namespace About
{
namespace
{
std::optional<QByteArray> readFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    auto content = file.readAll();
    return file.error() == QFileDevice::NoError ? std::optional(std::move(content)) : std::nullopt;
}

QByteArray resolveWayland(QByteArray name, const QByteArray &runtime)
{
    if (!name.isEmpty() && !name.startsWith('/') && !runtime.isEmpty())
        return runtime + '/' + name;
    return name;
}

QByteArrayView takeToken(QByteArrayView &remaining, char delimiter)
{
    const auto end = remaining.indexOf(delimiter);
    if (end < 0)
        return std::exchange(remaining, QByteArrayView());
    const auto token = remaining.first(end);
    remaining = remaining.sliced(end + 1);
    return token;
}

QByteArrayView field(QByteArrayView file, QByteArrayView key)
{
    while (!file.isEmpty()) {
        const auto line = takeToken(file, '\n');
        if (line.startsWith(key))
            return line.sliced(key.size());
    }
    return {};
}

struct ProcessHandle {
    explicit ProcessHandle(int descriptor) : fd(descriptor) {}
    ~ProcessHandle() { if (fd >= 0) close(fd); }
    ProcessHandle(const ProcessHandle &) = delete;
    ProcessHandle &operator=(const ProcessHandle &) = delete;

    int liveness() const
    {
        if (fd < 0)
            return EBADF;
        pollfd request{fd, POLLIN, 0};
        int ready;
        do {
            ready = poll(&request, 1, 0);
        } while (ready < 0 && errno == EINTR);
        if (ready < 0)
            return errno;
        if (request.revents & (POLLIN | POLLHUP))
            return ESRCH;
        return ready == 0 ? 0 : EIO;
    }

    bool alive() const { return liveness() == 0; }

    int fd;
};

bool accessDenied(int error)
{
    return error == EACCES || error == EPERM;
}

constexpr int ProcessDirectoryFlags = O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;

bool graphicalSessionType(QByteArrayView type)
{
    return type == "wayland" || type == "x11";
}

int sessionBusPeer(QByteArrayView addresses)
{
    while (!addresses.isEmpty()) {
        auto address = takeToken(addresses, ';');
        if (!address.startsWith("unix:"))
            continue;
        address = address.sliced(5);
        while (!address.isEmpty()) {
            const auto option = takeToken(address, ',');
            const bool abstract = option.startsWith("abstract=");
            if (abstract || option.startsWith("path=")) {
                const auto path = QByteArray::fromPercentEncoding(option.sliced(abstract ? 9 : 5).toByteArray());
                if (abstract || path.startsWith('/')) {
                    if (const int pid = unixSocketPeer(path, abstract); pid > 0)
                        return pid;
                }
            }
        }
    }
    return 0;
}

DesktopPeers currentDesktopPeers(bool includeWindowing)
{
    DesktopPeers peers;
    peers.sessionBus = sessionBusPeer(qgetenv("DBUS_SESSION_BUS_ADDRESS"));
    if (!includeWindowing)
        return peers;

    const auto displays = currentGraphicalDisplays();
    if (displays.wayland.startsWith('/')) {
        if (const int pid = unixSocketPeer(displays.wayland); pid > 1)
            peers.windowServers.insert(pid);
    }
    if (displays.x11.startsWith(':') || displays.x11.startsWith("unix:")) {
        auto number = QByteArrayView(displays.x11).sliced(displays.x11.indexOf(':') + 1);
        number = takeToken(number, '.');
        bool valid = false;
        const uint display = number.toUInt(&valid);
        if (valid && number == QByteArray::number(display)) {
            const auto path = "/tmp/.X11-unix/X" + QByteArray::number(display);
            int pid = unixSocketPeer(path, true);
            if (pid <= 1)
                pid = unixSocketPeer(path);
            if (pid > 1)
                peers.windowServers.insert(pid);
        }
    }
    if (!peers.windowServers.isEmpty())
        peers.sessionLeader = getsid(0);
    return peers;
}

bool ownedDirectory(int directory, uint uid)
{
    struct stat info{};
    return fstat(directory, &info) == 0 && info.st_uid == uid;
}

bool windowingProcess(int pid, const QByteArray &proc, uint uid, const DesktopPeers &peers)
{
    if (peers.windowServers.contains(pid) || pid == peers.sessionLeader)
        return true;
    for (int server : peers.windowServers) {
        // Windowing ancestry ends at the session leader, PID 1 or a UID boundary.
        QSet<int> visited;
        while (server > 1 && !visited.contains(server)) {
            visited.insert(server);
            const ProcessHandle directory(open((proc + '/' + QByteArray::number(server)).constData(), ProcessDirectoryFlags));
            if (!ownedDirectory(directory.fd, uid))
                break;
            const auto info = readProcessControlStat(directory.fd);
            if (!info || terminalProcess(info->state))
                break;
            if (pid == int(info->session) || pid == int(info->parent))
                return true;
            if (server == int(info->session))
                break;
            server = int(info->parent);
        }
    }
    return false;
}

struct ExecutableFingerprint {
    QByteArray path;
    dev_t device = 0;
    ino_t inode = 0;
    QByteArray comm;
    QByteArray command;
    bool operator==(const ExecutableFingerprint &) const = default;
};

// Which file a process runs. The kernel knows that for a running program, so
// don't ask the drive, which may not answer (#690).
bool programIdentity(int directory, const char *link, struct stat &info)
{
    Progress::about("program", link);
    struct statx file{};
    if (::statx(directory, link, AT_STATX_DONT_SYNC, STATX_INO, &file) != 0 || !(file.stx_mask & STATX_INO))
        return false;
    info.st_dev = makedev(file.stx_dev_major, file.stx_dev_minor);
    info.st_ino = file.stx_ino;
    return true;
}

std::optional<ExecutableFingerprint> processFingerprint(int directory, const QByteArray &comm)
{
    char path[PATH_MAX];
    const auto size = readlinkat(directory, "exe", path, sizeof(path));
    if (size >= 0) {
        struct stat info{};
        if (size == 0 || size == ssize_t(sizeof(path)) || !programIdentity(directory, "exe", info))
            return {};
        return ExecutableFingerprint{QByteArray(path, size), info.st_dev, info.st_ino, {}, {}};
    }
    if (!accessDenied(errno))
        return {};
    if (auto digest = processCommandFingerprint(directory))
        return ExecutableFingerprint{{}, 0, 0, comm, std::move(*digest)};
    return {};
}

bool matchingCredentials(int directory, uint pid, uint uid)
{
    if (!ownedDirectory(directory, uid))
        return false;
    const ProcessHandle status(openat(directory, "status", O_RDONLY | O_CLOEXEC));
    if (status.fd < 0)
        return false;
    // These fields precede supplementary groups and signal masks in procfs.
    char buffer[4096];
    const auto size = read(status.fd, buffer, sizeof(buffer));
    if (size <= 0)
        return false;
    const QByteArrayView bytes(buffer, size);
    const auto id = QByteArray::number(pid);
    if (field(bytes, "Tgid:").trimmed() != id || field(bytes, "Pid:").trimmed() != id)
        return false;
    const auto ids = field(bytes, "Uid:").toByteArray().simplified().split(' ');
    const auto user = QByteArray::number(uid);
    return ids.size() == 4 && ids[0] == user && ids[1] == user && ids[2] == user;
}

// The caller's pidfd keeps the PID from being reused. A process that hides its
// executable is identified by its command instead, which has an empty path.
std::optional<ExecutableFingerprint> processExecutable(const QDir &process, uint pid, uint uid, bool commands)
{
    const auto link = QFile::encodeName(process.filePath(u"exe"_s));
    char target[PATH_MAX];
    const auto size = readlink(link.constData(), target, sizeof(target));
    if (size >= 0) {
        struct stat info{};
        if (size == 0 || size == ssize_t(sizeof(target)) || !programIdentity(AT_FDCWD, link.constData(), info))
            return {};
        ExecutableFingerprint result{QByteArray(target, size), info.st_dev, info.st_ino, {}, {}};
        if (commands && commandRuntime(normalizedProcessExe(QFile::decodeName(result.path)))) {
            const ProcessHandle directory(open(QFile::encodeName(process.path()).constData(), ProcessDirectoryFlags));
            const auto command = processCommandFingerprint(directory.fd);
            if (!command)
                return {};
            result.command = *command;
        }
        return result;
    }
    if (!accessDenied(errno))
        return {};
    const ProcessHandle directory(open(QFile::encodeName(process.path()).constData(), ProcessDirectoryFlags));
    const auto before = readProcessControlStat(directory.fd);
    if (!before || terminalProcess(before->state))
        return {};
    auto command = processFingerprint(directory.fd, before->comm);
    // Read comm again so an exec can't mix two commands. The credentials
    // come last, since that exec could also have been setuid.
    const auto after = readProcessControlStat(directory.fd);
    if (!command || !command->path.isEmpty() || !after || terminalProcess(after->state) || after->comm != before->comm
        || !matchingCredentials(directory.fd, pid, uid)) {
        return {};
    }
    return command;
}

struct Target {
    Target(const QDir &proc, const QString &text, int pid, int fd, QString unit)
        : process(proc.filePath(text)), handle(fd), scope(std::move(unit)), pid(pid)
    {}

    bool matchesIdentity(uint uid) const
    {
        struct stat info{};
        if (!handle.alive() || stat(QFile::encodeName(process.path()).constData(), &info) != 0 || info.st_uid != uid)
            return false;
        if (!scope.isEmpty() && !processInScope(process, scope))
            return false;
        const auto current = processExecutable(process, uint(pid), uid, commands);
        return executable && current == executable && handle.alive();
    }

    bool matchesSession(const GraphicalDisplays &displays, std::optional<int> &sessionCount,
                        const std::function<int()> *readSessions = nullptr) const
    {
        const auto environment = readFile(process.filePath(u"environ"_s));
        if (!environment && !hidesEnvironment())
            return false;
        // A hidden environment can't name a display, so like an empty one it
        // needs the only graphical session.
        const auto actual = environment ? graphicalDisplays(*environment) : GraphicalDisplays{};
        if (!actual.valid
            || (!actual.wayland.isNull() && (displays.wayland.isNull() || actual.wayland != displays.wayland))
            || (!actual.x11.isNull() && (displays.x11.isNull() || actual.x11 != displays.x11))) {
            return false;
        }
        if (actual.wayland.isEmpty() && actual.x11.isEmpty()) {
            if (!sessionCount && readSessions)
                sessionCount = (*readSessions)();
            if (sessionCount != 1)
                return false;
        }
        return true;
    }

    // Only for a process that also hides its executable.
    bool hidesEnvironment() const
    {
        if (!executable || !executable->path.isEmpty())
            return false;
        const auto path = QFile::encodeName(process.filePath(u"environ"_s));
        const ProcessHandle file(open(path.constData(), O_RDONLY | O_CLOEXEC));
        return file.fd < 0 && accessDenied(errno);
    }

    int parentPid() const
    {
        if (const auto stat = readFile(process.filePath(u"stat"_s))) {
            // The command name is parenthesized and can itself contain ')'.
            const auto end = stat->lastIndexOf(')');
            if (end >= 0 && end + 4 < stat->size()) {
                auto tail = QByteArrayView(*stat).sliced(end + 4); // After ") <state> ".
                return takeToken(tail, ' ').toInt();
            }
        }
        return 0;
    }

    QDir process;
    ProcessHandle handle;
    QString scope;
    std::optional<ExecutableFingerprint> executable;
    int pid;
    bool commands = false;
};

}

struct EndTargets {
    GraphicalDisplays displays;
    uint uid = 0;
    std::optional<int> sessionCount;
    EndSkips skipped;
    std::function<int(int, int)> sendSignal;
    decltype(EndTaskSource::attributedPids) attributedPids;
    decltype(EndTaskSource::ticket) ticketSource;
    decltype(EndTaskSource::whileTicket) whileTicket;
    std::optional<quint64> ticket = 0; // Nothing if it wasn't available.
    QHash<QString, QString> scopes;
    bool recheck = false;
    QString appId;
    std::vector<std::unique_ptr<Target>> processes;
    std::unique_ptr<Target> self;
};

GraphicalDisplays graphicalDisplays(const QByteArray &environment)
{
    GraphicalDisplays displays;
    QByteArray runtime;
    const auto assign = [&](QByteArray &value, QByteArrayView entry, qsizetype keySize) {
        const auto found = entry.sliced(keySize);
        if (!value.isNull() && value != found)
            displays.valid = false;
        value = found.toByteArray();
    };
    auto remaining = QByteArrayView(environment);
    while (!remaining.isEmpty()) {
        const auto entry = takeToken(remaining, '\0');
        if (entry.startsWith("WAYLAND_DISPLAY="))
            assign(displays.wayland, entry, sizeof("WAYLAND_DISPLAY=") - 1);
        else if (entry.startsWith("DISPLAY="))
            assign(displays.x11, entry, sizeof("DISPLAY=") - 1);
        else if (entry.startsWith("XDG_RUNTIME_DIR="))
            assign(runtime, entry, sizeof("XDG_RUNTIME_DIR=") - 1);
    }
    displays.wayland = resolveWayland(std::move(displays.wayland), runtime);
    return displays;
}

GraphicalDisplays currentGraphicalDisplays()
{
    return {resolveWayland(qgetenv("WAYLAND_DISPLAY"), qgetenv("XDG_RUNTIME_DIR")), qgetenv("DISPLAY")};
}

int graphicalSessionCount(const LoginSessions &sessions, uint uid)
{
    if (!sessions.ids || !sessions.session)
        return -1;
    const auto ids = sessions.ids(uid);
    if (!ids)
        return -1;

    int count = 0;
    for (const auto &id : *ids) {
        const auto session = sessions.session(id);
        if (!session || session->uid != uid)
            return -1;
        const auto &type = session->type;
        if (graphicalSessionType(type))
            ++count;
        else if (type != "tty" && type != "unspecified" && type != "web")
            return -1;
    }
    // Even an empty list must be stable across the check.
    return sessions.ids(uid) == ids ? count : -1;
}

std::optional<Attribution> attributionOf(AppReader &apps, const QString &id, const QHash<QString, QString> &scopes)
{
    quint64 ticket = 0;
    auto pids = apps.scopedControlPids(id, scopes, &ticket);
    return pids ? std::optional(Attribution(std::move(*pids), ticket)) : std::nullopt;
}

EndTaskSource systemEndTaskSource(const SystemPaths &paths, std::shared_ptr<AppReader> apps)
{
    if (paths.root != u"/"_s)
        return {};
    if (!apps)
        apps = std::make_shared<AppReader>(paths);
    return {
        u"/proc"_s, getuid(),
        [] { return graphicalSessionCount(systemLoginSessions(), getuid()); },
        [](int pid) { return int(syscall(SYS_pidfd_open, pid, 0)); },
        [](int fd, int signal) { return int(syscall(SYS_pidfd_send_signal, fd, signal, nullptr, 0)); },
        [apps](const QString &id, const QHash<QString, QString> &scopes) { return attributionOf(*apps, id, scopes); },
        [apps] { return apps->ticket(); },
        [apps] { return apps->reader().stalls(); },
        [apps](quint64 ticket, const std::function<void()> &send) { return apps->whileTicket(ticket, send); },
        {systemLoginSessions().session, u"/sys/fs/cgroup"_s, currentDesktopPeers, std::move(apps)}
    };
}

DesktopCritical desktopCritical(int pid, const EndTaskSource &source)
{
    if (pid <= 1)
        return DesktopCritical::None;
    const QDir proc(source.procRoot);
    const QByteArray uid = QByteArray::number(source.uid);
    const auto manager = "user@" + uid + ".service";
    bool inSessionSlice = false;
    if (const auto cgroups = readFile(proc.filePath(u"%1/cgroup"_s.arg(pid)))) {
        auto rows = QByteArrayView(*cgroups);
        while (!rows.isEmpty()) {
            auto row = takeToken(rows, '\n');
            const auto hierarchy = takeToken(row, ':');
            const auto controllers = takeToken(row, ':');
            if (!(hierarchy == "0" && controllers.isEmpty()) && controllers != "name=systemd")
                continue;
            const auto parts = row.toByteArray().split('/');
            // A subgroup named app.slice inside a login is still part of it.
            if (parts.contains("app.slice") && !(parts.size() > 3 && parts[3].startsWith("session-")))
                return DesktopCritical::None;
            const auto userService = parts.indexOf(manager);
            if (userService >= 0 && userService + 1 < parts.size()) {
                const auto &slice = parts[userService + 1];
                if (slice == "init.scope")
                    return DesktopCritical::Manager;
                if (slice == "session.slice")
                    inSessionSlice = true;
                if (slice == "background.slice" && userService + 2 < parts.size()) {
                    const auto &unit = parts[userService + 2];
                    if (unit.startsWith("plasma-") && unit.endsWith(".service"))
                        return DesktopCritical::BackgroundService;
                }
                // The bus listener may have been created by the user manager
                // (socket activation). Its service contains the launcher and broker.
                const auto &unit = parts[userService + (userService + 2 < parts.size() ? 2 : 1)];
                if (unit == "dbus.service" || unit == "dbus-broker.service")
                    return DesktopCritical::SessionBus;
            }
            if (source.desktop.session) {
                for (const auto &part : parts) {
                    if (!part.startsWith("session-") || !part.endsWith(".scope"))
                        continue;
                    const auto id = QByteArrayView(part).sliced(8, part.size() - 14);
                    const auto session = source.desktop.session(id);
                    if (session && session->uid == source.uid && graphicalSessionType(session->type)) {
                        // LXQt has a session.slice too, but its display server
                        // lives in the login scope alongside ordinary apps.
                        const auto peers = source.desktop.peers ? source.desktop.peers(true) : DesktopPeers{};
                        if (peers.windowServers.isEmpty()
                            || windowingProcess(pid, QFile::encodeName(source.procRoot), source.uid, peers))
                            return DesktopCritical::SessionScope;
                        if (!source.desktop.apps)
                            return DesktopCritical::SessionScope;
                        // Only for the warning, so it leaves time for the rest of the step.
                        auto wait = Limits::Step::wait();
                        wait.until = std::min(wait.until, Limits::now() + Limits::values.warning);
                        const auto ordinary = source.desktop.apps->ordinarySessionApp(wait, pid);
                        return !ordinary ? DesktopCritical::Unknown
                            : *ordinary ? DesktopCritical::None : DesktopCritical::SessionScope;
                    }
                }
            }
        }
    }
    if (inSessionSlice)
        return DesktopCritical::SessionSlice;

    if (source.desktop.peers) {
        const bool fallback = source.desktop.cgroupRoot.isEmpty()
            || !QFileInfo::exists(source.desktop.cgroupRoot
                                 + u"/user.slice/user-%1.slice/user@%1.service/session.slice"_s.arg(source.uid));
        const auto peers = source.desktop.peers(fallback);
        if (pid == peers.sessionBus)
            return DesktopCritical::SessionBus;
        if (fallback && windowingProcess(pid, QFile::encodeName(source.procRoot), source.uid, peers))
            return DesktopCritical::Windowing;
    }
    return DesktopCritical::None;
}

struct PreparedProcess {
    PreparedProcess(ProcessIdentity id, int fd, const EndTaskSource &files)
        : identity(id), handle(fd), source(files) {}

    ProcessActionResult verify(ExecutableFingerprint *capture = nullptr) const
    {
        const auto failure = [this] {
            return handle.liveness() == ESRCH ? ProcessActionResult::Exited : ProcessActionResult::Unverified;
        };
        if (!handle.alive() || !matchingCredentials(directory->fd, identity.pid, source.uid))
            return failure();
        const auto stat = readProcessControlStat(directory->fd);
        if (!stat || stat->startTime != identity.startTime)
            return failure();
        if (terminalProcess(stat->state))
            return ProcessActionResult::Exited;
        const auto current = processFingerprint(directory->fd, stat->comm);
        if (!current || (!capture && fingerprint != *current)
            || !matchingCredentials(directory->fd, identity.pid, source.uid) || !handle.alive())
            return failure();
        if (current->path.isEmpty()) {
            // comm was read before cmdline. Verify it again on the same proc
            // directory so an exec during the fingerprint read can't mix them.
            const auto after = readProcessControlStat(directory->fd);
            if (!after || after->startTime != stat->startTime || after->comm != stat->comm)
                return failure();
            if (terminalProcess(after->state))
                return ProcessActionResult::Exited;
        }
        if (capture)
            *capture = *current;
        return ProcessActionResult::Ready;
    }

    ProcessIdentity identity;
    ProcessHandle handle;
    std::unique_ptr<ProcessHandle> directory;
    EndTaskSource source;
    ExecutableFingerprint fingerprint;
    DesktopCritical critical = DesktopCritical::None;
};

ProcessPreparation prepareProcess(ProcessIdentity identity, const EndTaskSource &source, SignalGuard &guard)
{
    if (guard.cancelled())
        return {ProcessActionResult::Cancelled, {}, {}};
    if (identity.pid <= 1 || identity.pid > INT_MAX || source.procRoot.isEmpty() || !source.openPidfd || !source.sendSignal)
        return {};
    const int fd = source.openPidfd(int(identity.pid));
    if (fd < 0)
        return {errno == ESRCH ? ProcessActionResult::Exited : ProcessActionResult::Unverified, {}, {}};
    auto target = std::make_shared<PreparedProcess>(identity, fd, source);
    const auto path = QFile::encodeName(QDir(source.procRoot).filePath(QString::number(identity.pid)));
    target->directory = std::make_unique<ProcessHandle>(open(path.constData(), ProcessDirectoryFlags));
    const auto status = target->verify(&target->fingerprint);
    if (status != ProcessActionResult::Ready)
        return {status, {}, {}};
    target->critical = desktopCritical(int(identity.pid), source);
    if (target->handle.liveness() == ESRCH)
        return {ProcessActionResult::Exited, {}, {}};
    if (guard.cancelled())
        return {ProcessActionResult::Cancelled, {}, {}};
    return {ProcessActionResult::Ready, target, target->critical};
}

ProcessActionResult actOnProcess(const PreparedProcess &process, int number, SignalGuard &guard, bool warned)
{
    if (guard.cancelled())
        return ProcessActionResult::Cancelled;
    if (number != SIGTERM && number != SIGKILL)
        return ProcessActionResult::Unverified;
    if (process.handle.liveness() == ESRCH)
        return ProcessActionResult::Exited;
    // An ordinary process can move into a protected group while its dialog
    // is open. Require a fresh action if it now needs the stronger warning.
    if (process.critical == DesktopCritical::None && !warned) {
        const auto critical = desktopCritical(int(process.identity.pid), process.source);
        if (critical != DesktopCritical::None && process.handle.liveness() == ESRCH)
            return ProcessActionResult::Exited;
        if (critical == DesktopCritical::Unknown)
            return ProcessActionResult::AskAgain;
        if (critical != DesktopCritical::None)
            return ProcessActionResult::Unverified;
    }
    const auto status = process.verify();
    if (status != ProcessActionResult::Ready)
        return status;
    if (int(process.identity.pid) == getpid() && number == SIGTERM)
        return ProcessActionResult::Ready; // The GUI performs normal Quit.
    const int error = guard.deliver(process.source.sendSignal, process.handle.fd, number);
    if (error == SignalGuard::Cancelled)
        return ProcessActionResult::Cancelled;
    if (error == ESRCH)
        return ProcessActionResult::Exited;
    return error ? ProcessActionResult::SendFailed : ProcessActionResult::Ready;
}

std::shared_ptr<const EndTargets> prepareEndTask(const AppMemory &app, const GraphicalDisplays &displays,
                                                const EndTaskSource &source, std::stop_token stop)
{
    auto result = std::make_shared<EndTargets>();
    if (stop.stop_requested() || app.id.isEmpty() || !source.openPidfd || !source.sendSignal || !source.graphicalSessions)
        return result;

    result->displays = displays;
    result->uid = source.uid;
    result->appId = app.id;
    result->recheck = steamClientId(app.id) || steamGame(app.id);
    result->sendSignal = source.sendSignal;
    result->attributedPids = source.attributedPids;
    result->ticketSource = source.ticket;
    result->whileTicket = source.whileTicket;
    // An action from before a stall doesn't go on after it, not even with an answer
    // that is newer than both (#760). An error that is gone since is no obstacle:
    // the answer has read everything anew.
    const auto stalls = source.stalls ? source.stalls() : 0;
    const QDir proc(source.procRoot);
    std::vector<std::unique_ptr<Target>> candidates;
    QHash<QString, QString> candidateScopes;
    const auto scope = source.desktop.apps ? source.desktop.apps->sessionScope() : QString();
    if (!scope) {
        result->ticket.reset();
        return result;
    }
    const auto &session = *scope;
    for (const auto &text : app.pids) {
        if (stop.stop_requested())
            return {};
        const int pid = text.toInt();
        const bool self = pid == getpid();
        if (pid <= 1 || text != QString::number(pid) || (self && app.id != TaskManagerId)) {
            ++result->skipped.identity;
            continue;
        }
        auto target = std::make_unique<Target>(proc, text, pid, source.openPidfd(pid), app.scopes.value(text));
        // A session child can depend on a process above it. Even a previous
        // non-match can become a new launcher before KWin receives the request.
        target->commands = !session.isEmpty() && (commandScope(target->scope, session)
            || target->scope.section(u'/', -1).startsWith(u"vte-spawn-"));
        result->recheck |= target->commands;
        if (target->handle.alive())
            target->executable = processExecutable(target->process, uint(pid), source.uid, target->commands);
        if (!target->executable) {
            ++result->skipped.identity;
            continue;
        }
        candidateScopes.insert(text, target->scope);
        candidates.push_back(std::move(target));
    }
    // Bind the PIDs before checking attribution. The executable must remain
    // the same through verification, including any ownership changes within a unit.
    const auto attributed = !candidateScopes.isEmpty() && source.attributedPids
        ? source.attributedPids(app.id, candidateScopes) : Attribution({});
    if (attributed && attributed->ticket)
        result->ticket = attributed->ticket;
    else if (source.ticket)
        result->ticket = source.ticket();
    if (!attributed || (source.stalls && source.stalls() != stalls))
        result->ticket.reset();
    if (!result->ticket)
        return result;
    const auto self = QString::number(getpid());
    for (auto &target : candidates) {
        if (stop.stop_requested())
            return {};
        const auto pid = target->process.dirName();
        const auto exe = app.controlExecutables.constFind(pid);
        const bool member = (!source.attributedPids || attributed->pids.contains(pid))
            && (!target->scope.isEmpty()
                || (exe != app.controlExecutables.cend()
                    && normalizedProcessExe(QFile::decodeName(target->executable->path)) == *exe));
        if (!member || !target->matchesIdentity(source.uid)) {
            ++result->skipped.identity;
            continue;
        }
        if (!target->matchesSession(displays, result->sessionCount, &source.graphicalSessions)) {
            ++result->skipped.session;
            continue;
        }
        result->scopes.insert(pid, target->scope);
        if (pid == self) {
            Q_ASSERT(app.id == TaskManagerId);
            result->self = std::move(target);
        } else {
            result->processes.push_back(std::move(target));
        }
    }
    return result;
}

int endTargetCount(const EndTargets &targets)
{
    return int(targets.processes.size()) + bool(targets.self);
}

bool targetsAvailable(const EndTargets &targets)
{
    return targets.ticket && (!targets.ticketSource || targets.ticketSource() == targets.ticket);
}

EndSkips endTargetSkips(const EndTargets &targets)
{
    return targets.skipped;
}

QSet<int> otherTargetPids(const EndTargets &targets)
{
    QSet<int> pids;
    pids.reserve(qsizetype(targets.processes.size()));
    for (const auto &target : targets.processes)
        pids.insert(target->pid);
    return pids;
}

bool needsWindowRecheck(const EndTargets &targets)
{
    return targets.recheck && bool(targets.attributedPids);
}

QSet<int> recheckWindowPids(const EndTargets &targets)
{
    const auto members = targets.attributedPids ? targets.attributedPids(targets.appId, targets.scopes)
                                                : Attribution({});
    if (!members || (members->ticket && members->ticket != targets.ticket))
        return {};
    auto sessions = targets.sessionCount;
    QSet<int> result;
    for (const auto &target : targets.processes) {
        if ((!targets.attributedPids || members->pids.contains(target->process.dirName()))
            && target->matchesSession(targets.displays, sessions)
            && target->matchesIdentity(targets.uid))
            result.insert(target->pid);
    }
    // An error can have come up while the processes were looked at.
    return targetsAvailable(targets) ? result : QSet<int>();
}

bool isLiveTarget(const EndTargets &targets, int pid)
{
    return std::ranges::any_of(targets.processes, [pid](const auto &target) {
        return target->pid == pid && target->handle.alive();
    });
}

void SignalGuard::cancel()
{
    m_stop.request_stop();
    // Wait only for a send already committed to the kernel, never for /proc
    // reads or attribution. The worker checks again while holding this lock.
    const std::lock_guard lock(m_delivery);
}

int SignalGuard::deliver(const std::function<int(int, int)> &send, int fd, int number, const WhileTicket &whileTicket)
{
    const std::lock_guard lock(m_delivery);
    // Always this lock before that of the ticket. Nothing in here waits for a drive.
    int result = Cancelled;
    const auto deliver = [&] {
        if (cancelled() || late())
            return;
        result = send(fd, number) == 0 ? 0 : errno;
        m_sent.ended += result == 0;
        m_sent.failed += result != 0 && result != ESRCH;
    };
    if (!whileTicket)
        deliver();
    else if (!cancelled() && !late() && !whileTicket(deliver))
        result = OtherTicket;
    return result;
}

SignalGuard::Sent SignalGuard::sent() const
{
    const std::lock_guard lock(m_delivery);
    return m_sent;
}

EndResult signalTargets(const EndTargets &targets, int number, SignalGuard *guard)
{
    EndResult result;
    result.skipped = targets.skipped;
    SignalGuard always({});
    if (!guard)
        guard = &always;
    // Games can still be saving once the last window has gone.
    if (number == SIGTERM && steamGame(targets.appId))
        return result;
    std::optional<Attribution> attributed;
    auto sessionCount = targets.sessionCount;
    const auto signal = [&](const Target &target) {
        if (result.unavailable || guard->cancelled() || guard->late() || !target.handle.alive())
            return;
        if (targets.attributedPids && steamClientId(targets.appId)) {
            // A process can move below reaper even between two sends.
            attributed = targets.attributedPids(targets.appId, {{target.process.dirName(), target.scope}});
        } else if (targets.attributedPids && !attributed) {
            attributed = targets.attributedPids(targets.appId, targets.scopes);
        }
        // A new answer after an error doesn't belong to this action either.
        if (targets.attributedPids && (!attributed || (attributed->ticket && attributed->ticket != targets.ticket))) {
            result.unavailable = true;
        } else if (attributed && !attributed->pids.contains(target.process.dirName())) {
            ++result.skipped.identity;
        } else if (!target.matchesSession(targets.displays, sessionCount)) {
            ++result.skipped.session;
        } else if (!target.matchesIdentity(targets.uid)) {
            ++result.skipped.identity;
        } else {
            // Last, because an error or a stall can have come up while the process was
            // looked at.
            const int error = guard->deliver(targets.sendSignal, target.handle.fd, number, [&](const std::function<void()> &send) {
                if (targets.whileTicket)
                    return targets.ticket && targets.whileTicket(*targets.ticket, send);
                if (!targetsAvailable(targets))
                    return false;
                send();
                return true;
            });
            if (!error)
                ++result.ended;
            else if (error == SignalGuard::OtherTicket)
                result.unavailable = true;
            else if (error != ESRCH && error != SignalGuard::Cancelled)
                ++result.failed;
        }
    };
    if (number == SIGTERM) {
        if (guard->cancelled())
            return result;
        // Read parent links before sending anything. A parent may exit and
        // reparent its children as soon as it receives SIGTERM.
        const auto pids = otherTargetPids(targets);
        QMultiHash<int, const Target *> children;
        QList<const Target *> ordered;
        for (const auto &target : targets.processes) {
            const int parent = target->handle.alive() ? target->parentPid() : 0;
            if (pids.contains(parent) && parent != target->pid)
                children.insert(parent, target.get());
            else
                ordered.append(target.get());
        }
        for (qsizetype i = 0; i < ordered.size(); ++i) {
            const auto [first, last] = children.equal_range(ordered[i]->pid);
            for (auto child = first; child != last; ++child)
                ordered.append(child.value());
            signal(*ordered[i]);
        }
        // Independently read parent links can be inconsistent if processes
        // exit or reparent during the scan. Still validate any unvisited PID.
        if (ordered.size() < qsizetype(targets.processes.size())) {
            QSet<int> visited;
            for (const auto *target : ordered)
                visited.insert(target->pid);
            for (const auto &target : targets.processes)
                if (!visited.contains(target->pid))
                    signal(*target);
        }
    } else {
        for (const auto &target : targets.processes)
            signal(*target);
        // End Task deliberately skips ~AboutWindow() and any in-flight work.
        if (targets.self)
            signal(*targets.self);
    }
    return result;
}

EndResult endTask(const EndTargets &targets, SignalGuard *guard)
{
    return signalTargets(targets, SIGKILL, guard);
}
}
