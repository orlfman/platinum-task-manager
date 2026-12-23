// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later


#include "clocksettings.h"

#include <QDir>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QtConcurrentRun>

#include <array>
#include <bitset>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace About
{
namespace
{
constexpr std::array<std::pair<QByteArrayView, bool RecordGraphs::*>, 6> RecordKeys{{
    {"RecordCpu=", &RecordGraphs::cpu},
    {"RecordMemory=", &RecordGraphs::memory},
    {"RecordDisk=", &RecordGraphs::disk},
    {"RecordGpu=", &RecordGraphs::gpu},
    {"RecordNetwork=", &RecordGraphs::network},
    {"RecordHidden=", &RecordGraphs::hidden},
}};

QString fileName(const QString &directory)
{
    return directory + u"/platinum-task-managerrc"_s;
}
}

ClockSettings::ClockSettings(const QString &root)
{
    connect(&m_load, &QFutureWatcherBase::finished, this, [this] {
        auto [directory, settings] = m_load.result();
        m_directory = directory;
        if (loaded)
            loaded(settings);
    });
    m_load.setFuture(QtConcurrent::run([root] {
        const auto directory = root == u"/" ? QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                                             : root + u"/config"_s;
        return std::pair{directory, read(directory)};
    }));
}

UserSettings ClockSettings::read(const QString &directory)
{
    if (directory.isEmpty())
        return {};
    const int fd = ::open(QFile::encodeName(fileName(directory)).constData(),
                          O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0)
        return {};
    struct stat st{};
    QFile file;
    if (!file.open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
        ::close(fd);
        return {};
    }
    if (::fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_size > 4096)
        return {};
    const auto bytes = file.read(4096);
    if (file.error() != QFileDevice::NoError || bytes.size() != st.st_size || bytes.contains('\0'))
        return {};
    UserSettings settings;
    QByteArray group;
    bool seenPrecise = false, seenInterval = false;
    std::bitset<RecordKeys.size()> seenRecord;
    for (auto line : bytes.split('\n')) {
        if (line.endsWith('\r'))
            line.chop(1);
        if (line.startsWith('[')) {
            group = line;
        } else if (group == "[CPU]" && line.startsWith("PreciseClocks=")) {
            settings.precise = !seenPrecise && line == "PreciseClocks=true";
            seenPrecise = true;
        } else if (group == "[General]" && line.startsWith("DefaultUpdateIntervalMs=")) {
            settings.interval = UpdateInterval::TwoSeconds;
            if (!seenInterval) {
                for (const auto rate : UpdateRates) {
                    if (line == "DefaultUpdateIntervalMs=" + QByteArray::number(int(rate)))
                        settings.interval = rate;
                }
            }
            seenInterval = true;
        } else if (group == "[General]") {
            for (size_t i = 0; i < RecordKeys.size(); ++i) {
                const auto &[key, value] = RecordKeys[i];
                if (!line.startsWith(key))
                    continue;
                // Anything but a single plain "false" leaves the graph on.
                settings.record.*value = seenRecord[i] || QByteArrayView(line).sliced(key.size()) != "false";
                seenRecord.set(i);
            }
        }
    }
    return settings;
}

bool ClockSettings::write(const QString &directory, UserSettings settings)
{
    if (directory.isEmpty() || !QDir().mkpath(directory))
        return false;
    const auto path = fileName(directory);
    QTemporaryFile temp(path + u".XXXXXX"_s);
    QByteArray bytes = settings.precise ? "[CPU]\nPreciseClocks=true\n" : "[CPU]\nPreciseClocks=false\n";
    bytes += "[General]\nDefaultUpdateIntervalMs=" + QByteArray::number(int(settings.interval)) + '\n';
    for (const auto &[key, value] : RecordKeys)
        bytes.append(key).append(settings.record.*value ? "true\n" : "false\n");
    if (!temp.open() || temp.write(bytes) != bytes.size() || !temp.flush() || ::fsync(temp.handle()))
        return false;
    const auto source = QFile::encodeName(temp.fileName());
    temp.close();
    if (temp.error() != QFileDevice::NoError || ::rename(source.constData(), QFile::encodeName(path).constData()))
        return false;
    temp.setAutoRemove(false);
    return true;
}

void ClockSettings::save(UserSettings settings)
{
    if (!m_writer.joinable()) {
        try {
            m_writer = std::thread(&ClockSettings::run, this);
        } catch (const std::system_error &) {
            qWarning("Could not start the Preferences writer");
            if (saved)
                saved(false);
            return;
        }
    }
    {
        std::lock_guard lock(m_mutex);
        ++m_revision;
        m_pending = settings;
    }
    m_ready.notify_one();
}

void ClockSettings::run()
{
    std::unique_lock lock(m_mutex);
    for (;;) {
        m_ready.wait(lock, [this] { return m_quit || m_pending; });
        if (!m_pending)
            return;
        const auto revision = m_revision;
        const auto settings = *std::exchange(m_pending, std::nullopt);
        lock.unlock();
        const bool ok = write(m_directory, settings);
        if (!ok)
            qWarning("Could not save preferences");
        QMetaObject::invokeMethod(this, [this, revision, ok] {
            // Both revision changes and delivery happen on the GUI thread.
            if (revision == m_revision && saved)
                saved(ok);
        }, Qt::QueuedConnection);
        lock.lock();
    }
}

ClockSettings::~ClockSettings()
{
    if (m_writer.joinable()) {
        {
            std::lock_guard lock(m_mutex);
            m_quit = true;
        }
        m_ready.notify_one();
        m_writer.join();
    }
}
}
