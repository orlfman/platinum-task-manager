// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later


#pragma once

#include <QFutureWatcher>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>

namespace About
{
// Owned by the window. File I/O never runs on its thread.
class ClockSettings final : public QObject
{
public:
    explicit ClockSettings(const QString &root);
    ~ClockSettings() override;
    void save(bool enabled);
    std::function<void(bool)> loaded;
    std::function<void(bool)> saved;

    static bool read(const QString &directory);
    static bool write(const QString &directory, bool enabled);

private:
    void run();
    QFutureWatcher<std::pair<QString, bool>> m_load;
    QString m_directory;
    std::mutex m_mutex;
    std::condition_variable m_ready;
    std::optional<bool> m_pending;
    bool m_quit = false;
    quint64 m_revision = 0;
    std::thread m_writer;
};
}
