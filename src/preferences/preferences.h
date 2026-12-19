// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "cpu/cpudata.h"
#include "helper/privhelper.h"
#include "privlauncher.h"

#include <QDialog>
#include <QFutureWatcher>

#include <optional>

class QCheckBox;
class QLabel;
class QPushButton;
class QScrollArea;
class QToolButton;
class QWidget;

namespace About
{
class PrivAction;

struct PowerSnapshot {
    RaplAccess access;
    Priv::Inspection rule;
    HelperCheck helper;
    Priv::CounterInspection counters{};
};

class Preferences final : public QDialog
{
public:
    explicit Preferences(QWidget *parent, PrivAction *action = nullptr);
    ~Preferences() override;
    void setClockState(std::optional<bool> enabled, CounterAccess access, ClockStatus status, bool saveFailed);
    std::function<void(bool)> preciseChanged;
    void showAccess(const SystemPaths &paths);
    void setPrivEnvironmentForTest(std::optional<PrivEnvironment> env);
    void handleActionFinished(Priv::Action action, Priv::Outcome outcome, const QString &diagnostic);

protected:
    bool event(QEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void buildCounterControls();
    void updateCounterDetails();
    void startRead();
    void resetDisplayForRead();
    void displayResult();
    void updateActionUi();
    void fitDetails();
    void triggerAction(Priv::Action action);
    PrivEnvironment activeEnvironment() const;

    PrivAction *m_action = nullptr;
    SystemPaths m_paths;
    std::optional<PrivEnvironment> m_testEnv;
    std::optional<PowerSnapshot> m_snapshot;
    QString m_messageText;
    bool m_counterMessage = false;
    CounterAccess m_counterAccess = CounterAccess::Untested;
    QCheckBox *m_precise;
    QLabel *m_clockNote, *m_counterName, *m_counterState, *m_counterWarning, *m_counterDetails, *m_counterResult;
    QToolButton *m_counterToggle;
    QPushButton *m_counterAction;
    QWidget *m_counterRow;
    QScrollArea *m_counterScroll;
    QLabel *m_name, *m_state, *m_warning, *m_message, *m_details;
    QWidget *m_actionRow, *m_actionSpacer;
    QPushButton *m_turnOn, *m_turnOff;
    QToolButton *m_toggle;
    QScrollArea *m_scroll;
    QPushButton *m_close;
    QFutureWatcher<PowerSnapshot> m_read;
    std::stop_source m_stop;
    bool m_pending = false;
    bool m_unseenOutcome = false;
};
}
