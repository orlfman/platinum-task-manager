// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "nethistory.h"

#include <QWidget>

class QComboBox;
class QLabel;

namespace About
{
class DetailLabel;
template <class Series> class LineGraph;

class NetworkPage final : public QWidget
{
    Q_OBJECT

public:
    explicit NetworkPage(NetworkStore &store, QWidget *parent = nullptr);

    int selectedIfindex() const { return m_store.selectedIfindex(); }
    const NetworkInventory &inventory() const { return m_store.inventory(); }
    void setInventory(const NetworkInventory &inventory);
    void selectAdapter(int ifindex);
    void stop(qint64 end);
    void breakHistory() { m_store.breakHistory(); }
    void showStore();
    void detachHistory();
    void showHistoryThrough(qint64 end);
    void applySample(std::span<const std::optional<NetworkCounters>> counters, std::chrono::milliseconds cadence,
                     bool seed, bool suspended, qint64 end);
    void applyWifi(int ifindex, const std::optional<WifiDetails> &details, QStringView name);
    const NetworkSeries *series(int ifindex) const { return m_store.series(ifindex); }

protected:
    void changeEvent(QEvent *event) override;

private:
    struct Throughput;
    class SignalBars;
    enum Field { Receive, Send, Received, Sent, Link, Connection, IPv4, IPv6, Name, Signal, Band, Count };
    using AdapterView = NetworkStore::AdapterView;

    void rebuildSwitcher();
    void showAdapter();
    void showHistory();
    void showRates(const NetworkSeries *series);
    void showWifi(const AdapterView &adapter);
    void setRow(Field field, const QString &value, const QString &tip = {});
    void retranslate();
    void updateFonts();

    NetworkStore &m_store;
    bool m_attached = true;
    QComboBox *m_switcher;
    QWidget *m_contents;
    QLabel *m_empty, *m_title, *m_caption, *m_scale;
    DetailLabel *m_model;
    LineGraph<Throughput> *m_graph;
    SignalBars *m_signal;
    std::array<DetailLabel *, Count> m_captions, m_values;
};
}
