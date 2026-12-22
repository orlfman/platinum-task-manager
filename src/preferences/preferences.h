// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "cpu/cpudata.h"
#include "helper/privhelper.h"
#include "privlauncher.h"
#include "clocksettings.h"
#include "prefwidgets.h"

#include <QDialog>
#include <QFutureWatcher>

#include <optional>

class QVBoxLayout;
class QComboBox;
class QTabBar;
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
                       const ClockPolicy &policy = {}, UpdateInterval rate = UpdateInterval::TwoSeconds,
                       bool saving = false, const RecordGraphs &record = {});
    std::function<void(UpdateInterval)> intervalChanged;
    std::function<void(const RecordGraphs &)> recordChanged;
    std::function<void()> retrySave;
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
    // Full sizes the window. Grow only adds room that new content needs.
    // Sync refreshes the pre-change baseline at the current width for Grow.
    enum class FitReason { Full, Grow, Resize, Layout, Sync };
    void buildCard(QVBoxLayout *body, bool counters);
    void buildRecordCard(QVBoxLayout *body);
    bool updatePrecise();
    void updateCounterDetails();
    void startRead();
    void resetDisplayForRead();
    void displayResult();
    void updateActionUi();
    void fitDetails(FitReason reason = FitReason::Full);
    void refreshPageGeometry(QWidget *page);
    void invalidateFitMetrics();
    void queueMetricRefit();
    void updateTab();
    void readIfNeeded();
    void watchScreen();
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
    QTabBar *m_tabs;
    QWidget *m_general, *m_cpu;
    QComboBox *m_interval;
    QLabel *m_intervalHint;
    std::array<PreferenceSwitch *, 5> m_record;
    std::array<QLabel *, 5> m_recordHints;
    QPushButton *m_retry;
    QMetaObject::Connection m_screenChange, m_windowChange, m_focusChange;
    bool m_stale = true;
    struct PageFit {
        bool overflow = false;
        int overflowWidth = 0;
        int overflowHeight = 0;
        int fitWidth = 0;
        int fitLimit = 0;
        int lastWidth = 0;
        int lastHeight = 0;
    };
    int m_reservedWidth = 0;
    int m_fitHeight = 0;
    PageFit m_pageFit[2];
    int m_baseWidth = 0;
    int m_basePageHeight = 0; // Tallest closed page height at m_baseWidth (no temporary messages).
    int m_wantedHeight = 0;
    bool m_wantedValid = false;
    bool m_fitting = false;
    bool m_fitMetricsDirty = false;
    bool m_metricRefitPending = false;
    bool m_ready = false;
    QLabel *m_name, *m_message, *m_details;
    QPushButton *m_apply;
    QToolButton *m_toggle;
    QScrollArea *m_scroll;
    QPushButton *m_close;
    QFutureWatcher<PowerSnapshot> m_read;
    std::stop_source m_stop;
    bool m_pending = false;
    bool m_unseenOutcome = false;
};
}
