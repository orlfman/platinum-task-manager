// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "aboutwindow.h"
#include "data/detached_p.h"
#include "processes/appcontrol.h"

#include <KWindowSystem>

#include <QApplication>
#include <QCryptographicHash>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QWindow>

#include <chrono>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace
{
const auto Service = u"io.github.orlfman.PlatinumTaskManager"_s;
const auto ObjectPath = u"/io/github/orlfman/PlatinumTaskManager"_s;

class Activation : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.orlfman.PlatinumTaskManager")

public:
    using QObject::QObject;

Q_SIGNALS:
    void requested(const QString &token);

public Q_SLOTS:
    void Activate(const QString &token) { Q_EMIT requested(token); }
};

QString serviceName()
{
    // A systemd user bus can be shared between graphical sessions.
    auto session = qgetenv("WAYLAND_DISPLAY");
    if (!session.isEmpty()) {
        if (!session.startsWith('/')) {
            session = qgetenv("XDG_RUNTIME_DIR") + '/' + session;
        }
    } else {
        session = qgetenv("DISPLAY");
        if (session.isEmpty()) {
            session = qgetenv("XDG_SESSION_ID");
        }
    }
    const auto hash = QCryptographicHash::hash(session, QCryptographicHash::Sha256).toHex().left(16);
    return Service + u".session_"_s + QString::fromLatin1(hash);
}

QDBusMessage activate(const QDBusConnection &bus, const QString &service, const QString &token)
{
    auto request = QDBusMessage::createMethodCall(service, ObjectPath, Service, u"Activate"_s);
    request << token;
    return bus.call(request, QDBus::Block, 500);
}

bool forwardExisting(char *program, const QString &service, const QString &token)
{
    int argc = 1;
    char *argv[] = {program, nullptr};
    QCoreApplication core(argc, argv);
    const auto connectionName = u"platinum-task-manager-startup"_s;
    const auto bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, connectionName);
    const auto reply = bus.isConnected() ? bus.interface()->isServiceRegistered(service) : QDBusReply<bool>();
    const bool delivered = reply.isValid() && reply.value()
        && activate(bus, service, token).type() == QDBusMessage::ReplyMessage;
    QDBusConnection::disconnectFromBus(connectionName);
    return delivered;
}
}

int main(int argc, char *argv[])
{
    const auto activationToken = qEnvironmentVariable("XDG_ACTIVATION_TOKEN");
    const auto service = serviceName();
    char fallbackProgram[] = "platinum-task-manager";
    char *program = (argc > 0 && argv && argv[0]) ? argv[0] : fallbackProgram;
    if (forwardExisting(program, service, activationToken)) {
        return 0;
    }
    QApplication app(argc, argv);
    QApplication::setApplicationName(u"platinum-task-manager"_s);
    QApplication::setApplicationDisplayName(QObject::tr("Platinum Task Manager"));
    QApplication::setDesktopFileName(u"io.github.orlfman.PlatinumTaskManager"_s);

    Activation activation;
    auto bus = QDBusConnection::sessionBus();
    if (bus.isConnected() && bus.registerObject(ObjectPath, &activation, QDBusConnection::ExportAllSlots)
        && !bus.registerService(service)) {
        const auto reply = activate(bus, service, activationToken);
        if (reply.type() == QDBusMessage::ReplyMessage) {
            return 0;
        }
        // The first process can exit while a second launch is on its way.
        if (!bus.registerService(service)) {
            qWarning("Could not activate Platinum Task Manager: %s", qPrintable(reply.errorMessage()));
            return 1;
        }
    }

    QObject::connect(&app, &QCoreApplication::aboutToQuit, &activation, [&] {
        // Before anything that can take long, so that Platinum can be started again.
        if (bus.isConnected()) {
            bus.unregisterService(service);
            bus.unregisterObject(ObjectPath);
        }
    });
    int status = 0;
    {
        auto paths = About::systemPaths();
        paths.waylandSocket = About::currentGraphicalDisplays().wayland;
        About::AboutWindow window(std::move(paths));
        QObject::connect(&activation, &Activation::requested, &window, [&](const QString &token) {
            if (window.isMinimized()) {
                window.setWindowState(window.windowState() & ~Qt::WindowMinimized);
            }
            window.show();
            if (!KWindowSystem::isPlatformWayland()) {
                window.raise();
                window.activateWindow();
            } else if (!token.isEmpty()) {
                if (auto *handle = window.windowHandle()) {
                    KWindowSystem::setCurrentXdgActivationToken(token);
                    KWindowSystem::activateWindow(handle);
                }
            }
        });
        window.show();
        status = app.exec();
    }
    // The window has told its threads to end. One that's still busy may be
    // stuck on a drive that doesn't answer, and nothing may be torn down under it.
    if (!About::Detached::finished(std::chrono::milliseconds(100))) {
        ::_exit(status);
    }
    return status;
}

#include "main.moc"
