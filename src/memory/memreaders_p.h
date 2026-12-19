// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "memdata.h"
#include "data/samplefile_p.h"

#include <algorithm>
#include <span>

namespace About
{
namespace Detail
{
inline QByteArrayView takeLine(QByteArrayView &text)
{
    const auto end = text.indexOf('\n');
    const auto line = end < 0 ? text : text.first(end);
    text = end < 0 ? QByteArrayView() : text.sliced(end + 1);
    return line;
}

inline QByteArrayView takeWord(QByteArrayView &line)
{
    line = line.trimmed();
    if (line.isEmpty()) {
        return {};
    }
    const auto *end = std::find_if(line.begin(), line.end(), [](char c) { return c == ' ' || c == '\t'; });
    const auto word = line.first(end - line.begin());
    line = line.sliced(word.size());
    return word;
}

MeminfoSummary parseMeminfoSummary(QByteArrayView bytes);
}

// Keep these files and the short parse in the Applications translation unit.
// The app first links the full collector when it gains the Memory page.
struct MemoryReaders::Files {
    explicit Files(const SystemPaths &paths);

    QByteArrayView readMeminfo(std::span<char> buffer);
    void readSwaps(std::optional<SwapDevices> &snapshot);

    SystemPaths root;
    Detail::SampleFile meminfo, swaps;
    QByteArray meminfoOverflow, swapsOverflow, lastSwaps;
    SwapDevices swapDevices;
    quint64 swapRevision = 0; // Validity and device list changes drive zram rediscovery.
    bool swapsValid = false;
};
}
