// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "netdata.h"
#include "ui/historyring.h"

#include <map>

namespace About
{
struct NetworkRates {
    double receiveBps;
    double sendBps;
    bool operator==(const NetworkRates &) const = default;
};

struct NetworkPoint {
    qint64 timeMs = 0;
    NetworkRates rates{};
    bool breakBefore = false;
    int cadenceMs = 2000;
};

using NetworkHistory = HistoryRing<NetworkPoint>;

class NetworkSeries
{
public:
    void stop();
    void breakHistory() { m_breakPending = true; rates.reset(); }
    void noteInterval(int ms) { m_longest = std::max(m_longest, ms); }
    void expire(qint64 end);
    void sample(const std::optional<NetworkCounters> &counters, std::chrono::milliseconds cadence,
                bool detailsOnly, bool suspended);

    NetworkHistory history;
    std::optional<NetworkCounters> counters;
    std::optional<NetworkRates> rates;

private:
    std::optional<NetworkCounters> m_baseline;
    int m_longest = 0;
    bool m_breakPending = true;
};

int selectNetworkAdapter(const NetworkInventory &inventory, int selectedIfindex);

// Adapter registrations and their rate baselines live as long as the window.
class NetworkStore
{
public:
    int selectedIfindex() const { return m_selected; }
    const NetworkInventory &inventory() const { return m_inventory; }
    void setInventory(const NetworkInventory &inventory);
    bool selectAdapter(int ifindex);
    void stop(qint64 end);
    void breakHistory();
    void noteInterval(int ms);
    void expire(qint64 end);
    void applySample(std::span<const std::optional<NetworkCounters>> counters, std::chrono::milliseconds cadence,
                     bool detailsOnly, bool suspended, qint64 end);
    bool applyWifi(int ifindex, const std::optional<WifiDetails> &details, QStringView name);
    const NetworkSeries *series(int ifindex) const;

private:
    friend class NetworkPage;
    struct AdapterView {
        NetworkSeries series;
        std::optional<WifiDetails> wifi;
        QString networkName;
    };

    NetworkInventory m_inventory;
    std::map<int, AdapterView> m_adapters;
    int m_selected = 0;
    qint64 m_end = 0;
};
}
