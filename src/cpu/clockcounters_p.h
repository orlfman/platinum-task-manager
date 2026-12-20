// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "cpudata.h"
#include "data/samplefile_p.h"

namespace About::Detail
{
std::unique_ptr<ClockCounters> perfCounters(const SystemPaths &paths);

// One visit, owned by the sampler. Staging never advances an endpoint
// until the matching usage baseline is committed.
class ClockSession
{
public:
    ClockSession(ClockCounters &backend, ClockPolicy &state) : events(backend), policy(state) {}
    ~ClockSession() { events.closeLive(); }

    void stage(const CpuSnapshot &out, const ProcStat &stat, bool measure, std::stop_token stop,
               const std::function<bool(size_t)> &validUsage);
    void breakInterval();
    bool refreshSensor(size_t index) const { return groups[index].lost; }
    bool releaseForSysfs(int error, qint64 now);
    void finish(CpuSnapshot &out, bool valid);
    void addCoverage(CpuSpeed &speed, size_t index) const;
    void applyCells(CpuSnapshot &out) const;

private:
    using Endpoint = ClockCounters::Endpoint;
    struct Group {
        int cpu;
        bool online;
        explicit Group(const CpuReading &reading) : cpu(reading.cpu), online(reading.online == true) {}
        Fd leader, member;
        std::optional<Endpoint> previous;
        Endpoint staged{};
        std::optional<double> mhz;
        CpuClockNote note = CpuClockNote::Sysfs;
        int strikes = 0, offlineErrors = 0;
        bool lost = false, ticks = false;
        void close();
        void fail();
    };

    ClockCounters &events;
    ClockPolicy &policy;
    std::optional<std::optional<int>> firstDenial;
    bool started = false;
    std::vector<Group> groups;
    CounterAccess access = CounterAccess::Untested;
    ClockStatus attempt;
    unsigned reference = 0;
    bool active = false, checkAccess = false;
    int opensLeft = 2;
    qint64 nextCheck = 0;
    size_t probeIndex = 0;

    bool topology(const CpuSnapshot &out);
    bool verifyReference(std::stop_token stop);
    int openPair(Group &group);
    void retire(ClockStatus failure, qint64 now);
    void reject(CpuClockReason reason);
    void denied(int error, qint64 now);
    void openFailed(int error, qint64 now);
    void openSet(qint64 now, std::stop_token stop);
    void probe(qint64 now);
    void evaluate(Group &group, qint64 now);
    void read(Group &group, bool measure, qint64 now);
};
}
