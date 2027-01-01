// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "appreader.h"

#include "progress_p.h"

namespace About
{
using Task = StallReader::Task;
using PssMode = MemoryCollector::PssMode;

AppReader::AppReader(SystemPaths paths) : m_apps(std::make_shared<MemoryCollector>(std::move(paths))) {}

// After a stall. First everything about entries, then a whole update as on
// Processes, and the question of an action if it was that. Nothing that is
// remembered may let it skip what waited.
StallReader::Check AppReader::check(StallReader::Work question) const
{
    StallReader::Check parts{
        [apps = m_apps](const Task &task) {
            // The CPU times before a stall say nothing about the update after it.
            apps->forgetCpu();
            apps->readAgain(task.stop);
        },
        [apps = m_apps](const Task &task) { apps->readProcessOwners(task.stop); },
    };
    if (question)
        parts.push_back(std::move(question));
    return parts;
}

AppReader::Answer<MemorySnapshot> AppReader::read(const Wait &wait, const QString &systemName, PssMode pssMode,
                                                  const MemoryCollector::ReadSystemCpu &cpu)
{
    auto parts = check();
    parts.back() = [apps = m_apps](const Task &task) {
        apps->read({}, task.stop, PssMode::Uncached);
        apps->forgetCpu(); // Those of the trial don't count either (#771).
    };
    auto answer = m_reader.ask<Answer<MemorySnapshot>>(wait, [apps = m_apps, systemName, pssMode, cpu](const Task &task) {
        const auto wanted = [&](std::stop_token stop) {
            std::optional<MemoryCollector::SystemCpuSample> sample;
            task.whileWanted([&] { sample = cpu(stop); });
            return sample;
        };
        auto memory = apps->read(systemName, task.stop, pssMode, cpu ? MemoryCollector::ReadSystemCpu(wanted) : cpu);
        return Answer<MemorySnapshot>{std::move(memory), apps->appInfo()};
    }, std::move(parts));
    return answer.value_or(Answer<MemorySnapshot>());
}

AppReader::Answer<AppReader::Version> AppReader::version(const Wait &wait)
{
    // Of before, so that a stall in between makes another one the next time.
    const auto before = m_reader.stalls();
    auto answer = m_reader.ask<Answer<Version>>(wait, [apps = m_apps](const Task &) {
        const auto list = apps->refreshList();
        return Answer<Version>{Version{list, apps->number()}, apps->appInfo()};
    }, check());
    if (!answer)
        return {};
    answer->value->number += before;
    return *answer;
}

AppReader::Answer<AppReader::Owners> AppReader::owners(const Wait &wait, OwnerCapture processes)
{
    const auto before = m_reader.stalls();
    auto answer = m_reader.ask<Answer<Owners>>(wait, [apps = m_apps, processes = std::move(processes)](const Task &task) {
        Owners owners;
        owners.apps = apps->readProcessOwners(task.stop, &processes.processes, &processes.hostMount, &owners.names);
        const auto info = apps->appInfo();
        if (info.state == AppInfo::Missing)
            return Answer<Owners>{std::nullopt, info};
        owners.version = {apps->listVersion(), apps->number()};
        return Answer<Owners>{std::move(owners), info};
    }, check());
    if (!answer)
        return {};
    if (answer->value)
        answer->value->version.number += before;
    return std::move(*answer);
}

std::optional<QString> AppReader::sessionDirectory(const Wait &wait)
{
    return m_reader.ask<QString>(wait, [apps = m_apps](const Task &) { return apps->sessionDirectory(); }, check());
}

std::optional<QString> AppReader::sessionScope()
{
    return m_reader.ask<QString>(Limits::Step::wait(), [apps = m_apps](const Task &) { return apps->sessionScope(); }, check());
}

std::optional<QHash<QString, QString>> AppReader::windowNames(const QString &row)
{
    const auto ask = [apps = m_apps, row](const Task &task) {
        const Progress::Question question(task.stop);
        return apps->windowNames(row);
    };
    return m_reader.ask<std::optional<QHash<QString, QString>>>(Limits::Step::wait(), ask, check(ask)).value_or(std::nullopt);
}

std::optional<QSet<QString>> AppReader::scopedControlPids(const QString &app, const QHash<QString, QString> &targetScopes,
                                                          quint64 *ticket)
{
    using Known = std::pair<std::optional<QSet<QString>>, quint64>;
    const auto ask = [apps = m_apps, app, targetScopes](const Task &task) {
        const Progress::Question question(task.stop);
        Known known;
        known.first = apps->scopedControlPids(app, targetScopes, &known.second);
        return known;
    };
    // The answer belongs to the number before it. A stall in between makes another.
    const auto before = m_reader.stalls();
    auto answer = m_reader.ask<Known>(Limits::Step::wait(), ask, check(ask));
    if (!answer || !answer->first)
        return std::nullopt;
    if (ticket)
        *ticket = answer->second + before;
    return std::move(answer->first);
}

std::optional<bool> AppReader::ordinarySessionApp(const Wait &wait, int pid)
{
    const auto ask = [apps = m_apps, pid](const Task &task) {
        const Progress::Question question(task.stop);
        return apps->ordinarySessionApp(pid);
    };
    return m_reader.ask<std::optional<bool>>(wait, ask, check(ask)).value_or(std::nullopt);
}

std::optional<quint64> AppReader::ticket()
{
    std::optional<quint64> result;
    m_reader.hold([&](bool available, quint64 stalls) {
        if (available)
            result = m_apps->ticket();
        if (result)
            *result += stalls;
    });
    return result;
}

QString AppReader::unreadableFile()
{
    // A stall isn't about a file, and one from an earlier error can be fine again (#750).
    return m_reader.available() ? m_apps->unreadableFile() : QString();
}

bool AppReader::whileTicket(quint64 ticket, const std::function<void()> &work)
{
    bool done = false;
    m_reader.hold([&](bool available, quint64 stalls) {
        done = available && ticket >= stalls && m_apps->whileTicket(ticket - stalls, work);
    });
    return done;
}
}
