// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "gpuhistory.h"

#include <QPointer>
#include <QWidget>

class QComboBox;
class QGridLayout;
class QLabel;

namespace About
{
const GpuPoint *gpuPointAt(const GpuHistory &history, qint64 end, qint64 time);

class GpuPage final : public QWidget
{
    Q_OBJECT
public:
    explicit GpuPage(GpuStore &store, QWidget *parent = nullptr);
    ~GpuPage() override;
    // The first machine snapshot can arrive behind a paused page.
    void showCards();
    void setCards(const QList<GpuInfo> &cards);
    int selected() const { return m_store.selected(); }
    const GpuInfo *intelCard() const { return m_store.intelCard(selected()); }
    GpuStore::Choice choice() const { return m_store.choice(selected()); }
    void choose(IntelSource source, bool failed = false) { m_store.choose(selected(), source, failed); }
    void applyChoice();
    bool canRecord() const { return m_store.canRecord(selected()); }
    void stop(bool keepRecording = false);
    void apply(const GpuSnapshot &sample, int cadenceMs, bool historyOnly = false, bool due = true);
    const GpuHistory &history(int index) const { return m_store.history(index); }

Q_SIGNALS:
    void cardChanged(int previous);

protected:
    void changeEvent(QEvent *) override;
    bool eventFilter(QObject *, QEvent *) override;

private:
    class Graph;
    class DetailLabel;
    using Field = GpuStore::Field;
    using enum GpuStore::Field;
    void translate();
    void captions();
    void fonts();
    void display();
    void row(Field, const QString &, const QString &tip = {});
    void hover(Graph *, QPoint);
    void clearHover();
    void refreshHover();
    GpuStore &m_store;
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
