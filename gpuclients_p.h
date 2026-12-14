// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "gpudata.h"

namespace About::Detail
{
// One per Intel device generation. The walk writes scratch storage only.
// Commit after the clock read, power and identity checks and cancellation.
class GpuClients
{
public:
    GpuClients(QByteArray proc, QByteArray address, bool xe);
    ~GpuClients();

    std::array<std::optional<dev_t>, 2> nodes;
    enum class VideoSource { Unknown, Present, Absent };
    VideoSource videoSource = VideoSource::Unknown;
    bool unsupported = false;
    int videoEngines = 0;
    std::optional<std::chrono::nanoseconds> intervalStart;

    void reset();
    GpuFailure scan(GpuFiles &io, std::stop_token stop, const std::function<bool()> &beforeRead);
    void commit(GpuSnapshot &out);

private:
    struct Data;
    std::unique_ptr<Data> d;
};
}
