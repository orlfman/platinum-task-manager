// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "cpu/cpudata.h"
#include "helper/privhelper.h"
#include "privlauncher.h"
#include "prefwidgets.h"

#include <QDialog>
#include <QFutureWatcher>

#include <optional>

class QVBoxLayout;
class QLabel;
class QPushButton;
class QScrollArea;
class QToolButton;
class QWidget;

namespace About
{
class PrivAction;

struct PowerSnapshot {
    ClockSupport support = ClockSupport::Unknown;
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
    void setClockState(std::optional<bool> enabled, CounterAccess access, ClockStatus status, bool saveFailed,
                       const ClockPolicy &policy = {});
    std::function<void(ClockSupport, std::optional<int>)> policyRead;
    void refreshPolicy();
    void setLocalBaseForTest(unsigned base) { m_localBase = base; }
    std::function<void(bool)> preciseChanged;
    void showAccess(const SystemPaths &paths);
    void setPrivEnvironmentForTest(std::optional<PrivEnvironment> env);
    void handleActionFinished(Priv::Action action, Priv::Outcome outcome, const QString &diagnostic);

protected:
    bool event(QEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void buildCard(QVBoxLayout *body, bool counters);
    bool updatePrecise();
    void updateCounterDetails();
    void startRead();
    void resetDisplayForRead();
    void displayResult();
    void updateActionUi();
    void fitDetails();
    void triggerAction(Priv::Action action);
    PrivEnvironment activeEnvironment() const;

    PreferenceIcons m_icons;
    PrivAction *m_action = nullptr;
    SystemPaths m_paths;
    std::optional<PrivEnvironment> m_testEnv;
    std::optional<PowerSnapshot> m_snapshot;
    QString m_messageText;
    bool m_counterMessage = false;
    CounterAccess m_counterAccess = CounterAccess::Untested;
    ClockPolicy m_policy;
    ClockStatus m_status;
    std::optional<unsigned> m_localBase;
    std::optional<bool> m_enabled;
    bool m_saveFailed = false;
    PreferenceSwitch *m_precise, *m_counterAction, *m_powerAction;
    QWidget *m_subRow, *m_hintRow, *m_saveRow, *m_warning, *m_counterWarning;
    QLabel *m_clockNote, *m_description, *m_saveNote;
    QLabel *m_counterName, *m_counterDetails, *m_counterResult;
    StatusPill *m_counterState, *m_state;
    QToolButton *m_counterToggle;
    QScrollArea *m_counterScroll;
    QLabel *m_name, *m_message, *m_details;
    QPushButton *m_apply;
    QToolButton *m_toggle;
    QScrollArea *m_scroll;
    QPushButton *m_close;
    QFutureWatcher<PowerSnapshot> m_read;
    std::stop_source m_stop;
    int m_spare = 0;
    bool m_pending = false;
    bool m_unseenOutcome = false;
};
}
