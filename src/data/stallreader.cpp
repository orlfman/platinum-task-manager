// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "stallreader_p.h"

#include "detached_p.h"
#include "progress_p.h"

#include <algorithm>
#include <condition_variable>
#include <deque>

namespace About
{
using Limits::Time;

struct StallReader::Request {
    Work work;
    Check check;
    std::stop_source stop;
    Time until; // The caller takes no answer after that.
    std::stop_token caller;
    bool done = false;
    bool refused = false; // It was waiting for its turn when another one stalled.
    // Held while something runs that must not outlast the caller.
    std::mutex wanted;
    bool givenUp = false;
};

struct StallReader::State final : Progress::Listener {
    enum class Phase {
        Open,
        Stalled, // The thread is still in the read that waits.
        Waiting, // It has come back. An update of a page may start the check.
        Checking,
    };

    explicit State(const char *name) : name(name) {}

    const char *const name;
    std::mutex mutex;
    std::condition_variable begin;
    std::condition_variable_any answer;
    std::deque<std::shared_ptr<Request>> queue;
    bool started = false, closed = false;
    Phase phase = Phase::Open;
    quint64 stalls = 0;
    Time notBefore{}; // For the next check.
    std::optional<Time> openedAgain, stalledAt;
    Check check; // Of the request that stalled.
    std::stop_token checkPage;
    bool pageLeft = false; // Before the check stalled.
    std::stop_source reading; // Of the request or the part of the check that is done now.
    bool busy = false;
    quint64 clock = 0; // Counts how often a test has moved it.
    // The thread writes these without the mutex.
    std::atomic<Time> begun{}, last{};
    std::atomic<bool> dropped = false;

    void made() override
    {
        const auto now = Limits::now();
        if (overdue(now)) {
            const std::scoped_lock lock(mutex);
            look(now);
        }
        last.store(now, std::memory_order_relaxed);
    }
    bool abandoned() const override { return dropped.load(std::memory_order_relaxed); }

    bool overdue(Time now) const
    {
        return now - last.load(std::memory_order_relaxed) >= Limits::values.idle
            || now - begun.load(std::memory_order_relaxed) >= Limits::values.whole;
    }
    // Everything below with the mutex.
    void look(Time now)
    {
        // A check that nobody wants any more has no stall, however long its last
        // read takes. The next page starts a new one, without a pause (#763).
        if (!busy || phase == Phase::Stalled || (phase == Phase::Checking && pageLeft) || !overdue(now))
            return;
        stalledAt = last.load(std::memory_order_relaxed);
        phase = Phase::Stalled;
        ++stalls;
        dropped = true;
        reading.request_stop();
        // They would be done as if nothing had happened as soon as the read is back (#761).
        for (const auto &request : queue)
            request->refused = true;
        queue.clear();
        answer.notify_all();
    }
    void start(std::stop_source source)
    {
        reading = std::move(source);
        busy = true;
        dropped = false;
        begun = last = Limits::now();
    }
    // False: it has stalled, and has now come back.
    bool finish()
    {
        const auto now = Limits::now();
        look(now);
        busy = false;
        return phase != Phase::Stalled;
    }
    void pauseAfterStall(bool again)
    {
        again |= openedAgain && *stalledAt - *openedAgain < Limits::values.pause;
        notBefore = again ? Limits::now() + Limits::values.pause : Time{};
        phase = Phase::Waiting;
    }
    void giveUp(const std::shared_ptr<Request> &request)
    {
        std::erase(queue, request);
        {
            const std::scoped_lock wanted(request->wanted);
            request->givenUp = true;
        }
        request->stop.request_stop();
    }
};

bool StallReader::Task::whileWanted(const std::function<void()> &work) const
{
    if (!m_request)
        return false; // Nobody waits for a check.
    const std::scoped_lock lock(m_request->wanted);
    if (m_request->givenUp)
        return false;
    work();
    return true;
}

StallReader::StallReader(const char *name) : m_state(std::make_shared<State>(name)) {}

bool StallReader::run(const Wait &wait, Work work, Check check)
{
    auto &state = *m_state;
    std::unique_lock lock(state.mutex);
    const auto now = Limits::now();
    state.look(now);
    if (state.closed)
        return false;
    if (state.phase != State::Phase::Open) {
        if (state.phase == State::Phase::Waiting && wait.page && !wait.page->stop_requested() && now >= state.notBefore) {
            state.phase = State::Phase::Checking;
            state.checkPage = *wait.page;
            state.pageLeft = false;
            state.begin.notify_one();
        }
        return false;
    }
    if (wait.stop.stop_requested() || now >= wait.until)
        return false;
    // Without a thread it's tried again with the next request.
    if (!state.started && !(state.started = Detached::start(state.name, [state = m_state] { StallReader::work(state); })))
        return false;
    const auto request = std::make_shared<Request>();
    request->work = std::move(work);
    request->check = std::move(check);
    request->until = wait.until;
    request->caller = wait.stop;
    state.queue.push_back(request);
    state.begin.notify_one();

    const auto over = [&] { return request->done || request->refused || state.closed || state.phase != State::Phase::Open; };
    for (;;) {
        const auto now = Limits::now();
        state.look(now);
        if (request->done && now < wait.until)
            return true;
        if (over() || wait.stop.stop_requested() || now >= wait.until) {
            state.giveUp(request);
            return false;
        }
        // Also until the running one is overdue, whoever that belongs to. One that
        // begins meanwhile isn't overdue before that.
        auto until = std::min(wait.until, now + Limits::values.idle);
        if (state.busy)
            until = std::min({until, state.last.load() + Limits::values.idle, state.begun.load() + Limits::values.whole});
        state.answer.wait_for(lock, wait.stop, until - now, [&, clock = state.clock] { return over() || clock != state.clock; });
    }
}

void StallReader::work(const std::shared_ptr<State> &shared)
{
    auto &state = *shared;
    Progress::listener = &state;
    std::unique_lock lock(state.mutex);
    for (;;) {
        state.begin.wait(lock, [&] {
            return state.closed || state.phase == State::Phase::Checking
                || (state.phase == State::Phase::Open && !state.queue.empty());
        });
        if (state.closed)
            return;
        if (state.phase == State::Phase::Checking) {
            const auto page = state.checkPage;
            bool finished = true;
            for (const auto &part : state.check) {
                std::stop_source source;
                state.start(source);
                lock.unlock();
                {
                    const std::stop_callback left(page, [&] {
                        {
                            // Whichever came first counts, a stall or leaving.
                            const std::scoped_lock lock(state.mutex);
                            state.look(Limits::now());
                            state.pageLeft = true;
                        }
                        state.dropped = true;
                        source.request_stop();
                    });
                    if (!page.stop_requested())
                        part(Task(source.get_token(), nullptr));
                }
                lock.lock();
                finished = state.finish();
                if (!finished || state.closed || page.stop_requested())
                    break;
            }
            if (!finished) {
                state.pauseAfterStall(true);
            } else if (page.stop_requested()) {
                state.phase = State::Phase::Waiting; // The next page starts a new one.
            } else {
                state.phase = State::Phase::Open;
                state.openedAgain = Limits::now();
                state.check.clear();
            }
            continue;
        }
        const auto request = std::move(state.queue.front());
        state.queue.pop_front();
        // Its caller may not have noticed yet that it has waited too long. Begun
        // now it could still stall, for nobody (#768).
        if (Limits::now() >= request->until || request->caller.stop_requested()) {
            request->refused = true;
            state.answer.notify_all();
            continue;
        }
        state.start(request->stop);
        lock.unlock();
        request->work(Task(request->stop.get_token(), request.get()));
        lock.lock();
        if (state.finish()) {
            request->done = !request->givenUp && Limits::now() < request->until;
            state.answer.notify_all();
        } else {
            state.check = std::move(request->check);
            state.pauseAfterStall(false);
        }
    }
}

void StallReader::close()
{
    const std::scoped_lock lock(m_state->mutex);
    m_state->closed = true;
    m_state->dropped = true;
    m_state->reading.request_stop();
    m_state->begin.notify_all();
    m_state->answer.notify_all();
}

bool StallReader::available()
{
    bool result = false;
    hold([&](bool available, quint64) { result = available; });
    return result;
}

quint64 StallReader::stalls()
{
    quint64 result = 0;
    hold([&](bool, quint64 stalls) { result = stalls; });
    return result;
}

void StallReader::hold(const std::function<void(bool, quint64)> &work)
{
    const std::scoped_lock lock(m_state->mutex);
    m_state->look(Limits::now());
    work(m_state->phase == State::Phase::Open && !m_state->closed, m_state->stalls);
}

void StallReader::clockMoved()
{
    const std::scoped_lock lock(m_state->mutex);
    ++m_state->clock;
    m_state->answer.notify_all();
}

StallReader::Now StallReader::now()
{
    const std::scoped_lock lock(m_state->mutex);
    return {m_state->busy, int(m_state->queue.size())};
}
}
