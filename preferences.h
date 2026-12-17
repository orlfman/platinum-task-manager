// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "cpudata.h"
#include "privhelper.h"
#include "privlauncher.h"

#include <QDialog>
#include <QFutureWatcher>

#include <optional>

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
};

class Preferences final : public QDialog
{
public:
    explicit Preferences(QWidget *parent, PrivAction *action = nullptr);
    ~Preferences() override;
    void showAccess(const SystemPaths &paths);
    void setPrivEnvironmentForTest(std::optional<PrivEnvironment> env);
    void handleActionFinished(Priv::Action action, Priv::Outcome outcome, const QString &diagnostic);

protected:
    void hideEvent(QHideEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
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
