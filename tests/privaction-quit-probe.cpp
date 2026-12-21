// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/aboutwindow.h"
#include "preferences/preferences.h"
#include "preferences/privaction.h"
#include "privlauncher_test.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QTabBar>
#include <QPushButton>
#include <QThread>
#include <QTimer>

#include <cstdio>
#include <fstream>
#include <string>
#include <sys/prctl.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace
{
bool enforceIsolation()
{
    if (::prctl(PR_SET_NO_NEW_PRIVS, 1L, 0L, 0L, 0L) != 0 || ::geteuid() == 0)
        return false;
    std::ifstream status("/proc/self/status");
    unsigned fields = 0;
    for (std::string line; std::getline(status, line);) {
        if (line.starts_with("CapEff:") || line.starts_with("CapPrm:") || line.starts_with("CapAmb:")) {
            if (line.substr(7).find_first_not_of("0\t ") != std::string::npos)
                return false;
            ++fields;
        }
    }
    return fields == 3;
}
}

class AboutWindowTest
{
public:
    static int run(QApplication &app, const QString &triggerMode, const QString &fakeMode,
                   const QString &root)
    {
        using namespace About;
        const QString fakePkexec = QCoreApplication::applicationDirPath() + u"/fake-pkexec"_s;
        if (!QFileInfo::exists(fakePkexec))
            return 8;
        const QString readyPath = root + u"/quit-probe.ready"_s;
        const QString waitPath = root + u"/quit-probe.wait"_s;
        const QString donePath = root + u"/quit-probe.done"_s;
        QFile::remove(readyPath);
        QFile::remove(waitPath);
        QFile::remove(donePath);

        qputenv("PTM_FAKE_PKEXEC_MODE", fakeMode.toUtf8());
        qputenv("PTM_FAKE_PKEXEC_READY", QFile::encodeName(readyPath));
        qputenv("PTM_FAKE_PKEXEC_WAIT", QFile::encodeName(waitPath));
        qputenv("PTM_FAKE_PKEXEC_DONE_FILE", QFile::encodeName(donePath));

        TestPriv::setConfig({
            PrivEnvironment{root, u"/usr/local/libexec/ptm-fixture-helper"_s,
                            u"/usr/bin/fixture-pkexec"_s, ::geteuid(), ::getegid()},
            fakePkexec, root + u"/fixture-helper"_s
        });

        auto waitUntil = [&](auto pred, int timeoutMs) {
            QElapsedTimer timer;
            timer.start();
            while (!pred() && timer.elapsed() < timeoutMs) {
                app.processEvents(QEventLoop::AllEvents);
                if (!pred())
                    QThread::msleep(5);
            }
            return pred();
        };

        SystemPaths paths;
        paths.root = root;
        AboutWindow window(paths);
        window.show();
        if (!waitUntil([&] { return !window.m_refreshActive; }, 5000))
            return 9;

        window.m_preferencesAction->trigger();
        if (!waitUntil([&] { return window.m_preferences && window.m_preferences->isVisible(); }, 5000))
            return 10;

        auto *dialog = window.m_preferences;
        dialog->findChild<QTabBar *>()->setCurrentIndex(1);
        auto *state = dialog->findChild<QLabel *>(u"powerPolicy"_s);
        auto *turnOff = dialog->findChild<QAbstractButton *>(u"powerAction"_s);
        if (!state || !turnOff || !window.m_privAction)
            return 10;

        bool notified = false;
        window.m_privAction->setNotifyHookForTest([&](const QString &text) {
            if (text == u"Finishing a system change…"_s)
                notified = true;
        });

        if (!waitUntil([&] { return state->text() == u"On"_s && turnOff->isEnabled(); }, 5000))
            return 11;

        turnOff->click();
        if (!waitUntil([&] { return QFileInfo::exists(readyPath); }, 5000) || !window.m_privAction->isRunning())
            return 12;

        if (triggerMode == u"quit"_s)
            window.quit();
        else
            window.close();

        if (window.isVisible() || dialog->isVisible() || window.recording()
            || !window.m_privAction->isRunning() || !notified)
            return 13;

        // Release fake-pkexec shortly after entering the real QApplication::exec() loop.
        QTimer::singleShot(30, &app, [&] {
            QFile f(waitPath);
            if (f.open(QIODevice::WriteOnly))
                f.write("go\n");
        });

        bool timedOut = false;
        QTimer watchdog;
        watchdog.setSingleShot(true);
        QObject::connect(&watchdog, &QTimer::timeout, &app, [&] {
            timedOut = true;
            app.exit(124);
        });
        watchdog.start(5000);

        const int rc = app.exec();
        watchdog.stop();
        if (timedOut || rc != 0)
            return 14;
        if (window.m_privAction->isRunning())
            return 15;
        if (!QFileInfo::exists(donePath))
            return 16;
        return 0;
    }
};

int main(int argc, char **argv)
{
    if (!enforceIsolation())
        return 2;
    QApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.size() < 4)
        return 3;
    return AboutWindowTest::run(app, args.at(1), args.at(2), args.at(3));
}
