// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <atomic>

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
// next read isn't begun. An ordinary stop is not this: a list that is half read
// would look like one with an error.
inline bool abandoned()
{
    return listener && listener->abandoned();
}

// Tests wait in here, in place of the read that comes next. They know it by its path.
inline std::atomic<void (*)(const char *what, const char *path)> beforeRead = nullptr;
inline void about(const char *what, const char *path)
{
    if (const auto wait = beforeRead.load(std::memory_order_acquire))
        wait(what, path);
}
}
