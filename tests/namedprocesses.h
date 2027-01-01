// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "processes/procdata.h"

// The rows of Processes with their apps, like the window makes them, but all on
// this thread and with a collector of the test.
class NamedProcesses
{
public:
    using Sweep = About::ProcessCollector::Sweep;
    using CpuUpdate = About::ProcessCollector::CpuUpdate;

    explicit NamedProcesses(const About::ProcessPaths &paths = {}) : m_processes(paths), m_names(paths) {}

    std::optional<QList<About::ProcessRow>> sample(const About::ProcessCpuCapture &cpu, Sweep sweep, CpuUpdate update = CpuUpdate::Regular,
                                                   About::MemoryCollector *apps = nullptr, std::stop_token stop = {}, bool again = false)
    {
        auto rows = m_processes.sample(cpu, sweep, update, stop);
        if (!rows || !apps)
            return rows;
        const auto version = [&](quint64 list) { return About::ProcessNames::Version{list, apps->number()}; };
        m_names.apply(*rows, m_processes.changes(), {
            [&] { return std::optional(version(apps->refreshList())); },
            {},
            [&] { return m_processes.ownerCapture(stop); },
            [&](About::OwnerCapture capture) -> std::optional<About::ProcessNames::Owners> {
                About::ProcessNames::Owners owners;
                owners.apps = apps->readProcessOwners(stop, &capture.processes, &capture.hostMount, &owners.names);
                if (apps->appInfo().state == About::AppInfo::Missing)
                    return std::nullopt;
                owners.version = version(apps->listVersion());
                return owners;
            },
        }, again);
        return stop.stop_requested() ? std::nullopt : rows;
    }
    About::ProcessCpuCapture captureCpu(std::optional<About::CpuTicks> system) const { return m_processes.captureCpu(system); }
    quint64 ownershipReads() const { return m_names.ownershipReads(); }
    quint64 watchRebuilds() const { return m_names.watchRebuilds(); }

private:
    About::ProcessCollector m_processes;
    About::ProcessNames m_names;
};
