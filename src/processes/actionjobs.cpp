// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "actionjobs.h"

#include <list>
#include <mutex>

namespace About
{
struct ActionJobs::Places {
    struct Place {
        QString target;
        Limits::Time until;
    };
    std::mutex mutex;
    std::list<Place> taken;
};

ActionJobs::ActionJobs(int perTarget) : m_places(std::make_shared<Places>()), m_perTarget(perTarget) {}

std::shared_ptr<void> ActionJobs::take(const QString &target, Limits::Time until)
{
    const std::scoped_lock lock(m_places->mutex);
    auto &taken = m_places->taken;
    if (taken.size() >= Most)
        return {};
    const auto now = Limits::now();
    int same = 0;
    for (const auto &place : taken) {
        if (place.target != target)
            continue;
        if (++same >= m_perTarget || now >= place.until)
            return {};
    }
    const auto place = taken.insert(taken.end(), {target, until});
    return {&*place, [places = m_places, place](void *) {
        const std::scoped_lock lock(places->mutex);
        places->taken.erase(place);
    }};
}
}
