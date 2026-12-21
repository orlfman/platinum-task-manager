// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "nethistory.h"

#include <algorithm>
#include <tuple>
#include <utility>

namespace About
{
void NetworkSeries::stop()
{
    counters.reset();
    m_baseline.reset();
    m_longest = 0;
    breakHistory();
}

void NetworkSeries::expire(qint64 end)
{
    if (m_baseline && std::chrono::milliseconds(end) - m_baseline->sampledAt
            > std::chrono::milliseconds(m_longest) * 9 / 4)
        breakHistory();
}

void NetworkSeries::sample(const std::optional<NetworkCounters> &reading, std::chrono::milliseconds cadence,
                           bool detailsOnly, bool suspended)
{
    const auto previous = m_baseline;
    const bool rollback = counters && reading
        && networkCounterChange(*counters, *reading) != NetworkCounterChange::Continuous;
    counters = reading; // Totals always follow the details, even on a quick return.
    noteInterval(int(cadence.count()));
    const auto elapsed = previous && reading ? reading->sampledAt - previous->sampledAt
                                            : std::chrono::nanoseconds{};
    const bool interrupted = !previous || !reading || suspended || rollback
        || elapsed < std::chrono::nanoseconds::zero() || (!detailsOnly && elapsed.count() == 0)
        || elapsed > std::chrono::milliseconds(m_longest) * 9 / 4;
    if (detailsOnly && !interrupted)
        return;
    m_baseline = reading;
    m_longest = int(cadence.count());
    if (interrupted) {
        breakHistory();
        return;
    }
    const auto seconds = std::chrono::duration<double>(elapsed).count();
    rates = NetworkRates{double(reading->receiveBytes - previous->receiveBytes) * 8 / seconds,
                         double(reading->transmitBytes - previous->transmitBytes) * 8 / seconds};
    history.append({std::chrono::duration_cast<std::chrono::milliseconds>(reading->sampledAt).count(),
                    *rates, std::exchange(m_breakPending, false), int(cadence.count())});
}

int selectNetworkAdapter(const NetworkInventory &inventory, int selectedIfindex)
{
    if (std::ranges::find(inventory.adapters, selectedIfindex, &NetworkAdapter::ifindex) != inventory.adapters.end())
        return selectedIfindex;
    if (inventory.defaultIfindex)
        return *inventory.defaultIfindex;
    const auto connected = std::ranges::find(inventory.adapters, true, &NetworkAdapter::connected);
    if (connected != inventory.adapters.end())
        return connected->ifindex;
    return inventory.adapters.isEmpty() ? 0 : inventory.adapters.front().ifindex;
}

void NetworkStore::setInventory(const NetworkInventory &inventory)
{
    const auto selected = selectNetworkAdapter(inventory, m_selected);
    for (const auto &old : m_inventory.adapters) {
        const auto current = std::ranges::find(inventory.adapters, old.ifindex, &NetworkAdapter::ifindex);
        if (current == inventory.adapters.end()) {
            m_adapters.erase(old.ifindex);
        } else if (current->registration != old.registration) {
            // Preserve a break marker even if the same ifindex is reused.
            auto &view = m_adapters.at(old.ifindex);
            view = {};
            view.series.stop();
        } else if (!current->connected || current->adminDown || current->runtimeSuspended) {
            auto &view = m_adapters.at(old.ifindex);
            view.series.stop();
            view.wifi.reset();
            view.networkName.clear();
        }
    }
    for (const auto &adapter : inventory.adapters)
        m_adapters.try_emplace(adapter.ifindex);
    m_inventory = inventory;
    m_selected = selected;
}

bool NetworkStore::selectAdapter(int ifindex)
{
    if (ifindex == m_selected || !m_adapters.contains(ifindex))
        return false;
    m_selected = ifindex;
    return true;
}

void NetworkStore::stop(qint64 end)
{
    m_end = end;
    for (auto &[index, view] : m_adapters)
        view.series.stop();
}

void NetworkStore::breakHistory()
{
    for (auto &[index, view] : m_adapters)
        view.series.breakHistory();
}

void NetworkStore::noteInterval(int ms)
{
    for (auto &[index, view] : m_adapters)
        view.series.noteInterval(ms);
}

void NetworkStore::expire(qint64 end)
{
    m_end = end;
    for (auto &[index, view] : m_adapters)
        view.series.expire(end);
}

void NetworkStore::applySample(std::span<const std::optional<NetworkCounters>> readings, std::chrono::milliseconds cadence,
                              bool detailsOnly, bool suspended, qint64 end)
{
    Q_ASSERT(readings.size() == size_t(m_inventory.adapters.size()));
    m_end = end;
    for (size_t i = 0; i < readings.size(); ++i) {
        auto &series = m_adapters.at(m_inventory.adapters[qsizetype(i)].ifindex).series;
        series.sample(readings[i], cadence, detailsOnly, suspended);
        if (readings[i])
            m_end = std::max<qint64>(m_end, std::chrono::duration_cast<std::chrono::milliseconds>(readings[i]->sampledAt).count());
    }
}

bool NetworkStore::applyWifi(int ifindex, const std::optional<WifiDetails> &details, QStringView name)
{
    const auto found = m_adapters.find(ifindex);
    if (found == m_adapters.end())
        return false;
    auto &view = found->second;
    const auto fields = [](const WifiDetails &w) {
        return std::tie(w.signalDbm, w.widthMHz, w.signalBars, w.receiveKbps, w.transmitKbps, w.generation, w.band);
    };
    if (view.networkName == name && view.wifi.has_value() == details.has_value()
        && (!details || fields(*view.wifi) == fields(*details)))
        return false;
    view.wifi = details;
    view.networkName = name.toString();
    return true;
}

const NetworkSeries *NetworkStore::series(int ifindex) const
{
    const auto view = m_adapters.find(ifindex);
    return view == m_adapters.end() ? nullptr : &view->second.series;
}
}
