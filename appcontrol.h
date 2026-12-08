// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "systemdata.h"

#include <functional>
#include <memory>

namespace About
{
inline constexpr QLatin1StringView TaskManagerId("io.github.orlfman.PlatinumTaskManager");

struct GraphicalDisplays {
    QByteArray wayland;
    QByteArray x11;
    bool valid = true;
};

struct EndTaskSource {
    QString procRoot;
    uint uid = 0;
    std::function<int()> graphicalSessions;
    std::function<int(int pid)> openPidfd;
    std::function<int(int fd, int signal)> sendSignal;
    // Scoped PIDs can change rows without leaving a shared unit.
    std::function<QSet<QString>(const QString &id, const QHash<QString, QString> &scopes)> attributedPids;
};

struct EndTargets;

struct EndSkips {
    int identity = 0;
    int session = 0;
    int total() const { return identity + session; }
};

struct EndResult {
    int ended = 0;
    int failed = 0;
    EndSkips skipped;
};

GraphicalDisplays graphicalDisplays(const QByteArray &environment);
GraphicalDisplays currentGraphicalDisplays();
int graphicalSessionCount(const QString &logindRoot, uint uid);
EndTaskSource systemEndTaskSource(const SystemPaths &paths, std::shared_ptr<MemoryCollector> collector = {});

std::shared_ptr<const EndTargets> prepareEndTask(const AppMemory &app, const GraphicalDisplays &displays,
                                                const EndTaskSource &source);
int endTargetCount(const EndTargets &targets);
EndSkips endTargetSkips(const EndTargets &targets);
EndResult endTask(const EndTargets &targets);
}
