// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "diskhistory.h"

#include <algorithm>
#include <cmath>
#include <tuple>
#include <utility>

namespace About
{
using namespace std::chrono;

namespace
{
// Sizes times 100, and their sums, don't fit in 64 bits.
__extension__ using Wide = unsigned __int128;
Wide total(const DiskSpace &space) { return Wide(space.used) + space.available; }
}

std::optional<int> DiskVolume::percent() const
{
    if (!space || total(*space) == 0)
        return {};
    return int((Wide(space->used) * 100 + total(*space) - 1) / total(*space));
}

bool DiskVolume::fullerThan(const DiskVolume &other) const
{
    if (!space || total(*space) == 0)
        return false;
    if (!other.space || total(*other.space) == 0)
        return true;
    // The exact products need up to 129 bits. What this loses is far below
    // anything two filesystems could be told apart by.
    const auto a = total(*space), b = total(*other.space);
    return (long double)(space->used) * (long double)(b) > (long double)(other.space->used) * (long double)(a);
}

void DiskTemperature::normalize()
{
    if (warning && critical && *warning > *critical)
        warning.reset();
}

DiskTemperature::Level DiskTemperature::level() const
{
    constexpr int WarmBelowWarning = 15; // drivehealth 8858ebc, temp_paint().
    auto limits = *this;
    limits.normalize();
    if ((limits.warning && celsius >= *limits.warning) || (critical && celsius >= *critical))
        return Level::Hot;
    return limits.warning && celsius >= *limits.warning - WarmBelowWarning ? Level::Warm : Level::Normal;
}

bool DiskVolume::boot() const
{
    return path == u"/boot" || path == u"/efi" || path.startsWith(QStringLiteral("/boot/"));
}

const DiskVolume *DiskDetails::fullest() const
{
    const DiskVolume *result = nullptr;
    if (volumes) {
        const bool boot = onlyBoot();
        for (const auto &volume : *volumes) {
            if ((boot || !volume.boot()) && volume.percent() && (!result || volume.fullerThan(*result)))
                result = &volume;
        }
    }
    return result;
}

bool DiskDetails::fullestUncertain() const
{
    return volumes && std::ranges::any_of(*volumes, [boot = onlyBoot()](const DiskVolume &volume) {
        return (boot || !volume.boot()) && !volume.percent();
    });
}

void DiskSeries::stop()
{
    counters.reset();
    m_baseline.reset();
    m_longest = 0;
    breakHistory();
}

void DiskSeries::expire(qint64 end)
{
    if (m_baseline && milliseconds(end) - m_baseline->sampledAt > milliseconds(m_longest) * 9 / 4)
        breakHistory();
}

void DiskSeries::sample(const std::optional<DiskCounters> &reading, milliseconds cadence, bool detailsOnly,
                        bool suspended, bool verified)
{
    const auto previous = m_baseline;
    const auto latest = std::exchange(counters, reading); // Totals always follow the details.
    noteInterval(int(cadence.count()));
    const auto backwards = [&](const std::optional<DiskCounters> &before) {
        return before->id != reading->id || reading->reads < before->reads || reading->writes < before->writes
            || reading->readSectors < before->readSectors || reading->writtenSectors < before->writtenSectors;
    };
    const auto elapsed = previous && reading ? reading->sampledAt - previous->sampledAt : nanoseconds{};
    // A quick reading may already have seen a reset that the baseline hides.
    const bool interrupted = !previous || !reading || suspended || backwards(previous)
        || (latest && backwards(latest)) || elapsed <= nanoseconds::zero()
        || elapsed > milliseconds(m_longest) * 9 / 4;
    if (detailsOnly && !interrupted)
        return;
    m_baseline = reading;
    m_longest = int(cadence.count());
    if (interrupted) {
        breakHistory();
        return;
    }
    rates = diskRates(*previous, *reading);
    const auto fields = [](const DiskCounters &c) {
        return std::tie(c.reads, c.readSectors, c.readMs, c.writes, c.writtenSectors, c.writeMs, c.busyMs);
    };
    const bool idle = fields(*previous) == fields(*reading);
    if (reading->reads != previous->reads || reading->writes != previous->writes)
        finishedSince = duration_cast<milliseconds>(previous->sampledAt).count();
    if (!rates || (idle && !verified)) {
        breakHistory();
        return;
    }
    history.append({duration_cast<milliseconds>(reading->sampledAt).count(), rates->readBytesPerSecond,
                    rates->writtenBytesPerSecond, float(rates->activePercent.value_or(-1)), int(cadence.count()),
                    std::exchange(m_breakPending, false), idle});
}

void DiskSeries::countingStopped()
{
    totalsIncomplete = true;
    while (!history.isEmpty() && history.last().idle)
        history.removeLast();
    stop();
}

void DiskStore::setInventory(const DiskInventory &inventory)
{
    std::erase_if(m_series, [&](const auto &entry) {
        return std::ranges::find(inventory.disks, entry.first, &Disk::id) == inventory.disks.end();
    });
    std::erase_if(m_details, [&](const auto &entry) { return !m_series.contains(entry.first); });
    for (const auto &disk : inventory.disks) {
        const auto [entry, added] = m_series.try_emplace(disk.id);
        const auto old = std::ranges::find(m_inventory.disks, disk.id, &Disk::id);
        const bool wasCounting = added || old == m_inventory.disks.end() || old->counting.value_or(true);
        if (!disk.counting.value_or(true) && wasCounting)
            entry->second.countingStopped();
        if (!disk.available)
            entry->second.stop();
    }
    // A filesystem that has lost one of its disks, or can't be sure of it: its
    // size doesn't wait for the next look to go.
    const auto usable = [&](const DiskId &id) {
        const auto disk = std::ranges::find(inventory.disks, id, &Disk::id);
        return disk != inventory.disks.end() && disk->available;
    };
    for (auto &[id, details] : m_details) {
        if (!details.volumes)
            continue;
        for (auto &volume : *details.volumes) {
            if (!std::ranges::all_of(volume.disks, usable))
                volume.space.reset();
        }
    }
    // The system disk can become known only later. Then it's selected first
    // after all, unless the user has chosen by now.
    const auto system = [](const DiskInventory &list) { return !list.disks.isEmpty() && list.disks.front().system.value_or(false); };
    const bool late = !m_chosen && !system(m_inventory) && system(inventory);
    m_inventory = inventory;
    m_listed = true;
    m_all = m_all && m_inventory.disks.size() > 1;
    const bool gone = !m_series.contains(m_selected);
    if (gone || late)
        m_selected = m_inventory.disks.isEmpty() ? DiskId{} : m_inventory.disks.front().id;
    m_chosen = m_chosen && !gone;
}

const Disk *DiskStore::selected() const
{
    const auto disk = std::ranges::find(m_inventory.disks, m_selected, &Disk::id);
    return m_all || disk == m_inventory.disks.end() ? nullptr : &*disk;
}

bool DiskStore::select(const DiskId &id)
{
    if (!m_series.contains(id))
        return false;
    m_chosen = true;
    if (id == m_selected && !m_all)
        return false;
    m_selected = id;
    m_all = false;
    return true;
}

bool DiskStore::selectAll()
{
    if (m_all || m_inventory.disks.size() < 2)
        return false;
    m_all = m_chosen = true;
    return true;
}

void DiskStore::stop(qint64 end)
{
    m_end = end;
    for (auto &[id, series] : m_series)
        series.stop();
}

void DiskStore::breakHistory()
{
    for (auto &[id, series] : m_series)
        series.breakHistory();
}

void DiskStore::noteInterval(int ms)
{
    for (auto &[id, series] : m_series)
        series.noteInterval(ms);
}

void DiskStore::expire(qint64 end)
{
    m_end = end;
    for (auto &[id, series] : m_series)
        series.expire(end);
}

void DiskStore::applySample(const std::vector<DiskReading> &readings, milliseconds cadence, bool detailsOnly,
                            bool suspended, qint64 end)
{
    m_end = end;
    for (const auto &reading : readings) {
        const auto disk = std::ranges::find(m_inventory.disks, reading.id, &Disk::id);
        if (disk == m_inventory.disks.end())
            continue;
        const bool usable = reading.counters && disk->available && disk->counting.value_or(true);
        m_series.at(reading.id).sample(usable ? reading.counters : std::nullopt, cadence, detailsOnly, suspended,
                                       disk->counting.has_value());
        if (usable)
            m_end = std::max<qint64>(m_end, duration_cast<milliseconds>(reading.counters->sampledAt).count());
    }
}

const DiskSeries *DiskStore::series(const DiskId &id) const
{
    const auto found = m_series.find(id);
    return found == m_series.end() ? nullptr : &found->second;
}

bool DiskStore::setDetails(const DiskId &id, const DiskDetails &found)
{
    auto details = found;
    if (details.temperature)
        details.temperature->normalize();
    if (!m_series.contains(id) || m_details[id] == details)
        return false;
    m_details[id] = std::move(details);
    return true;
}

bool DiskStore::expireDetails(qint64 now)
{
    bool changed = false;
    for (auto &[id, details] : m_details) {
        if (details.temperature && now - details.temperature->timeMs > DetailsLifetimeMs) {
            details.temperature.reset();
            changed = true;
        }
        if (!details.volumes)
            continue;
        for (auto &volume : *details.volumes) {
            if (volume.space && now - volume.spaceTimeMs > DetailsLifetimeMs) {
                volume.space.reset();
                changed = true;
            }
        }
    }
    return changed;
}

std::optional<qint64> DiskStore::nextExpiry() const
{
    std::optional<qint64> first;
    const auto add = [&](qint64 time) { first = first ? std::min(*first, time) : time; };
    for (const auto &[id, details] : m_details) {
        if (details.temperature)
            add(details.temperature->timeMs);
        for (const auto &volume : details.volumes.value_or(QList<DiskVolume>())) {
            if (volume.space)
                add(volume.spaceTimeMs);
        }
    }
    return first ? std::optional(*first + DetailsLifetimeMs + 1) : std::nullopt;
}

bool DiskStore::forgetSpace()
{
    bool changed = false;
    for (auto &[id, details] : m_details) {
        if (!details.volumes)
            continue;
        for (auto &volume : *details.volumes)
            changed |= std::exchange(volume.space, {}).has_value();
    }
    return changed;
}

std::map<DiskId, qint64> DiskStore::finished() const
{
    std::map<DiskId, qint64> result;
    for (const auto &[id, series] : m_series) {
        if (series.finishedSince)
            result[id] = *series.finishedSince;
    }
    return result;
}

const DiskDetails &DiskStore::details(const DiskId &id) const
{
    static const DiskDetails unknown;
    const auto found = m_details.find(id);
    return found == m_details.end() ? unknown : found->second;
}
}
