// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QDBusConnection>
#include <QImage>

#include <chrono>
#include <functional>
#include <memory>

class QWidget;

namespace About::Screenshot
{
struct Source {
    QDBusConnection bus;
    QString captureService = QStringLiteral("org.kde.KWin.ScreenShot2");
    QString capturePath = QStringLiteral("/org/kde/KWin/ScreenShot2");
    QString windowService = QStringLiteral("org.kde.KWin");
    QString windowPath = QStringLiteral("/KWin");
    int pid = 0;
    QString desktopId = QStringLiteral("io.github.orlfman.PlatinumTaskManager");
    std::chrono::steady_clock::time_point (*now)() = std::chrono::steady_clock::now;
    int captureTimeoutMs = 3000;
    int identityTimeoutMs = 1000;
    int readTimeoutMs = 3000;
};

// Destroying the returned handle cancels the capture and its completion.
std::unique_ptr<QObject> capture(QWidget &window, QImage fallback, const Source *testSource,
                                 std::function<void(QImage)> save);
}
