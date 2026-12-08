// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "appcontrol.h"

#include <QDir>
#include <QFile>

#include <cerrno>
#include <climits>
#include <csignal>
#include <poll.h>
#include <sys/stat.h>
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

    bool alive() const
    {
        pollfd request{fd, POLLIN, 0};
        return fd >= 0 && poll(&request, 1, 0) == 0;
    }

    int fd;
};

struct Executable {
    QString path;
    dev_t device;
    ino_t inode;
    bool operator==(const Executable &) const = default;
};

std::optional<Executable> processExecutable(const QDir &process)
{
    const auto link = QFile::encodeName(process.filePath(u"exe"_s));
    char target[PATH_MAX];
    const auto size = readlink(link.constData(), target, sizeof(target));
    struct stat info{};
    if (size <= 0 || size == ssize_t(sizeof(target)) || stat(link.constData(), &info) != 0)
        return {};
    return Executable{QFile::decodeName(QByteArrayView(target, size).toByteArray()), info.st_dev, info.st_ino};
}

struct Target {
    Target(const QDir &proc, const QString &pid, int fd, QString unit)
        : process(proc.filePath(pid)), handle(fd), scope(std::move(unit))
    {}

    bool matchesIdentity(uint uid) const
    {
        struct stat info{};
        if (!handle.alive() || stat(QFile::encodeName(process.path()).constData(), &info) != 0 || info.st_uid != uid)
            return false;
        if (!scope.isEmpty() && !processInScope(process, scope))
            return false;
        const auto current = processExecutable(process);
        return executable && current == executable && handle.alive();
    }

    bool matchesSession(const GraphicalDisplays &displays, std::optional<int> &sessionCount,
                        const std::function<int()> *readSessions = nullptr) const
    {
        const auto environment = readFile(process.filePath(u"environ"_s));
        if (!environment)
            return false;
        const auto actual = graphicalDisplays(*environment);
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

    QDir process;
    ProcessHandle handle;
    QString scope;
    std::optional<Executable> executable;
};

}

struct EndTargets {
    GraphicalDisplays displays;
    uint uid = 0;
    std::optional<int> sessionCount;
    EndSkips skipped;
    std::function<int(int, int)> sendSignal;
    decltype(EndTaskSource::attributedPids) attributedPids;
    QHash<QString, QString> scopes;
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

int graphicalSessionCount(const QString &logindRoot, uint uid)
{
    // Read logind's runtime state without a bus round trip. Missing or
    // inconsistent records cannot establish that this is the only session.
    const QDir logind(logindRoot);
    const QByteArray user = QByteArray::number(uid);
    const auto userPath = logind.filePath(u"users/"_s + QString::fromLatin1(user));
    const auto userState = readFile(userPath);
    if (!userState)
        return -1;
    auto sessions = field(*userState, "SESSIONS=");
    if (sessions.isNull())
        return -1;

    int count = 0;
    while (!sessions.isEmpty()) {
        const auto id = takeToken(sessions, ' ');
        if (id.isEmpty())
            continue;
        // Session IDs are filenames. Reject corrupt or partial state.
        if (id.contains('/') || id == "." || id == "..")
            return -1;
        const auto state = readFile(logind.filePath(u"sessions/"_s + QString::fromLatin1(id)));
        if (!state || field(*state, "UID=") != user)
            return -1;
        const auto type = field(*state, "TYPE=");
        if (type == "wayland" || type == "x11")
            ++count;
        else if (type != "tty" && type != "unspecified" && type != "web")
            return -1;
    }
    const auto current = readFile(userPath);
    return current && field(*current, "SESSIONS=") == field(*userState, "SESSIONS=") ? count : -1;
}

EndTaskSource systemEndTaskSource(const SystemPaths &paths, std::shared_ptr<MemoryCollector> collector)
{
    if (paths.root != u"/"_s)
        return {};
    if (!collector)
        collector = std::make_shared<MemoryCollector>(paths);
    return {
        u"/proc"_s, getuid(),
        [] { return graphicalSessionCount(u"/run/systemd"_s, getuid()); },
        [](int pid) { return int(syscall(SYS_pidfd_open, pid, 0)); },
        [](int fd, int signal) { return int(syscall(SYS_pidfd_send_signal, fd, signal, nullptr, 0)); },
        [collector = std::move(collector)](const QString &id, const QHash<QString, QString> &scopes) {
            return collector->scopedControlPids(id, scopes);
        }
    };
}

std::shared_ptr<const EndTargets> prepareEndTask(const AppMemory &app, const GraphicalDisplays &displays,
                                                const EndTaskSource &source)
{
    auto result = std::make_shared<EndTargets>();
    if (app.id.isEmpty() || !source.openPidfd || !source.sendSignal || !source.graphicalSessions)
        return result;

    result->displays = displays;
    result->uid = source.uid;
    result->appId = app.id;
    result->sendSignal = source.sendSignal;
    result->attributedPids = source.attributedPids;
    const QDir proc(source.procRoot);
    std::vector<std::unique_ptr<Target>> candidates;
    QHash<QString, QString> candidateScopes;
    for (const auto &text : app.pids) {
        const int pid = text.toInt();
        const bool self = pid == getpid();
        if (pid <= 1 || text != QString::number(pid) || (self && app.id != TaskManagerId)) {
            ++result->skipped.identity;
            continue;
        }
        auto target = std::make_unique<Target>(proc, text, source.openPidfd(pid), app.scopes.value(text));
        if (target->handle.alive())
            target->executable = processExecutable(target->process);
        if (!target->executable) {
            ++result->skipped.identity;
            continue;
        }
        if (!target->scope.isEmpty())
            candidateScopes.insert(text, target->scope);
        candidates.push_back(std::move(target));
    }
    // Bind the PIDs before checking attribution. The executable must remain
    // the same through verification, including any ownership changes within a unit.
    const auto scoped = !candidateScopes.isEmpty() && source.attributedPids
        ? source.attributedPids(app.id, candidateScopes) : QSet<QString>();
    const auto self = QString::number(getpid());
    for (auto &target : candidates) {
        const auto pid = target->process.dirName();
        const auto scope = candidateScopes.constFind(pid);
        const auto exe = app.controlExecutables.constFind(pid);
        const bool member = scope != candidateScopes.cend()
            ? (!source.attributedPids || scoped.contains(pid))
            : (exe != app.controlExecutables.cend() && normalizedProcessExe(target->executable->path) == *exe);
        if (!member || !target->matchesIdentity(source.uid)) {
            ++result->skipped.identity;
            continue;
        }
        if (!target->matchesSession(displays, result->sessionCount, &source.graphicalSessions)) {
            ++result->skipped.session;
            continue;
        }
        if (scope != candidateScopes.cend())
            result->scopes.insert(pid, *scope);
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

EndSkips endTargetSkips(const EndTargets &targets)
{
    return targets.skipped;
}

EndResult endTask(const EndTargets &targets)
{
    EndResult result;
    result.skipped = targets.skipped;
    std::optional<QSet<QString>> scopedPids;
    auto sessionCount = targets.sessionCount;
    const auto signal = [&](const Target &target) {
        if (!target.handle.alive())
            return;
        if (!target.scope.isEmpty() && targets.attributedPids && !scopedPids)
            scopedPids = targets.attributedPids(targets.appId, targets.scopes);
        if (scopedPids && !target.scope.isEmpty() && !scopedPids->contains(target.process.dirName())) {
            ++result.skipped.identity;
        } else if (!target.matchesSession(targets.displays, sessionCount)) {
            ++result.skipped.session;
        } else if (!target.matchesIdentity(targets.uid)) {
            ++result.skipped.identity;
        } else if (targets.sendSignal(target.handle.fd, SIGKILL) == 0) {
            ++result.ended;
        } else if (errno != ESRCH) {
            ++result.failed;
        }
    };
    for (const auto &target : targets.processes)
        signal(*target);
    // End Task deliberately skips ~AboutWindow() and any in-flight work.
    if (targets.self)
        signal(*targets.self);
    return result;
}
}
