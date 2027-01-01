// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

// Loaded into the real program by closing-test.sh. Closes its window, with a
// folder that doesn't answer if there is one, and says how main() ended.

#include "hang.h"

#include <QAction>
#include <QApplication>
#include <QShortcut>
#include <QTimer>
#include <QWidget>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <dlfcn.h>
#include <thread>

namespace
{
Hang *hang = nullptr; // Never destroyed. It would wait.
std::atomic<bool> half = false;

void say(const char *text);
}

// A menu folder, which the app list reads with these.
extern "C" int stat(const char *path, struct stat *info) noexcept
{
    Hang::visit(path);
    return int(::syscall(SYS_newfstatat, AT_FDCWD, path, info, 0));
}
extern "C" DIR *opendir(const char *path)
{
    Hang::visit(path);
    static const auto next = reinterpret_cast<DIR *(*)(const char *)>(::dlsym(RTLD_NEXT, "opendir"));
    return next(path);
}

// The drive stops answering in the middle of a picture.
extern "C" ssize_t write(int file, const void *data, size_t size)
{
    const auto result = ::syscall(SYS_write, file, data, size);
    if (qEnvironmentVariableIsSet("PTM_CLOSE_HALF") && size >= 8 && !std::memcmp(data, "\x89PNG", 4)) {
        half = true;
        ::pause();
    }
    return result;
}

namespace
{
void say(const char *text)
{
    std::fputs(text, stdout);
    std::fflush(stdout);
}

template<class Ready, class Then> void when(Ready ready, Then then)
{
    if (ready())
        then();
    else
        QTimer::singleShot(5, qApp, [=] { when(ready, then); });
}

void close(QWidget *window)
{
    if (const int ms = qEnvironmentVariableIntValue("PTM_CLOSE_RELEASE")) {
        // The drive comes back that much later.
        std::thread([ms] {
            std::this_thread::sleep_for(std::chrono::milliseconds(ms));
            hang->release();
        }).detach();
    }
    say("closing\n");
    window->close();
}

void begin()
{
    QWidget *window = nullptr;
    for (auto *widget : QApplication::topLevelWidgets()) {
        if (widget->isVisible())
            window = widget;
    }
    if (!window) {
        QTimer::singleShot(5, qApp, begin);
        return;
    }
    if (qEnvironmentVariableIsSet("PTM_CLOSE_SCREENSHOT")) {
        for (auto *shortcut : window->findChildren<QShortcut *>()) {
            if (shortcut->key() == QKeySequence(Qt::Key_F10))
                Q_EMIT shortcut->activated();
        }
        for (auto *action : window->findChildren<QAction *>()) {
            if (action->text() == QLatin1String("Take Screenshot"))
                action->trigger();
        }
    }
    if (qEnvironmentVariableIsSet("PTM_CLOSE_HALF"))
        when([] { return half.load(); }, [window] { close(window); });
    else if (hang)
        when([] { return hang->waiting() == 1; }, [window] {
            // Or only when the page has said that it can't be updated.
            QTimer::singleShot(qEnvironmentVariableIntValue("PTM_CLOSE_LATER") * 2500, qApp, [window] { close(window); });
        });
    else
        QTimer::singleShot(300, qApp, [window] { close(window); });
}

void start()
{
    static bool first = true;
    if (std::exchange(first, false)) {
        // Before Qt's own static objects, so it runs after them.
        if (const auto folder = qEnvironmentVariable("PTM_CLOSE_HANG"); !folder.isEmpty())
            hang = new Hang(folder);
    }
    // The first QCoreApplication only looks for another instance and never runs a loop.
    QTimer::singleShot(0, QCoreApplication::instance(), begin);
}
Q_COREAPP_STARTUP_FUNCTION(start)

const bool registered = std::atexit([] { say("torn down\n"); }) == 0;
}
