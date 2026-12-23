// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "diskpools.h"
#include "data/samplefile_p.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <csignal>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#include <thread>
#include <vector>

namespace About
{
namespace
{
using Detail::Fd;
using Detail::number;

QByteArray toolPath(const QByteArray &name)
{
    // Only folders of the system, whatever PATH says. The last is NixOS.
    for (const auto *folder : {"/usr/bin/", "/usr/sbin/", "/bin/", "/sbin/", "/usr/local/bin/", "/usr/local/sbin/", "/run/current-system/sw/bin/"}) {
        const auto path = folder + name;
        if (::access(path.constData(), X_OK) == 0)
            return path;
    }
    return {};
}

// One that was killed and is still stuck in the kernel. Until it has gone
// another one would only get stuck as well.
std::atomic<pid_t> stuck = 0;

bool reaped(pid_t pid, int *status = nullptr)
{
    pid_t result;
    do {
        result = ::waitpid(pid, status, WNOHANG);
    } while (result < 0 && errno == EINTR);
    return result != 0;
}
}

QByteArray diskPoolName(const DiskMount &mount)
{
    if (mount.type != "zfs")
        return {};
    const auto end = std::ranges::find_if(mount.source, [](char c) { return c == '/' || c == '@'; });
    const auto name = mount.source.first(end - mount.source.begin());
    const auto letter = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
    // pool_namecheck(). So it's never taken for an option either.
    const bool valid = !name.isEmpty() && letter(name[0]) && std::ranges::all_of(name, [&](char c) {
        return letter(c) || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == ':' || c == ' ';
    });
    return valid ? name : QByteArray();
}

std::optional<DiskPool> parseDiskPool(QByteArrayView text, const QByteArray &pool)
{
    // print_list_stats() in zpool_main.c, 0.8 to 2.4. The pool comes first,
    // then with a tab in front each group (mirror-0) and device. Lines without
    // one begin the logs, special, dedup, cache and spare devices.
    DiskPool result;
    bool named = false, spares = false;
    while (!text.isEmpty()) {
        const auto newline = text.indexOf('\n');
        const auto line = newline < 0 ? text : text.first(newline);
        text = newline < 0 ? QByteArrayView() : text.sliced(newline + 1);
        const auto fields = line.toByteArray().split('\t');
        if (!named) {
            if (fields.size() < 2 || fields[0] != pool)
                return {};
            named = true;
            continue;
        }
        if (fields.size() < 3 || !fields[0].isEmpty()) {
            spares = line.startsWith("spare"); // Nothing of the pool is on them until they're used.
            continue;
        }
        if (spares)
            continue;
        const auto &name = fields[1];
        // A device that is gone may only have a number left, and the path of
        // one can belong to another disk by now.
        const bool gone = std::ranges::all_of(name, [](char c) { return c >= '0' && c <= '9'; });
        if (name.startsWith('/') && std::any_of(fields.begin() + 2, fields.end(), [](const QByteArray &f) { return f == "ONLINE" || f == "DEGRADED"; }))
            result.devices << name;
        else if (name.startsWith('/') || gone)
            result.complete = false;
    }
    return result.devices.isEmpty() ? std::nullopt : std::optional(result);
}

std::optional<QByteArray> runDiskTool(const QByteArrayList &arguments)
{
    using namespace std::chrono;
    if (const auto pid = stuck.load(); pid && !reaped(pid))
        return {};
    stuck = 0;
    const auto path = toolPath(arguments.value(0));
    int ends[2];
    if (path.isEmpty() || ::pipe2(ends, O_CLOEXEC) != 0)
        return {};
    Fd output(ends[0]), input(ends[1]);
    posix_spawn_file_actions_t files;
    posix_spawnattr_t attributes;
    ::posix_spawn_file_actions_init(&files);
    ::posix_spawnattr_init(&attributes);
    ::posix_spawn_file_actions_addopen(&files, 0, "/dev/null", O_RDONLY, 0);
    ::posix_spawn_file_actions_adddup2(&files, input.value, 1);
    ::posix_spawn_file_actions_addopen(&files, 2, "/dev/null", O_WRONLY, 0);
    sigset_t none, usual;
    ::sigemptyset(&none);
    ::sigemptyset(&usual);
    ::sigaddset(&usual, SIGPIPE);
    ::posix_spawnattr_setsigmask(&attributes, &none);
    ::posix_spawnattr_setsigdefault(&attributes, &usual);
    ::posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF);
    std::vector<char *> argv;
    for (const auto &argument : arguments)
        argv.push_back(const_cast<char *>(argument.constData()));
    argv.push_back(nullptr);
    std::array<char *, 2> environment{const_cast<char *>("LC_ALL=C"), nullptr};
    pid_t pid = 0;
    const int failed = ::posix_spawn(&pid, path.constData(), &files, &attributes, argv.data(), environment.data());
    ::posix_spawn_file_actions_destroy(&files);
    ::posix_spawnattr_destroy(&attributes);
    input = Fd(-1);
    if (failed)
        return {};
    const auto deadline = steady_clock::now() + seconds(3);
    const auto left = [&] { return int(std::max<qint64>(duration_cast<milliseconds>(deadline - steady_clock::now()).count(), 0)); };
    QByteArray text;
    bool ended = false;
    char buffer[4096];
    while (!ended) {
        pollfd file{output.value, POLLIN, 0};
        const int ready = ::poll(&file, 1, left());
        if (ready < 0 && errno == EINTR)
            continue;
        if (ready <= 0)
            break;
        const auto size = ::read(output.value, buffer, sizeof(buffer));
        if (size < 0 && errno == EINTR)
            continue;
        if (size < 0 || text.size() + size > (1 << 20))
            break;
        ended = size == 0;
        text.append(buffer, size);
    }
    // It has closed its output, so it's about to exit. Or it never will.
    int status = 0;
    for (int wait = ended ? 0 : 100; !reaped(pid, &status); ++wait) {
        if (wait == 100)
            ::kill(pid, SIGKILL);
        if (wait == 200) {
            stuck = pid;
            return {};
        }
        std::this_thread::sleep_for(milliseconds(1));
    }
    return ended && WIFEXITED(status) && WEXITSTATUS(status) == 0 ? std::optional(text) : std::nullopt;
}

namespace
{
std::optional<QByteArray> ask(const QByteArrayList &arguments, const DiskSources &sources)
{
    return sources.tool ? sources.tool(arguments) : runDiskTool(arguments);
}
}

std::optional<DiskSpace> readDiskPoolSpace(const QByteArray &pool, const DiskSources &sources, const std::function<bool()> &more)
{
    // Lines of numbers, without the names. "-" is a property that an old pool
    // doesn't have.
    const auto lines = [&](const QByteArrayList &arguments, qsizetype columns) {
        QList<QList<quint64>> result;
        const auto text = ask(arguments, sources).value_or(QByteArray());
        for (const auto &line : text.split('\n')) {
            QList<quint64> values;
            for (const auto &field : line.split('\t')) {
                const auto value = field == "-" ? 0 : number<quint64>(field);
                if (!value)
                    break;
                values << *value;
            }
            if (values.size() == columns)
                result << values;
        }
        return result;
    };
    // Used is everything in the pool, and space that the first dataset has
    // reserved for itself. Available is what that dataset may still fill
    // (dsl_dataset_space): its reservation comes on top, and its refquota,
    // which is only about its own files, cuts it off.
    const auto root = [&] { return lines({"zfs", "list", "-Hpo", "used,available,refquota,referenced,usedbyrefreservation", pool}, 5); };
    const auto answer = [](quint64 used, quint64 available) -> std::optional<DiskSpace> {
        quint64 total;
        return __builtin_add_overflow(used, available, &total) ? std::nullopt : std::optional(DiskSpace{total, used, available});
    };
    const auto cutOff = [](const QList<quint64> &first) { return first[2] != 0 && first[1] >= first[2] - std::min(first[2], first[3]); };
    const auto whole = [&](const QList<quint64> &first) { return answer(first[0], first[1] - std::min(first[1], first[4])); };
    auto first = root();
    if (first.size() != 1)
        return {};
    if (!cutOff(first[0]))
        return whole(first[0]);

    // A dataset below it, without limits of its own, has what the pool has. The
    // two have to be from the same state of the pool. Comparing the first one
    // isn't enough: it can have changed and changed back.
    const auto wanted = [&] { return !more || more(); };
    const auto state = [&] { return sources.poolState ? sources.poolState(pool) : readDiskPoolState(pool); };
    constexpr int Attempts = 2;
    for (int attempt = 1; attempt <= Attempts; ++attempt) {
        if (!wanted())
            return {};
        const auto before = state();
        if (!before) {
            constexpr std::chrono::milliseconds Pause(20); // Most are written in less.
            if (attempt < Attempts)
                sources.pause ? sources.pause(Pause) : std::this_thread::sleep_for(Pause);
            continue;
        }
        if (!wanted())
            return {};
        first = root();
        if (first.size() != 1)
            return {};
        if (!cutOff(first[0]))
            return whole(first[0]);
        if (!wanted())
            return {};
        std::optional<quint64> below;
        for (const auto &child : lines({"zfs", "list", "-Hpo", "available,quota,refquota,reservation,refreservation", "-d", "1", "-t", "filesystem", pool}, 5)) {
            if (std::all_of(child.begin() + 1, child.end(), [](quint64 limit) { return limit == 0; }))
                below = std::max(below.value_or(0), child[0]);
        }
        if (!below || !wanted())
            return {};
        if (state() == before)
            return answer(first[0][0], *below);
    }
    return {}; // Too busy. The last value stays until it's too old.
}

std::optional<quint64> readDiskPoolState(const QByteArray &pool, const SystemPaths &paths)
{
    // spa_txg_history_show(): number, birth and state, oldest first. It's S from
    // before spa_sync() until after it, then C. The newest one is always open.
    const Fd file(::open((QFile::encodeName(paths.path(QStringLiteral("proc/spl/kstat/zfs/"))) + pool + "/txgs").constData(), O_RDONLY | O_CLOEXEC));
    QByteArray text;
    char buffer[4096];
    for (;;) {
        const auto size = file.value < 0 ? -1 : ::read(file.value, buffer, sizeof(buffer));
        if (size < 0 && file.value >= 0 && errno == EINTR)
            continue;
        if (size < 0 || text.size() + size > (4 << 20))
            return {};
        if (size == 0)
            break;
        text.append(buffer, size);
    }
    std::optional<quint64> written, next;
    for (const auto &line : text.split('\n')) {
        const auto fields = line.simplified().split(' ');
        const auto group = number<quint64>(fields[0]);
        if (!group || fields.size() < 12 || fields[2].size() != 1)
            continue; // The two lines on top.
        if (fields[2] == "S")
            return {};
        (fields[2] == "C" ? written : next) = group;
    }
    // Without the one after it nobody can tell that it hasn't been started.
    return written && next && *next > *written ? written : std::nullopt;
}

void DiskPools::check(const QList<DiskMount> &mounts, const DiskInventory &inventory, const SystemPaths &paths)
{
    std::map<QByteArray, QList<DiskMount>> now;
    for (const auto &mount : mounts) {
        if (const auto pool = diskPoolName(mount); !pool.isEmpty())
            now[pool].append(mount);
    }
    std::erase_if(m_pools, [&](const auto &entry) { return !now.contains(entry.first); });
    if (now.empty())
        return;
    QList<DiskId> disks;
    for (const auto &disk : inventory.disks)
        disks << disk.id;
    const bool changed = m_watch.changed();
    if (changed)
        m_watch = DiskMountWatch(::open(QFile::encodeName(paths.path(QStringLiteral("proc/self/mountinfo"))).constData(), O_RDONLY | O_CLOEXEC));
    const bool all = changed || disks != m_disks;
    m_disks = disks;
    for (const auto &[pool, places] : now) {
        auto &entry = m_pools[pool];
        if (all || entry.mounts != places) {
            entry.certain = false;
            entry.askedMs.reset();
        }
        entry.mounts = places;
    }
}

std::optional<DiskPool> DiskPools::known(const QByteArray &pool) const
{
    const auto entry = m_pools.find(pool);
    return entry == m_pools.end() || !entry->second.certain ? std::nullopt : entry->second.pool;
}

bool DiskPools::outdated(const QByteArray &pool) const
{
    const auto entry = m_pools.find(pool);
    return entry != m_pools.end() && entry->second.pool && !entry->second.certain;
}

bool DiskPools::update(const QByteArray &pool, const DiskSources &sources, qint64 nowMs)
{
    const auto entry = m_pools.find(pool);
    if (entry == m_pools.end() || (entry->second.askedMs && nowMs - *entry->second.askedMs < LifetimeMs))
        return false;
    auto &state = entry->second;
    const auto before = known(pool);
    const auto text = ask({"zpool", "list", "-HvPLp", pool}, sources);
    state.pool = text ? parseDiskPool(*text, pool) : std::nullopt;
    state.certain = state.pool && !m_watch.changed();
    state.askedMs = nowMs;
    return known(pool) != before;
}
}
