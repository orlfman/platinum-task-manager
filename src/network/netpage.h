// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "ui/historyring.h"
#include "netdata.h"

#include <QWidget>

#include <map>

class QComboBox;
class QLabel;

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
    void breakHistory() { m_breakPending = true; }
    void sample(const std::optional<NetworkCounters> &counters, std::chrono::milliseconds cadence,
                bool seed, bool suspended);

    NetworkHistory history;
    std::optional<NetworkCounters> counters;
    std::optional<NetworkRates> rates;

private:
    bool m_breakPending = true;
};

int selectNetworkAdapter(const NetworkInventory &inventory, int selectedIfindex);

class NetworkPage final : public QWidget
{
    Q_OBJECT

public:
    explicit NetworkPage(QWidget *parent = nullptr);

    int selectedIfindex() const { return m_selected; }
    const NetworkInventory &inventory() const { return m_inventory; }
    void setInventory(const NetworkInventory &inventory);
    void selectAdapter(int ifindex);
    void stop(qint64 end);
    void breakHistory();
    void showHistoryThrough(qint64 end);
    void applySample(std::span<const std::optional<NetworkCounters>> counters, std::chrono::milliseconds cadence,
                     bool seed, bool suspended, qint64 end);
    void applyWifi(int ifindex, const std::optional<WifiDetails> &details, QStringView name);
    const NetworkSeries *series(int ifindex) const;

protected:
    void changeEvent(QEvent *event) override;

private:
    class Graph;
    class DetailLabel;
    class SignalBars;
    enum Field { Receive, Send, Received, Sent, Link, Connection, IPv4, IPv6, Name, Signal, Band, Count };
    struct AdapterView {
        NetworkSeries series;
        std::optional<WifiDetails> wifi;
        QString networkName;
    };

    void rebuildSwitcher();
    void showAdapter();
    void showHistory();
    void showRates(const NetworkSeries *series);
    void showWifi(const AdapterView &adapter);
    void setRow(Field field, const QString &value, const QString &tip = {});
    void retranslate();
    void updateFonts();

    NetworkInventory m_inventory;
    std::map<int, AdapterView> m_adapters;
    int m_selected = 0;
    qint64 m_end = 0;
    QComboBox *m_switcher;
    QWidget *m_contents;
    QLabel *m_empty, *m_title, *m_caption, *m_scale;
    DetailLabel *m_model;
    Graph *m_graph;
    SignalBars *m_signal;
    std::array<DetailLabel *, Count> m_captions, m_values;
};
}
