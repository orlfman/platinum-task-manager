// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "gpudata.h"
#include "ui/historyring.h"

#include <QPointer>
#include <QWidget>
#include <bitset>

class QComboBox;
class QGridLayout;
class QLabel;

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
const GpuPoint *gpuPointAt(const GpuHistory &history, qint64 end, qint64 time);

class GpuPage final : public QWidget
{
    Q_OBJECT
public:
    explicit GpuPage(QWidget *parent = nullptr);
    ~GpuPage() override;
    // The first machine snapshot can arrive behind a paused page.
    void prepareCards(const QList<GpuInfo> &cards);
    void showCards();
    void setCards(const QList<GpuInfo> &cards);
    int selected() const { return m_selected; }
    struct Choice {
        IntelSource source = IntelSource::Default;
        bool missing = false, failed = false;
    };
    const GpuInfo *intelCard() const;
    Choice choice() const { return intelCard() ? m_cards[m_selected].choice : Choice{}; }
    void choose(IntelSource source, bool failed = false);
    void applyChoice();
    bool canRecord() const;
    void stop(bool keepRecording = false);
    void apply(const GpuSnapshot &sample, int cadenceMs, bool historyOnly = false);
    const GpuHistory &history(int index) const { return m_cards.at(index).history; }

Q_SIGNALS:
    void cardChanged();

protected:
    void changeEvent(QEvent *) override;
    bool eventFilter(QObject *, QEvent *) override;

private:
    class Graph;
    class DetailLabel;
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
        qint64 cadenceMs = 0;
        bool intel = false, hideMemory = false, pending = true, sampled = false;
        bool displayedHelperFailure = false; // Retained with the sample while paused.
    };
    void translate();
    void captions();
    void fonts();
    void display();
    void row(Field, const QString &, const QString &tip = {});
    void hover(Graph *, QPoint);
    void clearHover();
    void refreshHover();
    std::vector<Card> m_cards;
    int m_selected = -1;
    QComboBox *m_switcher;
    QGridLayout *m_plots, *m_large;
    bool m_intelLayout = false;
    std::array<QPalette, 2> m_hot;
    bool m_known = false;
    QLabel *m_empty, *m_title, *m_caption, *m_message;
    QWidget *m_content;
    DetailLabel *m_name;
    std::array<DetailLabel *,Count> m_labels;
    std::array<QLabel *,Count> m_values;
    std::array<Graph *,3> m_graphs;
    std::array<QLabel *,3> m_titles, m_scales;
    Graph *m_source = nullptr;
    QPoint m_pos;
    QPointer<QWidget> m_tip;
    QString m_text, m_sharedTip;
    int m_videoEngines = 0;
    QMetaObject::Connection m_destroyed;
};
}
