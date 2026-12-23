// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later


#pragma once

#include "interval.h"
#include <QFutureWatcher>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>

namespace About
{
// Which graphs keep recording while their page isn't shown, and whether any
// do while the window is hidden. On unless the user turned one off.
struct RecordGraphs {
    bool cpu = true, memory = true, disk = true, network = true, gpu = true, hidden = true;
    bool operator==(const RecordGraphs &) const = default;
};

struct UserSettings {
    bool precise = false;
    UpdateInterval interval = UpdateInterval::TwoSeconds;
    RecordGraphs record = {};
};

// Owned by the window. File I/O never runs on its thread.
class ClockSettings final : public QObject
{
public:
    explicit ClockSettings(const QString &root);
    ~ClockSettings() override;
    void save(UserSettings settings);
    std::function<void(UserSettings)> loaded;
    std::function<void(bool)> saved;

    static UserSettings read(const QString &directory);
    static bool write(const QString &directory, UserSettings settings);

private:
    void run();
    QFutureWatcher<std::pair<QString, UserSettings>> m_load;
    QString m_directory;
    std::mutex m_mutex;
    std::condition_variable m_ready;
    std::optional<UserSettings> m_pending;
    bool m_quit = false;
    quint64 m_revision = 0;
    std::thread m_writer;
};
}
