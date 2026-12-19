// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "processes/procpage.h"

#include <QContextMenuEvent>
#include <QFile>
#include <QHeaderView>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSemaphore>
#include <QTemporaryDir>
#include <QLabel>
#include <QLineEdit>
#include <QSortFilterProxyModel>
#include <QTableView>
#include <QTranslator>
#include <QtTest>

#include <algorithm>
#include <atomic>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <sys/eventfd.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace About;
using namespace Qt::StringLiterals;

static std::atomic<ino_t> trackedInode{0};
static std::atomic_int trackedReads{0};

extern "C" ssize_t __real_readlinkat(int, const char *, char *, size_t);
extern "C" int __real_fstat(int, struct stat *);
extern "C" ssize_t __real_read(int, void *, size_t);

extern "C" ssize_t __wrap_readlinkat(int fd, const char *file, char *buffer, size_t size)
{
    if (std::strcmp(file, "exe") == 0 && faccessat(fd, "locked-exe", F_OK, 0) == 0) {
        errno = EACCES;
        return -1;
    }
    return __real_readlinkat(fd, file, buffer, size);
}

extern "C" int __wrap_fstat(int fd, struct stat *info)
{
    const auto result = __real_fstat(fd, info);
    if (result == 0 && S_ISDIR(info->st_mode) && faccessat(fd, "other-owner", F_OK, 0) == 0)
        ++info->st_uid;
    return result;
}

extern "C" ssize_t __wrap_read(int fd, void *buffer, size_t size)
{
    if (const auto inode = trackedInode.load()) {
        struct stat info{};
        if (__real_fstat(fd, &info) == 0 && info.st_ino == inode)
            ++trackedReads;
    }
    return __real_read(fd, buffer, size);
}

namespace
{
constexpr ProcessMemory pss(quint64 kib) { return {ProcessMemorySource::Pss, ProcessMemoryReason::None, kib}; }
constexpr ProcessMemory rss(quint64 kib) { return {ProcessMemorySource::Rss, ProcessMemoryReason::AccessDenied, kib}; }

QList<ProcessRow> rows()
{
    return {{{22, 40}, u"Alpha"_s, u"/fixture/alpha"_s, 'R', 11, 4.0, rss(126362), {}, {}, {}},
            {{11, 60}, u"alpha"_s, {}, 'Z', 1, {}, {ProcessMemorySource::Hidden, ProcessMemoryReason::NoAddressSpace, 0},
                 u"studio"_s, u"Studio"_s, {}},
            {{33, 50}, u"Beta"_s, u"/fixture/beta"_s, 'S', 4, 6.0, pss(10), u"editor"_s, u"Editor"_s, {}},
            {{44, 70}, u"Gamma"_s, {}, 'D', 4, 1.0, pss(2097152), {}, {}, {}}};
}

struct View {
    ProcessPage page;
    QTableView *table = page.findChild<QTableView *>();
    QLineEdit *filter = page.findChild<QLineEdit *>();
    QSortFilterProxyModel *proxy = qobject_cast<QSortFilterProxyModel *>(table->model());

    QList<uint> pids() const
    {
        QList<uint> pids;
        for (int row = 0; row < proxy->rowCount(); ++row)
            pids.append(proxy->index(row, 1).data().toString().toUInt());
        return pids;
    }
};

struct ActionFixture {
    QTemporaryDir root;
    EndTaskSource source;
    QHash<int, int> handles;
    QList<QPair<int, int>> signalsSent;
    std::atomic_int opens{0};
    int openError = 0;
    int sendError = 0;
    QSemaphore *holdOpen = nullptr;

    ActionFixture()
    {
        source.procRoot = root.filePath(u"proc"_s);
        source.uid = getuid();
        source.desktop.logindRoot = root.filePath(u"logind"_s);
        source.desktop.cgroupRoot = root.filePath(u"cgroup"_s);
        source.openPidfd = [this](int pid) {
            ++opens;
            if (holdOpen && !holdOpen->tryAcquire(1, 5000)) {
                errno = ETIMEDOUT;
                return -1;
            }
            if (openError) {
                errno = openError;
                return -1;
            }
            const int fd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
            if (fd >= 0)
                handles[pid] = fd;
            return fd;
        };
        source.sendSignal = [this](int fd, int number) {
            signalsSent.append({handles.key(fd), number});
            if (!sendError)
                return 0;
            errno = sendError;
            return -1;
        };
        write(u"image"_s, "fake executable");
        write(u"image2"_s, "second fake executable");
    }

    void write(const QString &path, const QByteArray &bytes)
    {
        const auto filename = root.filePath(path);
        QVERIFY(QDir().mkpath(QFileInfo(filename).absolutePath()));
        QFile file(filename);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QCOMPARE(file.write(bytes), bytes.size());
    }

    void proc(int pid, const QString &file, const QByteArray &bytes)
    {
        write(u"proc/%1/"_s.arg(pid) + file, bytes);
    }

    void statLine(ProcessIdentity id, QByteArray comm = "made)up", int parent = 2, int leader = 2)
    {
        const auto stat = QByteArray::number(id.pid) + " (" + comm + ") S " + QByteArray::number(parent)
            + " 1 " + QByteArray::number(leader) + " 0 0 0 0 0 0 0 0 0 0 0 20 0 1 0 "
            + QByteArray::number(id.startTime) + " 4096 1\n";
        proc(id.pid, u"stat"_s, stat);
    }

    void credentials(int pid, int tgid, uint real, uint effective, uint saved)
    {
        const auto line = "Tgid:\t" + QByteArray::number(tgid) + "\nPid:\t" + QByteArray::number(pid)
            + "\nUid:\t" + QByteArray::number(real) + '\t' + QByteArray::number(effective) + '\t'
            + QByteArray::number(saved) + "\t" + QByteArray::number(source.uid) + '\n';
        proc(pid, u"status"_s, line);
    }

    void image(int pid, const QString &name)
    {
        const auto link = root.filePath(u"proc/%1/exe"_s.arg(pid));
        if (QFileInfo(link).isSymLink())
            QVERIFY(QFile::remove(link));
        QVERIFY(QFile::link(root.filePath(name), link));
    }

    void process(ProcessIdentity id)
    {
        statLine(id);
        credentials(id.pid, id.pid, source.uid, source.uid, source.uid);
        proc(id.pid, u"cmdline"_s, "made-up\0fixture\0"_ba);
        image(id.pid, u"image"_s);
    }

    QByteArray unit(const QByteArray &tail) const
    {
        const auto uid = QByteArray::number(source.uid);
        return "0::/user.slice/user-" + uid + ".slice/user@" + uid + ".service/" + tail + '\n';
    }
};

bool startChild(QProcess &process, const QString &mode = u"normal"_s)
{
    process.start(QCoreApplication::applicationFilePath(), {u"--test-child"_s, mode});
    return process.waitForStarted() && process.waitForReadyRead() && process.readAllStandardOutput() == "ready\n";
}

ProcessIdentity childIdentity(const QProcess &child)
{
    const uint pid = child.processId();
    const int fd = open(QFile::encodeName(u"/proc/%1"_s.arg(pid)).constData(), O_DIRECTORY | O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return {};
    const auto info = readProcessControlStat(fd);
    close(fd);
    return {pid, info ? info->startTime : 0};
}

QMessageBox *visibleMessage(ProcessPage &page, const QString &name = u"processConfirmation"_s)
{
    for (auto *message : page.findChildren<QMessageBox *>(name))
        if (message->isVisible())
            return message;
    return nullptr;
}

QMenu *visibleMenu(ProcessPage &page)
{
    for (auto *menu : page.findChildren<QMenu *>(u"processMenu"_s))
        if (menu->isVisible())
            return menu;
    return nullptr;
}

void rightClick(QTableView *table, int row)
{
    const auto local = table->visualRect(table->model()->index(row, 0)).center();
    QContextMenuEvent event(QContextMenuEvent::Mouse, local, table->viewport()->mapToGlobal(local));
    QApplication::sendEvent(table->viewport(), &event);
}

void acceptDestructive(QMessageBox *confirm)
{
    for (auto *button : confirm->buttons()) {
        if (confirm->buttonRole(button) == QMessageBox::DestructiveRole) {
            button->click();
            return;
        }
    }
    QFAIL("Confirmation needs a destructive button");
}
}

class ProcessPageTest final : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void processIdentity_data()
    {
        QTest::addColumn<QByteArray>("change");
        QTest::addColumn<ProcessActionResult>("expected");
        QTest::addColumn<bool>("prepared");
        const auto add = [](const char *name, ProcessActionResult status, bool prepared = true) {
            QTest::newRow(name) << QByteArray(name) << status << prepared;
        };
        add("reuse", ProcessActionResult::Exited);
        add("changed-start", ProcessActionResult::Unverified);
        add("exec-path", ProcessActionResult::Unverified);
        add("exec-inode", ProcessActionResult::Unverified);
        add("saved-uid", ProcessActionResult::Unverified);
        add("real-uid", ProcessActionResult::Unverified);
        add("effective-uid", ProcessActionResult::Unverified);
        add("thread", ProcessActionResult::Unverified, false);
        add("thread-pidfd", ProcessActionResult::Unverified, false);
        add("pid-zero", ProcessActionResult::Unverified, false);
        add("pid-one", ProcessActionResult::Unverified, false);
        add("owner", ProcessActionResult::Unverified);
        add("vanished", ProcessActionResult::Exited, false);
        add("signal-esrch", ProcessActionResult::Exited);
        add("signal-eperm", ProcessActionResult::SendFailed);
        add("locked-match", ProcessActionResult::Ready);
        add("locked-comm", ProcessActionResult::Unverified);
        add("locked-command", ProcessActionResult::Unverified);
        add("locked-becomes-readable", ProcessActionResult::Unverified);
        add("readable-becomes-locked", ProcessActionResult::Unverified);
        add("becomes-critical", ProcessActionResult::Unverified);
        add("cancelled", ProcessActionResult::Cancelled);
    }

    void processIdentity()
    {
        QFETCH(QByteArray, change);
        QFETCH(ProcessActionResult, expected);
        QFETCH(bool, prepared);
        ActionFixture fixture;
        ProcessIdentity id{22, 40};
        fixture.process(id);
        if (change.startsWith("locked"))
            fixture.proc(id.pid, u"locked-exe"_s, {});
        if (change == "thread")
            fixture.credentials(id.pid, id.pid + 1, fixture.source.uid, fixture.source.uid, fixture.source.uid);
        if (change == "thread-pidfd")
            fixture.openError = EINVAL;
        if (change == "vanished")
            fixture.openError = ESRCH;
        if (change == "pid-zero" || change == "pid-one")
            id.pid = change == "pid-one";
        SignalGuard guard({});
        const auto result = prepareProcess(id, fixture.source, guard);
        QCOMPARE(bool(result.target), prepared);
        if (!prepared) {
            QCOMPARE(result.result, expected);
            QVERIFY(fixture.signalsSent.isEmpty());
            if (id.pid <= 1)
                QCOMPARE(fixture.opens.load(), 0);
            return;
        }
        QCOMPARE(result.result, ProcessActionResult::Ready);
        const auto uid = fixture.source.uid;
        if (change == "reuse" || change == "changed-start") {
            fixture.statLine({id.pid, id.startTime + 1});
            if (change == "reuse")
                QCOMPARE(eventfd_write(fixture.handles.value(id.pid), 1), 0);
        } else if (change == "exec-path") {
            fixture.image(id.pid, u"image2"_s);
        } else if (change == "exec-inode") {
            QVERIFY(QFile::rename(fixture.root.filePath(u"image"_s), fixture.root.filePath(u"previous"_s)));
            fixture.write(u"image"_s, "replacement");
        } else if (change.endsWith("-uid")) {
            fixture.credentials(id.pid, id.pid, uid + (change == "real-uid"),
                                uid + (change == "effective-uid"), uid + (change == "saved-uid"));
        } else if (change == "owner") {
            fixture.proc(id.pid, u"other-owner"_s, {});
        } else if (change == "signal-esrch") {
            fixture.sendError = ESRCH;
        } else if (change == "signal-eperm") {
            fixture.sendError = EPERM;
        } else if (change == "locked-comm") {
            fixture.statLine(id, "new comm");
        } else if (change == "locked-command") {
            fixture.proc(id.pid, u"cmdline"_s, "made-up\0different\0"_ba);
        } else if (change == "locked-becomes-readable") {
            QVERIFY(QFile::remove(fixture.root.filePath(u"proc/22/locked-exe"_s)));
        } else if (change == "readable-becomes-locked") {
            fixture.proc(id.pid, u"locked-exe"_s, {});
        } else if (change == "becomes-critical") {
            fixture.proc(id.pid, u"cgroup"_s, fixture.unit("session.slice/window.service"));
        } else if (change == "cancelled") {
            guard.cancel();
        }
        QCOMPARE(actOnProcess(*result.target, SIGKILL, guard), expected);
        const bool attempted = change.startsWith("signal-") || change == "locked-match";
        QCOMPARE(fixture.signalsSent.size(), int(attempted));
        if (attempted)
            QCOMPARE(fixture.signalsSent.front(), qMakePair(int(id.pid), SIGKILL));
    }

    void criticalCategories_data()
    {
        QTest::addColumn<QByteArray>("unit");
        QTest::addColumn<DesktopCritical>("expected");
        QTest::newRow("manager") << QByteArray("init.scope") << DesktopCritical::Manager;
        QTest::newRow("session-slice") << QByteArray("session.slice/windowing.service") << DesktopCritical::SessionSlice;
        QTest::newRow("wayland-scope") << QByteArray("/session-a.scope") << DesktopCritical::SessionScope;
        QTest::newRow("x11-scope") << QByteArray("/session-b.scope") << DesktopCritical::SessionScope;
        QTest::newRow("tty-scope") << QByteArray("/session-c.scope") << DesktopCritical::None;
        QTest::newRow("other-uid") << QByteArray("/session-d.scope") << DesktopCritical::None;
        QTest::newRow("polkit") << QByteArray("background.slice/plasma-polkit-agent.service") << DesktopCritical::BackgroundService;
        QTest::newRow("background") << QByteArray("background.slice/plasma-power.service") << DesktopCritical::BackgroundService;
        QTest::newRow("session-bus") << QByteArray("session.slice/dbus-broker.service") << DesktopCritical::SessionBus;
        QTest::newRow("ordinary") << QByteArray("app.slice/plasma-polkit-agent.service") << DesktopCritical::None;
        QTest::newRow("window-peer") << QByteArray("window") << DesktopCritical::Windowing;
        QTest::newRow("window-parent") << QByteArray("parent") << DesktopCritical::Windowing;
        QTest::newRow("session-leader") << QByteArray("leader") << DesktopCritical::Windowing;
        QTest::newRow("bus-peer") << QByteArray("bus") << DesktopCritical::SessionBus;
        QTest::newRow("none") << QByteArray() << DesktopCritical::None;
    }

    void criticalCategories()
    {
        QFETCH(QByteArray, unit);
        QFETCH(DesktopCritical, expected);
        ActionFixture fixture;
        fixture.process({22, 40});
        const auto uid = QByteArray::number(fixture.source.uid);
        fixture.write(u"logind/sessions/a"_s, "UID=" + uid + "\nTYPE=wayland\n");
        fixture.write(u"logind/sessions/b"_s, "UID=" + uid + "\nTYPE=x11\n");
        fixture.write(u"logind/sessions/c"_s, "UID=" + uid + "\nTYPE=tty\n");
        fixture.write(u"logind/sessions/d"_s, "UID=" + QByteArray::number(fixture.source.uid + 1) + "\nTYPE=wayland\n");
        if (unit.startsWith('/'))
            fixture.proc(22, u"cgroup"_s, "0::/user.slice/user-" + uid + ".slice" + unit + '\n');
        else if (unit.contains('/') || unit == "init.scope")
            fixture.proc(22, u"cgroup"_s, fixture.unit(unit));
        else
            fixture.source.desktop.logindRoot.clear();
        if (unit == "parent")
            fixture.statLine({23, 50}, "fake server", 22, 20);
        fixture.source.desktop.peers = [&](bool windowing) {
            if (!windowing)
                return DesktopPeers{};
            DesktopPeers peers;
            if (unit == "window" || unit.startsWith("app.slice"))
                peers.windowServers.insert(22);
            if (unit == "parent")
                peers.windowServers.insert(23);
            if (unit == "leader")
                peers.sessionLeader = 22;
            if (unit == "bus")
                peers.sessionBus = 22;
            return peers;
        };
        QCOMPARE(desktopCritical(22, fixture.source), expected);
    }

    void processMenuAndConfirm()
    {
        ActionFixture fixture;
        fixture.process({22, 40});
        View view;
        view.page.setActions([&] { return fixture.source; }, {});
        view.page.resize(600, 320);
        view.page.applySample(rows());
        view.page.show();
        view.page.activateWindow();
        view.table->setFocus();
        QTRY_VERIFY(view.table->hasFocus());
        const int target = view.pids().indexOf(22);
        rightClick(view.table, target);
        QTRY_VERIFY(visibleMenu(view.page));
        auto *menu = visibleMenu(view.page);
        QVERIFY(menu->toolTipsVisible());
        QCOMPARE(menu->actions().size(), 3);
        QSignalSpy refresh(&view.page, &ProcessPage::actionRefreshRequested);
        menu->setActiveAction(menu->actions()[0]);
        QTest::keyClick(menu, Qt::Key_Return);
        QTRY_COMPARE(refresh.size(), 1);
        QVERIFY(!visibleMessage(view.page));
        QCOMPARE(fixture.signalsSent, (QList{qMakePair(22, SIGTERM)}));

        fixture.proc(22, u"cgroup"_s, fixture.unit("background.slice/plasma-polkit-agent.service"));
        for (const bool ask : {true, false}) {
            view.page.activateWindow();
            view.table->setFocus();
            QTRY_VERIFY(view.table->hasFocus());
            QTest::keyClick(view.table, Qt::Key_F10, Qt::ShiftModifier);
            QTRY_VERIFY(visibleMenu(view.page));
            menu = visibleMenu(view.page);
            menu->setActiveAction(menu->actions()[ask ? 0 : 1]);
            QTest::keyClick(menu, Qt::Key_Return);
            QTRY_VERIFY(visibleMessage(view.page));
            auto *confirm = visibleMessage(view.page);
            QCOMPARE(confirm->windowTitle(), ask ? u"Ask to Quit"_s : u"End Process"_s);
            QVERIFY(confirm->text().contains(u"Alpha (PID 22)"));
            QVERIFY(confirm->informativeText().contains(u"end or break your desktop session"));
            QVERIFY(confirm->informativeText().contains(u"Unsaved work in every app"));
            QCOMPARE(confirm->defaultButton(), confirm->button(QMessageBox::Cancel));
            QTest::keyClick(confirm, Qt::Key_Return);
            QTRY_VERIFY(!visibleMessage(view.page));
            QCOMPARE(fixture.signalsSent.size(), 1);
        }
    }

    void processConfirmationPreservesPlaceholders_data()
    {
        QTest::addColumn<bool>("askToQuit");
        QTest::newRow("critical-ask-to-quit") << true;
        QTest::newRow("end-process") << false;
    }

    void processConfirmationPreservesPlaceholders()
    {
        QFETCH(bool, askToQuit);
        ActionFixture fixture;
        fixture.process({22, 40});
        if (askToQuit)
            fixture.proc(22, u"cgroup"_s, fixture.unit("background.slice/plasma-polkit-agent.service"));

        auto sample = rows();
        sample[0].name = u"Example %1 %2 %%"_s;
        View view;
        view.page.setActions([&] { return fixture.source; }, {});
        view.page.resize(600, 320);
        view.page.applySample(sample);
        view.page.show();
        rightClick(view.table, view.pids().indexOf(22));
        QTRY_VERIFY(visibleMenu(view.page));
        auto *menu = visibleMenu(view.page);
        menu->setActiveAction(menu->actions()[askToQuit ? 0 : 1]);
        QTest::keyClick(menu, Qt::Key_Return);

        QTRY_VERIFY(visibleMessage(view.page));
        auto *confirm = visibleMessage(view.page);
        QCOMPARE(confirm->text(), askToQuit ? u"Ask Example %1 %2 %% (PID 22) to quit?"_s
                                            : u"End Example %1 %2 %% (PID 22)?"_s);
        confirm->button(QMessageBox::Cancel)->click();
        QVERIFY(fixture.signalsSent.isEmpty());
    }

    void processKeysAndPin()
    {
        ActionFixture fixture;
        fixture.process({22, 40});
        fixture.process({33, 50});
        View view;
        view.page.setActions([&] { return fixture.source; }, {});
        view.page.resize(600, 320);
        auto sample = rows();
        view.page.applySample(sample);
        view.page.show();
        view.filter->setText(u"xAlpha"_s);
        view.filter->setFocus();
        QTRY_VERIFY(view.filter->hasFocus());
        view.filter->setCursorPosition(0);
        QTest::keyClick(view.filter, Qt::Key_Delete);
        QCOMPARE(view.filter->text(), u"Alpha"_s);
        QCOMPARE(fixture.opens.load(), 0);
        view.filter->clear();
        const auto select = [&](uint pid) { view.table->selectRow(view.pids().indexOf(pid)); };
        view.page.activateWindow();
        view.table->setFocus();
        QTRY_VERIFY(view.table->hasFocus());
        select(22);
        QTest::keyClick(view.table, Qt::Key_Menu);
        QTRY_VERIFY(visibleMenu(view.page));
        view.table->sortByColumn(1, Qt::DescendingOrder);
        sample[0].cpuPercent = 7.2;
        view.page.applySample(sample);
        QVERIFY(visibleMenu(view.page));
        select(33);
        QTRY_VERIFY(!visibleMenu(view.page));
        QCoreApplication::processEvents();

        select(22);
        view.page.activateWindow();
        view.table->setFocus();
        QTRY_VERIFY(view.table->hasFocus());
        QTest::keyClick(view.table, Qt::Key_Delete);
        QTRY_VERIFY(visibleMessage(view.page));
        auto *confirm = visibleMessage(view.page);
        QVERIFY(confirm->text().contains(u"PID 22"));
        QCOMPARE(confirm->defaultButton(), confirm->button(QMessageBox::Cancel));
        QVERIFY(!confirm->informativeText().contains(u"desktop session"));
        view.table->sortByColumn(0, Qt::AscendingOrder);
        sample[0].name = u"Changed name"_s;
        view.page.applySample(sample);
        QCOMPARE(visibleMessage(view.page), confirm);
        QTest::keyClick(view.table, Qt::Key_Delete);
        QCOMPARE(fixture.opens.load(), 1);
        view.filter->setText(u"Beta"_s);
        QTRY_VERIFY(!visibleMessage(view.page));
        QVERIFY(fixture.signalsSent.isEmpty());
        view.filter->clear();

        select(22);
        view.page.activateWindow();
        view.table->setFocus();
        QTRY_VERIFY(view.table->hasFocus());
        QTest::keyClick(view.table, Qt::Key_Delete);
        QTRY_VERIFY(visibleMessage(view.page));
        auto reused = sample;
        reused[0].identity.startTime++;
        view.page.applySample(reused);
        QTRY_VERIFY(!visibleMessage(view.page));
        QVERIFY(fixture.signalsSent.isEmpty());

        QSemaphore release;
        fixture.holdOpen = &release;
        select(33);
        view.page.activateWindow();
        view.table->setFocus();
        QTRY_VERIFY(view.table->hasFocus());
        QTest::keyClick(view.table, Qt::Key_Delete);
        QTRY_COMPARE(fixture.opens.load(), 3);
        select(22);
        QTest::keyClick(view.table, Qt::Key_Delete);
        release.release();
        QTest::qWait(80);
        QCOMPARE(fixture.opens.load(), 3);
        QVERIFY(!visibleMessage(view.page));
        QVERIFY(fixture.signalsSent.isEmpty());
    }

    void deadAndCommandLine()
    {
        ActionFixture fixture;
        fixture.process({22, 40});
        const auto commandPath = fixture.root.filePath(u"proc/22/cmdline"_s);
        struct stat info{};
        QCOMPARE(stat(QFile::encodeName(commandPath).constData(), &info), 0);
        trackedInode = info.st_ino;
        trackedReads = 0;
        const auto reset = qScopeGuard([] { trackedInode = 0; });
        fixture.proc(22, u"cmdline"_s, u"demo\0word\u202e\n"_s.toUtf8() + QByteArray(8700, 'a'));
        View view;
        view.page.setActions([&] { return fixture.source; }, {});
        view.page.resize(600, 320);
        view.page.show();
        auto sample = rows();
        for (const char state : {'Z', 'X', 'x', 'S'}) {
            sample[0].state = state;
            view.page.applySample(sample);
            view.table->selectRow(view.pids().indexOf(22));
            view.page.activateWindow();
            view.table->setFocus();
            QTRY_VERIFY(view.table->hasFocus());
            if (state != 'S') {
                QTest::keyClick(view.table, Qt::Key_Delete);
                QCOMPARE(fixture.opens.load(), 0);
                QVERIFY(!visibleMessage(view.page));
            }
            QTest::keyClick(view.table, Qt::Key_Menu);
            QTRY_VERIFY(visibleMenu(view.page));
            auto *menu = visibleMenu(view.page);
            for (const auto *action : menu->actions()) {
                QCOMPARE(action->isEnabled(), state == 'S');
                if (state != 'S')
                    QVERIFY(!action->toolTip().isEmpty() && action->toolTip() != action->text());
            }
            QCOMPARE(trackedReads.load(), 0);
            if (state != 'S') {
                QTest::keyClick(menu, Qt::Key_Escape);
                QCoreApplication::processEvents();
            }
        }
        for (int attempt = 0; attempt < 2; ++attempt) {
            if (attempt) {
                fixture.proc(22, u"cmdline"_s, "fresh\0value\0"_ba);
                view.page.activateWindow();
                view.table->setFocus();
                QTRY_VERIFY(view.table->hasFocus());
                QTest::keyClick(view.table, Qt::Key_Menu);
                QTRY_VERIFY(visibleMenu(view.page));
            }
            auto *menu = visibleMenu(view.page);
            menu->actions()[2]->trigger();
            QTRY_VERIFY(view.page.findChild<QPlainTextEdit *>());
            auto *edit = view.page.findChild<QPlainTextEdit *>();
            QVERIFY(edit->isReadOnly());
            QCOMPARE(edit->toPlainText(), attempt ? u"fresh value"_s
                                                 : u"demo word"_s + QString(502, u'a') + u'…');
            QCOMPARE(trackedReads.load(), attempt + 1);
            edit->selectAll();
            QVERIFY(edit->textCursor().hasSelection());
            qobject_cast<QDialog *>(edit->window())->reject();
            QTRY_VERIFY(!view.page.findChild<QPlainTextEdit *>());
        }
        QVERIFY(QFile::remove(commandPath));
        view.page.activateWindow();
        view.table->setFocus();
        QTRY_VERIFY(view.table->hasFocus());
        QTest::keyClick(view.table, Qt::Key_Menu);
        QTRY_VERIFY(visibleMenu(view.page));
        const auto *action = visibleMenu(view.page)->actions()[2];
        QVERIFY(!action->isEnabled() && action->toolTip().contains(u"unavailable"));
    }

    void ownProcessAndFeedback()
    {
        ActionFixture fixture;
        auto sample = rows();
        const uint self = getpid();
        sample[0].identity.pid = self;
        sample[0].name = u"Fixture own row"_s;
        fixture.process(sample[0].identity);
        View view;
        int quits = 0;
        view.page.setActions([&] { return fixture.source; }, [&] { ++quits; });
        view.page.resize(600, 320);
        view.page.show();
        view.page.applySample(sample);
        view.table->selectRow(view.pids().indexOf(self));
        view.page.activateWindow();
        view.table->setFocus();
        QTRY_VERIFY(view.table->hasFocus());
        QTest::keyClick(view.table, Qt::Key_Menu);
        QTRY_VERIFY(visibleMenu(view.page));
        visibleMenu(view.page)->actions()[0]->trigger();
        QTRY_COMPARE(quits, 1);
        QVERIFY(fixture.signalsSent.isEmpty());
        for (const int error : {0, ESRCH, EPERM}) {
            fixture.sendError = error;
            view.page.activateWindow();
            view.table->setFocus();
            QTRY_VERIFY(view.table->hasFocus());
            QTest::keyClick(view.table, Qt::Key_Delete);
            QTRY_VERIFY(visibleMessage(view.page));
            QSignalSpy refresh(&view.page, &ProcessPage::actionRefreshRequested);
            acceptDestructive(visibleMessage(view.page));
            if (error == EPERM) {
                QTRY_VERIFY(visibleMessage(view.page, u"processActionError"_s));
                visibleMessage(view.page, u"processActionError"_s)->reject();
            } else {
                QTRY_COMPARE(refresh.size(), 1);
                QVERIFY(!visibleMessage(view.page, u"processActionError"_s));
            }
            QCOMPARE(fixture.signalsSent.back(), qMakePair(int(self), SIGKILL));
        }
        QCOMPARE(quits, 1);
    }


    void realProcessActions()
    {
        QProcess term, killed, locked, sibling;
        const auto cleanup = qScopeGuard([&] {
            for (auto *child : {&term, &killed, &locked, &sibling}) {
                if (child->state() != QProcess::NotRunning) {
                    child->kill();
                    child->waitForFinished();
                }
            }
        });
        QVERIFY(startChild(term, u"term-handler"_s));
        QVERIFY(startChild(killed));
        QVERIFY(startChild(locked, u"locked"_s));
        QVERIFY(startChild(sibling));
        auto source = systemEndTaskSource(systemPaths());
        source.desktop = {};
        const auto valid = QList{childIdentity(term), childIdentity(killed), childIdentity(locked)};
        QVERIFY(valid[0].startTime && valid[1].startTime && valid[2].startTime);
        // Restrict the real open seam to children spawned by this test.
        source.openPidfd = [openPidfd = source.openPidfd, valid](int pid) {
            if (std::ranges::any_of(valid, [pid](ProcessIdentity id) { return int(id.pid) == pid; }))
                return openPidfd(pid);
            errno = EINVAL;
            return -1;
        };
        for (auto *child : {&term, &killed, &locked}) {
            const auto target = childIdentity(*child);
            SignalGuard guard({});
            if (child == &locked) {
                char exe[64];
                const auto path = QFile::encodeName(u"/proc/%1/exe"_s.arg(target.pid));
                QCOMPARE(readlink(path.constData(), exe, sizeof(exe)), -1);
                QCOMPARE(errno, EACCES);
            }
            const auto prepared = prepareProcess(target, source, guard);
            QCOMPARE(prepared.result, ProcessActionResult::Ready);
            const int number = child == &term ? SIGTERM : SIGKILL;
            QCOMPARE(actOnProcess(*prepared.target, number, guard), ProcessActionResult::Ready);
            QVERIFY(child->waitForFinished());
            QCOMPARE(child->exitStatus(), child == &term ? QProcess::NormalExit : QProcess::CrashExit);
            QCOMPARE(child->exitCode(), child == &term ? 42 : int(SIGKILL));
        }
        QCOMPARE(sibling.state(), QProcess::Running);
    }

    void recycledPidNamespace()
    {
        struct stat ns{};
        QCOMPARE(stat("/proc/self/ns/pid", &ns), 0);
        const auto namespaceId = QByteArray::number(qulonglong(ns.st_ino));
        const auto outside = qgetenv("PTM_TEST_PROCESSES_OUTSIDE_NAMESPACE");
        if (outside.isEmpty()) {
            const QStringList options{u"--user"_s, u"--map-root-user"_s, u"--pid"_s, u"--fork"_s, u"--mount-proc"_s};
            QProcess probe;
            probe.start(u"unshare"_s, options + QStringList{u"/usr/bin/test"_s, u"-w"_s, u"/proc/sys/kernel/ns_last_pid"_s});
            if (!probe.waitForStarted() || !probe.waitForFinished() || probe.exitCode() != 0)
                QSKIP("Requires an isolated PID namespace with writable ns_last_pid");
            auto env = QProcessEnvironment::systemEnvironment();
            env.insert(u"PTM_TEST_PROCESSES_OUTSIDE_NAMESPACE"_s, QString::fromLatin1(namespaceId));
            QProcess nested;
            nested.setProcessEnvironment(env);
            nested.start(u"unshare"_s, options + QStringList{QCoreApplication::applicationFilePath(),
                                                             u"recycledPidNamespace"_s, u"-platform"_s, u"offscreen"_s});
            QVERIFY(nested.waitForStarted());
            QVERIFY(nested.waitForFinished());
            const auto trace = nested.readAllStandardOutput() + nested.readAllStandardError();
            QVERIFY2(nested.exitCode() == 0 && trace.contains("PASS   : ProcessPageTest::recycledPidNamespace()"),
                     trace.constData());
            return;
        }
        QCOMPARE(getpid(), 1);
        QVERIFY(namespaceId != outside);
        QProcess child;
        const auto cleanup = qScopeGuard([&] {
            if (child.state() != QProcess::NotRunning) {
                child.kill();
                child.waitForFinished();
            }
        });
        QVERIFY(startChild(child));
        const auto id = childIdentity(child);
        SignalGuard guard({});
        auto source = systemEndTaskSource(systemPaths());
        source.desktop = {};
        source.openPidfd = [openPidfd = source.openPidfd, id](int pid) {
            if (uint(pid) == id.pid)
                return openPidfd(pid);
            errno = EINVAL;
            return -1;
        };
        const auto prepared = prepareProcess(id, source, guard);
        QCOMPARE(prepared.result, ProcessActionResult::Ready);
        child.kill();
        QVERIFY(child.waitForFinished());
        QFile last(u"/proc/sys/kernel/ns_last_pid"_s);
        const auto predecessor = QByteArray::number(id.pid - 1);
        QVERIFY(last.open(QIODevice::WriteOnly));
        QCOMPARE(last.write(predecessor), predecessor.size());
        QVERIFY(last.flush());
        last.close();
        QVERIFY(startChild(child));
        QCOMPARE(uint(child.processId()), id.pid);
        QCOMPARE(actOnProcess(*prepared.target, SIGKILL, guard), ProcessActionResult::Exited);
        QCOMPARE(child.state(), QProcess::Running);
    }

    void nativeProcessActions()
    {
        if (QGuiApplication::platformName() != u"wayland"_s)
            QSKIP("Requires approved isolated KWin");
        QProcess term, killed;
        const auto cleanup = qScopeGuard([&] {
            for (auto *child : {&term, &killed}) {
                if (child->state() != QProcess::NotRunning) {
                    child->kill();
                    child->waitForFinished();
                }
            }
        });
        QVERIFY(startChild(term, u"term-handler"_s));
        QVERIFY(startChild(killed));
        auto source = systemEndTaskSource(systemPaths());
        auto sample = rows().mid(0, 2);
        sample[0].identity = childIdentity(term);
        sample[1].identity = childIdentity(killed);
        sample[1].state = 'S';
        source.openPidfd = [send = source.openPidfd, first = sample[0].identity.pid,
                            second = sample[1].identity.pid](int pid) {
            if (uint(pid) == first || uint(pid) == second)
                return send(pid);
            errno = EINVAL;
            return -1;
        };
        View view;
        view.page.setActions([&] { return source; }, {});
        view.page.resize(600, 320);
        view.page.applySample(sample);
        const auto pointer = qEnvironmentVariable("PTM_TEST_NATIVE_POINTER");
        if (pointer.isEmpty() || qgetenv("WAYLAND_DISPLAY") != "ptm-processes-step3-test")
            QSKIP("Requires the private virtual KWin input driver");
        view.page.showFullScreen();
        QVERIFY(QTest::qWaitForWindowExposed(&view.page));
        for (auto *child : {&term, &killed}) {
            const bool ask = child == &term;
            const auto index = view.proxy->index(view.pids().indexOf(uint(child->processId())), 0);
            const auto pos = view.table->viewport()->mapToGlobal(view.table->visualRect(index).center());
            QProcess input;
            input.start(pointer, {QString::number(pos.x()), QString::number(pos.y())});
            QVERIFY(input.waitForStarted());
            QTRY_VERIFY(visibleMenu(view.page));
            auto *menu = visibleMenu(view.page);
            menu->setActiveAction(menu->actions()[ask ? 0 : 1]);
            QTest::keyClick(menu, Qt::Key_Return);
            if (!ask) {
                QTRY_VERIFY(visibleMessage(view.page));
                acceptDestructive(visibleMessage(view.page));
            }
            QTRY_COMPARE(child->state(), QProcess::NotRunning);
            QCOMPARE(child->exitCode(), ask ? 42 : int(SIGKILL));
            QTRY_COMPARE(input.state(), QProcess::NotRunning);
            QCOMPARE(input.exitCode(), 0);
        }
    }

    void sorting()
    {
        View view;
        view.page.applySample(rows());
        const QStringList titles{u"Name"_s, u"PID"_s, u"Status"_s, u"CPU"_s, u"Memory"_s, u"Threads"_s, u"Application"_s};
        QCOMPARE(view.proxy->columnCount(), titles.size());
        const QList<QList<uint>> ascending{{11, 22, 33, 44}, {11, 22, 33, 44}, {22, 33, 44, 11},
            {44, 22, 33, 11}, {33, 22, 44, 11}, {11, 33, 44, 22}, {33, 11, 22, 44}};
        const QList<QList<uint>> descending{{44, 33, 11, 22}, {44, 33, 22, 11}, {11, 44, 33, 22},
            {33, 22, 44, 11}, {44, 22, 33, 11}, {22, 33, 44, 11}, {11, 33, 22, 44}};
        QCOMPARE(view.pids(), ascending[0]);
        for (int col = 0; col < titles.size(); ++col) {
            QCOMPARE(view.proxy->headerData(col, Qt::Horizontal).toString(), titles[col]);
            view.table->sortByColumn(col, Qt::AscendingOrder);
            QCOMPARE(view.pids(), ascending[col]);
            view.table->sortByColumn(col, Qt::DescendingOrder);
            QCOMPARE(view.pids(), descending[col]);
        }
    }

    void values()
    {
        View view;
        view.page.setLocale(QLocale::c());
        auto sample = rows();
        for (const auto reason : {ProcessMemoryReason::AccessDenied, ProcessMemoryReason::AwaitingSweep,
                                  ProcessMemoryReason::RollupUnavailable, ProcessMemoryReason::ReadFailed}) {
            const auto pid = uint(sample.size() + 100);
            ProcessRow row;
            row.identity = {pid, pid};
            row.memory.reason = reason;
            sample.append(row);
        }
        view.page.applySample(sample);
        view.table->sortByColumn(1, Qt::AscendingOrder);
        const auto data = [&](int row, int column, int role = Qt::DisplayRole) {
            return view.proxy->index(row, column).data(role).toString();
        };
        QCOMPARE(data(0, 0, Qt::ToolTipRole), u"Unavailable"_s);
        QCOMPARE(data(1, 0, Qt::ToolTipRole), u"/fixture/alpha"_s);
        QCOMPARE(data(1, 4), u"≈ 123.4 MB"_s);
        QCOMPARE(data(1, 4, Qt::AccessibleTextRole), u"approximately 123.4 MB"_s);
        QVERIFY(data(1, 4, Qt::ToolTipRole).contains(u"shared memory is counted in full"));
        QCOMPARE(data(2, 4), u"< 0.1 MB"_s);
        QCOMPARE(data(3, 4), u"2.0 GB"_s);
        QCOMPARE(data(0, 4), u"—"_s);
        const QStringList hidden{u"address space"_s, u"locked"_s, u"not been measured"_s,
                                 u"kernel"_s, u"could not be read"_s};
        for (int i = 0; i < hidden.size(); ++i)
            QVERIFY(data(i == 0 ? 0 : i + 3, 4, Qt::ToolTipRole).contains(hidden[i]));
        view.page.clearCpu();
        for (int row = 0; row < view.proxy->rowCount(); ++row)
            QCOMPARE(data(row, 3), u"—"_s);
    }

    void selectionAndDiff()
    {
        View view;
        auto sample = rows();
        view.page.show();
        view.page.applySample(sample);
        auto *source = view.proxy->sourceModel();
        QSignalSpy resets(source, &QAbstractItemModel::modelReset);
        QSignalSpy inserted(source, &QAbstractItemModel::rowsInserted);
        QSignalSpy removed(source, &QAbstractItemModel::rowsRemoved);
        QSignalSpy changed(source, &QAbstractItemModel::dataChanged);
        view.table->selectRow(1);
        const auto selected = [&] {
            const auto rows = view.table->selectionModel()->selectedRows(1);
            return rows.isEmpty() ? 0u : rows.first().data().toString().toUInt();
        };
        QCOMPARE(selected(), 22u);
        view.table->sortByColumn(4, Qt::DescendingOrder);
        QCOMPARE(selected(), 22u);
        view.filter->setText(u"beTa"_s);
        QCOMPARE(view.pids(), QList<uint>{33});
        QCOMPARE(selected(), 0u);
        view.filter->setText(u"2"_s);
        QCOMPARE(view.pids(), QList<uint>{});
        QVERIFY(view.page.findChild<QLabel *>(u"processEmpty"_s)->isVisible());
        view.filter->setText(u"22"_s);
        QCOMPARE(view.pids(), QList<uint>{22});
        QCOMPARE(selected(), 22u);
        QCOMPARE(changed.size(), 0);
        view.filter->clear();
        sample.removeAt(2);
        sample[0].threads = 15;
        sample.append({{88, 19}, u"New"_s, {}, 'I', 2, {}, pss(10), {}, {}, {}});
        view.page.applySample(sample);
        QCOMPARE(resets.size(), 0);
        QCOMPARE(inserted.size(), 1);
        QCOMPARE(removed.size(), 1);
        QVERIFY(changed.size() >= 1);
        QCOMPARE(selected(), 22u);
        view.filter->setText(u"none"_s);
        ++sample[0].identity.startTime;
        view.page.applySample(sample);
        view.filter->clear();
        QCOMPARE(selected(), 0u);
    }

    void localeAndWidth_data()
    {
        QTest::addColumn<QString>("locale");
        QTest::addColumn<QString>("heading");
        QTest::addColumn<QString>("state");
        QTest::newRow("German") << u"de_DE"_s << u"Anwendungsprogrammzuordnung"_s << u"Wartet auf Datenträger"_s;
        QTest::newRow("Russian") << u"ru_RU"_s << u"Принадлежность к установленному приложению"_s << u"Ожидание дисковой операции"_s;
    }

    void localeAndWidth()
    {
        QFETCH(QString, locale);
        QFETCH(QString, heading);
        QFETCH(QString, state);
        class Translation final : public QTranslator {
        public:
            QString heading, state;
            QString translate(const char *context, const char *source, const char *, int) const override
            {
                const QByteArrayView name(context), label(source);
                if (name == "ProcessStatus" && label == "Waiting (disk)")
                    return state;
                if (name.endsWith("ProcessPage") && (label == "Application" || label == "Threads"))
                    return heading;
                return {};
            }
        } translation;
        translation.heading = heading;
        translation.state = state;
        View view;
        auto sample = rows();
        sample[3].appName = heading;
        view.page.resize(548, 350);
        view.page.show();
        view.page.applySample(sample);
        view.page.setLocale(QLocale(locale));
        QCoreApplication::installTranslator(&translation);
        QEvent language(QEvent::LanguageChange);
        QCoreApplication::sendEvent(&view.page, &language);
        const auto restore = qScopeGuard([&] { QCoreApplication::removeTranslator(&translation); });
        for (int col = 0; col < 7; ++col) {
            view.table->sortByColumn(col, Qt::DescendingOrder);
            QCoreApplication::processEvents();
            QCOMPARE(view.table->horizontalHeader()->length(), view.table->viewport()->width());
            QCOMPARE(view.table->horizontalHeader()->sortIndicatorSection(), col);
            QCOMPARE(view.table->horizontalScrollBarPolicy(), Qt::ScrollBarAlwaysOff);
            QCOMPARE(view.page.width(), 548);
        }
        view.table->sortByColumn(1, Qt::AscendingOrder);
        QCOMPARE(view.proxy->headerData(6, Qt::Horizontal).toString(), heading);
        QCOMPARE(view.proxy->index(3, 2).data().toString(), state);
        QVERIFY(view.proxy->index(1, 4).data().toString().contains(u"123,4"));
        if (qEnvironmentVariable("QT_SCALE_FACTOR") == u"1.5"_s)
            QCOMPARE(view.page.devicePixelRatioF(), 1.5);
    }
};

int main(int argc, char **argv)
{
    if (argc == 3 && std::strcmp(argv[1], "--test-child") == 0) {
        if (std::strcmp(argv[2], "term-handler") == 0)
            std::signal(SIGTERM, [](int) { _exit(42); });
        if (std::strcmp(argv[2], "locked") == 0 && prctl(PR_SET_DUMPABLE, 0, 0, 0, 0) != 0)
            return 2;
        if (write(STDOUT_FILENO, "ready\n", 6) != 6)
            return 3;
        for (;;)
            pause();
    }
    QApplication app(argc, argv);
    ProcessPageTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "procpage-test.moc"
