// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QByteArrayList>
#include <QFile>

#include <condition_variable>
#include <cstdarg>
#include <fcntl.h>
#include <mutex>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

// A folder that doesn't answer, like a network drive whose server is gone.
// Every open(), statx() and mkdir() below it waits until it's released, those
// of Qt's libraries too, because the program's own functions go first.
// The main thread never waits, or the test would. It's written down instead.
// Include it in one file of a test program.
class Hang
{
public:
    explicit Hang(const QString &folder)
    {
        const std::scoped_lock lock(state().mutex);
        state().folder = QFile::encodeName(folder);
        state().onMain.clear();
        state().visits = 0;
        state().dead = true;
    }
    ~Hang()
    {
        release();
        std::unique_lock lock(state().mutex);
        state().changed.wait(lock, [] { return state().waiting == 0; });
        state().folder.clear();
    }
    void release()
    {
        const std::scoped_lock lock(state().mutex);
        state().dead = false;
        state().changed.notify_all();
    }
    int waiting() const
    {
        const std::scoped_lock lock(state().mutex);
        return state().waiting;
    }
    // All of them so far, on any other thread.
    int visits() const
    {
        const std::scoped_lock lock(state().mutex);
        return state().visits;
    }
    // Also after the release.
    QByteArrayList onMain() const
    {
        const std::scoped_lock lock(state().mutex);
        return state().onMain;
    }

    static void visit(const char *path)
    {
        auto &all = state();
        std::unique_lock lock(all.mutex);
        if (all.folder.isEmpty() || !path || !QByteArrayView(path).startsWith(all.folder))
            return;
        if (::gettid() == ::getpid()) {
            all.onMain << path;
            return;
        }
        ++all.visits;
        ++all.waiting;
        all.changed.wait(lock, [&] { return !all.dead; });
        --all.waiting;
        all.changed.notify_all();
    }

private:
    struct State {
        std::mutex mutex;
        std::condition_variable changed;
        QByteArray folder;
        QByteArrayList onMain;
        bool dead = false;
        int waiting = 0, visits = 0;
    };
    static State &state()
    {
        static auto &instance = *new State;
        return instance;
    }
};

extern "C" int open(const char *path, int flags, ...)
{
    va_list rest;
    va_start(rest, flags);
    const mode_t mode = (flags & O_CREAT) || (flags & O_TMPFILE) == O_TMPFILE ? va_arg(rest, mode_t) : 0;
    va_end(rest);
    Hang::visit(path);
    return int(::syscall(SYS_openat, AT_FDCWD, path, flags, mode));
}
extern "C" int open64(const char *path, int flags, ...) __attribute__((alias("open")));
extern "C" int mkdir(const char *path, mode_t mode) noexcept
{
    Hang::visit(path);
    return int(::syscall(SYS_mkdirat, AT_FDCWD, path, mode));
}
extern "C" int statx(int folder, const char *path, int flags, unsigned mask, struct statx *info) noexcept
{
    Hang::visit(path);
    return int(::syscall(SYS_statx, folder, path, flags, mask, info));
}
