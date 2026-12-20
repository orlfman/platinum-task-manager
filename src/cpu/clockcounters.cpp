// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "clockcounters_p.h"

#include "helper/privprotocol.h"

#include <algorithm>
#include <charconv>
#include <linux/capability.h>
#include <linux/perf_event.h>
#include <sched.h>
#include <sys/syscall.h>
#include <thread>
#if defined(__i386__) || defined(__x86_64__)
#include <cpuid.h>
#endif

using namespace Qt::StringLiterals;

namespace About
{
void ClockPolicy::observe(ClockSupport cpu, std::optional<int> value)
{
    observed = true;
    support = cpu;
    live = value;
    if (live && live != refused)
        refused.reset();
}

CpuClockReason ClockPolicy::unavailable() const
{
    using Reason = CpuClockReason;
    if (support == ClockSupport::Missing || rejection == Reason::Unsupported)
        return Reason::Unsupported;
    if (support == ClockSupport::Unknown)
        return Reason::Open;
    if (support == ClockSupport::NoBase || rejection == Reason::Reference || referencePending)
        return Reason::Reference;
    if (refused && live == refused)
        return Reason::Refused;
    if (!capable && !live)
        return Reason::AccessUnknown;
    if (!capable && live > 0)
        return Reason::Permission;
    return Reason::None;
}

bool effectivePerfCapability()
{
    __user_cap_header_struct header{_LINUX_CAPABILITY_VERSION_3, 0};
    __user_cap_data_struct words[2]{};
    if (syscall(SYS_capget, &header, words))
        return false;
    const auto effective = [&](unsigned cap) {
        return words[cap / 32].effective & (1u << (cap % 32));
    };
    return effective(CAP_PERFMON) || effective(CAP_SYS_ADMIN);
}

namespace Detail
{
namespace
{
using Reason = CpuClockReason;
using Note = CpuClockNote;
constexpr qint64 Minute = 60000;
static_assert(sizeof(ClockCounters::Endpoint) == 40);

ClockStatus failure(int error)
{
    switch (error) {
    case EPERM: case EACCES: return {Reason::Permission, error};
    case ENOENT: case EINVAL: case EOPNOTSUPP: return {Reason::Unsupported, error};
    case EMFILE: case ENFILE: return {Reason::Files, error};
    case ENODEV: return {Reason::Offline, error};
    default: return {Reason::Open, error};
    }
}

class Perf final : public ClockCounters
{
    const SystemPaths paths;
    SampleFile live;
    unsigned type = 0;
    quint64 aperf = 0, mperf = 0;

    template<class T> int attribute(const QString &name, T &value, bool event)
    {
        SampleFile file(paths.path(u"sys/bus/event_source/devices/msr/"_s + name));
        char buffer[64];
        const auto n = file.read(buffer, sizeof(buffer), false);
        if (n < 0)
            return int(-n);
        if (!n || n == sizeof(buffer))
            return EINVAL;
        auto field = QByteArrayView(buffer, n).trimmed();
        if (event) {
            if (!field.startsWith("event=0x"))
                return EINVAL;
            field = field.sliced(8);
        }
        const auto [last, ec] = std::from_chars(field.begin(), field.end(), value, event ? 16 : 10);
        return ec == std::errc() && last == field.end() ? 0 : EINVAL;
    }

public:
    explicit Perf(const SystemPaths &paths)
        : paths(paths), live(paths.path(u"proc/sys/kernel/perf_event_paranoid"_s)) {}

    std::optional<int> liveValue() override
    {
        char bytes[13];
        const auto n = live.read(bytes, sizeof(bytes), true);
        if (n > 0)
            return Priv::parseCounterValue({bytes, size_t(n)});
        closeLive();
        return {};
    }
    void closeLive() override { live.fd.reset(); }

    int discover() override
    {
        if (const int err = attribute(u"type"_s, type, false))
            return err;
        if (const int err = attribute(u"events/aperf"_s, aperf, true))
            return err;
        return attribute(u"events/mperf"_s, mperf, true);
    }

    unsigned localBaseMHz() override
    {
#if defined(__i386__) || defined(__x86_64__)
        unsigned a, b, c, d;
        if (__get_cpuid(0x16, &a, &b, &c, &d))
            return a & 0xffff;
#endif
        return 0;
    }

    std::optional<unsigned> baseMHz(int cpu) override
    {
        if (cpu < 0 || cpu >= CPU_SETSIZE)
            return {};
        cpu_set_t mask;
        CPU_ZERO(&mask);
        CPU_SET(cpu, &mask);
        if (sched_setaffinity(0, sizeof(mask), &mask) || sched_getcpu() != cpu)
            return {};
        const auto base = localBaseMHz();
        if (sched_getcpu() != cpu)
            return {};
        return base;
    }

    int openEvent(int cpu, int leader) override
    {
        // A fixture must never select a real system-wide event.
        if (paths.root != u"/")
            return -EOPNOTSUPP;
        perf_event_attr attr{};
        attr.size = sizeof(attr);
        attr.type = type;
        attr.config = leader < 0 ? aperf : mperf;
        attr.read_format = PERF_FORMAT_GROUP | PERF_FORMAT_TOTAL_TIME_ENABLED | PERF_FORMAT_TOTAL_TIME_RUNNING;
        int fd;
        do {
            fd = int(syscall(SYS_perf_event_open, &attr, -1, cpu, leader, PERF_FLAG_FD_CLOEXEC));
        } while (fd < 0 && errno == EINTR);
        return fd < 0 ? -errno : fd;
    }

    ssize_t readGroup(int, int leader, Endpoint &out) override
    {
        // A signal must not count as a broken group (#360).
        ssize_t n;
        do {
            n = ::read(leader, &out, sizeof(out));
        } while (n < 0 && errno == EINTR);
        return n < 0 ? -errno : n;
    }
};
}

static ClockSupport discoverSupport(ClockCounters &events, int error, std::optional<unsigned> base = {})
{
    if (error == ENOENT || error == EINVAL)
        return ClockSupport::Missing;
    if (error)
        return ClockSupport::Unknown;
    return ((base ? *base : events.localBaseMHz()) & 0xffff) ? ClockSupport::Supported : ClockSupport::NoBase;
}

std::unique_ptr<ClockCounters> perfCounters(const SystemPaths &paths)
{
    return std::make_unique<Perf>(paths);
}

void ClockSession::Group::close()
{
    member.reset();
    leader.reset();
    previous.reset();
    mhz.reset();
}

void ClockSession::Group::fail()
{
    close();
    note = Note::Failed;
    ++strikes;
}

bool ClockSession::topology(const CpuSnapshot &out)
{
    if (std::ranges::equal(groups, out.cpus, [](const Group &g, const CpuReading &r) {
            return g.cpu == r.cpu && g.online == (r.online == true);
        }))
        return false;

    std::vector<Group> updated;
    updated.reserve(out.cpus.size());
    auto old = groups.begin();
    for (const auto &cpu : out.cpus) {
        while (old != groups.end() && old->cpu < cpu.cpu)
            ++old;
        if (old != groups.end() && old->cpu == cpu.cpu && old->online && cpu.online == true) {
            auto &kept = updated.emplace_back(std::move(*old));
            kept.strikes = kept.offlineErrors = 0;
        } else {
            updated.emplace_back(cpu);
        }
    }
    groups.swap(updated);
    opensLeft = 2;
    probeIndex = 0;
    return true;
}

bool ClockSession::verifyReference(std::stop_token stop)
{
    unsigned base = 0;
    bool inconsistent = false;
    try {
        std::thread probe([&] {
            for (const auto &group : groups) {
                if (!group.online)
                    continue;
                if (stop.stop_requested())
                    return;
                const auto measured = events.baseMHz(group.cpu);
                if (!measured) {
                    base = 0;
                    return;
                }
                const unsigned current = *measured & 0xffff;
                if (!current || (base && current != base)) {
                    inconsistent = true;
                    base = 0;
                    return;
                }
                base = current;
            }
        });
        probe.join();
    } catch (const std::system_error &) {
        base = 0;
    }
    if (stop.stop_requested())
        return false;
    if (!base) {
        if (inconsistent)
            reject(Reason::Reference);
        else
            policy.referencePending = true;
        return false;
    }
    reference = base;
    return true;
}

int ClockSession::openPair(Group &group)
{
    const int leader = events.openEvent(group.cpu, -1);
    if (leader < 0)
        return -leader;
    Fd owner(leader);
    const int member = events.openEvent(group.cpu, leader);
    if (member < 0)
        return -member;
    group.leader = std::move(owner);
    group.member.reset(member);
    group.offlineErrors = 0;
    return 0;
}

void ClockSession::retire(ClockStatus status, qint64 now)
{
    for (auto &group : groups) {
        group.close();
        group.note = Note::Sysfs;
    }
    active = false;
    attempt = status;
    access = status.reason == Reason::Permission || status.reason == Reason::Refused
        ? CounterAccess::Denied : CounterAccess::Unavailable;
    checkAccess = status.reason == Reason::Files || status.error == ENOMEM;
    nextCheck = now + Minute;
}

void ClockSession::reject(Reason reason)
{
    policy.rejection = reason;
    policy.rejectedOnline.clear();
    for (const auto &group : groups)
        if (group.online)
            policy.rejectedOnline.append(group.cpu);
    opensLeft = 0;
}

void ClockSession::denied(int error, qint64 now)
{
    policy.observe(policy.support, events.liveValue());
    if (policy.unavailable() == Reason::None) {
        if (!firstDenial || *firstDenial != policy.live) {
            firstDenial.emplace(policy.live);
            opensLeft = 1;
            retire({Reason::Permission, error}, now);
            return;
        }
        if (policy.live && *policy.live <= 0)
            policy.refused = policy.live;
        else
            policy.capable = false;
    }
    firstDenial.reset();
    opensLeft = 0;
    retire({policy.unavailable(), error}, now);
}

void ClockSession::openFailed(int error, qint64 now)
{
    const auto status = failure(error);
    if (status.reason == Reason::Permission) {
        denied(error, now);
        return;
    }
    firstDenial.reset();
    if (status.reason == Reason::Unsupported) {
        opensLeft = std::min(opensLeft, 1);
        if (!opensLeft)
            reject(Reason::Unsupported);
    }
    retire(status, now);
}

void ClockSession::openSet(qint64 now, std::stop_token stop)
{
    const bool recheck = !opensLeft;
    if (!recheck)
        --opensLeft;
    for (auto &group : groups) {
        if (!group.online)
            continue;
        if (stop.stop_requested()) {
            for (auto &partial : groups)
                partial.close();
            if (!recheck)
                ++opensLeft;
            return;
        }
        if (const int err = openPair(group)) {
            openFailed(err, now);
            if (recheck && err == ENODEV)
                checkAccess = true;
            return;
        }
    }
    active = true;
    access = CounterAccess::Granted;
    attempt = {};
    checkAccess = false;
    nextCheck = now + Minute;
}

void ClockSession::probe(qint64 now)
{
    nextCheck = now + Minute;
    for (size_t count = 0; count < groups.size(); ++count) {
        auto &group = groups[probeIndex++ % groups.size()];
        if (!group.online)
            continue;
        const int fd = events.openEvent(group.cpu, -1);
        if (fd >= 0) {
            Fd temporary(fd);
        } else if (fd == -EACCES || fd == -EPERM) {
            denied(-fd, now);
        }
        return;
    }
}

void ClockSession::read(Group &group, bool measure, qint64 now)
{
    group.mhz.reset();
    group.note = Note::Failed;
    if (group.leader.value < 0) {
        if (group.strikes >= 3 || group.offlineErrors >= 2 || (group.offlineErrors && (!measure || !group.ticks)))
            return;
        if (const int err = openPair(group)) {
            if (err == EACCES || err == EPERM || failure(err).reason == Reason::Unsupported) {
                openFailed(err, now);
                return;
            }
            if (err == ENODEV)
                ++group.offlineErrors;
            group.fail();
            return;
        }
    }
    auto &end = group.staged;
    const auto bytes = events.readGroup(group.cpu, group.leader.value, end);
    if (bytes == -EACCES || bytes == -EPERM) {
        denied(int(-bytes), now);
        return;
    }
    if (bytes != sizeof(end) || end.count != 2) {
        group.lost = true;
        group.fail();
        return;
    }
    if (!measure || !group.ticks || !group.previous) {
        group.note = Note::Restarting;
        return;
    }
    const auto &start = *group.previous;
    const auto elapsed = end.enabled - start.enabled;
    if (end.enabled <= start.enabled || end.running <= start.running || elapsed != end.running - start.running
        || end.aperf < start.aperf || end.mperf < start.mperf) {
        group.lost = true;
        group.fail();
        return;
    }
}

// Evaluate ratios and forgive strikes only after the sample has passed
// the final cancellation point and the matching usage was committed.
void ClockSession::evaluate(Group &group, qint64 now)
{
    if (!group.online || group.leader.value < 0 || group.note == Note::Restarting)
        return;
    const auto &start = *group.previous;
    const auto &end = group.staged;
    const auto elapsed = end.enabled - start.enabled;
    const auto a = end.aperf - start.aperf, m = end.mperf - start.mperf;
    // Exact comparison at 1.01, even for large absolute 64-bit counters.
    using Wide = unsigned __int128;
    if (Wide(m) * 100000 > Wide(reference) * 101 * elapsed) {
        reject(Reason::Reference);
        retire({Reason::Reference}, now);
        return;
    }
    if ((!a) != (!m))
        return; // A bad ratio, but this endpoint is usable next time.
    group.strikes = 0;
    if (m < quint64(reference) * 1000) {
        group.note = Note::TooIdle;
        return;
    }
    group.note = Note::Precise;
    group.mhz = double((Wide(reference) * a + m / 2) / m);
}

void ClockSession::stage(const CpuSnapshot &out, const ProcStat &stat, bool measure, std::stop_token stop,
                         const std::function<bool(size_t)> &validUsage)
{
    const bool changed = topology(out);
    for (auto &group : groups)
        group.lost = false;
    if (stat.cpus.empty()) {
        active = false;
        return;
    }
    const auto now = out.timeMs;
    const bool due = !started || now >= nextCheck;
    if (changed && policy.rejection != Reason::None
        && !std::ranges::equal(stat.cpus, policy.rejectedOnline, {}, &ProcCpu::cpu)) {
        policy.rejection = Reason::None;
        policy.rejectedOnline.clear();
    }
    if (changed)
        reference = 0;
    if (due || changed) {
        const auto previous = policy.unavailable();
        const auto priorSupport = policy.support;
        const auto priorLive = policy.live;
        const bool fresh = !started && policy.observed;
        int error = 0;
        if (!started || changed || policy.support == ClockSupport::Unknown) {
            error = events.discover();
            policy.support = discoverSupport(events, error);
        }
        if (due) {
            policy.observe(policy.support, events.liveValue());
            nextCheck = now + Minute;
        }
        // Preferences uses the helper's stricter path checks. If its
        // fresh read blocked access, a less restrictive seed must wait
        // for the next minute check. Never mask a new worker denial.
        if (fresh && policy.unavailable() == Reason::None && previous != Reason::None
            && previous != Reason::Refused && !policy.referencePending) {
            policy.observe(priorSupport, priorLive);
            if (priorSupport == ClockSupport::Unknown)
                error = EIO;
        }
        started = true;
        policy.referencePending = false;
        if (auto reason = policy.unavailable(); reason != Reason::None) {
            if (policy.support == ClockSupport::Missing && error == ENOENT)
                reason = Reason::MissingPmu;
            firstDenial.reset();
            opensLeft = 0;
            retire({reason, error}, now);
            return;
        }
        if (previous != Reason::None)
            opensLeft = 2;
        if (active && due) {
            probe(now);
            if (!active)
                return;
        }
    }
    if (!active && policy.unavailable() != Reason::None)
        return;
    if (!reference && !verifyReference(stop)) {
        if (!stop.stop_requested()) {
            opensLeft = 0;
            retire({Reason::Reference}, now);
        }
        return;
    }
    if (!active && (opensLeft || (checkAccess && due)))
        openSet(now, stop);
    auto line = stat.cpus.begin();
    for (size_t i = 0; i < groups.size(); ++i) {
        auto &group = groups[i];
        if (!active || stop.stop_requested())
            break;
        if (group.online) {
            group.ticks = (line++)->ticks.has_value();
            // Only spend the ENODEV retry on a usable per-CPU delta.
            // A parsed tick line alone can still be unchanged or reset.
            const bool eligible = measure && (!group.offlineErrors || validUsage(i));
            read(group, eligible, out.timeMs);
        }
    }
    // A successful open alone does not rule out a denied group read.
    if (active && !stop.stop_requested())
        firstDenial.reset();
}

void ClockSession::breakInterval()
{
    for (auto &group : groups)
        group.previous.reset();
}

bool ClockSession::releaseForSysfs(int error, qint64 now)
{
    if (!active || (error != EMFILE && error != ENFILE))
        return false;
    opensLeft = 0;
    retire(failure(error), now);
    return true;
}

void ClockSession::finish(CpuSnapshot &out, bool valid)
{
    if (valid && active) {
        for (auto &group : groups) {
            evaluate(group, out.timeMs);
            if (!active) // One inconsistent reference rejects all CPUs.
                break;
        }
    }
    out.clockPolicy = policy;
    out.counterAccess = access;
    out.counterAttempt = attempt;
    auto &status = out.speed.clock;
    status = attempt;
    if (!valid || !active) {
        breakInterval();
        if (status.reason == Reason::None)
            status.reason = Reason::Starting;
        return;
    }

    int restarting = 0, failed = 0, tooIdle = 0, busyClocks = 0;
    for (size_t i = 0; i < groups.size(); ++i) {
        auto &g = groups[i];
        if (!g.online)
            continue;
        if (g.leader.value >= 0 && g.ticks)
            g.previous = g.staged;
        else
            g.previous.reset();
        const auto &reading = out.cpus[i];
        if (reading.usagePercent.value_or(0) <= 0)
            continue;
        switch (g.note) {
        case Note::Restarting: ++restarting; break;
        case Note::Failed: ++failed; break;
        case Note::TooIdle: ++tooIdle; break;
        case Note::Precise: ++busyClocks; break;
        case Note::Sysfs: break;
        }
    }
    if (!out.totalPercent || restarting)
        status = {Reason::Starting, 0, restarting};
    else if (failed)
        status = {Reason::Read};
    else if (!busyClocks)
        status = {Reason::LowActivity};
    else if (tooIdle)
        status = {Reason::PartialActivity, 0, tooIdle};
    else {
        status.precise = true;
        // Only interval clocks participate in this sample's summaries.
        // Save the original sysfs value for each cell that needs it.
        for (size_t i = 0; i < groups.size(); ++i)
            std::swap(out.cpus[i].clockMHz, groups[i].mhz);
    }
}

void ClockSession::addCoverage(CpuSpeed &speed, size_t index) const
{
    if (index >= groups.size() || !groups[index].online)
        return;
    ++speed.onlineCpus;
    const auto note = groups[index].note;
    if (note == Note::Precise)
        ++speed.preciseCpus;
    else if (speed.clock.precise && note > speed.idleCause)
        speed.idleCause = note; // Failure takes precedence over restart, then low activity.
}

void ClockSession::applyCells(CpuSnapshot &out) const
{
    if (!active)
        return;
    for (size_t i = 0; i < groups.size(); ++i) {
        auto &cell = out.cpus[i];
        const auto &g = groups[i];
        cell.clockNote = g.note;
        if (out.speed.clock.precise ? !cell.clockMHz : g.note == Note::Precise)
            cell.clockMHz = g.mhz;
    }
}
}

ClockSupport clockSupport(const SystemPaths &paths, std::optional<unsigned> localBase)
{
    Detail::Perf events(paths);
    return Detail::discoverSupport(events, events.discover(), localBase);
}
}
