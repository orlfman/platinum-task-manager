// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "actionjobs.h"
#include "appcontrol.h"

#include <QWidget>

#include <array>

class QHideEvent;
class QLabel;
class QLineEdit;
class QSortFilterProxyModel;
class QTableView;

namespace About
{
class ProcessModel;
class ProcessView;

class ProcessPage final : public QWidget
{
    Q_OBJECT

public:
    explicit ProcessPage(QWidget *parent = nullptr);
    ~ProcessPage() override;
    void setActions(std::function<EndTaskSource()> source, std::function<void()> quit);
    void applySample(const QList<ProcessRow> &rows);
    void cancelAction();
    void setNotice(const QString &text, const QString &tip); // Above the table. Hidden without text.
    void clearCpu();
    void focusFilter();
    void reloadIcons();

Q_SIGNALS:
    void actionRefreshRequested();

protected:
    bool event(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void changeEvent(QEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    friend class ProcessView;
    enum class Action { AskToQuit, EndProcess, CommandLine };
    struct ActionState;

    const ProcessRow *selectedRow() const;
    bool shown(ProcessIdentity identity) const; // Not hidden by the filter.
    void openMenu(const QPoint &anchor);
    void showMenu(const QPoint &anchor, bool readable);
    void nameMenu();
    void startAction(Action action, bool fromMenu = false);
    void confirmAction(std::shared_ptr<const PreparedProcess> target, DesktopCritical critical);
    void deliverAction(std::shared_ptr<const PreparedProcess> prepared, Action action, bool warned = false);
    // One step of the action that looks at the process. Without a result it took too long.
    template<class Work, class Done> void runStep(Work work, Done done);
    void showCommandLine(QString text);
    void finishAction(ProcessActionResult result = ProcessActionResult::Cancelled);
    void validateActionTarget(bool byUser);

    void restoreSelection();
    void fitColumns(bool resizing = false);
    void updateColumnMetrics();
    void updateEmptyState();

    ProcessModel *m_model;
    QSortFilterProxyModel *m_proxy;
    QLineEdit *m_filter;
    QTableView *m_table;
    QLabel *m_empty;
    QLabel *m_notice = nullptr;
    std::optional<ProcessIdentity> m_selected;
    std::function<EndTaskSource()> m_actionSource;
    std::function<void()> m_quit;
    std::unique_ptr<ActionState> m_action;
    ActionJobs m_jobs;
    bool m_restoring = false;
    bool m_fitting = false;
    std::array<int, 7> m_numericWidths{};
    std::array<int, 7> m_headerWidths{}, m_sortedWidths{}; // Without and with the sort arrow.
    std::array<int, 7> m_shortWidths{}; // With only a few letters and no arrow.
    int m_cellPadding = 0, m_nameWidth = 0;
};
}
