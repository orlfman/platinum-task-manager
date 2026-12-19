// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "privhelper.h"
#include "cpu/raplselect.h"

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <climits>
#include <fcntl.h>
#include <linux/openat2.h>
#include <linux/magic.h>
#include <sys/file.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>
#include <utility>

namespace About::Priv
{
Operations::Operations()
    : open2([](int dir, const char *path, int flags, uint64_t resolve) {
          const open_how how{uint64_t(flags), 0, resolve};
          return int(syscall(SYS_openat2, dir, path, &how, sizeof(how)));
      }),
      create([](int dir, const char *path, int flags, mode_t mode) { return openat(dir, path, flags, mode); }),
      close(::close), stat(fstat), statfs(fstatfs), pread(::pread), pwrite(::pwrite),
      lookup(fstatat), readLink(readlinkat), read(::read), write(::write),
      openDir(fdopendir), next(readdir), closeDir(closedir), lock(flock), mask(umask), now(clock_gettime),
      sleep(clock_nanosleep), chmod(fchmod), sync(fsync), rename(renameat2), unlink(unlinkat)
{
}

bool waitForReload(pid_t child, const Wait &wait)
{
    if (child <= 0)
        return false;
    int status;
    pid_t result;
    do {
        result = wait(child, &status, 0);
    } while (result < 0 && errno == EINTR);
    return result == child && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

namespace
{
constexpr int directory = O_RDONLY | O_CLOEXEC | O_DIRECTORY;
constexpr int reading = O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW;
constexpr uint64_t confined = RESOLVE_BENEATH | RESOLVE_NO_MAGICLINKS | RESOLVE_NO_XDEV;
constexpr char rulesPath[] = "etc/udev/rules.d";
constexpr char lockName[] = "platinum-task-manager.lock";

struct Fd {
    Operations &ops;
    int fd;
    Fd(Operations &ops, int fd = -1) : ops(ops), fd(fd) {}
    Fd(Fd &&other) noexcept : ops(other.ops), fd(other.release()) {}
    ~Fd() { close(); }
    int release() { return std::exchange(fd, -1); }
    bool close() { return fd < 0 || ops.close(release()) == 0; }
    explicit operator bool() const { return fd >= 0; }
};

// A RESOLVE_BENEATH lookup that passes ".." (sysfs class links do) fails
// with EAGAIN when any rename or mount happens on the system meanwhile;
// openat2(2) asks the caller to retry. Bounded, so a busy system can't
// keep the helper spinning; a lasting EAGAIN fails like any open (#364).
int openBeneath(Operations &ops, int dir, const char *path, int flags, uint64_t resolve)
{
    int fd = -1;
    for (int attempt = 0; attempt < 16; ++attempt) {
        fd = ops.open2(dir, path, flags, resolve);
        if (fd >= 0 || errno != EAGAIN)
            break;
    }
    return fd;
}

bool same(const struct stat &a, const struct stat &b)
{
    return a.st_dev == b.st_dev && a.st_ino == b.st_ino;
}

bool writeAll(Operations &ops, int fd, std::string_view bytes)
{
    while (!bytes.empty()) {
        const auto n = ops.write(fd, bytes.data(), bytes.size());
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return false;
        bytes.remove_prefix(n);
    }
    return true;
}

// One extra byte distinguishes an exact match from an identical prefix.
std::optional<std::string> readBounded(Operations &ops, int fd, size_t limit)
{
    std::string bytes;
    char buffer[512];
    while (bytes.size() <= limit) {
        const auto n = ops.read(fd, buffer, std::min(sizeof(buffer), limit + 1 - bytes.size()));
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0)
            return {};
        if (n == 0)
            break;
        bytes.append(buffer, n);
    }
    return bytes;
}

struct Tree {
    Operations &ops;
    int root;
    uid_t uid;
    gid_t gid;

    bool owned(const struct stat &st) const { return st.st_uid == uid && st.st_gid == gid; }
    bool trusted(const struct stat &st) const { return owned(st) && !(st.st_mode & 0022); }
    bool safeDir(int fd) const
    {
        struct stat st{};
        return ops.stat(fd, &st) == 0 && S_ISDIR(st.st_mode) && trusted(st);
    }
    bool file(const struct stat &st, mode_t mode) const
    {
        return owned(st) && S_ISREG(st.st_mode) && (st.st_mode & 07777) == mode && st.st_nlink == 1;
    }

    // Only fixed, relative paths. Report missing separately from any unsafe
    // component, lookup failure or unsupported openat2.
    Fd dir(std::string_view path, bool *missing = nullptr) const
    {
        Fd current(ops);
        while (!path.empty()) {
            const auto end = path.find('/');
            const std::string part(path.substr(0, end));
            Fd next(ops, ops.open2(current ? current.fd : root, part.c_str(), directory, RESOLVE_NO_SYMLINKS));
            if (!next) {
                if (missing && errno == ENOENT)
                    *missing = true;
                return Fd(ops);
            }
            if (!safeDir(next.fd) || !current.close())
                return Fd(ops);
            current.fd = next.release();
            if (end == path.npos)
                break;
            path.remove_prefix(end + 1);
        }
        return current;
    }

    Fd program(const char *name) const
    {
        auto bin = dir("usr/bin");
        if (!bin)
            return Fd(ops);
        Fd fd(ops, ops.open2(bin.fd, name, O_PATH | O_CLOEXEC, RESOLVE_NO_SYMLINKS));
        struct stat st{};
        if (!fd || ops.stat(fd.fd, &st) || !S_ISREG(st.st_mode) || !trusted(st)
            || !(st.st_mode & S_IXUSR) || (st.st_mode & (S_ISUID | S_ISGID)))
            return Fd(ops);
        return fd;
    }

    RuleState ownedFile(int dirfd, const char *name, size_t limit, std::string &contents, Fd *pin = nullptr) const
    {
        struct stat entry{}, opened{};
        if (ops.lookup(dirfd, name, &entry, AT_SYMLINK_NOFOLLOW))
            return errno == ENOENT ? RuleState::Absent : RuleState::Unknown;
        if (!file(entry, 0644))
            return RuleState::Changed;
        Fd fd(ops, ops.open2(dirfd, name, reading, RESOLVE_NO_SYMLINKS));
        if (!fd || ops.stat(fd.fd, &opened) || !same(entry, opened) || !file(opened, 0644))
            return RuleState::Unknown;
        auto bytes = readBounded(ops, fd.fd, limit);
        if (!bytes)
            return RuleState::Unknown;
        contents = std::move(*bytes);
        if (pin)
            pin->fd = fd.release();
        return RuleState::Intact;
    }

    RuleState rule(int dirfd, std::optional<std::string> &id, Fd *pin = nullptr) const
    {
        std::string contents;
        const auto state = ownedFile(dirfd, ruleName, ruleText(std::string(32, '0')).size(), contents, pin);
        if (state != RuleState::Intact)
            return state;
        id = parseRule(contents);
        return id ? RuleState::Intact : RuleState::Changed;
    }

    RuleState record(int dirfd, std::optional<CounterRecord> &result, Fd *pin = nullptr) const
    {
        std::string contents;
        const auto state = ownedFile(dirfd, countersName, 128, contents, pin);
        if (state != RuleState::Intact)
            return state;
        result = parseRecord(contents);
        return result ? RuleState::Intact : RuleState::Changed;
    }

    Inspection inspect(int pinned = -1, Fd *pin = nullptr) const
    {
        Inspection result;
        if (!safeDir(root))
            return result;
        bool missing = false;
        auto ours = dir(rulesPath, &missing);
        if (!ours && !missing)
            return result;
        if (pinned >= 0) {
            struct stat a{}, b{};
            if (!ours || ops.stat(ours.fd, &a) || ops.stat(pinned, &b) || !same(a, b))
                return result;
        }
        result.rulesDirExists = bool(ours);
        result.state = ours ? rule(ours.fd, result.id, pin) : RuleState::Absent;
        for (std::string_view loader : {"run", "usr/local/lib", "usr/lib", "lib"}) {
            struct stat entry{};
            if (loader == "lib") {
                if (ops.lookup(root, "lib", &entry, AT_SYMLINK_NOFOLLOW)) {
                    if (errno == ENOENT)
                        continue;
                    return result;
                }
                if (S_ISLNK(entry.st_mode)) {
                    char link[8];
                    if (!owned(entry) || ops.readLink(root, "lib", link, sizeof(link)) != 7
                        || std::string_view(link, 7) != "usr/lib")
                        return result;
                    continue; // Already checked /usr/lib.
                }
            }
            missing = false;
            const auto path = std::string(loader) + "/udev/rules.d";
            auto other = dir(path, &missing);
            if (missing)
                continue;
            if (!other)
                return result;
            if (ops.lookup(other.fd, ruleName, &entry, AT_SYMLINK_NOFOLLOW) == 0)
                result.namesakes.push_back("/" + path + "/" + ruleName);
            else if (errno != ENOENT)
                return result;
        }
        result.namesakesKnown = true;
        return result;
    }
};

bool acquire(const Tree &tree, int run, int &lockfd)
{
    auto &ops = tree.ops;
    const auto mask = ops.mask(0077);
    lockfd = ops.create(run, lockName, O_RDWR | O_CREAT | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC, 0600);
    ops.mask(mask);
    struct stat st{};
    if (lockfd < 0 || ops.stat(lockfd, &st) || !tree.file(st, 0600))
        return false;
    timespec now{};
    if (ops.now(CLOCK_MONOTONIC, &now))
        return false;
    auto deadline = now;
    deadline.tv_sec += 10;
    for (;;) {
        if (!ops.lock(lockfd, LOCK_EX | LOCK_NB))
            return true;
        if (errno != EWOULDBLOCK && errno != EINTR)
            return false;
        auto wake = now;
        wake.tv_nsec += 100000000;
        if (wake.tv_nsec >= 1000000000) {
            ++wake.tv_sec;
            wake.tv_nsec -= 1000000000;
        }
        if (wake.tv_sec > deadline.tv_sec || (wake.tv_sec == deadline.tv_sec && wake.tv_nsec > deadline.tv_nsec))
            wake = deadline;
        const int rc = ops.sleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &wake, nullptr);
        if ((rc && rc != EINTR) || ops.now(CLOCK_MONOTONIC, &now) || now.tv_sec > deadline.tv_sec
            || (now.tv_sec == deadline.tv_sec && now.tv_nsec >= deadline.tv_nsec))
            return false;
    }
}

std::optional<std::string> attribute(Operations &ops, int base, const char *path, size_t limit = 128)
{
    Fd fd(ops, openBeneath(ops, base, path, reading, confined));
    struct stat st{};
    if (!fd || ops.stat(fd.fd, &st) || !S_ISREG(st.st_mode))
        return {};
    auto bytes = readBounded(ops, fd.fd, limit);
    if (!bytes || bytes->size() > limit || !fd.close())
        return {};
    constexpr auto space = " \t\r\n\v\f";
    const auto begin = bytes->find_first_not_of(space);
    if (begin == bytes->npos)
        return {};
    return bytes->substr(begin, bytes->find_last_not_of(space) - begin + 1);
}

std::optional<unsigned> decimal(std::string_view s)
{
    if (s.empty())
        return {};
    unsigned value;
    const auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), value);
    return error == std::errc() && end == s.data() + s.size() ? std::optional(value) : std::nullopt;
}

bool covered(Operations &ops, int sys, const Rapl::Selection &selected)
{
    const auto online = attribute(ops, sys, "devices/system/cpu/online", 65536);
    if (!online)
        return false;
    std::string_view remaining(*online);
    std::optional<unsigned> previous;
    for (;;) {
        const auto comma = remaining.find(',');
        const auto range = remaining.substr(0, comma);
        const auto dash = range.find('-');
        const auto start = decimal(range.substr(0, dash));
        const auto end = dash == range.npos ? start : decimal(range.substr(dash + 1));
        if (!start || !end || *end < *start || *end >= 1u << 22 || (previous && *start <= *previous))
            return false;
        for (unsigned i = *start; i <= *end; ++i) {
            const auto path = "devices/system/cpu/cpu" + std::to_string(i) + "/topology/physical_package_id";
            const auto package = attribute(ops, sys, path.c_str());
            const auto id = package ? decimal(*package) : std::nullopt;
            if (!id || *id > INT_MAX)
                return false;
            const Rapl::Cpu cpu{true, int(*id)};
            if (!selected.covers({&cpu, 1}))
                return false;
        }
        if (comma == remaining.npos)
            return true;
        remaining.remove_prefix(comma + 1);
        previous = end;
    }
}

struct LiveZone {
    Zone zone;
    dev_t device;
    Fd dir;
};
using Snapshot = std::vector<LiveZone>;

bool energy(Operations &ops, int fd, struct stat &st)
{
    return fd >= 0 && !ops.stat(fd, &st) && S_ISREG(st.st_mode) && !(st.st_mode & 07000);
}

bool snapshot(Operations &ops, int sys, Snapshot &live)
{
    Fd base(ops, openBeneath(ops, sys, "class/powercap", directory, confined));
    if (!base)
        return false;
    DIR *dir = ops.openDir(base.fd);
    if (!dir)
        return false;
    base.release(); // fdopendir owns it now.
    std::vector<std::string> names;
    for (;;) {
        errno = 0;
        const auto entry = ops.next(dir);
        if (!entry) {
            const int error = errno;
            if (ops.closeDir(dir) || error)
                return false;
            break;
        }
        if ((entry->d_type == DT_DIR || entry->d_type == DT_LNK || entry->d_type == DT_UNKNOWN)
            && Rapl::prefixOf(entry->d_name))
            names.emplace_back(entry->d_name);
    }
    std::ranges::sort(names);
    for (auto prefix : Rapl::order) {
        std::vector<Rapl::Zone> zones;
        std::vector<Fd> dirs;
        for (const auto &name : names) {
            if (Rapl::prefixOf(name) != prefix)
                continue;
            const auto path = "class/powercap/" + name;
            Fd zone(ops, openBeneath(ops, sys, path.c_str(), directory, confined));
            if (!zone)
                return false;
            const auto label = attribute(ops, zone.fd, "name");
            if (!label)
                return false;
            zones.push_back({name, *label});
            dirs.push_back(std::move(zone));
        }
        const auto selected = Rapl::select(zones);
        if (selected.state == Rapl::State::Empty)
            continue;
        if (selected.state != Rapl::State::Selected || selected.indices.size() > maxZones)
            return false;
        for (auto i : selected.indices) {
            Fd fd(ops, openBeneath(ops, dirs[i].fd, "energy_uj", O_PATH | O_NOFOLLOW | O_CLOEXEC, confined));
            struct stat st{};
            if (!energy(ops, fd.fd, st) || !fd.close())
                return false;
            live.push_back({{zones[i].name, st.st_ino, st.st_mode & 0777}, st.st_dev, std::move(dirs[i])});
        }
        return covered(ops, sys, selected);
    }
    return false;
}

bool matches(const Snapshot &live, const Request &request, bool final)
{
    if (live.size() != request.zones.size())
        return false;
    for (const auto &expected : request.zones) {
        const auto it = std::ranges::find_if(live, [&](const auto &z) { return z.zone.name == expected.name; });
        if (it == live.end() || it->zone.inode != expected.inode
            || (final ? !(it->zone.mode & S_IROTH) : it->zone.mode != expected.mode))
            return false;
    }
    return true;
}

// No copy or replacement fallback. Only this run's successful O_EXCL
// entitles us to clean up the temporary name.
int publishFile(const Tree &tree, int dir, const char *name, const std::string &id, std::string_view contents)
{
    auto &ops = tree.ops;
    const auto tmp = ".platinum-task-manager-" + id + ".tmp";
    Fd fd(ops, ops.create(dir, tmp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0644));
    if (!fd)
        return 4;
    const auto discard = [&] {
        if (ops.unlink(dir, tmp.c_str(), 0))
            writeAll(ops, STDERR_FILENO, "Could not remove staging file\n");
        return 4;
    };
    struct stat staged{};
    if (!writeAll(ops, fd.fd, contents) || ops.chmod(fd.fd, 0644) || ops.sync(fd.fd)
        || ops.stat(fd.fd, &staged) || !tree.file(staged, 0644) || !fd.close())
        return discard();

    if (ops.rename(dir, tmp.c_str(), dir, name, RENAME_NOREPLACE)) {
        const auto error = errno;
        struct stat source{}, dest{};
        const bool haveSource = !ops.lookup(dir, tmp.c_str(), &source, AT_SYMLINK_NOFOLLOW);
        const auto sourceError = errno;
        const bool haveDest = !ops.lookup(dir, name, &dest, AT_SYMLINK_NOFOLLOW);
        if ((!haveSource && sourceError != ENOENT) || (!haveDest && errno != ENOENT))
            return 6;
        if (haveSource && same(source, staged) && (!haveDest || (error == EEXIST && !same(staged, dest))))
            return discard();
        std::string actual;
        if (haveSource || !haveDest || !same(staged, dest)
            || tree.ownedFile(dir, name, contents.size(), actual) != RuleState::Intact || actual != contents)
            return 6;
    }
    std::string actual;
    if (ops.sync(dir) || tree.ownedFile(dir, name, contents.size(), actual) != RuleState::Intact || actual != contents)
        return 6;
    return 0;
}

int removeFile(const Tree &tree, int dir, const char *name, int pinned, std::string_view contents)
{
    auto &ops = tree.ops;
    struct stat opened{}, entry{};
    if (ops.stat(pinned, &opened) || ops.lookup(dir, name, &entry, AT_SYMLINK_NOFOLLOW)
        || !same(opened, entry) || !tree.file(entry, 0644))
        return 4;
    const int rc = ops.unlink(dir, name, 0);
    std::string actual;
    const auto state = tree.ownedFile(dir, name, contents.size(), actual);
    if (rc && state == RuleState::Intact && actual == contents)
        return 4;
    if (state != RuleState::Absent || ops.sync(dir))
        return 6;
    return 0;
}

Fd procAnchor(const Tree &tree)
{
    auto proc = tree.dir("proc");
    struct statfs fs{};
    if (!proc || tree.ops.statfs(proc.fd, &fs) || fs.f_type != PROC_SUPER_MAGIC)
        return Fd(tree.ops);
    return proc;
}

Fd valueFile(Operations &ops, int proc, int mode)
{
    Fd file(ops, openBeneath(ops, proc, "sys/kernel/perf_event_paranoid",
                           mode | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC, confined | RESOLVE_NO_SYMLINKS));
    struct stat st{};
    if (!file || ops.stat(file.fd, &st) || !S_ISREG(st.st_mode))
        return Fd(ops);
    return file;
}

std::optional<int32_t> liveValue(Operations &ops, int proc)
{
    auto file = valueFile(ops, proc, O_RDONLY);
    if (!file)
        return {};
    char bytes[13];
    size_t used = 0;
    while (used < sizeof(bytes)) {
        const auto n = ops.pread(file.fd, bytes + used, sizeof(bytes) - used, used);
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0)
            return {};
        if (!n)
            break;
        used += n;
    }
    if (used == sizeof(bytes) || !file.close())
        return {};
    return parseCounterValue({bytes, used});
}

// Never resume a partial numeric sysctl write. Even an error can have
// changed the value, so only a fresh read decides what can be undone.
std::optional<int32_t> setValue(Operations &ops, int proc, Fd &file, int32_t target)
{
    const auto bytes = std::to_string(target) + '\n';
    ssize_t n;
    do {
        n = ops.pwrite(file.fd, bytes.data(), bytes.size(), 0);
    } while (n < 0 && errno == EINTR);
    file.close();
    return liveValue(ops, proc);
}

int changeCounters(const Tree &tree, int run, int proc, const Request &request)
{
    auto &ops = tree.ops;
    Fd pin(ops);
    std::optional<CounterRecord> record;
    const auto state = tree.record(run, record, &pin);
    const auto &[live, previous] = *request.counters;
    if (liveValue(ops, proc) != live)
        return 4;

    if (request.action == Action::CountersOn) {
        if (state != RuleState::Absent)
            return 4;
        auto writer = valueFile(ops, proc, O_WRONLY);
        if (!writer)
            return 4;
        const CounterRecord expected{request.nonce, live};
        const auto contents = recordText(expected);
        if (const int code = publishFile(tree, run, countersName, request.nonce, contents))
            return code;
        const auto after = setValue(ops, proc, writer, 0);
        if (after == 0)
            return 0;
        if (after != live || tree.record(run, record, &pin) != RuleState::Intact || record != expected)
            return 6;
        // Only a verified reversal of this publication can return 4.
        if (!removeFile(tree, run, countersName, pin.fd, contents))
            return 4;
        tree.record(run, record);
        return 6;
    }

    if (state != RuleState::Intact || record->id != request.ruleId || record->previous != previous)
        return 4;
    if (live == 0) {
        auto writer = valueFile(ops, proc, O_WRONLY);
        if (!writer)
            return 4;
        const auto after = setValue(ops, proc, writer, *previous);
        if (after == 0)
            return 4;
        if (after != previous)
            return 6;
    }
    // The cleanup-only variant must never open the sysctl for writing.
    if (removeFile(tree, run, countersName, pin.fd, recordText(*record)))
        return 6;
    return liveValue(ops, proc) == previous ? 0 : 6;
}

int grant(Operations &ops, int sys, const Request &request, const Snapshot &before, bool changed)
{
    bool failed = false;
    for (const auto &z : before) {
        Fd fd(ops, openBeneath(ops, z.dir.fd, "energy_uj", reading, confined));
        struct stat a{}, b{};
        if (!energy(ops, fd.fd, a) || a.st_dev != z.device || a.st_ino != z.zone.inode
            || (a.st_mode & 0777) != z.zone.mode) {
            failed = true;
            break;
        }
        const auto mode = z.zone.mode | 0444;
        const auto rc = ops.chmod(fd.fd, mode);
        // Even a failed chmod may have taken effect. Preserve evidence of
        // earlier grants, but a verified no-op on a retry is still status 4.
        const bool known = energy(ops, fd.fd, b) && same(a, b);
        changed |= !known || a.st_mode != b.st_mode || (!rc && mode != z.zone.mode);
        if (rc || !known || (b.st_mode & 0777) != mode || !fd.close()) {
            failed = true;
            break;
        }
    }

    Snapshot after;
    const auto complete = snapshot(ops, sys, after);
    if (!failed && complete && matches(after, request, true))
        return 0;
    writeAll(ops, STDERR_FILENO, complete ? "Final selection:\n" : "Final selection incomplete:\n");
    for (const auto &z : after)
        writeAll(ops, STDERR_FILENO, z.zone.name + " inode " + std::to_string(z.zone.inode)
                 + " mode (decimal) " + std::to_string(z.zone.mode) + "\n");
    return failed && !changed ? 4 : 6;
}
}

Inspection inspectPowerRule(int rootfd, uid_t uid, gid_t gid)
{
    Operations ops;
    return Tree{ops, rootfd, uid, gid}.inspect();
}

CounterInspection inspectCounters(Operations &ops, int rootfd, uid_t uid, gid_t gid)
{
    CounterInspection result;
    const Tree tree{ops, rootfd, uid, gid};
    if (!tree.safeDir(rootfd))
        return result;
    if (auto run = tree.dir("run"))
        result.state = tree.record(run.fd, result.record);
    if (auto proc = procAnchor(tree))
        result.live = liveValue(ops, proc.fd);
    return result;
}

CounterInspection inspectCounters(int rootfd, uid_t uid, gid_t gid)
{
    Operations ops;
    return inspectCounters(ops, rootfd, uid, gid);
}

int runHelper(Operations &ops, int rootfd, uid_t uid, gid_t gid, const Request &request, int &lockfd)
{
    const auto preflight = [&] {
        writeAll(ops, STDOUT_FILENO, "PTM-PREFLIGHT\n");
        return 4;
    };
    const Tree tree{ops, rootfd, uid, gid};
    if (buildHelperArgs(request).empty() || !tree.safeDir(rootfd))
        return preflight();
    const bool counters = request.counters.has_value();
    auto run = tree.dir("run");
    auto proc = counters ? procAnchor(tree) : Fd(ops);
    auto sys = counters ? Fd(ops) : tree.dir("sys");
    auto rules = counters ? Fd(ops) : tree.dir(rulesPath);
    auto udev = counters ? Fd(ops) : tree.program("udevadm");
    if (!run || (counters ? !proc : (!sys || !rules || !udev || !ops.reload)))
        return preflight();
    if (!writeAll(ops, STDOUT_FILENO, "PTM-START " + request.nonce + "\n"))
        return 4;

    const auto act = [&]() -> int {
        if (!acquire(tree, run.fd, lockfd))
            return 4;
        if (counters)
            return changeCounters(tree, run.fd, proc.fd, request);
        Snapshot before;
        if (request.action == Action::On && (!snapshot(ops, sys.fd, before) || !matches(before, request, false)))
            return 4;
        Fd pin(ops);
        const auto rule = tree.inspect(rules.fd, &pin);
        if (!rule.namesakesKnown || !rule.namesakes.empty() || rule.id != request.ruleId
            || rule.state != (request.ruleId ? RuleState::Intact : RuleState::Absent))
            return 4;
        if (request.action == Action::Off) {
            if (const auto rc = removeFile(tree, rules.fd, ruleName, pin.fd, ruleText(*rule.id)))
                return rc;
            return ops.reload(udev.fd) ? 0 : 6;
        }
        if (!rule.id) {
            if (!tree.program("chmod"))
                return 4;
            if (const auto rc = publishFile(tree, rules.fd, ruleName, request.nonce, ruleText(request.nonce)))
                return rc;
        }
        if (!ops.reload(udev.fd))
            return rule.id ? 4 : 6;
        return grant(ops, sys.fd, request, before, !rule.id);
    };
    const int code = act();
    writeAll(ops, STDOUT_FILENO, "PTM-RESULT " + request.nonce + " " + std::to_string(code) + "\n");
    return code;
}
}
