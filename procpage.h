// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "procdata.h"

#include <QWidget>

#include <array>

class QLabel;
class QLineEdit;
class QSortFilterProxyModel;
class QTableView;

namespace About
{
class ProcessModel;

class ProcessPage final : public QWidget
{
    Q_OBJECT

public:
    explicit ProcessPage(QWidget *parent = nullptr);
    void applySample(const QList<ProcessRow> &rows);
    void clearCpu();
    void focusFilter();
    void reloadIcons();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    void restoreSelection();
    void fitColumns(bool resizing = false);
    void updateColumnMetrics();
    void updateEmptyState();

    ProcessModel *m_model;
    QSortFilterProxyModel *m_proxy;
    QLineEdit *m_filter;
    QTableView *m_table;
    QLabel *m_empty;
    std::optional<ProcessIdentity> m_selected;
    bool m_restoring = false;
    bool m_fitting = false;
    std::array<int, 7> m_numericWidths{}, m_headerWidths{};
    int m_headerPadding = 0, m_sortMarkWidth = 0;
};
}
