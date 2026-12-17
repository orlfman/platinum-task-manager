// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "privaction.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFile>
#include <QProcess>
#include <QtConcurrentRun>

#include <fcntl.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace About
{
namespace
{
HelperCheck checkOnWorker(const PrivEnvironment &env)
{
    const QByteArray root = QFile::encodeName(env.root);
    const int rootfd = ::open(root.constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (rootfd < 0)
        return {false, QCoreApplication::translate("Preferences", "Could not check the installed helper.")};
    const auto helper = env.helperPath.toUtf8();
    const auto pkexec = env.pkexecPath.toUtf8();
    const auto result = checkInstalledHelper(rootfd,
                                             std::string_view(helper.constData(), static_cast<size_t>(helper.size())),
                                             std::string_view(pkexec.constData(), static_cast<size_t>(pkexec.size())),
                                             env.uid, env.gid);
    ::close(rootfd);
    return result;
}

void closeNotification(quint32 id)
{
    if (!id)
        return;
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;
    auto close = QDBusMessage::createMethodCall(
        u"org.freedesktop.Notifications"_s, u"/org/freedesktop/Notifications"_s,
        u"org.freedesktop.Notifications"_s, u"CloseNotification"_s);
    close << id;
    bus.asyncCall(close);
}

void drainBounded(QByteArray &chunk, QByteArray &buffer, size_t limit, bool &truncated)
{
    if (chunk.isEmpty())
        return;
    const auto have = static_cast<size_t>(buffer.size());
    if (have < limit) {
        const auto take = std::min(limit - have, static_cast<size_t>(chunk.size()));
        buffer.append(chunk.constData(), static_cast<qsizetype>(take));
        if (take < static_cast<size_t>(chunk.size()))
            truncated = true;
    } else {
        truncated = true;
    }
}
}

PrivAction::PrivAction(QObject *parent)
    : QObject(parent)
{
    connect(&m_check, &QFutureWatcherBase::finished, this, &PrivAction::launchAfterCheck);
    m_notifyRenew.setSingleShot(true);
    m_notifyRenew.setInterval(3500);
    connect(&m_notifyRenew, &QTimer::timeout, this, &PrivAction::sendFinishingNotification);
}

PrivAction::~PrivAction()
{
    if (m_check.isRunning())
        m_check.waitForFinished();
    if (m_process && m_process->state() != QProcess::NotRunning)
        m_process->waitForFinished(-1);
    clearFinishingNotification();
}

bool PrivAction::start(Priv::Request request, const PrivEnvironment &env)
{
    if (m_running)
        return false;
    if (request.nonce.empty()) {
        const auto nonce = Priv::generateNonce();
        if (!nonce)
            return false;
        request.nonce = *nonce;
    }
    m_running = true;
    m_request = std::move(request);
    m_action = m_request.action;
    m_stdout.clear();
    m_stderr.clear();
    m_stdoutTruncated = false;
    m_stderrTruncated = false;
    m_finishingNotified = false;
    Q_EMIT started(m_action);
    m_check.setFuture(QtConcurrent::run(checkOnWorker, env));
    return true;
}

void PrivAction::launchAfterCheck()
{
    if (!m_running)
        return;
    const auto check = m_check.result();
    if (!check.ok) {
        complete(Priv::Outcome::Preflight, check.reason);
        return;
    }
    const auto spec = privLaunchSpec(m_request);
    if (!spec.valid()) {
        complete(Priv::Outcome::Preflight, {});
        return;
    }
    m_process = new QProcess(this);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &PrivAction::drainStdout);
    connect(m_process, &QProcess::readyReadStandardError, this, &PrivAction::drainStderr);
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart && m_running)
            complete(Priv::Outcome::Uncertain, m_process ? m_process->errorString() : QString());
    });
    connect(m_process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this](int code, QProcess::ExitStatus status) {
                if (!m_running)
                    return;
                drainStdout();
                drainStderr();
                const auto outcome = Priv::parseOutcome(
                    status == QProcess::NormalExit, code,
                    std::string_view(m_stdout.constData(), static_cast<size_t>(m_stdout.size())),
                    m_stdoutTruncated || m_stderrTruncated, m_request.nonce);
                complete(outcome, QString::fromUtf8(m_stderr));
            });
    m_process->start(spec.program, spec.arguments);
}

void PrivAction::drainStdout()
{
    if (!m_process)
        return;
    auto chunk = m_process->readAllStandardOutput();
    drainBounded(chunk, m_stdout, Priv::stdoutLimit, m_stdoutTruncated);
}

void PrivAction::drainStderr()
{
    if (!m_process)
        return;
    auto chunk = m_process->readAllStandardError();
    drainBounded(chunk, m_stderr, Priv::stderrLimit, m_stderrTruncated);
}

void PrivAction::complete(Priv::Outcome outcome, const QString &diagnostic)
{
    if (!m_running)
        return;
    m_running = false;
    if (m_process) {
        m_process->disconnect(this);
        m_process->deleteLater();
        m_process = nullptr;
    }
    clearFinishingNotification();
    Q_EMIT finished(m_action, outcome, diagnostic);
}

void PrivAction::notifyFinishing()
{
    if (!m_running || m_finishingNotified)
        return;
    m_finishingNotified = true;
    const auto text = tr("Finishing a system change…");
    if (m_notifyHook) {
        m_notifyHook(text);
        return;
    }
    sendFinishingNotification();
}

void PrivAction::sendFinishingNotification()
{
    // #342: never send a second creation while waiting for the first ID.
    // If renewal falls due meanwhile, the reply will see the inactive timer.
    if (!m_running || !m_finishingNotified || m_notifyHook || m_notifyCall != NotifyCall::Idle)
        return;
    m_notifyRenew.start();
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;
    // Use a finite expiry (5 s) renewed while running so a delayed D-Bus reply
    // or sudden exit can never leave a permanent notification behind (#340).
    auto call = QDBusMessage::createMethodCall(
        u"org.freedesktop.Notifications"_s, u"/org/freedesktop/Notifications"_s,
        u"org.freedesktop.Notifications"_s, u"Notify"_s);
    const quint32 replacesId = m_notificationId;
    call << tr("Platinum Task Manager") << replacesId << u"io.github.orlfman.PlatinumTaskManager"_s
         << tr("Platinum Task Manager") << tr("Finishing a system change…")
         << QStringList() << QVariantMap() << qint32(5000);
    m_notifyCall = NotifyCall::Pending;
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, replacesId] {
        const bool superseded = m_notifyCall == NotifyCall::Superseded;
        m_notifyCall = NotifyCall::Idle;
        QDBusPendingReply<quint32> reply = *watcher;
        watcher->deleteLater();
        if (reply.isValid()) {
            if (!superseded)
                m_notificationId = reply.value();
            else if (reply.value() != replacesId)
                closeNotification(reply.value()); // clear already closed replacesId
        }
        if (!m_notifyRenew.isActive())
            sendFinishingNotification();
    });
}

void PrivAction::clearFinishingNotification()
{
    m_notifyRenew.stop();
    m_finishingNotified = false;
    // A reactivation can be followed by another Quit before the reply.
    // Discard the previous ID even if a new notification is now wanted.
    if (m_notifyCall == NotifyCall::Pending)
        m_notifyCall = NotifyCall::Superseded;
    closeNotification(m_notificationId);
    m_notificationId = 0;
}
}
