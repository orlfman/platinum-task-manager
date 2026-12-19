// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "privlauncher.h"
#include "helper/privprotocol.h"

#include <QFutureWatcher>
#include <QObject>
#include <QTimer>

#include <functional>

class QProcess;

namespace About
{
// App-level owner of privileged helper actions (#305). At most one action runs
// at a time, survives closing the Preferences dialog, and keeps the process
// alive until the child exits.
class PrivAction final : public QObject
{
    Q_OBJECT

public:
    explicit PrivAction(QObject *parent = nullptr);
    ~PrivAction() override;

    bool isRunning() const { return m_running; }
    std::optional<Priv::Action> activeAction() const { return m_running ? std::optional(m_action) : std::nullopt; }
    bool start(Priv::Request request, const PrivEnvironment &env);

    void notifyFinishing();
    void clearFinishingNotification();

    // Test hook only: intercepts desktop notification calls in offscreen tests.
    void setNotifyHookForTest(std::function<void(const QString &)> hook) { m_notifyHook = std::move(hook); }

Q_SIGNALS:
    void started(About::Priv::Action action);
    void finished(About::Priv::Action action, About::Priv::Outcome outcome, const QString &diagnostic);

private:
    void launchAfterCheck();
    void drainStdout();
    void drainStderr();
    void sendFinishingNotification();
    void complete(Priv::Outcome outcome, const QString &diagnostic);

    QFutureWatcher<HelperCheck> m_check;
    Priv::Request m_request{};
    Priv::Action m_action = Priv::Action::On;
    QProcess *m_process = nullptr;
    QByteArray m_stdout;
    QByteArray m_stderr;
    bool m_stdoutTruncated = false;
    bool m_stderrTruncated = false;
    bool m_running = false;
    bool m_finishingNotified = false;
    enum class NotifyCall { Idle, Pending, Superseded };
    NotifyCall m_notifyCall = NotifyCall::Idle;
    quint32 m_notificationId = 0;
    QTimer m_notifyRenew;
    std::function<void(const QString &)> m_notifyHook;
};
}
