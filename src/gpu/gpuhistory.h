// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "gpudata.h"
#include "ui/historyring.h"

#include <bitset>
#include <vector>

class AboutWindowTest;

namespace About
{
struct GpuPoint {
    qint64 timeMs;
    qint64 cadenceMs;
    bool breakBefore;
    std::array<std::optional<quint64>, 3> values; // usage %, video %, VRAM bytes
    std::bitset<3> breaks;
};

using GpuHistory = HistoryRing<GpuPoint>;

// Lives in the window, independent of the lazily constructed page.
class GpuStore
{
public:
    struct Change {
        bool reset = false;
        bool captions = false;
        bool display = false;
    };
    void prepareCards(const QList<GpuInfo> &cards);
    int selected() const { return m_selected; }
    struct Choice {
        IntelSource source = IntelSource::Default;
        bool missing = false, failed = false;
    };
    int count() const { return int(m_cards.size()); }
    const GpuInfo *intelCard(int index) const;
    Choice choice(int index) const { return intelCard(index) ? m_cards[index].choice : Choice{}; }
    void choose(int index, IntelSource source, bool failed = false);
    bool applyChoice(int index);
    bool canRecord(int index) const;
    bool canRecordAny() const;
    void stop(int index);
    void resume(int index, qint64 now);
    void noteInterval(int ms);
    Change apply(const GpuSnapshot &sample, int cadenceMs, bool historyOnly = false, bool due = true);
    const GpuHistory &history(int index) const { return m_cards.at(index).history; }

private:
    friend class GpuPage;
    friend class ::AboutWindowTest;
    enum Field { Usage, Video, Memory, Power, Temperature, Clock, Status, Hotspot, MemoryTemp,
                 MemoryClock, Shared, Fan, Driver, Count };
    struct Card {
        void initialize(const GpuInfo &gpu);
        GpuInfo info;
        Choice choice;
        GpuSnapshot sample;
        GpuHistory history;
        std::bitset<Count> absent;
        std::optional<quint64> generation;
        quint64 total = 0;
        qint64 end = 0;
        qint64 lastReading = 0;
        qint64 cadenceMs = 0; // Longest effective interval since lastReading.
        bool intel = false, hideMemory = false, pending = true, sampled = false;
        bool displayedHelperFailure = false; // Retained with the sample while paused.
    };
    std::vector<Card> m_cards;
    int m_selected = -1;
};
}
