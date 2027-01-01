// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "limits_p.h"

#include <QtTypes>

#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <vector>

namespace About
{
// One thread for reads that can wait forever for a drive. Requests are done one
// after another. Nobody waits for one without a limit, and the reader itself
// knows when it's stuck: two seconds without progress, or ten in all.
//
// From then on nothing is answered. When the waiting read has come back, the
// next update of a page starts a check, which reads everything anew. Only after
// that do requests go through again. See docs/plans/PLAN-NETWORK-DRIVES.md, 3.1 to 3.3.
class StallReader
{
    struct State;
    struct Request;

public:
    using Wait = Limits::Wait;

    // What a request knows while it's done.
    class Task
    {
    public:
        const std::stop_token stop;
        // Runs it unless the caller has given up. The caller can't do that meanwhile,
        // so it must be something that never waits.
        bool whileWanted(const std::function<void()> &work) const;

    private:
        friend class StallReader;
        Task(std::stop_token stop, Request *request) : stop(std::move(stop)), m_request(request) {}
        Request *m_request;
    };
    using Work = std::function<void(const Task &)>;
    // The parts of the check, each with limits of its own.
    using Check = std::vector<Work>;

    explicit StallReader(const char *name); // 15 letters at most.
    ~StallReader() { close(); }
    StallReader(const StallReader &) = delete;
    StallReader &operator=(const StallReader &) = delete;

    // Everything that the work uses has to belong to it, because it can go on after
    // the caller has left. True: it's done, and its result counts.
    bool run(const Wait &wait, Work work, Check check);
    // The same with a result.
    template<class Result, class Ask> std::optional<Result> ask(const Wait &wait, Ask ask, Check check)
    {
        auto result = std::make_shared<std::optional<Result>>();
        if (!run(wait, [result, ask = std::move(ask)](const Task &task) { *result = ask(task); }, std::move(check)))
            return std::nullopt;
        return std::move(*result);
    }

    // Whoever waits gets no answer, and nothing more is begun. Never waits.
    void close();

    // Neither of these waits. A stall is noticed here, too.
    bool available();
    quint64 stalls(); // Each counts once.
    // With both of them, while no new stall can be noted. Must not wait either.
    void hold(const std::function<void(bool available, quint64 stalls)> &work);

    // Only for tests: one that moves the clock says so, and one that has to know what
    // the thread is doing asks. Not busy means that it reads nothing any more.
    void clockMoved();
    struct Now {
        bool busy;
        int queued;
    };
    Now now();

private:
    static void work(const std::shared_ptr<State> &state);
    std::shared_ptr<State> m_state;
};
}
