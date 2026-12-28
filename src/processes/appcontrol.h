// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "loginsessions.h"
#include "procdata.h"
#include "data/systemdata.h"

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <stop_token>
#include <utility>

namespace About
{
inline constexpr QLatin1StringView TaskManagerId("io.github.orlfman.PlatinumTaskManager");

struct GraphicalDisplays {
    QByteArray wayland;
    QByteArray x11;
    bool valid = true;
};

struct DesktopPeers {
    int sessionBus = 0;
    QSet<int> windowServers;
    int sessionLeader = 0;
};

struct DesktopCriticalSource {
    LoginSessions::Lookup session;
    QString cgroupRoot;
    // Graphical login scopes always need the display peers, even with session.slice.
    std::function<DesktopPeers(bool includeWindowing)> peers;
    std::shared_ptr<MemoryCollector> apps{};
};

enum class DesktopCritical { None, Manager, SessionSlice, SessionScope, BackgroundService, SessionBus, Windowing };

struct EndTaskSource {
    QString procRoot;
    uint uid = 0;
    std::function<int()> graphicalSessions;
    std::function<int(int pid)> openPidfd;
    std::function<int(int fd, int signal)> sendSignal;
    // Scoped PIDs can change rows without leaving a shared unit.
    std::function<QSet<QString>(const QString &id, const QHash<QString, QString> &scopes)> attributedPids;
    DesktopCriticalSource desktop{};
};

struct EndTargets;
struct PreparedProcess;

enum class ProcessActionResult { Ready, Exited, Unverified, SendFailed, Cancelled };

struct ProcessPreparation {
    ProcessActionResult result = ProcessActionResult::Unverified;
    std::shared_ptr<const PreparedProcess> target;
    DesktopCritical critical = DesktopCritical::None;
};

struct EndSkips {
    int identity = 0;
    int session = 0;
    int total() const { return identity + session; }
};

struct EndResult {
    int ended = 0;
    int failed = 0;
    EndSkips skipped;
};

// Close can be cancelled while the worker rechecks process identity.
class SignalGuard {
public:
    explicit SignalGuard(std::stop_token teardown) : m_teardown(std::move(teardown)) {}
    void cancel();
    int deliver(const std::function<int(int, int)> &send, int fd, int number);
    bool cancelled() const { return m_teardown.stop_requested() || m_cancelled.load(); }

private:
    std::stop_token m_teardown;
    std::atomic_bool m_cancelled = false;
    std::mutex m_delivery;
};

GraphicalDisplays graphicalDisplays(const QByteArray &environment);
GraphicalDisplays currentGraphicalDisplays();
int graphicalSessionCount(const LoginSessions &sessions, uint uid);
EndTaskSource systemEndTaskSource(const SystemPaths &paths, std::shared_ptr<MemoryCollector> collector = {});

std::shared_ptr<const EndTargets> prepareEndTask(const AppMemory &app, const GraphicalDisplays &displays,
                                                const EndTaskSource &source, std::stop_token stop = {});
DesktopCritical desktopCritical(int pid, const EndTaskSource &source);
ProcessPreparation prepareProcess(ProcessIdentity identity, const EndTaskSource &source, SignalGuard &guard);
ProcessActionResult actOnProcess(const PreparedProcess &process, int number, SignalGuard &guard);

int endTargetCount(const EndTargets &targets);
EndSkips endTargetSkips(const EndTargets &targets);
QSet<int> otherTargetPids(const EndTargets &targets);
bool needsWindowRecheck(const EndTargets &targets);
QSet<int> recheckWindowPids(const EndTargets &targets);
bool isLiveTarget(const EndTargets &targets, int pid);
EndResult signalTargets(const EndTargets &targets, int signal, SignalGuard *guard = nullptr);
EndResult endTask(const EndTargets &targets);
}
