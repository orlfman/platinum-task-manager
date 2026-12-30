// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "detached_p.h"

#include <mutex>
#include <pthread.h>
#include <thread>
#include <vector>

namespace About::Detached
{
namespace
{
struct Threads {
    std::mutex mutex;
    std::vector<pthread_t> all;

    // Takes out those that have ended. Only the system knows that for sure: Qt
    // and other libraries clean up after everything that we could count (#737).
    bool none()
    {
        std::erase_if(all, [](pthread_t thread) { return ::pthread_tryjoin_np(thread, nullptr) == 0; });
        return all.empty();
    }
};
// Never destroyed, because a thread can outlive main().
Threads &threads()
{
    static auto &instance = *new Threads;
    return instance;
}

struct Job {
    const char *name;
    std::function<void()> work;
};

void *enter(void *argument)
{
    const std::unique_ptr<Job> job(static_cast<Job *>(argument));
    ::pthread_setname_np(::pthread_self(), job->name);
    job->work();
    return nullptr;
}
}

bool start(const char *name, std::function<void()> work)
{
    auto job = std::make_unique<Job>(name, std::move(work));
    const std::scoped_lock lock(threads().mutex);
    threads().none(); // Or those that have ended would stay in memory.
    pthread_t thread;
    if (::pthread_create(&thread, nullptr, enter, job.get()) != 0)
        return false;
    job.release();
    threads().all.push_back(thread);
    return true;
}

bool finished(std::chrono::milliseconds limit)
{
    const auto until = std::chrono::steady_clock::now() + limit;
    for (;;) {
        {
            const std::scoped_lock lock(threads().mutex);
            if (threads().none())
                return true;
        }
        if (std::chrono::steady_clock::now() >= until)
            return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}
}
