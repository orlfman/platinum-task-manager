// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "helper/privhelper.h"
#include "cpu/raplselect.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdio>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <linux/openat2.h>
#include <linux/magic.h>
#include <sys/file.h>
#include <sys/inotify.h>
#include <sys/prctl.h>
#include <unistd.h>

using namespace About;
using namespace About::Priv;
namespace fs = std::filesystem;

namespace
{
#define CHECK(...) do { if (!(__VA_ARGS__)) { std::cerr << __LINE__ << ": " #__VA_ARGS__ << '\n'; std::abort(); } } while (false)

const std::string nonce = "0123456789abcdef0123456789abcdef";
const std::string old(32, 'f');
const std::string primary = "intel-rapl:a";
const std::string mmio = "intel-rapl-mmio:10";
const std::string start = "PTM-START " + nonce + "\n";

void isolate()
{
    CHECK(prctl(PR_SET_NO_NEW_PRIVS, 1L, 0L, 0L, 0L) == 0 && geteuid() != 0);
    std::ifstream status("/proc/self/status");
    unsigned fields = 0;
    for (std::string line; std::getline(status, line);) {
        if (line.starts_with("CapEff:") || line.starts_with("CapPrm:") || line.starts_with("CapAmb:")) {
            CHECK(line.substr(7).find_first_not_of("0\t ") == line.npos);
            ++fields;
        }
    }
    CHECK(fields == 3);
    umask(0022);
}

std::optional<Request> parse(const std::vector<std::string> &args)
{
    std::vector<std::string_view> views(args.begin(), args.end());
    return parseHelperArgs(views);
}

void protocol()
{
    const auto id = generateNonce();
    CHECK(id && generateNonce() != id && parseRule(ruleText(*id)) == id);
    CHECK(ruleText("bad").empty() && !parseRule({}));
    auto text = ruleText(nonce);
    CHECK(text == "# Written by Platinum Task Manager. Do not edit.\n# id=" + nonce
          + "\nSUBSYSTEM==\"powercap\", ACTION==\"add\", KERNEL==\"intel-rapl:*|intel-rapl-mmio:*\", "
            "KERNEL!=\"intel-rapl:*:*|intel-rapl-mmio:*:*\", ATTR{name}==\"package-*\", "
            "RUN+=\"/usr/bin/chmod a+r /sys%p/energy_uj\"\n");
    for (size_t i = 0; i < text.size(); ++i) {
        auto bad = text;
        bad[i] = '\0';
        CHECK(!parseRule(bad));
    }
    CHECK(!parseRule(text + "\n") && !parseRule(text.substr(0, text.size() - 1)));
    const Request off{Action::Off, nonce, old, {}};
    const Request longest{Action::On, nonce, old, {{"intel-rapl-mmio:ffffffff", UINT64_MAX, 0777}}};
    CHECK(parse(buildHelperArgs(longest)) == longest);
    CHECK(parse(buildHelperArgs(off)) == off);
    for (bool intact : {false, true}) {
        for (auto prefix : {"intel-rapl:", "intel-rapl-mmio:"}) {
            Request req{Action::On, nonce, {}, {}};
            if (intact)
                req.ruleId = old;
            CHECK(buildHelperArgs(req).empty());
            for (unsigned i = 0; i < 64; ++i) {
                req.zones.push_back({prefix + std::to_string(i), UINT64_MAX - i, 0777 - i});
                const auto args = buildHelperArgs(req);
                CHECK(args[0] == "1" && args[3] == (intact ? "intact:" + old : "absent") && parse(args) == req);
            }
            req.zones.push_back({primary, 1, 0});
            CHECK(buildHelperArgs(req).empty());
        }
    }
    const std::vector<std::string> good{"1", "rapl-on", nonce, "absent", primary + "@1=0000"};
    auto args = good;
    for (size_t i = 0; i < good.size(); ++i) {
        args = good;
        args.erase(args.begin() + i);
        CHECK(!parse(args));
        args = good;
        args[i] = std::string(65536, 'a');
        CHECK(!parse(args));
        // Exhaust every one-byte substitution and insertion including raw
        // NUL, control, non-ASCII and alternate punctuation. Any accepted
        // mutation must serialize byte for byte.
        for (size_t j = 0; j <= good[i].size(); ++j) {
            for (int byte = 0; byte < 256; ++byte) {
                for (size_t erase : {0, 1}) {
                    args[i] = good[i];
                    args[i].replace(j, erase, 1, char(byte));
                    if (const auto req = parse(args))
                        CHECK(byte >= 32 && byte < 127 && buildHelperArgs(*req) == args);
                }
            }
        }
    }
    for (auto bad : {"intel-rapl:@1=0000", "intel-rapl:0:1@1=0000", "intel-rapl:A@1=0000",
                     "intel-rapl:abcdef012@1=0000", "intel-rapl:0@0=0000", "intel-rapl:0@01=0000",
                     "intel-rapl:0@+1=0000", "intel-rapl:0@-1=0000", "intel-rapl:0@1=1000",
                     "intel-rapl:0@18446744073709551616=0000", "intel-rapl:0@1=0480", "intel-rapl:0@1=444",
                     "intel-rapl:0@1=04444", "intel-rapl:../lib@1=0444", "intel-rapl:0@1=0444\n"}) {
        args = good;
        args[4] = bad;
        CHECK(!parse(args));
    }
    args = good;
    args.push_back(args.back());
    CHECK(!parse(args));
    args.back() = mmio + "@2=0000";
    CHECK(!parse(args));
    args.resize(69);
    CHECK(!parse(args));
    CHECK(!parse({"2", "rapl-off", nonce, "intact:" + old}));
    CHECK(!parse({"1", "rapl-off", nonce, "absent"}));
    CHECK(!parse({"1", "rapl-off", nonce, "intact:" + old, good.back()}));
    CHECK(!parse({"1", "rapl-off", nonce, "intact:" + old + "\n"}));
    CHECK(!parse({"1", "rapl-off", std::string(32, 'F'), "intact:" + old}));

    for (int code : {-1, 0, 1, 2, 3, 4, 5, 6, 126, 127, 255}) {
        const auto result = "PTM-RESULT " + nonce + " " + std::to_string(code) + "\n";
        const auto normal = start + result;
        const auto check = [&](std::string bytes, Outcome expected) {
            CHECK(parseOutcome(true, code, bytes, false, nonce) == expected);
            CHECK(parseOutcome(false, code, bytes, false, nonce) == Outcome::Uncertain);
            CHECK(parseOutcome(true, code, bytes, true, nonce) == Outcome::Uncertain);
        };
        check("", code == 126 ? Outcome::Dismissed : code == 127 ? Outcome::NotAuthorized : Outcome::Uncertain);
        check("PTM-PREFLIGHT\n", code == 4 ? Outcome::Preflight : Outcome::Uncertain);
        check(normal, code == 0 ? Outcome::Status0 : code == 4 ? Outcome::Status4
              : code == 6 ? Outcome::Status6 : Outcome::Uncertain);
        for (const auto &bytes : {start, result, normal + "\n", normal + start, start + normal, result + start,
                                  normal.substr(0, normal.size() - 1), normal + '\0', "PTM-START " + old + "\n" + result,
                                  start + "PTM-RESULT " + nonce + " 3\n", std::string(1025, 'x'), start + "PTM-PREFLIGHT\n"})
            check(bytes, Outcome::Uncertain);
        for (int other : {0, 4, 6})
            if (other != code)
                check(start + "PTM-RESULT " + nonce + " " + std::to_string(other) + "\n", Outcome::Uncertain);
        CHECK(parseOutcome(true, code, normal, false, old) == Outcome::Uncertain);
    }
}

void selection()
{
    using namespace Rapl;
    using Z = Rapl::Zone;
    std::vector<Z> zones{{mmio, ""}, {primary, "package-1-die-2"}, {"intel-rapl:9", "package-1-die-1"},
                         {"intel-rapl:10", "package-0"}, {"intel-rapl:1:0", ""}, {"intel-rapl:A", ""}};
    auto s = select(zones);
    CHECK(s.state == State::Selected && s.indices == std::vector<size_t>{1, 2, 3});
    CHECK(s.covers(std::array{Cpu{true, 0}, Cpu{{}, 1}, Cpu{false, 2}}));
    CHECK(!s.covers(std::array{Cpu{{}, 2}}));
    for (auto bad : {"", "package-01-die-02", "package-0-die-", "package-x", "package-4294967296"}) {
        zones[2].label = bad;
        CHECK(select(zones).state == State::IncompleteZones);
    }
    zones = {{mmio, "package-0"}, {primary, "psys"}};
    CHECK(select(zones).indices == std::vector<size_t>{0});
    zones[1].label.clear();
    CHECK(select(zones).state == State::IncompleteZones);
    zones = {{"intel-rapl:1", "core"}};
    CHECK(select(zones).state == State::Empty);
}

void put(const fs::path &path, const std::string &contents, mode_t mode = 0644)
{
    std::ofstream out(path);
    out << contents;
    out.close();
    CHECK(out && !chmod(path.c_str(), mode));
}

std::string get(const fs::path &path)
{
    std::ifstream in(path);
    CHECK(in.good());
    return {std::istreambuf_iterator<char>(in), {}};
}

struct stat info(const fs::path &path)
{
    struct stat st{};
    CHECK(!lstat(path.c_str(), &st));
    return st;
}

unsigned mode(const fs::path &path)
{
    return info(path).st_mode & 07777;
}

struct Fixture {
    char tmp[64] = "/tmp/ptm-helper-XXXXXX";
    fs::path base{mkdtemp(tmp)};
    fs::path root = base / "root";
    fs::path rules = root / "etc/udev/rules.d";
    fs::path rule = rules / ruleName;
    fs::path staging = rules / (".platinum-task-manager-" + nonce + ".tmp");
    fs::path lock = root / "run/platinum-task-manager.lock";
    fs::path power = root / "sys/class/powercap";
    fs::path cpus = root / "sys/devices/system/cpu";
    fs::path zone = root / "sys/devices/virtual/powercap" / primary;
    fs::path energy = zone / "energy_uj";
    fs::path bin = root / "usr/bin";
    Operations ops;
    std::string output, log;
    int rootfd, reloads = 0;
    Request on{Action::On, nonce, {}, {}};
    Request off{Action::Off, nonce, old, {}};

    Fixture()
    {
        CHECK(mode(base) == 0700);
        // A real openat2 with RESOLVE_BENEATH may return EAGAIN whenever any
        // process renames something (#364). That noise must not change the
        // calls counted below; beneathRetry() tests the helper's own retry.
        ops.open2 = [real = ops.open2](int dir, const char *path, int flags, uint64_t resolve) {
            int fd;
            do {
                fd = real(dir, path, flags, resolve);
            } while (fd < 0 && errno == EAGAIN);
            return fd;
        };
        for (auto dir : {rules, power, zone, bin, base / "sibling", cpus / "cpu0/topology", cpus / "cpu1/topology",
                         cpus / "cpu3/topology", root / "run/udev/rules.d", root / "usr/local/lib/udev/rules.d",
                         root / "usr/lib/udev/rules.d"})
            fs::create_directories(dir);
        fs::create_symlink("usr/lib", root / "lib");
        fs::create_symlink("../../devices/virtual/powercap/" + primary, power / primary);
        put(cpus / "online", "0-1,3\n");
        for (auto cpu : {"cpu0", "cpu1", "cpu3"})
            put(cpus / cpu / "topology/physical_package_id", "0\n");
        put(zone / "name", "package-0\n");
        put(energy, "123\n", 0440);
        put(rules / "80-user.rules", "owned by user\n");
        put(bin / "udevadm", "fixture", 0755);
        put(bin / "chmod", "fixture", 0755);
        rootfd = open(root.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        CHECK(rootfd >= 0);
        on.zones.push_back({primary, info(energy).st_ino, 0440});
        ops.write = [&](int fd, const void *data, size_t n) -> ssize_t {
            if (fd > 2)
                return write(fd, data, n);
            (fd == 1 ? output : log).append(static_cast<const char *>(data), n);
            return n;
        };
        ops.reload = [&](int fd) {
            struct stat st{};
            CHECK(!fstat(fd, &st) && st.st_ino == info(bin / "udevadm").st_ino);
            ++reloads;
            return true;
        };
    }
    ~Fixture()
    {
        close(rootfd);
        fs::remove_all(base);
    }
    Inspection inspect() const { return inspectPowerRule(rootfd, geteuid(), getegid()); }
    int run(const Request &request)
    {
        output.clear();
        log.clear();
        int locked = -1;
        const int code = runHelper(ops, rootfd, geteuid(), getegid(), request, locked);
        if (locked >= 0)
            CHECK(!close(locked));
        return code;
    }
    void expect(const Request &request, int code, bool preflight = false)
    {
        CHECK(run(request) == code);
        CHECK(output == (preflight ? "PTM-PREFLIGHT\n" : "PTM-START " + request.nonce + "\nPTM-RESULT "
                         + request.nonce + " " + std::to_string(code) + "\n"));
        CHECK(get(rules / "80-user.rules") == "owned by user\n");
    }
    void installed()
    {
        put(rule, ruleText(old));
        on.ruleId = old;
    }
    fs::path second()
    {
        auto dir = power / "intel-rapl:b";
        fs::create_directory(dir);
        put(dir / "name", "package-1-die-0\n");
        put(dir / "energy_uj", "321\n", 0400);
        on.zones.push_back({"intel-rapl:b", info(dir / "energy_uj").st_ino, 0400});
        return dir / "energy_uj";
    }
};

void rulesAndLock()
{
    Fixture f;
    CHECK(f.inspect().rulesDirExists && f.inspect().state == RuleState::Absent && f.inspect().namesakesKnown);
    f.expect(f.off, 4);
    f.installed();
    CHECK(f.inspect().state == RuleState::Intact && f.inspect().id == old);
    CHECK(inspectPowerRule(f.rootfd, geteuid(), getegid() + 1).state == RuleState::Unknown);
    CHECK(inspectPowerRule(f.rootfd, geteuid() + 1, getegid()).state == RuleState::Unknown);
    for (auto path : {"run", "usr/lib", "usr/local/lib", "lib"}) {
        if (std::string_view(path) == "lib") {
            fs::remove(f.root / "lib");
            fs::create_directories(f.root / "lib/udev/rules.d");
        }
        const auto conflict = f.root / path / "udev/rules.d" / ruleName;
        fs::create_symlink("missing", conflict);
        const auto seen = f.inspect();
        CHECK(seen.namesakesKnown && seen.id == old && seen.namesakes.size() == 1);
        CHECK(seen.namesakes.front() == "/" + std::string(path) + "/udev/rules.d/" + ruleName);
        f.expect(f.off, 4);
        f.expect(f.on, 4);
        CHECK(get(f.rule) == ruleText(old) && fs::is_symlink(conflict));
        fs::remove(conflict);
    }
    fs::remove_all(f.root / "lib");
    fs::create_symlink("/usr/lib", f.root / "lib");
    CHECK(!f.inspect().namesakesKnown);
    f.expect(f.off, 4);
    fs::remove(f.root / "lib");
    fs::remove_all(f.root / "usr/local/lib/udev");
    fs::create_symlink("udev", f.root / "usr/local/lib/udev");
    CHECK(!f.inspect().namesakesKnown);
    f.expect(f.on, 4);
    fs::remove(f.root / "usr/local/lib/udev");
    CHECK(!chmod((f.root / "usr/local/lib").c_str(), 0000));
    CHECK(!f.inspect().namesakesKnown);
    f.expect(f.off, 4);
    CHECK(!chmod((f.root / "usr/local/lib").c_str(), 0755));
    CHECK(f.inspect().namesakesKnown);

    auto refuse = [&] {
        CHECK(f.inspect().state == RuleState::Changed);
        f.expect(f.off, 4);
        f.expect(f.on, 4);
        CHECK(fs::remove(f.rule));
    };
    put(f.rule, ruleText(old) + "x");
    refuse();
    put(f.rule, ruleText(old), 0600);
    refuse();
    put(f.rule, ruleText(old));
    fs::create_hard_link(f.rule, f.rules / "other");
    refuse();
    fs::create_symlink("missing", f.rule);
    refuse();
    fs::create_directory(f.rule);
    refuse();
    CHECK(!mkfifo(f.rule.c_str(), 0644));
    refuse();
    put(f.rule, ruleText(nonce));
    f.expect(f.on, 4);
    f.expect(f.off, 4);
    CHECK(get(f.rule) == ruleText(nonce));
    fs::remove(f.rule);
    f.on.ruleId.reset();
    for (auto path : {f.lock, f.staging}) {
        fs::remove(path);
        for (int type = 0; type < 3; ++type) {
            if (type == 0)
                fs::create_symlink("missing", path);
            if (type == 1)
                CHECK(!mkfifo(path.c_str(), 0600));
            if (type == 2)
                put(path, "occupied", 0644);
            const auto previous = info(path);
            f.expect(f.on, 4);
            CHECK(info(path).st_ino == previous.st_ino && !fs::exists(f.rule));
            if (type == 2)
                CHECK(get(path) == "occupied");
            fs::remove(path);
        }
    }
    fs::remove(f.lock);
    put(f.lock, "", 0600);
    fs::create_hard_link(f.lock, f.root / "run/other");
    f.expect(f.on, 4);
    fs::remove(f.root / "run/other");
    const int held = open(f.lock.c_str(), O_RDWR | O_CLOEXEC);
    CHECK(held >= 0 && !flock(held, LOCK_EX | LOCK_NB));
    timespec clock{5, 12345};
    int sleeps = 0;
    f.ops.now = [&](clockid_t which, timespec *out) {
        CHECK(which == CLOCK_MONOTONIC);
        *out = clock;
        return 0;
    };
    f.ops.sleep = [&](clockid_t which, int flags, const timespec *until, timespec *) {
        CHECK(which == CLOCK_MONOTONIC && flags == TIMER_ABSTIME);
        clock = *until;
        ++sleeps;
        return 0;
    };
    f.expect(f.on, 4);
    CHECK(sleeps == 100 && clock.tv_sec == 15 && clock.tv_nsec == 12345);
    f.ops.sleep = [](auto...) { return EIO; };
    f.expect(f.on, 4);
    CHECK(!close(held) && !fs::exists(f.rule) && mode(f.energy) == 0440);
    fs::remove_all(f.rules);
    CHECK(!f.inspect().rulesDirExists && f.inspect().state == RuleState::Absent);
    CHECK(f.run(f.on) == 4 && f.output == "PTM-PREFLIGHT\n" && !fs::exists(f.rules));
}

void unsafe()
{
    for (auto name : {"etc", "run", "sys", "usr/bin", "usr/bin/udevadm", "usr/bin/chmod"}) {
        Fixture f;
        const auto path = f.root / name;
        CHECK(!chmod(path.c_str(), 0777));
        f.expect(f.on, 4, path != f.bin / "chmod");
        CHECK(!fs::exists(f.rule));
        fs::rename(path, f.base / "original");
        fs::create_symlink(f.base / "original", path);
        f.expect(f.on, 4, path != f.bin / "chmod");
        CHECK(!fs::exists(f.rule));
    }
    for (auto name : {"udevadm", "chmod"}) {
        Fixture f;
        for (auto m : {04755, 02755, 0644}) {
            CHECK(!chmod((f.bin / name).c_str(), m));
            f.expect(f.on, 4, std::string_view(name) == "udevadm");
        }
    }
    for (bool group : {false, true}) {
        for (bool lock : {false, true}) {
            Fixture f;
            f.installed();
            put(f.lock, "", 0600);
            const auto inode = info(lock ? f.lock : f.rule).st_ino;
            const auto alter = [&](struct stat *st) {
                if (st->st_ino == inode) {
                    if (group)
                        ++st->st_gid;
                    else
                        ++st->st_uid;
                }
            };
            f.ops.stat = [&](int fd, struct stat *st) {
                const auto rc = fstat(fd, st);
                if (!rc)
                    alter(st);
                return rc;
            };
            f.ops.lookup = [&](int fd, const char *path, struct stat *st, int flags) {
                const auto rc = fstatat(fd, path, st, flags);
                if (!rc)
                    alter(st);
                return rc;
            };
            f.expect(f.off, 4);
            CHECK(get(f.rule) == ruleText(old));
        }
    }
    for (bool absolute : {false, true}) {
        for (int where = 0; where < 6; ++where) {
            Fixture f;
            const auto sibling = f.base / "sibling";
            const std::array paths{f.power, f.power / primary, f.zone / "name", f.energy, f.cpus / "online",
                                   f.cpus / "cpu0/topology/physical_package_id"};
            const auto path = paths[where];
            if (where == 0) {
                fs::remove_all(path);
                fs::create_directory(sibling / primary);
            } else if (where == 1) {
                fs::remove(path);
                put(sibling / "name", "package-0\n");
            } else {
                fs::rename(path, sibling / "file");
            }
            const auto target = where < 2 ? sibling : sibling / "file";
            fs::create_symlink(absolute ? target : target.lexically_relative(path.parent_path()), path);
            const int watch = inotify_init1(IN_CLOEXEC | IN_NONBLOCK);
            CHECK(watch >= 0 && inotify_add_watch(watch, sibling.c_str(), IN_OPEN | IN_ACCESS | IN_ATTRIB) >= 0);
            const auto open2 = f.ops.open2;
            bool refused = false;
            f.ops.open2 = [&](int fd, const char *name, int flags, uint64_t resolve) {
                const int rc = open2(fd, name, flags, resolve);
                if (resolve & RESOLVE_BENEATH) {
                    CHECK(resolve == (RESOLVE_BENEATH | RESOLVE_NO_MAGICLINKS | RESOLVE_NO_XDEV));
                    if (rc < 0 && (errno == EXDEV || errno == ELOOP))
                        refused = true;
                    if (rc >= 0) {
                        struct stat st{};
                        CHECK(!fstat(rc, &st) && st.st_ino != info(target).st_ino);
                        // O_PATH | O_NOFOLLOW can return the link itself.
                        if ((flags & O_PATH) && S_ISLNK(st.st_mode))
                            refused = true;
                    }
                }
                return rc;
            };
            f.expect(f.on, 4);
            char events[4096];
            CHECK(refused && read(watch, events, sizeof(events)) < 0 && errno == EAGAIN);
            CHECK(!close(watch) && !fs::exists(f.rule));
        }
    }
}

void actions()
{
    Fixture f;
    auto bad = f.on;
    bad.nonce += "\n";
    f.expect(bad, 4, true);
    CHECK(!fs::exists(f.lock));
    for (int i : {0, 1, 2}) {
        auto wrong = f.on;
        if (i == 0)
            ++wrong.zones[0].inode;
        if (i == 1)
            wrong.zones[0].mode = 0400;
        if (i == 2)
            wrong.zones[0].name = mmio;
        f.expect(wrong, 4);
    }
    for (auto mask : {"", "1-0", "1,1", "0,", "-1", "x", "0-9999999999", "2"}) {
        put(f.cpus / "online", mask);
        f.expect(f.on, 4);
    }
    put(f.cpus / "online", "0-1,3");
    put(f.cpus / "cpu3/topology/physical_package_id", "1");
    f.expect(f.on, 4);
    put(f.cpus / "cpu3/topology/physical_package_id", "0");
    fs::create_directory(f.power / "intel-rapl:0:1");
    fs::create_directory(f.power / mmio); // Unreadable alias never vetoes primary.
    for (auto label : {"core", "", "package-x"}) {
        put(f.zone / "name", label);
        f.expect(f.on, 4);
    }
    put(f.zone / "name", "package-0");
    const auto other = f.second();
    std::ranges::reverse(f.on.zones);
    const auto original = f.ops.reload;
    f.ops.reload = [&](int fd) {
        CHECK(f.inspect().id == nonce && mode(f.energy) == 0440 && mode(other) == 0400);
        return original(fd);
    };
    f.expect(f.on, 0);
    CHECK(mode(f.energy) == 0444 && mode(other) == 0444 && mode(f.lock) == 0600);
    CHECK(get(f.rule) == ruleText(nonce) && mode(f.rule) == 0644 && !fs::exists(f.staging));
    f.ops.reload = original;
    f.off.ruleId = nonce;
    fs::remove_all(f.power);
    f.expect(f.off, 0);
    CHECK(!fs::exists(f.rule) && mode(f.energy) == 0444 && f.reloads == 2);
    // Reboot removes live grants. Off must never have changed them itself.
    CHECK(!chmod(f.energy.c_str(), 0440));
    CHECK(f.inspect().state == RuleState::Absent);

    for (int i = 0; i < 4; ++i) {
        Fixture a;
        a.installed();
        a.ops.reload = [&](int) {
            if (i == 0)
                fs::remove(a.energy);
            if (i == 1)
                CHECK(!chmod(a.energy.c_str(), 0400));
            if (i == 2) {
                fs::rename(a.energy, a.zone / "old");
                put(a.energy, "", 0440);
            }
            return i != 3;
        };
        a.expect(a.on, 4);
        CHECK(get(a.rule) == ruleText(old) && (i == 0 || !(mode(a.energy) & 4)));
    }
    Fixture b;
    b.installed();
    const auto second = b.second();
    b.ops.chmod = [&](int fd, mode_t m) {
        if (mode(b.energy) == 0444) {
            fs::rename(b.energy, b.zone / "old");
            put(b.energy, "", 0444);
        }
        return fchmod(fd, m);
    };
    b.expect(b.on, 6);
    CHECK(mode(second) == 0444 && b.log.find(primary) != b.log.npos);

    Fixture c;
    fs::rename(c.power / primary, c.power / mmio);
    c.on.zones[0].name = mmio;
    c.expect(c.on, 0);
    CHECK(mode(c.energy) == 0444);
}

void changesDuringAction()
{
    // The name must still identify the descriptor checked for deletion.
    Fixture a;
    a.installed();
    int seen = 0;
    a.ops.lookup = [&](int dir, const char *name, struct stat *st, int flags) {
        if (name == std::string_view(ruleName) && ++seen == 2) {
            fs::rename(a.rule, a.rules / "original");
            put(a.rule, ruleText(old));
        }
        return fstatat(dir, name, st, flags);
    };
    a.expect(a.off, 4);
    CHECK(get(a.rule) == ruleText(old) && get(a.rules / "original") == ruleText(old));

    // A new primary displaces a previously selected MMIO set. Only the
    // originally selected directory may receive a grant during this run.
    Fixture b;
    fs::rename(b.power / primary, b.power / mmio);
    b.on.zones.front().name = mmio;
    const auto arrival = b.power / primary;
    b.ops.reload = [&](int) {
        fs::create_directory(arrival);
        put(arrival / "name", "package-0");
        put(arrival / "energy_uj", "", 0400);
        return true;
    };
    b.expect(b.on, 6);
    CHECK(mode(b.energy) == 0444 && mode(arrival / "energy_uj") == 0400);
    CHECK(b.log.find(primary) != b.log.npos && get(b.rule) == ruleText(nonce));

    Fixture c;
    c.installed();
    c.ops.open2 = [](auto...) { errno = ENOSYS; return -1; };
    c.expect(c.on, 4, true);
    CHECK(!fs::exists(c.lock) && get(c.rule) == ruleText(old));

    Fixture d;
    for (int i = 1; i <= 64; ++i) {
        auto dir = d.power / ("intel-rapl:" + std::to_string(i));
        fs::create_directory(dir);
        put(dir / "name", "package-" + std::to_string(i));
        put(dir / "energy_uj", "", 0400);
    }
    d.expect(d.on, 4);
    CHECK(!fs::exists(d.rule) && mode(d.energy) == 0440);

    Fixture e;
    e.installed();
    const auto second = e.second();
    CHECK(!chmod(e.energy.c_str(), 0444));
    e.on.zones[0].mode = 0444;
    int grants = 0;
    e.ops.chmod = [&](int fd, mode_t m) {
        if (++grants == 1)
            return fchmod(fd, m);
        errno = EIO;
        return -1;
    };
    e.expect(e.on, 4);
    CHECK(mode(e.energy) == 0444 && mode(second) == 0400 && get(e.rule) == ruleText(old));

    Fixture g;
    g.ops.sync = [](int) { errno = EIO; return -1; };
    g.ops.unlink = [](auto...) { errno = EIO; return -1; };
    g.expect(g.on, 4);
    CHECK(!fs::exists(g.rule) && get(g.staging) == ruleText(nonce) && !g.log.empty());
}

void ambiguous()
{
    for (int error : {ENOSYS, EINVAL, EOPNOTSUPP, EXDEV, EIO, EEXIST}) {
        Fixture f;
        f.ops.rename = [&](int, const char *, int, const char *, unsigned flags) {
            CHECK(flags == RENAME_NOREPLACE);
            if (error == EEXIST)
                put(f.rule, "other");
            errno = error;
            return -1;
        };
        f.expect(f.on, 4);
        CHECK(!fs::exists(f.staging) && mode(f.energy) == 0440);
        CHECK(error == EEXIST ? get(f.rule) == "other" : !fs::exists(f.rule));
    }
    for (int variant = 0; variant < 4; ++variant) {
        Fixture f;
        f.ops.rename = [&](auto... args) {
            if (variant == 0)
                CHECK(!renameat2(args...));
            if (variant == 1)
                fs::remove(f.staging);
            if (variant == 2)
                put(f.rule, "other");
            if (variant == 3)
                f.ops.lookup = [](auto...) { errno = EACCES; return -1; };
            errno = EIO;
            return -1;
        };
        f.expect(f.on, variant == 0 ? 0 : 6);
        CHECK(mode(f.energy) == (variant == 0 ? 0444u : 0440u));
        CHECK(fs::exists(f.staging) == (variant >= 2));
        if (variant == 0)
            CHECK(get(f.rule) == ruleText(nonce));
        else if (variant == 2)
            CHECK(get(f.rule) == "other");
        else
            CHECK(!fs::exists(f.rule));

        Fixture g;
        g.installed();
        g.ops.unlink = [&](auto... args) {
            if (variant == 0)
                CHECK(!unlinkat(args...));
            if (variant == 2)
                put(g.rule, ruleText(nonce));
            if (variant == 3)
                g.ops.lookup = [](auto...) { errno = EIO; return -1; };
            errno = EIO;
            return -1;
        };
        g.expect(g.off, variant == 0 ? 0 : variant == 1 ? 4 : 6);
        CHECK(variant == 0 ? !fs::exists(g.rule) : get(g.rule) == ruleText(variant == 2 ? nonce : old));
        CHECK(mode(g.energy) == 0440 && g.reloads == (variant == 0));
    }

    Fixture f;
    f.installed();
    f.ops.chmod = [](int fd, mode_t m) {
        CHECK(!fchmod(fd, m));
        errno = EIO;
        return -1;
    };
    f.expect(f.on, 6);
    CHECK(mode(f.energy) == 0444);
    Fixture g;
    auto write = g.ops.write;
    int attempts = 0;
    g.ops.write = [&](int fd, const void *data, size_t n) -> ssize_t {
        if (++attempts % 3 == 0) {
            errno = EINTR;
            return -1;
        }
        return write(fd, data, std::min<size_t>(n, 5));
    };
    g.ops.read = [](int fd, void *data, size_t n) { return read(fd, data, std::min<size_t>(n, 2)); };
    g.expect(g.on, 0);
    CHECK(get(g.rule) == ruleText(nonce));
    g.ops.reload = [](int) { return false; };
    g.off.ruleId = nonce;
    g.expect(g.off, 6);
    CHECK(!fs::exists(g.rule) && mode(g.energy) == 0444);

    for (int status : {0, 1 << 8, 127 << 8, SIGTERM}) {
        int calls = 0;
        CHECK(waitForReload(42, [&](pid_t pid, int *out, int flags) {
            CHECK(pid == 42 && !flags);
            if (!calls++) {
                errno = EINTR;
                return -1;
            }
            *out = status;
            return 42;
        }) == (status == 0));
        CHECK(calls == 2);
    }
    CHECK(!waitForReload(-1, {}));
    CHECK(!waitForReload(42, [](auto...) { errno = ECHILD; return -1; }));
    CHECK(!waitForReload(42, [](auto...) { return 43; }));
}

// Replay every fallible call from each successful path with a single EIO.
// On Linux close releases the fd even on error. Destructor cleanup cannot
// change an already verified result, unlike explicit closes before publication.
struct Injection {
    int failAt, calls = 0;
    std::string failed;
    bool hit(const char *name)
    {
        if (++calls != failAt)
            return false;
        failed = name;
        errno = EIO;
        return true;
    }
    template<class R, class... Args>
    void wrap(std::function<R(Args...)> &fn, const char *name, R failure = R(-1), bool release = false)
    {
        fn = [=, this, original = fn](Args... args) -> R {
            if (release) {
                const auto rc = original(args...);
                return hit(name) ? failure : rc;
            }
            return hit(name) ? failure : original(args...);
        };
    }
    void apply(Operations &ops)
    {
        wrap(ops.open2, "openat2");
        wrap(ops.create, "openat");
        wrap(ops.close, "close", -1, true);
        wrap(ops.stat, "fstat");
        wrap(ops.statfs, "fstatfs");
        wrap(ops.pread, "pread");
        wrap(ops.pwrite, "pwrite");
        wrap(ops.lookup, "fstatat");
        wrap(ops.readLink, "readlinkat");
        wrap(ops.read, "read");
        wrap(ops.write, "write");
        wrap(ops.openDir, "fdopendir", static_cast<DIR *>(nullptr));
        wrap(ops.next, "readdir", static_cast<dirent *>(nullptr));
        wrap(ops.closeDir, "closedir", -1, true);
        wrap(ops.lock, "flock");
        wrap(ops.now, "clock_gettime");
        wrap(ops.chmod, "fchmod");
        wrap(ops.sync, "fsync");
        wrap(ops.rename, "renameat2");
        wrap(ops.unlink, "unlinkat");
        wrap(ops.reload, "reload", false);
    }
};

void beneathRetry()
{
    // #364: a few EAGAINs on the class link are retried and the action
    // completes; a lasting EAGAIN is bounded and refuses (status 4).
    for (int failures : {3, 1000}) {
        Fixture f;
        const auto before = mode(f.energy);
        const auto open2 = f.ops.open2;
        int again = 0;
        f.ops.open2 = [&](int dir, const char *path, int flags, uint64_t resolve) {
            if ((resolve & RESOLVE_BENEATH) && std::string_view(path).starts_with("class/powercap/")
                && again < failures) {
                ++again;
                errno = EAGAIN;
                return -1;
            }
            return open2(dir, path, flags, resolve);
        };
        if (failures == 3) {
            f.expect(f.on, 0);
            CHECK(again == 3 && get(f.rule) == ruleText(nonce) && mode(f.energy) == 0444);
        } else {
            f.expect(f.on, 4);
            CHECK(again == 16 && !fs::exists(f.rule) && mode(f.energy) == before);
        }
    }
}

void failures()
{
    for (int which = 0; which < 3; ++which) {
        const bool off = which == 2;
        int steps = 0;
        for (int i = 0; i <= steps; ++i) {
            Fixture f;
            if (which)
                f.installed();
            const auto other = f.second();
            Injection inject{i, 0, {}};
            inject.apply(f.ops);
            const auto code = f.run(off ? f.off : f.on);
            if (!i)
                steps = inject.calls;
            else
                CHECK(!inject.failed.empty());
            const bool exists = fs::exists(f.rule);
            const bool first = mode(f.energy) == 0444;
            const bool second = mode(other) == 0444;
            CHECK(mode(f.energy) == (first ? 0444u : 0440u) && mode(other) == (second ? 0444u : 0400u));
            CHECK(!second || first);
            CHECK(!fs::exists(f.staging) && get(f.rules / "80-user.rules") == "owned by user\n");
            if (exists)
                CHECK(get(f.rule) == ruleText(which ? old : nonce) && mode(f.rule) == 0644);
            if (fs::exists(f.lock))
                CHECK(mode(f.lock) == 0600);
            if (off)
                CHECK(!first && !second);
            if (which == 1)
                CHECK(exists);
            const bool changed = (exists != bool(which)) || first || second;
            if (!i || (inject.failed == "close" && !code) || (inject.failed == "write" && f.output == start)) {
                CHECK(code == 0 && f.reloads == 1 && exists == !off && (off || second));
            } else {
                CHECK(code == (changed ? 6 : 4));
            }
            const auto outcome = parseOutcome(true, code, f.output, false, nonce);
            if (inject.failed == "write" && (f.output.empty() || f.output == start)) {
                CHECK(outcome == Outcome::Uncertain);
                if (f.output.empty())
                    CHECK(!fs::exists(f.lock) && !changed && code == 4);
            } else {
                CHECK(outcome == (code == 0 ? Outcome::Status0 : code == 6 ? Outcome::Status6 : Outcome::Status4)
                      || (code == 4 && outcome == Outcome::Preflight && !fs::exists(f.lock)));
            }
        }
        std::cout << "Path " << which << " checked " << steps << " injected failures\n";
    }
}

void counterProtocol()
{
    CHECK(parseCounterValue("-2147483648\n") == INT32_MIN);
    CHECK(parseCounterValue("2147483647") == INT32_MAX);
    CHECK(parseCounterValue("-1") == -1 && parseCounterValue("0\n") == 0);
    const auto text = recordText({nonce, 2});
    CHECK(text == "# Written by Platinum Task Manager. Do not edit.\nid=" + nonce + "\nprevious=2\n");
    CHECK(parseRecord(text) == CounterRecord{nonce, 2});
    CHECK(!parseRecord(text + "\n") && !parseRecord(text.substr(0, text.size() - 1)));
    for (size_t i = 0; i < text.size(); ++i) {
        auto bad = text;
        bad[i] = '\0';
        CHECK(!parseRecord(bad));
    }
    for (const auto &args : std::vector<std::vector<std::string>>{
             {"1", "counters-on", nonce, "absent", "2147483647"},
             {"1", "counters-off", nonce, "intact:" + old, "2", "0"},
             {"1", "counters-off", nonce, "intact:" + old, "2", "2"}}) {
        const auto req = parse(args);
        CHECK(req && buildHelperArgs(*req) == args);
        auto mixed = *req;
        mixed.zones.push_back({primary, 1, 0});
        CHECK(buildHelperArgs(mixed).empty());
        mixed = *req;
        mixed.action = Action::Off;
        CHECK(buildHelperArgs(mixed).empty());
        auto more = args;
        more.push_back(primary + "@1=0444");
        CHECK(!parse(more));
        for (size_t i = 0; i < args.size(); ++i) {
            auto fewer = args;
            fewer.erase(fewer.begin() + i);
            CHECK(!parse(fewer));
            for (auto bad : {"", "+1", "-0", "00", "02", " 2", "2\n", "2147483648", "-2147483649", "9999999999"}) {
                CHECK(!parseCounterValue(bad) || std::string_view(bad) == "2\n");
                auto broken = args;
                broken[i] = bad;
                CHECK(!parse(broken));
            }
        }
    }
    for (auto live : {"-1", "0", "-2147483648"})
        CHECK(!parse({"1", "counters-on", nonce, "absent", live}));
    CHECK(!parse({"1", "counters-off", nonce, "intact:" + old, "2", "3"}));
    CHECK(!parse({"1", "counters-off", nonce, "absent", "2", "0"}));
    CHECK(!parse({"1", "counters-on", nonce, "intact:" + old, "2"}));
}

struct CounterFixture : Fixture {
    fs::path record = root / "run" / countersName;
    fs::path value = root / "proc/sys/kernel/perf_event_paranoid";
    Request enable{Action::CountersOn, nonce, {}, {}, CounterValues{2, {}}};
    Request restore{Action::CountersOff, old, nonce, {}, CounterValues{0, 2}};
    Request cleanup{Action::CountersOff, old, nonce, {}, CounterValues{2, 2}};
    int writers = 0;
    CounterFixture()
    {
        fs::create_directories(value.parent_path());
        put(value, "2\n");
        ops.reload = {};
        ops.statfs = [&](int fd, struct statfs *s) {
            struct stat st{};
            CHECK(!fstat(fd, &st) && st.st_ino == info(root / "proc").st_ino);
            s->f_type = PROC_SUPER_MAGIC;
            return 0;
        };
        ops.open2 = [this, open = ops.open2](int dir, const char *name, int flags, uint64_t resolve) {
            const std::string_view path(name);
            CHECK(path != "sys" && path != "etc" && path != "usr");
            if (path == "sys/kernel/perf_event_paranoid") {
                CHECK(resolve == (RESOLVE_BENEATH | RESOLVE_NO_MAGICLINKS | RESOLVE_NO_XDEV | RESOLVE_NO_SYMLINKS));
                const auto required = O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC;
                CHECK((flags & required) == required && !(flags & O_TRUNC));
                writers += (flags & O_ACCMODE) == O_WRONLY;
            }
            return open(dir, name, flags, resolve);
        };
        ops.pwrite = [&](int fd, const void *bytes, size_t n, off_t offset) {
            CHECK(offset == 0 && fs::exists(record));
            const auto expected = parseRecord(get(record));
            CHECK(expected && (std::string_view(static_cast<const char *>(bytes), n) == "0\n"
                || std::string_view(static_cast<const char *>(bytes), n) == std::to_string(expected->previous) + "\n"));
            const auto written = pwrite(fd, bytes, n, offset);
            if (written == ssize_t(n))
                CHECK(!ftruncate(fd, n)); // Fixture-only emulation of the sysctl handler.
            return written;
        };
    }
    CounterInspection inspectCounters()
    {
        return Priv::inspectCounters(ops, rootfd, getuid(), getgid());
    }
};

void counterActions()
{
    {
        CounterFixture f;
        f.ops.lock = [](int, int) { errno = EIO; return -1; };
        f.expect(f.enable, 4);
        CHECK(!f.writers && !fs::exists(f.record));
    }
    {
        CounterFixture f;
        put(f.record, recordText({nonce, 2}), 0666);
        CHECK(f.inspectCounters().state == RuleState::Changed);
        f.expect(f.cleanup, 4);
        CHECK(!chmod(f.record.c_str(), 0644));
        fs::create_hard_link(f.record, f.base / "duplicate");
        CHECK(f.inspectCounters().state == RuleState::Changed);
        f.expect(f.cleanup, 4);
        CHECK(fs::exists(f.record) && !f.writers);
    }
    for (int previous : {1, 2, 3, 5, INT32_MAX}) {
        CounterFixture f;
        const auto original = std::to_string(previous) + "\n";
        put(f.value, original);
        f.enable.counters->live = previous;
        f.restore.counters->previous = previous;
        CHECK(f.inspectCounters().state == RuleState::Absent);
        f.expect(f.enable, 0);
        const auto seen = f.inspectCounters();
        CHECK(seen.state == RuleState::Intact && seen.live == 0 && mode(f.record) == 0644);
        CHECK(seen.record == CounterRecord{nonce, previous});
        f.expect(f.enable, 4);
        f.expect(f.cleanup, 4);
        f.expect(f.restore, 0);
        CHECK(!fs::exists(f.record) && get(f.value) == original && f.writers == 2);
    }
    {
        CounterFixture f;
        put(f.record, recordText({nonce, 2})); // Interrupted before enable or after restore.
        f.expect(f.restore, 4);
        put(f.value, "0\n");
        f.expect(f.cleanup, 4);
        put(f.value, "3\n");
        f.expect(f.restore, 4);
        put(f.value, "2\n");
        f.expect(f.cleanup, 0);
        CHECK(!fs::exists(f.record) && !f.writers);
        put(f.record, recordText({old, 2}));
        f.expect(f.cleanup, 4);
        put(f.record, recordText({nonce, 3}));
        f.expect(f.cleanup, 4);
        put(f.record, "edited\n");
        CHECK(f.inspectCounters().state == RuleState::Changed);
        f.expect(f.cleanup, 4);
        fs::remove(f.record);
        fs::create_symlink(f.value, f.record);
        f.expect(f.enable, 4);
        CHECK(get(f.value) == "2\n" && !f.writers);
    }
    {
        CounterFixture f;
        f.ops.statfs = [](int, struct statfs *s) { s->f_type = 0; return 0; };
        f.expect(f.enable, 4, true);
        CHECK(!f.inspectCounters().live);
    }
    for (auto bad : {"", "2\n\n", "-0", "2147483648\n", "000000000002\n", "2x", "-1", "-2147483648", "0", "1"}) {
        CounterFixture f;
        put(f.value, bad);
        f.expect(f.enable, 4);
        CHECK(f.inspectCounters().live == parseCounterValue(bad) && !f.writers && !fs::exists(f.record));
    }
    {
        CounterFixture f;
        fs::remove(f.value);
        CHECK(!f.inspectCounters().live);
        f.expect(f.enable, 4);
        const auto sentinel = f.base / "sibling/sysctl";
        put(sentinel, "2\n");
        fs::create_symlink(sentinel, f.value);
        f.expect(f.enable, 4);
        CHECK(get(sentinel) == "2\n");
    }
    {
        CounterFixture f;
        CHECK(!chmod(f.value.c_str(), 0444));
        f.expect(f.enable, 4);
        CHECK(!fs::exists(f.record));
    }
    for (bool restoring : {false, true}) {
        for (int failure = 0; failure < 7; ++failure) {
            CounterFixture f;
            if (restoring)
                f.expect(f.enable, 0);
            int calls = 0;
            f.ops.pwrite = [&, write = f.ops.pwrite](int fd, const void *data, size_t n, off_t offset) -> ssize_t {
                ++calls;
                if (failure == 0 && calls == 1) {
                    errno = EINTR;
                    return -1;
                }
                if (failure == 0 || failure == 6)
                    return write(fd, data, n, offset);
                if (failure == 1)
                    return 1; // Short write, unchanged value. Never append the remainder.
                if (failure == 2)
                    put(f.value, "7\n");
                if (failure == 3)
                    fs::remove(f.value);
                if (failure == 4)
                    f.ops.unlink = [](int, const char *, int) { return -1; };
                if (failure == 5)
                    f.ops.sync = [](int) { return -1; };
                errno = EIO;
                return -1;
            };
            if (failure == 6 && restoring)
                f.ops.unlink = [](int, const char *, int) { return -1; };
            const auto code = failure == 0 || (failure == 6 && !restoring) ? 0
                : failure == 1 || (restoring && (failure == 4 || failure == 5)) ? 4 : 6;
            f.expect(restoring ? f.restore : f.enable, code);
            CHECK(calls == (failure == 0 ? 2 : 1));
            CHECK(fs::exists(f.record) == (restoring ? failure != 0 : failure != 1 && failure != 5));
        }
    }
    Fixture f;
    f.installed();
    fs::remove(f.bin / "chmod");
    f.expect(f.off, 0); // #358
}

void counterFailures()
{
    for (int action = 0; action < 3; ++action) {
        int steps = 0;
        for (int i = 0; i <= steps; ++i) {
            CounterFixture f;
            if (action)
                put(f.record, recordText({nonce, 2}));
            if (action == 1)
                put(f.value, "0\n");
            Injection inject{i, 0, {}};
            inject.apply(f.ops);
            const int code = f.run(action == 0 ? f.enable : action == 1 ? f.restore : f.cleanup);
            if (!i) {
                steps = inject.calls;
                CHECK(!code);
            } else {
                CHECK(!inject.failed.empty());
            }
            const bool record = fs::exists(f.record);
            const bool enabled = get(f.value) == "0\n";
            CHECK(enabled || get(f.value) == "2\n");
            CHECK(!enabled || record);
            if (record)
                CHECK(get(f.record) == recordText({nonce, 2}));
            CHECK(!fs::exists(f.record.parent_path() / f.staging.filename()));
            if (code == 0)
                CHECK(record == !action && enabled == !action);
            else if (code == 4)
                CHECK(record == bool(action) && enabled == (action == 1));
            else
                CHECK(code == 6);
        }
        std::cout << "Counter path " << action << " checked " << steps << " injected failures\n";
    }
}

double micros(clockid_t clock)
{
    timespec t{};
    CHECK(!clock_gettime(clock, &t));
    return t.tv_sec * 1e6 + t.tv_nsec / 1e3;
}

template<class FixtureType>
void benchmark(const char *name, Request FixtureType::*enable, Request FixtureType::*disable)
{
    FixtureType f;
    (f.*disable).ruleId = nonce;
    std::vector<double> cpu[2], wall[2];
    for (int i = 0; i < 101; ++i) {
        CHECK(!chmod(f.energy.c_str(), 0440));
        for (int off : {0, 1}) {
            const auto t = micros(CLOCK_PROCESS_CPUTIME_ID);
            const auto w = micros(CLOCK_MONOTONIC);
            CHECK(!f.run(off ? f.*disable : f.*enable));
            wall[off].push_back(micros(CLOCK_MONOTONIC) - w);
            cpu[off].push_back(micros(CLOCK_PROCESS_CPUTIME_ID) - t);
        }
    }
    for (int off : {0, 1}) {
        std::ranges::sort(cpu[off]);
        std::ranges::sort(wall[off]);
        std::printf("%s %s median CPU %.3f us wall %.3f us\n", name, off ? "Off" : "On", cpu[off][50], wall[off][50]);
    }
}
}

int main(int argc, char **argv)
{
    isolate();
    if (argc == 2 && std::string_view(argv[1]) == "--bench") {
        benchmark("RAPL", &Fixture::on, &Fixture::off);
        benchmark("Counters", &CounterFixture::enable, &CounterFixture::restore);
        return 0;
    }
    protocol();
    counterProtocol();
    counterActions();
    counterFailures();
    selection();
    rulesAndLock();
    unsafe();
    actions();
    changesDuringAction();
    ambiguous();
    beneathRetry();
    failures();
}
