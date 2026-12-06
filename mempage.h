// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "historyring.h"

#include <QWidget>
#include <optional>

class QLabel;

namespace About
{
struct MemoryPageSnapshot;

struct MemoryPoint {
    qint64 timeMs = 0;
    std::optional<quint64> inUseKib;
    bool breakBefore = false;
    int cadenceMs = 2000;
};

using MemoryHistory = HistoryRing<MemoryPoint>;

class MemoryPage final : public QWidget
{
    Q_OBJECT

public:
    explicit MemoryPage(const MemoryHistory &history, QWidget *parent = nullptr);

    void setSnapshot(const MemoryPageSnapshot &snapshot, qint64 end);
    // Preview history must outlive the page, just like the live ring.
    void setView(const MemoryPageSnapshot &snapshot, const MemoryHistory &history, qint64 end);
    void showHistoryThrough(qint64 end, std::optional<quint64> total);

protected:
    void changeEvent(QEvent *event) override;

private:
    class Graph;
    class Details;
    void applySnapshot(const MemoryPageSnapshot &snapshot, qint64 end);
    void retranslate();
    void updateHeading();
    void updateScale();
    void updateHeights();

    Graph *m_graph = nullptr;
    QLabel *m_title, *m_headingValue, *m_caption, *m_scale;
    Details *m_details = nullptr;
    std::optional<quint64> m_total, m_installed, m_scaleTotal;
    std::optional<qint64> m_historyEnd;
    QString m_moduleType;
    bool m_reading = true;
    bool m_preview = false;
};
}
