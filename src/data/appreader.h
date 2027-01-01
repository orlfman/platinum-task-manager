// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "stallreader_p.h"
#include "systemdata.h"

namespace About
{
// The only way to a MemoryCollector for the window and for actions. Menu entries
// and what processes name can be on a drive that doesn't answer (#654). So the
// collector works on a thread of its own, and every question has a limit.
// Without an answer there is no app information, not half of it.
class AppReader
{
public:
    using Wait = StallReader::Wait;

    explicit AppReader(SystemPaths paths);
    // For tests, which look at the collector as well while nothing is asked.
    explicit AppReader(std::shared_ptr<MemoryCollector> apps) : m_apps(std::move(apps)) {}

    // An answer for a page, with what the page says about it.
    template<class Value> struct Answer {
        std::optional<Value> value; // Nothing: app information isn't available.
        AppInfo info{AppInfo::Stalled, {}};
    };
    // The CPU function runs on the reader's thread, but only while the caller waits.
    Answer<MemorySnapshot> read(const Wait &wait, const QString &systemName, MemoryCollector::PssMode pssMode,
                                const MemoryCollector::ReadSystemCpu &cpu);
    // Processes compares it with that of the names it shows. The number also
    // changes with a stall that has come and gone, when the list can be the same.
    struct Version {
        quint64 list = 0, number = 0;
        bool operator==(const Version &) const = default;
    };
    Answer<Version> version(const Wait &wait);
    struct Owners {
        QHash<uint, QString> apps;
        QHash<QString, MemoryCollector::ProcessApplication> names;
        Version version;
    };
    Answer<Owners> owners(const Wait &wait, OwnerCapture processes);
    // Empty without a login scope.
    std::optional<QString> sessionDirectory(const Wait &wait);

    // For actions. They wait as long as their step does.
    std::optional<QString> sessionScope();
    std::optional<QHash<QString, QString>> windowNames(const QString &row);
    std::optional<QSet<QString>> scopedControlPids(const QString &app, const QHash<QString, QString> &targetScopes,
                                                   quint64 *ticket = nullptr);
    std::optional<bool> ordinarySessionApp(const Wait &wait, int pid);

    // None of these waits for a drive. See MemoryCollector for the first and last.
    std::optional<quint64> ticket();
    QString unreadableFile();
    // Runs it only if the ticket is still that one. No other can come up meanwhile.
    bool whileTicket(quint64 ticket, const std::function<void()> &work);

    void close() { m_reader.close(); }
    StallReader &reader() { return m_reader; }

private:
    StallReader::Check check(StallReader::Work question = {}) const;

    const std::shared_ptr<MemoryCollector> m_apps; // Only its state is read elsewhere.
    StallReader m_reader{"ptm-apps"};
};
}
