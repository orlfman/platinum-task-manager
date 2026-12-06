// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "memdata.h"
#include "mempage.h"

#include <QAction>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <cmath>

namespace About::Mockup
{
constexpr qint64 MemoryEndMs = 120000;
constexpr quint64 MemoryTotalKib = 65065664;

inline MemoryPageSnapshot memorySnapshot()
{
    MemoryPageSnapshot snapshot;
    snapshot.meminfo.summary.total = MemoryTotalKib;
    snapshot.installedKib = 64 * 1048576ULL;
    snapshot.moduleType = QStringLiteral("DDR5");
    return snapshot;
}

inline MemoryHistory memoryHistory(int cadence)
{
    MemoryHistory history;
    const int spacing = cadence == 500 ? 499 : cadence; // Dense ring with sub-ms cadence jitter.
    for (qint64 time = 0; time <= MemoryEndMs; time += spacing) {
        const auto phase = time / 1000.;
        const double fraction = 0.13 + 0.023 * std::sin(phase / 8) + (phase > 36 ? 0.09 : 0)
            - (phase > 81 ? 0.06 : 0) + 0.008 * std::cos(phase);
        history.append({time, quint64(MemoryTotalKib * fraction), false, cadence});
    }
    return history;
}

inline std::optional<SystemPaths> memoryFixturePaths(const QTemporaryDir &fixture)
{
    if (!fixture.isValid())
        return std::nullopt;
    const auto write = [&fixture](const QString &name, QByteArrayView text) {
        QFile file(fixture.filePath(name));
        return QDir().mkpath(QFileInfo(file).absolutePath()) && file.open(QIODevice::WriteOnly)
            && file.write(text.data(), text.size()) == text.size();
    };
    if (!write(QStringLiteral("etc/os-release"), "PRETTY_NAME=CachyOS\n")
        || !write(QStringLiteral("proc/sys/kernel/osrelease"), "7.3.7-cachyos\n")
        || !write(QStringLiteral("sys/devices/system/cpu/online"), "0-23\n"))
        return std::nullopt;
    SystemPaths paths;
    paths.root = fixture.path();
    return paths;
}

inline MemoryPage *openMemory(QWidget &window)
{
    for (auto *action : window.actions()) {
        if (action->shortcut() == QKeySequence("Ctrl+3")) {
            action->trigger();
            break;
        }
    }
    return window.findChild<MemoryPage *>();
}
}
