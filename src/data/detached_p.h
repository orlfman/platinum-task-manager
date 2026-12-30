// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QFuture>
#include <QPromise>

#include <chrono>
#include <functional>
#include <memory>
#include <type_traits>
#include <utility>

// Threads for everything that can wait for a drive that no longer answers.
// Nobody waits for them, so one can still be stuck when the program ends. All
// of them start here and are known until the system says that they have ended,
// so that main() never tears anything down under one.
//
// The work has to own everything it uses, and end by itself or when it's told.
namespace About::Detached
{
// The name has 15 letters at most. False: no thread to be had.
bool start(const char *name, std::function<void()> work);

// The same with a result. The future is cancelled without a thread. A watcher
// that is gone by the time of the result never hears of it.
template<class Work> auto run(const char *name, Work work)
{
    using Result = std::invoke_result_t<Work &>;
    auto promise = std::make_shared<QPromise<Result>>();
    auto future = promise->future();
    promise->start();
    start(name, [promise = std::move(promise), work = std::move(work)]() mutable {
        promise->addResult(work());
        promise->finish();
    });
    return future;
}

// Waits until all have ended, but not longer than this. False: one is busy.
bool finished(std::chrono::milliseconds limit);
}
