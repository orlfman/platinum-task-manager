// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "data/limits_p.h"
#include "data/progress_p.h"

#include <QByteArray>
#include <QTest>

#include <condition_variable>
#include <mutex>
#include <unistd.h>

// Holds up one kind of read, like a drive that doesn't answer. The code itself
// says what it's about to do, so this also knows reads from an open file, of a
// folder's names or below another root (#755). A test waits for reached() before
// it goes on, so it never tries something else than it says.
class Barrier
{
public:
    // The read of anything with this in its path. "what" is look, follow, open,
    // read, list, memory, command or program. Empty is any of them.
    explicit Barrier(QByteArray what, QByteArray path = {}, int skip = 0)
    {
        const std::scoped_lock lock(state().mutex);
        state().what = std::move(what);
        state().path = std::move(path);
        state().skip = skip;
        state().closed = true;
        state().visits = 0;
        state().onMain = false;
        About::Progress::beforeRead = visit;
    }
    ~Barrier()
    {
        open();
        QVERIFY2(!state().onMain, "The GUI thread was about to wait for a drive.");
        std::unique_lock lock(state().mutex);
        state().changed.wait(lock, [] { return state().waiting == 0; });
        About::Progress::beforeRead = nullptr;
    }
    void open()
    {
        const std::scoped_lock lock(state().mutex);
        state().closed = false;
        state().changed.notify_all();
    }
    void close()
    {
        const std::scoped_lock lock(state().mutex);
        state().closed = true;
    }
    // Whether a thread is in it now.
    bool reached(int threads = 1) const
    {
        for (int i = 0; i < 2000; ++i) {
            if (waiting() >= threads)
                return true;
            QTest::qWait(2); // The window may have to begin it.
        }
        return false;
    }
    int waiting() const
    {
        const std::scoped_lock lock(state().mutex);
        return state().waiting;
    }
    // What the last one that had to wait is about to read, and where.
    QByteArray held() const
    {
        const std::scoped_lock lock(state().mutex);
        return state().held;
    }
    int visits() const // Open or not.
    {
        const std::scoped_lock lock(state().mutex);
        return state().visits;
    }

private:
    static void visit(const char *what, const char *path)
    {
        auto &all = state();
        std::unique_lock lock(all.mutex);
        if ((!all.what.isEmpty() && all.what != what) || !QByteArrayView(path).contains(all.path))
            return;
        if (::gettid() == ::getpid()) {
            all.onMain = true;
            return;
        }
        ++all.visits;
        if (all.skip-- > 0 || !all.closed)
            return;
        ++all.waiting;
        all.held = QByteArray(what) + ' ' + path;
        all.changed.notify_all();
        all.changed.wait(lock, [&] { return !all.closed; });
        --all.waiting;
        all.changed.notify_all();
    }

    struct State {
        std::mutex mutex;
        std::condition_variable changed;
        QByteArray what, path, held;
        int skip = 0, waiting = 0, visits = 0;
        bool closed = false, onMain = false;
    };
    static State &state()
    {
        static auto &instance = *new State;
        return instance;
    }
};

// Time for the readers and the steps of actions, without waiting for it.
inline void moveClock(std::chrono::milliseconds by)
{
    About::Limits::ahead += std::chrono::nanoseconds(by).count();
}
