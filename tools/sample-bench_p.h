// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "allocation-counter_p.h"

#include <algorithm>
#include <chrono>
#include <time.h>
#include <vector>

namespace
{
double cpuMicros()
{
    timespec now{};
    ::clock_gettime(CLOCK_THREAD_CPUTIME_ID, &now);
    return double(now.tv_sec) * 1e6 + double(now.tv_nsec) / 1000;
}

double wallMicros()
{
    return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

double median(std::vector<double> &values)
{
    std::ranges::sort(values);
    const auto mid = values.size() / 2;
    return (values[(values.size() - 1) / 2] + values[mid]) / 2;
}

}
