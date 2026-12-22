// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gpuhistory.h"

namespace About
{
using V = GpuValueState;
using S = GpuState;

void GpuStore::Card::initialize(const GpuInfo &gpu)
{
    info = gpu;
    intel = info.driver == u"i915" || info.driver == u"xe";
    if (intel) {
        // Also applies before the first sample, e.g. switching while paused.
        choice.source = gpu.driver == u"i915" ? IntelSource::Whole : IntelSource::Apps;
        sample.source = choice.source;
        hideMemory = true;
        for (auto field : {Memory, Power, Temperature, Hotspot, MemoryTemp, MemoryClock, Fan})
            absent.set(field);
    }
}

void GpuStore::prepareCards(const QList<GpuInfo> &cards)
{
    m_cards.clear();
    m_cards.resize(cards.size());
    for (int i = 0; i < cards.size(); ++i)
        m_cards[i].initialize(cards[i]);
    m_selected = cards.isEmpty() ? -1 : 0;
}

const GpuInfo *GpuStore::intelCard(int index) const
{
    return index >= 0 && m_cards[index].intel ? &m_cards[index].info : nullptr;
}

void GpuStore::choose(int index, IntelSource source, bool failed)
{
    auto &choice = m_cards[index].choice;
    choice.source = source;
    choice.failed = failed;
}

bool GpuStore::applyChoice(int index)
{
    if (!intelCard(index))
        return false;
    auto &c = m_cards[index];
    if (c.sample.source == c.choice.source)
        return false;
    Card next;
    next.initialize(c.info);
    next.choice = c.choice;
    next.sample.source = c.choice.source;
    next.displayedHelperFailure = c.choice.failed;
    c = std::move(next);
    return true;
}

bool GpuStore::canRecord(int index) const
{
    if (index < 0)
        return false;
    const auto &c = m_cards[index];
    return c.info.driver == u"amdgpu"
        || (c.info.driver == u"i915" && c.choice.source == IntelSource::Whole);
}

bool GpuStore::canRecordAny() const
{
    for (int i = 0; i < count(); ++i) {
        if (canRecord(i))
            return true;
    }
    return false;
}

void GpuStore::stop(int index)
{
    if (index >= 0)
        m_cards[index].pending = true;
}

// A stopped graph ends at the present when it's shown again, or it would jump
// when its first reading arrives.
void GpuStore::resume(int index, qint64 now)
{
    if (index >= 0 && m_cards[index].pending)
        m_cards[index].end = std::max(m_cards[index].end, now);
}

void GpuStore::noteInterval(int ms)
{
    for (auto &card : m_cards)
        card.cadenceMs = std::max<qint64>(card.cadenceMs, ms);
}

GpuStore::Change GpuStore::apply(const GpuSnapshot &s, int cadence, bool historyOnly, bool due)
{
    Change change;
    const auto index = s.index;
    if (index < 0 || index >= count() || (!historyOnly && index != m_selected))
        return change;
    auto &c = m_cards[index];
    const bool displayedHelperFailure = c.choice.failed && s.source == IntelSource::Apps;
    const bool changed = c.intel && (c.sample.source != s.source || c.choice.missing != s.helperPath.isEmpty()
        || c.displayedHelperFailure != displayedHelperFailure);
    if (historyOnly && c.intel && s.helperPath.isEmpty()) {
        c.choice = {IntelSource::Apps, true, false};
        const bool reset = applyChoice(index);
        return {reset, reset, reset};
    }
    if ((c.generation && *c.generation != s.generation) || (c.sampled && c.sample.source != s.source)) {
        change.reset = true;
        Card next;
        next.initialize(c.info);
        next.choice = c.choice;
        next.sample.source = s.source;
        c = std::move(next);
    }
    c.generation = s.generation;
    if (historyOnly && (s.state == S::Unavailable || s.state == S::Gone)) {
        c.pending = true;
        return change; // No recording. Leave the end of the graph in place.
    }
    const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(s.time.boottime).count();
    // Quiet advances the clock but leaves the last point and any pending break intact.
    const auto spacing = std::max<qint64>(cadence, s.spacingMs);
    const auto allowed = std::max(c.cadenceMs, spacing);
    c.pending |= s.crossedSuspend || now < c.end || now - c.lastReading > 9 * allowed / 4;
    c.cadenceMs = due ? spacing : allowed;
    if (due)
        c.lastReading = now;
    c.end = now;
    const bool point = (c.intel || c.info.driver == u"amdgpu") && (s.state == S::Active || s.state == S::Asleep);
    if (!historyOnly) {
        c.sampled = true;
        c.sample = s;
        if (c.intel) {
            c.choice.source = s.source;
            c.choice.missing = s.helperPath.isEmpty();
            c.displayedHelperFailure = displayedHelperFailure;
            change.captions = changed;
        }
        if (point) {
            const std::array fields{s.usagePercent.state, s.videoPercent.state, s.dedicatedUsed.state,
                s.powerUw.state, s.edge.state, s.gpuHz.state, V::NoReading, s.junction.state,
                s.memory.state, s.memoryHz.state, s.sharedUsed.state, s.fanRpm.state};
            for (size_t i = 0; i < fields.size(); ++i)
                if (fields[i] == V::Absent)
                    c.absent.set(i);
        }
    }
    if (point) {
        if (s.videoPercent.state == V::Absent)
            c.absent.set(Video);
        c.hideMemory |= s.dedicatedTotal.state == V::Absent;
        if (s.dedicatedTotal.state == V::Fresh)
            c.total = s.dedicatedTotal.value;
    }
    if (point && due) {
        GpuPoint p{now, spacing, c.pending, {}, {}};
        const std::array values{s.usagePercent, s.videoPercent, s.dedicatedUsed};
        for (int i = 0; i < 3; ++i) {
            if (values[i].state == V::Fresh && !(i == Memory && c.hideMemory) && !(i == Video && c.absent[Video]))
                p.values[i] = values[i].value;
            else
                p.breaks.set(i);
        }
        if (!p.breaks.all()) {
            c.history.append(p);
            c.pending = false;
        } else
            c.pending = true;
    } else if (!point && s.state != S::Quiet)
        c.pending = true;
    change.display = !historyOnly;
    return change;
}
}
