// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "appcontrol.h"
#include "data/detached_p.h"

#include <QFutureWatcher>
#include <QTimer>

#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

namespace About
{
// The steps of actions that look at processes. Even the program of a process or
// its command can be on a drive that doesn't answer (#690), so each step runs on
// a detached thread, and the window waits ten seconds at most. A step that comes
// back later has no result, and its guard lets no signal through.
class ActionJobs
{
public:
    static constexpr int Most = 8; // With those that are still stuck (#757).

    // How many steps one target may have at the same time. Two, if a new action takes
    // over from one that it has just cancelled and that can be in its last moments.
    explicit ActionJobs(int perTarget = 1);

    // Begins the step of the guard. "done" is called later on the thread of "owner",
    // without a result if there is no place or no thread, or if it took too long.
    // Deleting the object that this returns, or the owner, means that nobody wants
    // the result any more. The guard has to be cancelled as well then.
    template<class Work, class Done>
    QObject *start(QObject *owner, const QString &target, std::shared_ptr<SignalGuard> guard, Work work, Done done)
    {
        using Result = std::invoke_result_t<Work &>;
        guard->beginStep();
        auto *watcher = new QFutureWatcher<Result>(owner);
        const auto finish = [watcher, done = std::move(done), over = std::make_shared<bool>(false)](std::optional<Result> result) {
            if (std::exchange(*over, true))
                return;
            watcher->deleteLater();
            done(std::move(result));
        };
        auto place = take(target, guard->until());
        if (!place) {
            QTimer::singleShot(0, watcher, [finish] { finish(std::nullopt); });
            return watcher;
        }
        QObject::connect(watcher, &QFutureWatcherBase::finished, watcher, [watcher, guard, finish] {
            // Too late is too late, also if this thread was busy meanwhile.
            const bool counts = watcher->future().isResultReadyAt(0) && !guard->late();
            if (!counts)
                guard->cancel();
            finish(counts ? std::optional<Result>(watcher->future().takeResult()) : std::nullopt);
        });
        QTimer::singleShot(Limits::values.whole, Qt::PreciseTimer, watcher, [guard, finish] {
            guard->cancel();
            finish(std::nullopt);
        });
        watcher->setFuture(Detached::run("ptm-action", [place = std::move(place), guard, work = std::move(work)]() mutable {
            const Limits::Step step({guard->until(), guard->stop()});
            auto result = work();
            place.reset(); // Before anyone hears of the result and begins the next step.
            return result;
        }));
        return watcher;
    }

private:
    struct Places;
    // Nothing if all are taken, or if this target has its steps or one that is late. Free
    // again when the work is over, not when nobody waits for it any more.
    std::shared_ptr<void> take(const QString &target, Limits::Time until);
    const std::shared_ptr<Places> m_places;
    const int m_perTarget;
};
}
