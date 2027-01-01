// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <atomic>
#include <stop_token>
#include <utility>

// What a StallReader hears from the code that reads for it. Any other thread
// has nobody to tell, and nothing happens then.
namespace About::Progress
{
struct Listener {
    virtual void made() = 0;
    virtual bool abandoned() const = 0;

protected:
    ~Listener() = default;
};
inline thread_local Listener *listener = nullptr;

// Something is dealt with that could have waited for a drive.
inline void made()
{
    if (listener)
        listener->made();
}

// Nobody wants the result any more, and it's already known not to count. So the
// next read isn't begun. Everything is read anew after this.
inline bool abandoned()
{
    return listener && listener->abandoned();
}

// The question of an action. It reads everything for itself, so once the action is
// over nobody has any use for the rest, and its next read could be one that gets
// stuck (#776). An update of a page isn't this: what it reads late is there for the
// next one, or a slow drive would never get done.
class Question
{
public:
    explicit Question(std::stop_token stop) : m_stop(std::move(stop)), m_before(std::exchange(current(), &m_stop)) {}
    ~Question() { current() = m_before; }
    Question(const Question &) = delete;
    Question &operator=(const Question &) = delete;
    static bool over() { return current() && current()->stop_requested(); }

private:
    static const std::stop_token *&current()
    {
        thread_local const std::stop_token *stop = nullptr;
        return stop;
    }
    const std::stop_token m_stop;
    const std::stop_token *const m_before;
};

// Whether to begin no other read, for either reason.
inline bool over()
{
    return abandoned() || Question::over();
}

// Tests wait in here, in place of the read that comes next. They know it by its path.
inline std::atomic<void (*)(const char *what, const char *path)> beforeRead = nullptr;
inline void about(const char *what, const char *path)
{
    if (const auto wait = beforeRead.load(std::memory_order_acquire))
        wait(what, path);
}
}
