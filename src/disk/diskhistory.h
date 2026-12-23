// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "diskdata.h"
#include "ui/historyring.h"

#include <map>

namespace About
{
struct DiskPoint {
    qint64 timeMs = 0;
    double readBytesPerSecond = 0, writtenBytesPerSecond = 0;
    float activePercent = -1; // Negative: unknown, a gap in this line only.
    int cadenceMs = 2000;
    bool breakBefore = false;
    bool idle = false; // No counter moved at all, which rounding to zero doesn't prove.
};

using DiskHistory = HistoryRing<DiskPoint>;

// A mounted filesystem.
struct DiskVolume {
    QString name; // For the page. Empty: a removable volume without a name.
    QString path, type; // For the tooltip. The path can be missing too.
    QList<DiskId> disks; // All it's spread over, this one included.
    bool moreDisks = false; // There may be others.
    std::optional<DiskSpace> space; // Unset: only its place is known.
    qint64 spaceTimeMs = 0;
    bool operator==(const DiskVolume &) const = default;

    bool boot() const; // Holds only what starts the computer.
    std::optional<int> percent() const; // Rounded up, as df does.
    bool fullerThan(const DiskVolume &other) const; // Before rounding.
};

struct DiskTemperature {
    int celsius = 0;
    std::optional<int> warning, critical; // The drive's own limits, see normalize().
    qint64 timeMs = 0;
    bool operator==(const DiskTemperature &) const = default;

    enum class Level { Normal, Warm, Hot };
    Level level() const;
    // A warning above the critical limit contradicts itself, so nobody gets
    // to see it.
    void normalize();
};

// What the slow reads find out. Unset members aren't known.
struct DiskDetails {
    std::optional<QList<DiskVolume>> volumes; // In display order.
    bool unplaced = false; // A pool is mounted that may be on this disk too.
    std::optional<DiskTemperature> temperature;
    std::optional<QString> mainMount; // As shown. Empty like DiskVolume::name.
    bool operator==(const DiskDetails &) const = default;

    // Without boot partitions, unless there is nothing else: they are so small
    // that a kernel or two would hide how full the disk is (user, 2026-12-22).
    const DiskVolume *fullest() const;
    // One that would count for it has no number.
    bool fullestUncertain() const;

private:
    // Whether boot partitions count too.
    bool onlyBoot() const { return volumes && !unplaced && std::ranges::all_of(*volumes, &DiskVolume::boot); }
};

class DiskSeries
{
public:
    void stop();
    void breakHistory() { m_breakPending = true; rates.reset(); }
    void noteInterval(int ms) { m_longest = std::max(m_longest, ms); }
    void expire(qint64 end);
    // Counting hasn't been checked yet unless verified, and then a disk whose
    // counters stand still is unknown, not idle.
    void sample(const std::optional<DiskCounters> &counters, std::chrono::milliseconds cadence,
                bool detailsOnly, bool suspended, bool verified = true);
    // The kernel turned out not to count. Nobody knows since when, so the idle
    // points at the end go too.
    void countingStopped();

    DiskHistory history;
    std::optional<DiskCounters> counters;
    std::optional<DiskRates> rates;
    bool totalsIncomplete = false;
    // When a read or write last finished, taken as the start of the interval
    // it finished in.
    std::optional<qint64> finishedSince;

private:
    std::optional<DiskCounters> m_baseline;
    int m_longest = 0;
    bool m_breakPending = true;
};

// Disks and their graphs live as long as the window. Keyed by identity, never
// by the number shown to the user.
class DiskStore
{
public:
    const DiskInventory &inventory() const { return m_inventory; }
    void setInventory(const DiskInventory &inventory);
    bool listed() const { return m_listed; } // An empty list is an answer, no list isn't.

    // All disks is only ever chosen by the user, and needs two of them.
    bool showsAll() const { return m_all; }
    const Disk *selected() const;
    bool select(const DiskId &id);
    bool selectAll();

    void stop(qint64 end);
    void breakHistory();
    void noteInterval(int ms);
    void expire(qint64 end);
    // Matched by identity: readings for an older list neither land on another
    // disk nor interrupt one they don't mention.
    void applySample(const std::vector<DiskReading> &readings, std::chrono::milliseconds cadence,
                     bool detailsOnly, bool suspended, qint64 end);
    const DiskSeries *series(const DiskId &id) const;
    bool setDetails(const DiskId &id, const DiskDetails &details);
    // Drops values that are too old, and keeps the rows they belong to.
    static constexpr qint64 DetailsLifetimeMs = 30000;
    bool expireDetails(qint64 now);
    std::optional<qint64> nextExpiry() const; // When it would drop the next one.
    // The same for every size, however new.
    bool forgetSpace();
    // When each disk last finished a read or write, so it was awake.
    std::map<DiskId, qint64> finished() const;
    const DiskDetails &details(const DiskId &id) const;
    qint64 end() const { return m_end; }

private:
    DiskInventory m_inventory;
    std::map<DiskId, DiskSeries> m_series;
    std::map<DiskId, DiskDetails> m_details;
    DiskId m_selected;
    bool m_all = false, m_listed = false;
    bool m_chosen = false; // By the user, not just the first in the list.
    qint64 m_end = 0;
};
}
