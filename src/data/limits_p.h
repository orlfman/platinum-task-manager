// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <atomic>
#include <chrono>
#include <optional>
#include <stop_token>
#include <utility>

// How long anything waits for a drive that may not answer (#654). One place, so
// that the readers, the actions and the window agree about the time.
namespace About::Limits
{
using Time = std::chrono::steady_clock::time_point; // Stands still in suspend.
using std::chrono::milliseconds;

struct Values {
    milliseconds idle{2000}; // A request without any progress.
    milliseconds whole{10000}; // A request, an update of a page, or a step of an action.
    milliseconds pause{30000}; // Until the next check of a drive that stalls again.
    milliseconds names{5000}; // For the names on Processes, within the whole.
    milliseconds warning{5000}; // For the warning before a process is ended, within the whole.
};
// Only tests change these two, and only while nothing is read.
inline Values values;
inline std::atomic<std::chrono::nanoseconds::rep> ahead = 0;

inline Time now()
{
    return std::chrono::steady_clock::now() + std::chrono::nanoseconds(ahead.load(std::memory_order_relaxed));
}

// How long the caller waits, and what ends that early.
struct Wait {
    Time until;
    std::stop_token stop{};
    // An update of a page. Only that starts the check after a stall, and the
    // check ends with the page.
    std::optional<std::stop_token> page{};
};

// The step of an action that this thread is doing. Its questions to a reader
// end with it.
class Step
{
public:
    explicit Step(Wait wait) : m_before(std::exchange(current(), &m_wait)), m_wait(std::move(wait)) {}
    ~Step() { current() = m_before; }
    Step(const Step &) = delete;
    Step &operator=(const Step &) = delete;
    static Wait wait() { return current() ? *current() : Wait{now() + values.whole}; }

private:
    static const Wait *&current()
    {
        thread_local const Wait *wait = nullptr;
        return wait;
    }
    const Wait *m_before;
    const Wait m_wait;
};
}
