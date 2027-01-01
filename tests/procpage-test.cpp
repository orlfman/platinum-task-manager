// SPDX-FileCopyrightText: 2026 orlfman
// SPDX-License-Identifier: GPL-3.0-or-later

#include "barrier.h"
#include "hang.h"
#include "data/detached_p.h"
#include "processes/procpage.h"
#include "ui/iconfiles.h"

#include <QBuffer>
#include <QContextMenuEvent>
#include <QFile>
#include <QFontDatabase>
#include <QHeaderView>
#include <QScrollBar>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSemaphore>
#include <QTemporaryDir>
#include <QLabel>
#include <QLineEdit>
#include <QSortFilterProxyModel>
#include <QStyleFactory>
#include <QStyleOptionHeader>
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
#include <thread>
#include <unistd.h>

using namespace About;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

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

// What a heading needs in bold, with or without the sort arrow.
int headingWidth(const QHeaderView *header, int col, bool arrow)
{
    QStyleOptionHeader option;
    option.initFrom(header);
    option.state |= QStyle::State_Horizontal;
    option.orientation = Qt::Horizontal;
    option.section = col;
    option.text = header->model()->headerData(col, Qt::Horizontal).toString();
    auto font = header->font();
    font.setBold(true);
    option.fontMetrics = QFontMetrics(font);
    option.sortIndicator = arrow ? QStyleOptionHeader::SortDown : QStyleOptionHeader::None;
    return header->style()->sizeFromContents(QStyle::CT_HeaderSection, &option, {}, header).width();
}

// Ten letters of a process name beside its icon, as the delegate draws them.
int nameWidth(const View &view)
{
    const int margin = view.table->style()->pixelMetric(QStyle::PM_FocusFrameHMargin, nullptr, view.table) + 1;
    return view.page.fontMetrics().horizontalAdvance(QString(10, u'n')) + view.table->iconSize().width() + 4 * margin;
}

struct ActionFixture {
    QTemporaryDir root;
    EndTaskSource source;
    QHash<int, int> handles;
    QList<QPair<int, int>> signalsSent;
    std::atomic_int opens{0};
    int openError = 0;
    int sendError = 0;
    QSemaphore *holdOpen = nullptr;
    std::mutex mutex;

    ActionFixture()
    {
        source.procRoot = root.filePath(u"proc"_s);
        source.uid = getuid();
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
            const std::scoped_lock lock(mutex); // Two actions can be here at once.
            if (fd >= 0)
                handles[pid] = fd;
            return fd;
        };
        source.sendSignal = [this](int fd, int number) {
            const std::scoped_lock lock(mutex);
            signalsSent.append({handles.key(fd), number});
            if (!sendError)
                return 0;
            errno = sendError;
            return -1;
        };
        write(u"image"_s, "fake executable");
        write(u"image2"_s, "second fake executable");
    }

    // While an action may still be sending.
    QList<QPair<int, int>> sentSoFar()
    {
        const std::scoped_lock lock(mutex);
        return signalsSent;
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

// Short times for the window, which can't move its own timers.
struct ShortLimits {
    const Limits::Values before = Limits::values;
    ShortLimits(std::chrono::milliseconds whole, std::chrono::milliseconds idle = 100ms)
    {
        Limits::values = {idle, whole, 300ms, whole / 2, whole / 2};
    }
    ~ShortLimits() { Limits::values = before; }
};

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
        QTest::newRow("missing-session") << QByteArray("/session-e.scope") << DesktopCritical::None;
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
        fixture.source.desktop.session = [owner = fixture.source.uid](QByteArrayView id) -> std::optional<LoginSession> {
            if (id == "a")
                return LoginSession{owner, "wayland"};
            if (id == "b")
                return LoginSession{owner, "x11"};
            if (id == "c")
                return LoginSession{owner, "tty"};
            if (id == "d")
                return LoginSession{owner + 1, "wayland"};
            return {};
        };
        const bool hasSlash = unit.contains('/');
        if (unit.startsWith('/'))
            fixture.proc(22, u"cgroup"_s, "0::/user.slice/user-" + uid + ".slice" + unit + '\n');
        else if (hasSlash || unit == "init.scope")
            fixture.proc(22, u"cgroup"_s, fixture.unit(unit));
        else
            fixture.source.desktop.session = {};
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
        if (expected == DesktopCritical::SessionScope) {
            fixture.source.desktop.session = {};
            QCOMPARE(desktopCritical(22, fixture.source), DesktopCritical::None);
        }
    }

    void graphicalSessionWarning()
    {
        ActionFixture f;
        const auto uid = f.source.uid;
        const auto base = u"/user.slice/user-%1.slice/"_s.arg(uid);
        const auto scope = base + u"session-7.scope"_s;
        SystemPaths paths{f.root.path(), {f.root.filePath(u"data"_s)}, {"LXQt", "kwin_wayland"}, uid, {}};
        paths.sessionScope = scope;
        f.source.desktop.cgroupRoot = paths.path(u"sys/fs/cgroup"_s);
        QVERIFY(QDir().mkpath(f.source.desktop.cgroupRoot + base + u"user@%1.service/session.slice"_s.arg(uid)));
        f.source.desktop.session = [uid](QByteArrayView id) -> std::optional<LoginSession> {
            if (id == "7")
                return LoginSession{uid, "wayland"};
            return {};
        };
        int compositor = 23;
        f.source.desktop.peers = [&](bool includeWindowing) {
            DesktopPeers peers;
            if (includeWindowing && compositor)
                peers.windowServers.insert(compositor);
            return peers;
        };
        for (const auto &id : {u"kcalc"_s, u"pcmanfm-qt"_s}) {
            f.write(id, "program");
            f.write(u"data/applications/"_s + id + u".desktop"_s, "[Desktop Entry]\nType=Application\nName="
                    + id.toUtf8() + "\nExec=" + f.root.filePath(id).toUtf8() + '\n');
        }
        const auto mount = [&](const QString &pid) {
            const auto dir = f.root.filePath(u"proc/%1/ns"_s.arg(pid));
            QVERIFY(QDir().mkpath(dir));
            QCOMPARE(::symlink("mnt:[1]", QFile::encodeName(dir + u"/mnt"_s).constData()), 0);
        };
        mount(u"self"_s);
        QByteArray members;
        const auto add = [&](uint pid, int parent, const QByteArray &name) {
            f.process({pid, 40});
            f.statLine({pid, 40}, name, parent, 20);
            f.proc(pid, u"cgroup"_s, "0::" + scope.toUtf8() + '\n');
            mount(QString::number(pid));
            members += QByteArray::number(pid) + '\n';
        };
        add(20, 1, "lxqt-session");
        add(21, 20, "lxqt-panel");
        add(22, 20, "same-name");
        add(23, 20, "kwin_wayland_wrapper");
        add(24, 23, "kwin_wayland");
        add(25, 20, "unknown");
        add(26, 20, "lxqt-runner");
        add(27, 22, "restarted-panel");
        add(28, 22, "labwc");
        f.write(u"sys/fs/cgroup"_s + scope + u"/cgroup.procs"_s, members);
        f.image(22, u"kcalc"_s);
        auto &apps = f.source.desktop.apps;
        apps = std::make_shared<AppReader>(paths);
        QCOMPARE(MemoryCollector(paths).readProcessOwners().value(22), u"kcalc"_s);
        QCOMPARE(desktopCritical(22, f.source), DesktopCritical::None);
        for (int pid : {20, 21, 23, 24, 25, 26})
            QVERIFY(desktopCritical(pid, f.source) != DesktopCritical::None);
        QCOMPARE(desktopCritical(27, f.source), DesktopCritical::None);
        // A group with the slice's name inside the login is still the login.
        f.proc(25, u"cgroup"_s, "0::" + scope.toUtf8() + "/app.slice\n");
        QVERIFY(desktopCritical(25, f.source) != DesktopCritical::None);
        f.proc(25, u"cgroup"_s, "0::" + scope.toUtf8() + '\n');
        compositor = 28; // A compositor below an app still needs the warning.
        QVERIFY(desktopCritical(28, f.source) != DesktopCritical::None);
        QVERIFY(desktopCritical(22, f.source) != DesktopCritical::None);
        compositor = 0;
        QVERIFY(desktopCritical(22, f.source) != DesktopCritical::None);
        compositor = 23;
        f.image(22, u"image2"_s);
        QVERIFY(desktopCritical(22, f.source) != DesktopCritical::None);
        f.image(22, u"pcmanfm-qt"_s);
        QVERIFY(desktopCritical(22, f.source) != DesktopCritical::None);
        QVERIFY(desktopCritical(27, f.source) != DesktopCritical::None);
        paths.desktops = {"KDE"};
        apps = std::make_shared<AppReader>(paths);
        QCOMPARE(desktopCritical(22, f.source), DesktopCritical::None);
        paths.desktops = {"LXQt"};
        apps = std::make_shared<AppReader>(paths);
        View view;
        view.page.setActions([&] { return f.source; }, {});
        view.page.resize(600, 320);
        auto sample = rows();
        sample[0].name = u"pcmanfm-qt"_s;
        view.page.applySample(sample);
        view.page.show();
        rightClick(view.table, view.pids().indexOf(22));
        QTRY_VERIFY(visibleMenu(view.page));
        auto *menu = visibleMenu(view.page);
        menu->setActiveAction(menu->actions()[0]);
        QTest::keyClick(menu, Qt::Key_Return);
        QTRY_VERIFY(visibleMessage(view.page));
        auto *confirm = visibleMessage(view.page);
        QCOMPARE(confirm->windowTitle(), u"Ask to Quit"_s);
        QVERIFY(confirm->informativeText().contains(u"end or break your desktop session"));
        confirm->button(QMessageBox::Cancel)->click();
        QVERIFY(f.signalsSent.isEmpty());

        // A stall begins after an ordinary app was prepared. Nothing is sent before
        // the stronger question, and nothing without a yes to that (#751).
        f.image(22, u"kcalc"_s);
        for (const bool yes : {false, true}) {
            for (const bool ask : {true, false}) {
                f.signalsSent.clear();
                apps = std::make_shared<AppReader>(paths);
                const ShortLimits limits(2s);
                std::unique_ptr<Barrier> barrier;
                rightClick(view.table, view.pids().indexOf(22));
                QTRY_VERIFY(visibleMenu(view.page));
                menu = visibleMenu(view.page);
                menu->setActiveAction(menu->actions()[ask ? 0 : 1]);
                if (ask) // It has no first question. The second look is the one before the signal.
                    barrier = std::make_unique<Barrier>("list", "/data/applications", 1);
                QTest::keyClick(menu, Qt::Key_Return);
                if (!ask) {
                    QTRY_VERIFY(visibleMessage(view.page));
                    QVERIFY(!visibleMessage(view.page)->informativeText().contains(u"desktop session"));
                    barrier = std::make_unique<Barrier>("list", "/data/applications");
                    acceptDestructive(visibleMessage(view.page));
                }
                QVERIFY(barrier->reached());
                QTRY_VERIFY(visibleMessage(view.page));
                QVERIFY(visibleMessage(view.page)->informativeText().contains(u"end or break your desktop session"));
                QVERIFY(f.signalsSent.isEmpty());
                if (yes)
                    acceptDestructive(visibleMessage(view.page));
                else
                    visibleMessage(view.page)->button(QMessageBox::Cancel)->click();
                if (yes)
                    QTRY_COMPARE(f.sentSoFar(), (QList{qMakePair(22, ask ? SIGTERM : SIGKILL)}));
                QTest::qWait(30);
                QCOMPARE(f.signalsSent.size(), yes ? 1 : 0);
                QVERIFY(!visibleMessage(view.page, u"processActionError"_s));
                barrier.reset();
                // Its thread still looks at the limits, which are about to change.
                QTRY_VERIFY(!apps->reader().now().busy);
                apps->close();
            }
        }
    }

    void stuckCheck_data()
    {
        QTest::addColumn<bool>("ask");
        QTest::addColumn<bool>("prepared");
        QTest::addColumn<bool>("windowLate");
        for (const bool ask : {false, true}) {
            for (const bool prepared : {false, true}) {
                for (const bool late : {false, true})
                    QTest::addRow("%s-%s%s", ask ? "ask" : "end", prepared ? "signal" : "prepare", late ? "-late" : "") << ask << prepared << late;
            }
        }
    }

    // The program of a process is on a drive that doesn't answer (#690).
    void stuckCheck()
    {
        QFETCH(bool, ask);
        QFETCH(bool, prepared);
        QFETCH(bool, windowLate);
        ActionFixture fixture;
        fixture.process({22, 40});
        fixture.process({33, 50});
        const ShortLimits limits(300ms);
        View view;
        view.page.setActions([&] { return fixture.source; }, {});
        view.page.resize(600, 320);
        view.page.applySample(rows());
        view.page.show();
        const auto begin = [&](uint pid) {
            rightClick(view.table, view.pids().indexOf(pid));
            QTRY_VERIFY(visibleMenu(view.page));
            auto *menu = visibleMenu(view.page);
            menu->setActiveAction(menu->actions()[ask ? 0 : 1]);
            QTest::keyClick(menu, Qt::Key_Return);
        };
        const auto refused = [&] { return visibleMessage(view.page, u"processActionError"_s); };
        {
            Barrier barrier("program", {}, ask && prepared ? 1 : 0);
            if (!ask && prepared) {
                barrier.open();
                begin(22);
                QTRY_VERIFY(visibleMessage(view.page));
                barrier.close();
                acceptDestructive(visibleMessage(view.page));
            } else {
                begin(22);
            }
            QVERIFY(barrier.reached());
            if (windowLate) {
                // It comes back after the time, but before the window has noticed.
                std::thread drive([&] {
                    std::this_thread::sleep_for(400ms);
                    barrier.open();
                });
                std::this_thread::sleep_for(500ms);
                drive.join();
            }
            QTRY_VERIFY(refused());
            QVERIFY(!visibleMessage(view.page));
            refused()->accept();
            if (!windowLate) {
                // The same process again is refused at once. Another one isn't.
                begin(22);
                QTRY_VERIFY_WITH_TIMEOUT(refused(), 200);
                QCOMPARE(barrier.waiting(), 1);
                refused()->accept();
            }
            barrier.open();
        }
        QTest::qWait(50);
        QVERIFY(fixture.signalsSent.isEmpty());
        QVERIFY(!visibleMessage(view.page) && !refused());
        // All is free again.
        begin(22);
        if (!ask) {
            QTRY_VERIFY(visibleMessage(view.page));
            acceptDestructive(visibleMessage(view.page));
        }
        QTRY_COMPARE(fixture.sentSoFar().size(), 1);
    }

    // Eight stuck checks at most, whatever they are about (#757).
    void stuckChecksLimited()
    {
        ActionFixture fixture;
        QList<ProcessRow> sample;
        for (uint pid = 101; pid <= 109; ++pid) {
            fixture.process({pid, 40});
            sample.append({{pid, 40}, u"Row"_s, {}, 'S', 1, 1.0, pss(10), {}, {}, {}});
        }
        const ShortLimits limits(60ms);
        View view;
        view.page.setActions([&] { return fixture.source; }, {});
        view.page.resize(600, 600);
        view.page.applySample(sample);
        view.page.show();
        const auto end = [&](uint pid) {
            view.page.activateWindow();
            view.table->setFocus();
            QTRY_VERIFY(view.table->hasFocus());
            view.table->selectRow(view.pids().indexOf(pid));
            QTest::keyClick(view.table, Qt::Key_Delete);
        };
        const auto refused = [&] { return visibleMessage(view.page, u"processActionError"_s); };
        {
            Barrier barrier("program");
            for (uint pid = 101; pid <= 109; ++pid) {
                end(pid);
                QTRY_VERIFY(refused());
                refused()->accept();
                QCOMPARE(barrier.waiting(), std::min(int(pid) - 100, 8));
            }
            ActionJobs other; // Of the other page.
            bool ran = false;
            QObject owner;
            other.start(&owner, u"app"_s, std::make_shared<SignalGuard>(std::stop_token{}), [] { return 1; }, [&](auto result) { ran = result == 1; });
            QTRY_VERIFY(ran);
        }
        QTest::qWait(50);
        QVERIFY(fixture.signalsSent.isEmpty());
        Limits::values.whole = 5s;
        end(109);
        QTRY_VERIFY(visibleMessage(view.page));
        visibleMessage(view.page)->button(QMessageBox::Cancel)->click();
    }

    // Cancelling and trying again doesn't pile up steps for one process (#766).
    void stuckCheckRepeated()
    {
        ActionFixture fixture;
        fixture.process({22, 40});
        fixture.process({33, 50});
        View view;
        view.page.setActions([&] { return fixture.source; }, {});
        view.page.resize(600, 320);
        view.page.applySample(rows());
        view.page.show();
        const auto end = [&](uint pid) {
            view.page.activateWindow();
            view.table->setFocus();
            QTRY_VERIFY(view.table->hasFocus());
            view.table->selectRow(view.pids().indexOf(pid)); // Cancels the one before.
            QTest::keyClick(view.table, Qt::Key_Delete);
        };
        const auto refused = [&] { return visibleMessage(view.page, u"processActionError"_s); };
        Barrier barrier("program");
        end(22);
        QVERIFY(barrier.reached());
        for (int i = 0; i < 9; ++i) {
            view.table->selectRow(view.pids().indexOf(44));
            end(22);
            QTRY_VERIFY(refused());
            refused()->accept();
            QTRY_VERIFY(!refused());
        }
        QCOMPARE(barrier.waiting(), 1);
        end(33); // Another process has its place.
        QVERIFY(barrier.reached(2));
        barrier.open();
        QTRY_VERIFY(visibleMessage(view.page));
        QVERIFY(visibleMessage(view.page)->text().contains(u"PID 33"));
        visibleMessage(view.page)->button(QMessageBox::Cancel)->click();
        QVERIFY(fixture.signalsSent.isEmpty());
    }

    // The filter only finds the app's name, which a stall takes away (#751).
    void filterWithoutNames()
    {
        ActionFixture fixture;
        fixture.process({33, 50});
        View view;
        view.page.setActions([&] { return fixture.source; }, {});
        view.page.resize(600, 320);
        view.page.applySample(rows());
        view.page.show();
        view.filter->setText(u"Editor"_s);
        QCOMPARE(view.pids(), QList<uint>{33});
        auto nameless = rows();
        for (auto &row : nameless)
            row.appId = row.appName = QString();
        rightClick(view.table, 0);
        QTRY_VERIFY(visibleMenu(view.page));
        auto *menu = visibleMenu(view.page);
        view.page.applySample(nameless);
        QVERIFY(view.pids().isEmpty());
        QVERIFY(visibleMenu(view.page));
        menu->setActiveAction(menu->actions()[1]);
        QTest::keyClick(menu, Qt::Key_Return);
        QTRY_VERIFY(visibleMessage(view.page));
        QVERIFY(visibleMessage(view.page)->text().contains(u"PID 33"));
        view.page.applySample(nameless);
        QVERIFY(visibleMessage(view.page));
        visibleMessage(view.page)->button(QMessageBox::Cancel)->click();
        QTRY_VERIFY(!visibleMessage(view.page));
        // Ask to Quit has no question otherwise. Without its row it has one (#764).
        for (const bool yes : {false, true}) {
            view.page.applySample(rows());
            rightClick(view.table, 0);
            QTRY_VERIFY(visibleMenu(view.page));
            menu = visibleMenu(view.page);
            QCOMPARE(menu->actions().size(), 3);
            view.page.applySample(nameless);
            view.page.applySample(nameless);
            QCOMPARE(menu->actions().size(), 5); // Once, below the commands.
            QCOMPARE(menu->actions().last()->text(), u"Beta (PID 33)"_s);
            QVERIFY(!menu->actions().last()->isEnabled());
            menu->setActiveAction(menu->actions()[0]);
            QTest::keyClick(menu, Qt::Key_Return);
            QTRY_VERIFY(visibleMessage(view.page));
            QVERIFY(visibleMessage(view.page)->text().contains(u"Beta (PID 33) to quit"));
            QVERIFY(!visibleMessage(view.page)->informativeText().contains(u"forced"));
            QVERIFY(fixture.signalsSent.isEmpty());
            if (yes)
                acceptDestructive(visibleMessage(view.page));
            else
                visibleMessage(view.page)->button(QMessageBox::Cancel)->click();
            QTRY_VERIFY(!visibleMessage(view.page));
        }
        QTRY_COMPARE(fixture.sentSoFar(), (QList{qMakePair(33, SIGTERM)}));
        QTest::qWait(20);
        // The row goes away before the menu is there, with the mouse and the keys.
        for (const bool keys : {false, true}) {
            view.page.applySample(rows());
            if (keys) {
                view.page.activateWindow();
                view.table->setFocus();
                QTRY_VERIFY(view.table->hasFocus());
                view.table->selectRow(0);
                QTest::keyClick(view.table, Qt::Key_F10, Qt::ShiftModifier);
            } else {
                rightClick(view.table, 0);
                QCoreApplication::sendPostedEvents(&view.page); // It opens later.
                QCoreApplication::sendPostedEvents(view.table);
                QCoreApplication::sendPostedEvents(view.table->viewport());
            }
            QVERIFY(!visibleMenu(view.page));
            view.page.applySample(nameless);
            QTRY_VERIFY(visibleMenu(view.page));
            menu = visibleMenu(view.page);
            QCOMPARE(menu->actions().size(), 5);
            QCOMPARE(menu->actions().last()->text(), u"Beta (PID 33)"_s);
            QTest::keyClick(menu, Qt::Key_Escape);
            QTRY_VERIFY(!visibleMenu(view.page));
            QTest::qWait(10);
        }
        fixture.signalsSent.clear();
        view.page.applySample(rows());
        rightClick(view.table, 0);
        QTRY_VERIFY(visibleMenu(view.page));
        menu = visibleMenu(view.page);
        menu->setActiveAction(menu->actions()[1]);
        QTest::keyClick(menu, Qt::Key_Return);
        QTRY_VERIFY(visibleMessage(view.page));
        // Another process with that number, or another filter, still ends it.
        view.filter->setText(u"nothing"_s);
        QTRY_VERIFY(!visibleMessage(view.page));
        view.filter->setText(u"Editor"_s);
        view.page.applySample(rows());
        rightClick(view.table, 0);
        QTRY_VERIFY(visibleMenu(view.page));
        nameless[2].identity.startTime++;
        view.page.applySample(nameless);
        QTRY_VERIFY(!visibleMenu(view.page));
        QVERIFY(fixture.signalsSent.isEmpty());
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
            auto *cancel = confirm->button(QMessageBox::Cancel);
            QCOMPARE(confirm->defaultButton(), cancel);
            // KDE's native helper can show a second box with a different
            // default, so check what really gets the key (#625).
            QVERIFY(confirm->testOption(QMessageBox::Option::DontUseNativeDialog));
            QTRY_COMPARE(QApplication::activeWindow(), confirm);
            QTRY_COMPARE(QApplication::focusWidget(), cancel);
            QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return);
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

        view.page.applySample(sample);
        QSemaphore release;
        fixture.holdOpen = &release;
        select(33);
        view.page.activateWindow();
        view.table->setFocus();
        QTRY_VERIFY(view.table->hasFocus());
        QTest::keyClick(view.table, Qt::Key_Delete);
        QTRY_COMPARE(fixture.opens.load(), 3);
        // A step that is stuck doesn't hold up the next action, and shows nothing.
        select(22);
        QTest::keyClick(view.table, Qt::Key_Delete);
        QTRY_COMPARE(fixture.opens.load(), 4);
        release.release(2);
        QTRY_VERIFY(visibleMessage(view.page));
        QTest::qWait(80);
        QVERIFY(visibleMessage(view.page)->text().contains(u"22"_s));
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
                                                 : u"demo word"_s + QString(4083, u'a') + u'…');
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

    // CPU sorts by the displayed tenth, so rows that show the same number stay
    // in PID order and a change that can't be seen reports nothing (#682).
    void cpuSortsByDisplayedTenth()
    {
        View view;
        auto sample = rows();
        sample[0].cpuPercent = 0.02;
        sample[1].cpuPercent.reset();
        sample[2].cpuPercent = 0.0;
        sample[3].cpuPercent = 0.04;
        view.page.applySample(sample);
        const QList<uint> tied{22, 33, 44, 11}; // PID order both ways, no reading last
        view.table->sortByColumn(3, Qt::AscendingOrder);
        QCOMPARE(view.pids(), tied);
        view.table->sortByColumn(3, Qt::DescendingOrder);
        QCOMPARE(view.pids(), tied);

        QSignalSpy changed(view.proxy->sourceModel(), &QAbstractItemModel::dataChanged);
        QSignalSpy moved(view.proxy, &QAbstractItemModel::layoutChanged);
        sample[0].cpuPercent = 0.04;
        sample[2].cpuPercent = 0.03;
        sample[3].cpuPercent = 0.0;
        view.page.applySample(sample);
        QCOMPARE(view.pids(), tied);
        QCOMPARE(changed.size(), 0);
        QCOMPARE(moved.size(), 0);

        // Another column changing with it doesn't bring the raw value back.
        sample[0].threads = 12;
        view.page.applySample(sample);
        QCOMPARE(view.pids(), tied);

        sample[3].cpuPercent = 0.06;
        view.page.applySample(sample);
        QCOMPARE(view.pids(), (QList<uint>{44, 22, 33, 11}));
        sample[3].cpuPercent = 0.01;
        view.page.applySample(sample);
        QCOMPARE(view.pids(), tied);

        // A measured zero and no reading are still different.
        sample[3].cpuPercent.reset();
        view.page.applySample(sample);
        QCOMPARE(view.pids(), (QList<uint>{22, 33, 11, 44}));
        view.page.clearCpu();
        QCOMPARE(view.proxy->index(0, 3).data().toString(), u"\u2014"_s);
        view.page.applySample(sample);
        QCOMPARE(view.pids(), (QList<uint>{22, 33, 11, 44}));
    }

    // New rows go into a sorted list, so the values that changed in the same
    // sample have to be in place before (#685).
    void orderAfterMixedSamples()
    {
        const auto row = [](uint pid, std::optional<double> cpu, quint64 start = 1) {
            ProcessRow row;
            row.identity = {pid, start};
            row.name = u"Alpha"_s;
            row.state = 'S';
            row.cpuPercent = cpu;
            return row;
        };
        const auto order = [](Qt::SortOrder direction, const QList<ProcessRow> &before, const QList<ProcessRow> &after) {
            View view;
            view.table->sortByColumn(3, direction);
            view.page.applySample(before);
            view.page.applySample(after);
            return view.pids();
        };
        const auto up = Qt::AscendingOrder, down = Qt::DescendingOrder;
        QCOMPARE(order(up, {row(10, 1), row(11, 0)}, {row(10, 1.02), row(11, 3), row(12, 1.04)}),
                 (QList<uint>{10, 12, 11}));
        QCOMPARE(order(down, {row(10, 2), row(11, 3)}, {row(10, 2.02), row(11, 0), row(12, 1)}),
                 (QList<uint>{10, 12, 11}));
        QCOMPARE(order(up, {row(10, 0), row(12, 0)}, {row(10, 3), row(11, 2), row(12, 0)}),
                 (QList<uint>{12, 11, 10}));
        QCOMPARE(order(up, {row(10, {}), row(11, {}), row(12, {})}, {row(10, {}), row(11, 0), row(12, {}), row(13, 1)}),
                 (QList<uint>{11, 13, 10, 12}));
        QCOMPARE(order(up, {row(10, 1), row(11, 0), row(12, 1)}, {row(10, 3), row(11, 2, 2), row(12, 1.02)}),
                 (QList<uint>{12, 11, 10}));
    }

    // Every column, both ways, with and without a filter: processes start, end,
    // are renamed or reuse a number, and the order is the one of a full sort.
    void orderMatchesFullSort_data()
    {
        QTest::addColumn<int>("column");
        QTest::addColumn<QString>("filter");
        for (int column = 0; column < 7; ++column) {
            QTest::addRow("%d", column) << column << QString();
            QTest::addRow("%d-name", column) << column << u"beta"_s;
            QTest::addRow("%d-application", column) << column << u"APP 1"_s;
        }
    }

    void orderMatchesFullSort()
    {
        QFETCH(int, column);
        QFETCH(QString, filter);
        for (const auto direction : {Qt::AscendingOrder, Qt::DescendingOrder}) {
            View view;
            view.table->sortByColumn(column, direction);
            view.filter->setText(filter);
            quint32 seed = 685;
            const auto pick = [&seed](quint32 count) {
                seed = seed * 1664525u + 1013904223u;
                return (seed >> 16) % count;
            };
            QList<ProcessRow> all;
            for (uint pid = 10; pid < 22; ++pid) {
                ProcessRow row;
                row.identity = {pid, 1};
                row.name = u"Alpha"_s;
                row.state = 'S';
                all.append(row);
            }
            const std::array<std::optional<double>, 7> cpu{std::nullopt, 0.0, 0.02, 0.04, 1.0, 1.02, 3.0};
            for (int step = 0; step < 400; ++step) {
                QList<ProcessRow> sample;
                for (auto &row : all) {
                    if (pick(12) == 0)
                        ++row.identity.startTime;
                    if (pick(3) == 0)
                        row.cpuPercent = cpu[pick(cpu.size())];
                    if (pick(5) == 0)
                        row.name = pick(2) ? u"Alpha"_s : u"Beta"_s;
                    if (pick(5) == 0)
                        row.appName = pick(2) ? QString() : u"App %1"_s.arg(pick(3));
                    if (pick(4) == 0)
                        row.memory = pick(4) ? pss(pick(3) * 1000) : ProcessMemory{};
                    if (pick(5) == 0)
                        row.threads = 1 + pick(3);
                    if (pick(6) == 0)
                        row.state = "RSD"[pick(3)];
                    if (pick(5))
                        sample.append(row);
                }
                view.page.applySample(sample);
                const auto shown = view.pids();
                view.proxy->invalidate();
                QVERIFY2(shown == view.pids(), qPrintable(u"step %1"_s.arg(step)));
            }
        }
    }

    // The filter finds the application a process belongs to as well (#684).
    void filterByApplication()
    {
        View view;
        view.page.show();
        auto sample = rows();
        view.page.applySample(sample);
        const auto found = [&view](const QString &query) {
            view.filter->setText(query);
            return view.pids();
        };
        for (const auto &query : {u"Studio"_s, u"sTUDIO"_s, u"  studio "_s, u"tudi"_s})
            QCOMPARE(found(query), QList<uint>{11});
        QCOMPARE(found(u"ta"_s), QList<uint>{33}); // By its own name, as before.
        QCOMPARE(found(u"a"_s).size(), 4);
        QCOMPARE(found(u"/fixture"_s), QList<uint>{}); // Paths and states aren't searched.
        QCOMPARE(found(u"Sleeping"_s), QList<uint>{});
        // PIDs stay exact, but a number can be part of a name.
        QCOMPARE(found(u"2"_s), QList<uint>{});
        sample[2].appName = u"Editor 22"_s;
        view.page.applySample(sample);
        QCOMPARE(found(u"22"_s), (QList<uint>{22, 33}));

        // Labels come and go while the filter is on, and the selection with them.
        QCOMPARE(found(u"editor"_s), QList<uint>{33});
        view.table->selectRow(0);
        const auto selected = [&view] { return view.table->selectionModel()->selectedRows().size(); };
        QCOMPARE(selected(), 1);
        sample[3].appName = u"Editor"_s;
        view.page.applySample(sample);
        QCOMPARE(view.pids(), (QList<uint>{33, 44}));
        QCOMPARE(selected(), 1);
        sample[2].appName.clear();
        view.page.applySample(sample);
        QCOMPARE(view.pids(), QList<uint>{44});
        QCOMPARE(selected(), 0);
        sample[3].appName = u"Other"_s;
        view.page.applySample(sample);
        QCOMPARE(view.pids(), QList<uint>{});
        QVERIFY(view.page.findChild<QLabel *>(u"processEmpty"_s)->isVisible());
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

    void headingsFit_data()
    {
        QTest::addColumn<QString>("style");
        QTest::addColumn<int>("width");
        for (const auto &style : QStyleFactory::keys()) {
            if (style.compare(u"windows", Qt::CaseInsensitive) == 0)
                continue;
            for (const int width : {548, 700, 1100})
                QTest::addRow("%s-%d", qPrintable(style), width) << style << width;
        }
    }

    // A heading needs room for the sort arrow, and Qt draws it bold while a row
    // is selected. Neither may cut it off or move the columns.
    void headingsFit()
    {
        QFETCH(QString, style);
        QFETCH(int, width);
        const auto before = QApplication::style()->objectName();
        const auto restore = qScopeGuard([&] { QApplication::setStyle(before); });
        QApplication::setStyle(style);
        View view;
        view.page.resize(width, 350);
        view.page.show();
        view.page.applySample(rows());
        auto *header = view.table->horizontalHeader();
        const auto widths = [&] {
            QList<int> result;
            for (int col = 0; col < header->count(); ++col)
                result << header->sectionSize(col);
            return result;
        };
        view.table->selectRow(0);
        const auto first = widths();
        for (int sorted = 0; sorted < header->count(); ++sorted) {
            view.table->sortByColumn(sorted, Qt::DescendingOrder);
            QCOMPARE(widths(), first);
            QCOMPARE(header->length(), view.table->viewport()->width());
            for (int col = 0; col < header->count(); ++col) {
                QStyleOptionHeader option;
                option.initFrom(header);
                option.state |= QStyle::State_Horizontal;
                option.orientation = Qt::Horizontal;
                option.section = col;
                option.position = QStyleOptionHeader::Middle;
                option.rect = QRect(0, 0, header->sectionSize(col), header->height());
                option.text = header->model()->headerData(col, Qt::Horizontal).toString();
                option.sortIndicator = col == sorted ? QStyleOptionHeader::SortDown : QStyleOptionHeader::None;
                auto font = header->font();
                font.setBold(true);
                option.fontMetrics = QFontMetrics(font);
                int room = option.rect.width();
                int needed = header->style()->sizeFromContents(QStyle::CT_HeaderSection, &option, {}, header).width();
                QVERIFY2(room >= needed, qPrintable(u"%1 sorted by %2: %3 of %4"_s.arg(option.text).arg(sorted).arg(room).arg(needed)));
                // Union's label rectangle is only as large as the text.
                if (style.compare(u"union", Qt::CaseInsensitive) == 0)
                    continue;
                room = header->style()->subElementRect(QStyle::SE_HeaderLabel, &option, header).width();
                needed = option.fontMetrics.horizontalAdvance(option.text);
                QVERIFY2(room >= needed, qPrintable(u"%1 sorted by %2: %3 of %4"_s.arg(option.text).arg(sorted).arg(room).arg(needed)));
            }
        }
    }

    void headingsWithLargeFonts_data()
    {
        QTest::addColumn<QString>("style");
        QTest::addColumn<int>("points");
        QTest::addColumn<int>("floor"); // The page's smallest width with this font, without the window's margins.
        QTest::addColumn<QString>("family"); // Empty for the default font.
        for (const auto &style : QStyleFactory::keys()) {
            for (const auto &family : {QString(), u"SF Pro Text"_s}) {
                if (!family.isEmpty() && !QFontDatabase::hasFamily(family))
                    continue;
                for (const auto &[points, floor] : {std::pair{10, 516}, {12, 541}, {14, 598}, {16, 639}})
                    QTest::addRow("%s-%s%d", qPrintable(style), qPrintable(family), points) << style << points << floor << family;
            }
        }
    }

    // Many people need a larger font. A tight window gives the room for the
    // arrow only to the sorted column. If that isn't enough, headings are
    // shortened with an ellipsis, and never the numbers below them.
    void headingsWithLargeFonts()
    {
        QFETCH(QString, style);
        QFETCH(int, points);
        QFETCH(int, floor);
        QFETCH(QString, family);
        const auto before = QApplication::style()->objectName();
        const auto font = QApplication::font();
        const auto restore = qScopeGuard([&] {
            QApplication::setFont(font);
            QApplication::setStyle(before);
        });
        QApplication::setStyle(style);
        auto large = family.isEmpty() ? font : QFont(family);
        large.setPointSize(points);
        QApplication::setFont(large);
        View view;
        view.page.show();
        // Enough rows for a scroll bar, with icons, as in a real window.
        QList<ProcessRow> many;
        for (int i = 0; i < 60; ++i)
            many.append({{uint(54300 + i), quint64(i)}, u"plasma-systemmonitor"_s, {}, 'S', uint(1 + i % 48), i % 13 / 1.0,
                         pss(quint64(9000 + 4500 * i)), u"plasma"_s, u"System Monitor"_s, u"utilities-system-monitor"_s});
        view.page.applySample(many);
        view.table->selectRow(0);
        auto *header = view.table->horizontalHeader();
        QCOMPARE(header->textElideMode(), Qt::ElideRight);
        auto bold = header->font();
        bold.setBold(true);
        const QFontMetrics metrics(bold);
        const QStringList titles{u"Name"_s, u"PID"_s, u"Status"_s, u"CPU"_s, u"Memory"_s, u"Threads"_s, u"Application"_s};
        const auto wanted = [&](int col, bool arrow) { return headingWidth(header, col, arrow); };
        const int margin = 2 * header->style()->pixelMetric(QStyle::PM_HeaderMargin, nullptr, header);
        for (const int width : {floor, floor + 60, floor + 150, 1400}) {
            view.page.resize(width, 350);
            QCoreApplication::processEvents();
            QVERIFY(view.table->verticalScrollBar()->maximum() > 0);
            for (int sorted = 0; sorted < titles.size(); ++sorted) {
                view.table->sortByColumn(sorted, Qt::DescendingOrder);
                const int room = view.table->viewport()->width();
                QCOMPARE(header->length(), room);
                std::array<int, 7> values{}, needed{};
                for (const int col : {1, 3, 4, 5}) {
                    for (int row = 0; row < view.proxy->rowCount(); ++row)
                        values[col] = std::max(values[col], view.table->fontMetrics().horizontalAdvance(view.proxy->index(row, col).data().toString()));
                }
                // A process name matters more than a whole heading.
                const int names = nameWidth(view);
                int sum = 0, texts = room;
                for (int col = 0; col < titles.size(); ++col) {
                    // The smallest widths keep columns in place while their numbers change.
                    constexpr std::array smallest{0, 46, 0, 49, 74, 54, 0};
                    needed[col] = std::max({wanted(col, col == sorted), smallest[col], values[col] ? values[col] + margin : col == 0 ? names : 0});
                    sum += needed[col];
                    texts -= values[col] ? header->sectionSize(col) : 0;
                }
                // Only the shortest headings beside them come first.
                const auto least = [&](int col) {
                    const auto text = titles[col];
                    return wanted(col, col == sorted) - metrics.horizontalAdvance(text) + metrics.horizontalAdvance(text.left(2) + u'\u2026');
                };
                QVERIFY2(header->sectionSize(0) >= std::min(names, texts - least(2) - least(6)),
                         qPrintable(u"names %1 of %2"_s.arg(header->sectionSize(0)).arg(names)));
                // No heading gets more than it needs while the names are short of room.
                if (header->sectionSize(0) < names) {
                    for (const int col : {2, 6})
                        QVERIFY(header->sectionSize(col) <= wanted(col, col == sorted));
                }
                const bool fits = sum <= room;
                for (int col = 0; col < titles.size(); ++col) {
                    const auto text = qPrintable(u"%1 sorted by %2 at %3: %4 of %5, room for all %6"_s.arg(titles[col], titles[sorted])
                                                     .arg(width).arg(header->sectionSize(col)).arg(needed[col]).arg(fits));
                    if (values[col])
                        QVERIFY2(header->sectionSize(col) >= values[col] + margin, text);
                    if (fits)
                        QVERIFY2(header->sectionSize(col) >= needed[col], text);
                    // The full title is in the tooltip exactly while it's shortened.
                    const bool whole = header->sectionSize(col) >= wanted(col, col == sorted);
                    QCOMPARE(view.proxy->headerData(col, Qt::Horizontal, Qt::ToolTipRole).toString(), whole ? QString() : titles[col]);
                    // At least two letters and the arrow stay.
                    const int least = wanted(col, col == sorted) - metrics.horizontalAdvance(titles[col])
                        + metrics.horizontalAdvance(titles[col].left(2) + u'\u2026');
                    QVERIFY2(header->sectionSize(col) >= std::min(least, wanted(col, col == sorted)), text);
                }
            }
        }
    }

    void headingsUnderPressure_data()
    {
        QTest::addColumn<int>("points");
        QTest::addColumn<int>("width");
        QTest::addColumn<QString>("threads");
        QTest::addColumn<QString>("application");
        QTest::newRow("long-application") << 10 << 548 << u"Threads"_s << u"Anwendungsprogrammzuordnung des Systems"_s;
        QTest::newRow("long-threads") << 14 << 600 << u"Ausführungsstränge"_s << u"Application"_s;
        QTest::newRow("all-long") << 14 << 600 << u"Ausführungsstränge und mehr"_s << u"Anwendungsprogramm"_s;
        // The long one is capped, so there is more room than the others need.
        QTest::newRow("room-left") << 12 << 700 << u"Ausführungsstränge des ganzen Programms zusammen"_s << u"Application"_s;
        QTest::newRow("huge-font") << 20 << 640 << u"Threads"_s << u"Application"_s;
        QTest::newRow("no-room") << 20 << 500 << u"Threads"_s << u"Application"_s;
    }

    // Tighter than any usual setup: numbers stay whole, and names and headings
    // keep a readable rest.
    void headingsUnderPressure()
    {
        QFETCH(int, points);
        QFETCH(int, width);
        QFETCH(QString, threads);
        QFETCH(QString, application);
        class Translation final : public QTranslator {
        public:
            QString threads, application;
            bool all = false;
            QString translate(const char *context, const char *source, const char *, int) const override
            {
                const QByteArrayView page(context), label(source);
                const bool number = label == "Threads" || (all && (label == "PID" || label == "CPU" || label == "Memory"));
                return !page.endsWith("ProcessPage") ? QString() : number ? threads : label == "Application" ? application : QString();
            }
        } translation;
        translation.threads = threads;
        translation.application = application;
        translation.all = qstrcmp(QTest::currentDataTag(), "all-long") == 0;
        const auto font = QApplication::font();
        QCoreApplication::installTranslator(&translation);
        const auto restore = qScopeGuard([&] {
            QCoreApplication::removeTranslator(&translation);
            QApplication::setFont(font);
        });
        auto large = font;
        large.setPointSize(points);
        QApplication::setFont(large);
        View view;
        view.page.resize(width, 350);
        view.page.show();
        view.page.applySample(rows());
        auto *header = view.table->horizontalHeader();
        auto bold = header->font();
        bold.setBold(true);
        const QFontMetrics metrics(bold);
        const int margin = 2 * header->style()->pixelMetric(QStyle::PM_HeaderMargin, nullptr, header);
        for (int sorted = 0; sorted < header->count(); ++sorted) {
            view.table->sortByColumn(sorted, Qt::DescendingOrder);
            QCOMPARE(header->length(), view.table->viewport()->width());
            int room = header->length();
            for (const int col : {1, 3, 4, 5}) {
                room -= header->sectionSize(col);
                for (int row = 0; row < view.proxy->rowCount(); ++row) {
                    const auto number = view.proxy->index(row, col).data().toString();
                    QVERIFY2(view.table->fontMetrics().horizontalAdvance(number) + margin <= header->sectionSize(col), qPrintable(number));
                }
            }
            const int names = nameWidth(view);
            const auto least = [&](int col) {
                const auto text = header->model()->headerData(col, Qt::Horizontal).toString();
                return headingWidth(header, col, col == sorted) - metrics.horizontalAdvance(text) + metrics.horizontalAdvance(text.left(2) + u'\u2026');
            };
            const bool possible = room >= names + least(2) + least(6);
            if (points < 20)
                QVERIFY(possible);
            QVERIFY2(3 * header->sectionSize(0) + 3 >= std::min(3 * names, room), qPrintable(QString::number(header->sectionSize(0))));
            for (const int col : {2, 6}) {
                // While a heading is shortened, no other one gets more than it needs.
                if (header->sectionSize(5) < headingWidth(header, 5, sorted == 5))
                    QVERIFY(header->sectionSize(col) <= headingWidth(header, col, col == sorted));
                // Without room for that, both still get a fair part of it.
                QVERIFY(4 * header->sectionSize(col) >= std::min(4 * least(col), room - header->sectionSize(0)));
                if (possible)
                    QVERIFY2(header->sectionSize(col) >= least(col), qPrintable(u"%1 sorted by %2: %3 of %4"_s.arg(col).arg(sorted).arg(header->sectionSize(col)).arg(least(col))));
            }
        }
    }

    // In a narrow window, as long as there is room for all headings, none of
    // them is cut off for the share of another column.
    void headingsInNarrowWindow()
    {
        class Translation final : public QTranslator {
        public:
            QString name = u"Name"_s, status = u"Status"_s, application = u"Application"_s;
            QString translate(const char *context, const char *source, const char *, int) const override
            {
                const QByteArrayView page(context), label(source);
                return !page.endsWith("ProcessPage") ? QString() : label == "Name" ? name : label == "Status" ? status
                    : label == "Application" ? application : QString();
            }
        } translation;
        QCoreApplication::installTranslator(&translation);
        const auto restore = qScopeGuard([&] { QCoreApplication::removeTranslator(&translation); });
        View view;
        view.page.resize(548, 350);
        view.page.show();
        view.page.applySample(rows());
        auto *header = view.table->horizontalHeader();
        int longer = 0;
        for (QString *const text : {&translation.name, &translation.status, &translation.application}) {
            const auto original = *text;
            for (int i = 0; i < 60; ++i) {
                QEvent language(QEvent::LanguageChange);
                QCoreApplication::sendEvent(&view.page, &language);
                int room = header->length(), needed = 0;
                for (const int col : {1, 3, 4, 5})
                    room -= header->sectionSize(col);
                for (const int col : {0, 2, 6})
                    needed += headingWidth(header, col, col == header->sortIndicatorSection());
                needed += std::max(0, nameWidth(view) - headingWidth(header, 0, true)); // Room for names.
                QCOMPARE(header->length(), view.table->viewport()->width());
                if (needed > room)
                    break;
                longer += headingWidth(header, 6, false) > room / 3 || headingWidth(header, 2, false) > room / 4;
                for (const int col : {0, 2, 6})
                    QVERIFY2(header->sectionSize(col) >= headingWidth(header, col, col == header->sortIndicatorSection()), qPrintable(u"%1 %2"_s.arg(col).arg(*text)));
                *text += u'i';
            }
            *text = original;
        }
        QVERIFY(longer > 0);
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

    // An icon with a full path is on a drive that doesn't answer (#689).
    void iconFiles()
    {
        QTemporaryDir dir;
        const auto oldSearchPaths = QIcon::themeSearchPaths();
        const auto oldTheme = QIcon::themeName();
        const auto restoreTheme = qScopeGuard([&] {
            QIcon::setThemeSearchPaths(oldSearchPaths);
            QIcon::setThemeName(oldTheme);
        });
        const auto write = [&](const QString &name, const QByteArray &bytes) {
            const auto path = dir.filePath(name);
            QFile file(path);
            QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()) && file.open(QFile::WriteOnly) && file.write(bytes) == bytes.size());
        };
        const auto picture = [&](const QString &name, QColor color, int side) {
            QVERIFY(QDir().mkpath(QFileInfo(dir.filePath(name)).absolutePath()));
            QImage image(side, side, QImage::Format_ARGB32);
            image.fill(color);
            QVERIFY(image.save(dir.filePath(name)));
        };
        for (const auto &[theme, color] : {std::pair(u"first"_s, QColor(Qt::red)), std::pair(u"second"_s, QColor(Qt::blue))}) {
            write(theme + u"/index.theme"_s, "[Icon Theme]\nName=Test\nDirectories=16x16/apps\n"
                                             "[16x16/apps]\nSize=16\nType=Fixed\nContext=Applications\n");
            picture(theme + u"/16x16/apps/application-x-executable.png"_s, color, 16);
        }
        QIcon::setThemeSearchPaths({dir.path()});
        QIcon::setThemeName(u"first"_s);
        const auto net = dir.filePath(u"net"_s);
        picture(u"net/large.png"_s, Qt::yellow, 256);
        write(u"net/drawing.svg"_s, "<svg xmlns='http://www.w3.org/2000/svg' width='8' height='8'><rect width='8' height='8' fill='#00ff00'/></svg>");
        write(u"net/broken.png"_s, "no picture");
        QCOMPARE(::mkfifo(QFile::encodeName(net + u"/pipe.png"_s).constData(), 0600), 0);
        picture(u"net/huge.png"_s, Qt::cyan, 16);
        {
            QFile file(net + u"/huge.png"_s); // A picture, but more than 4 MiB.
            QVERIFY(file.open(QFile::Append) && file.resize((4 << 20) + 1));
        }
        QList<ProcessRow> list;
        const QStringList files{u"large.png"_s, u"drawing.svg"_s, u"broken.png"_s, u"pipe.png"_s, u"huge.png"_s, u"missing.png"_s, u"large.png"_s};
        for (const auto &file : files) {
            ProcessRow row = rows().first();
            row.identity = {uint(100 + list.size()), 1};
            row.appId = row.appName = u"app"_s;
            row.appIcon = net + u'/' + file;
            list << row;
        }
        const QColor general(Qt::red), otherGeneral(Qt::blue);
        const auto icon = [](const View &view, int row) { return view.proxy->index(row, 0).data(Qt::DecorationRole).value<QIcon>(); };
        const auto color = [&](const View &view, int row) {
            const auto image = icon(view, row).pixmap(16).toImage();
            return image.isNull() ? QColor() : image.pixelColor(image.rect().center());
        };
        Hang hang(net);
        {
            auto gone = std::make_unique<View>();
            gone->page.applySample(list);
            QTRY_COMPARE(hang.waiting(), 1);
            gone.reset(); // The page can go meanwhile.
            View view;
            view.table->sortByColumn(1, Qt::AscendingOrder);
            view.page.resize(600, 400);
            view.page.show();
            view.page.applySample(list);
            view.page.applySample(list);
            for (int row = 0; row < files.size(); ++row)
                QCOMPARE(color(view, row), general);
            view.page.grab();
            QCOMPARE(hang.waiting(), 1); // One thread for everything.
            QSignalSpy changes(view.proxy, &QAbstractItemModel::dataChanged);
            hang.release();
            QTRY_COMPARE(color(view, 0), QColor(Qt::yellow));
            QCOMPARE(color(view, 6), QColor(Qt::yellow));
            QTRY_COMPARE(color(view, 1), QColor(Qt::green));
            const auto pixels = QSize(16, 16) * view.page.devicePixelRatioF();
            const auto shown = [&](int row) { return icon(view, row).pixmap(QSize(16, 16), view.page.devicePixelRatioF()); };
            QCOMPARE(shown(0).size(), pixels);
            QCOMPARE(shown(1).size(), pixels); // Drawn as large as needed.
            QVERIFY(!changes.isEmpty());

            // A new theme only changes the general icon of the others.
            const auto key = icon(view, 0).cacheKey();
            QIcon::setThemeName(u"second"_s);
            view.page.reloadIcons();
            for (int row : {2, 3, 4, 5})
                QCOMPARE(color(view, row), otherGeneral);
            QCOMPARE(icon(view, 0).cacheKey(), key); // Until it has been read again.
            QTRY_VERIFY(icon(view, 0).cacheKey() != key);
            QCOMPARE(color(view, 0), QColor(Qt::yellow));
            // The same scale reads nothing again. The queue is done with the last failure.
            QTRY_VERIFY(Detached::finished(0ms));
            QEvent same(QEvent::DevicePixelRatioChange);
            QCoreApplication::sendEvent(&view.page, &same);
            QVERIFY(Detached::finished(0ms));
            view.page.applySample(list);
            QVERIFY(Detached::finished(0ms));
        }
        QVERIFY(hang.onMain().isEmpty());
    }

    // Another scale: the old picture stays until the new one is there, and what
    // was still on its way for the old one doesn't count.
    void iconFileScale()
    {
        QTemporaryDir dir;
        QImage image(256, 256, QImage::Format_ARGB32);
        image.fill(Qt::yellow);
        const auto path = dir.filePath(u"icon.png"_s);
        QVERIFY(image.save(path));
        QList<int> sizes;
        IconFiles files(16, [&](const QString &, const QIcon &icon) { sizes << icon.availableSizes().first().width(); });
        const QHash<QString, int> icons{{path, 0}, {u"by-name"_s, 0}};
        files.setScale(1, icons);
        QVERIFY(Detached::finished(0ms));
        files.load(path);
        QTRY_COMPARE(sizes, QList<int>{16});
        files.setScale(1.5, icons);
        QTRY_COMPARE(sizes, (QList<int>{16, 24}));
        {
            Hang hang(dir.path());
            files.load(path); // For 1.5.
            QTRY_COMPARE(hang.waiting(), 1);
            files.setScale(2, icons);
            files.load(path);
        }
        QTRY_VERIFY(Detached::finished(0ms));
        QTest::qWait(20);
        QCOMPARE(sizes, (QList<int>{16, 24, 32}));
    }

    // Two apps can use the same path one after the other (#733).
    void iconPathUsedAgain()
    {
        QTemporaryDir dir;
        const auto path = dir.filePath(u"icon.png"_s);
        const auto save = [&](QColor color) {
            QImage image(16, 16, QImage::Format_ARGB32);
            image.fill(color);
            QVERIFY(image.save(path));
        };
        const auto row = [&](uint pid, const QString &file) {
            auto result = rows().first();
            result.identity = {pid, 1};
            result.appIcon = file;
            return result;
        };
        View view;
        const auto color = [&] {
            const auto image = view.proxy->index(0, 0).data(Qt::DecorationRole).value<QIcon>().pixmap(16).toImage();
            return image.isNull() ? QColor() : image.pixelColor(8, 8);
        };
        save(Qt::red);
        view.page.applySample({row(100, path)});
        QTRY_COMPARE(color(), QColor(Qt::red));
        view.page.applySample({});
        save(Qt::blue);
        view.page.applySample({row(101, path)});
        QTRY_COMPARE(color(), QColor(Qt::blue));
        // As long as a row has it, a new theme reads it again.
        save(Qt::green);
        view.page.reloadIcons();
        QCOMPARE(color(), QColor(Qt::blue));
        QTRY_COMPARE(color(), QColor(Qt::green));
        // It was read for the first app, and arrives when the second one is there.
        view.page.applySample({});
        save(Qt::red);
        view.page.applySample({row(102, path)});
        QVERIFY(Detached::finished(5s)); // Its picture waits for the event loop.
        view.page.applySample({});
        save(Qt::blue);
        QList<QColor> seen;
        connect(view.proxy, &QAbstractItemModel::dataChanged, &view.page, [&] { seen << color(); });
        view.page.applySample({row(103, path)});
        QTRY_VERIFY(!seen.isEmpty());
        QCOMPARE(seen, QList<QColor>{Qt::blue});
        // It arrives while no row has it.
        view.page.applySample({});
        save(Qt::red);
        view.page.applySample({row(104, path)});
        view.page.applySample({});
        QVERIFY(Detached::finished(5s));
        QTest::qWait(20);
        save(Qt::green);
        view.page.applySample({row(105, path)});
        QTRY_COMPARE(color(), QColor(Qt::green));
        // A process can get another app.
        view.page.applySample({row(105, u"by-name"_s)});
        save(Qt::red);
        view.page.applySample({row(105, path)});
        QTRY_COMPARE(color(), QColor(Qt::red));
    }

    // Nothing is read any more for rows that have gone meanwhile.
    void iconsOfGoneRows()
    {
        QTemporaryDir dir;
        QList<QString> read;
        IconFiles files(16, [&](const QString &path, const QIcon &) { read << path; });
        const auto file = [&](int i) { return dir.filePath(QString::number(i) + u".png"_s); };
        for (int i = 0; i < 4; ++i) {
            QImage image(16, 16, QImage::Format_ARGB32);
            image.fill(Qt::red);
            QVERIFY(image.save(file(i)));
        }
        {
            Hang hang(dir.path());
            for (int i = 0; i < 4; ++i)
                files.load(file(i));
            QTRY_COMPARE(hang.waiting(), 1);
            for (int i = 0; i < 3; ++i)
                files.forget(file(i)); // The first is being read.
            hang.release();
            QVERIFY(Detached::finished(5s));
            QCOMPARE(hang.visits(), 2);
        }
        QTRY_COMPARE(read, QList<QString>{file(3)});
        QTest::qWait(20);
        QCOMPARE(read.size(), 1);
    }

    // Every file that QIcon can read, whatever its ending says (#739).
    void iconFormats_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QByteArray>("bytes");
        QByteArray png;
        QBuffer buffer(&png);
        QImage image(16, 16, QImage::Format_ARGB32);
        image.fill(Qt::green);
        QVERIFY(buffer.open(QIODevice::WriteOnly) && image.save(&buffer, "PNG"));
        for (const auto &name : {u"icon.png"_s, u"icon.ico"_s, u"icon.jpg"_s, u"icon.xpm"_s, u"ICON.PNG"_s, u"icon"_s})
            QTest::addRow("png as %s", qPrintable(name)) << name << png;
        const QByteArray svg = "<svg xmlns='http://www.w3.org/2000/svg' width='8' height='8'><rect width='8' height='8' fill='#00ff00'/></svg>";
        QTest::newRow("svg") << u"icon.svg"_s << svg;
        QTest::newRow("svg as png") << u"icon.png"_s << svg;
        QTest::newRow("svg after a comment") << u"icon.svg"_s << "<!-- a licence -->\n" + svg;
        // Only its ending says what it is.
        QTest::newRow("svg with a prefix") << u"icon.svg"_s
            << QByteArray("<s:svg xmlns:s='http://www.w3.org/2000/svg' width='8' height='8'><s:rect width='8' height='8' fill='#00ff00'/></s:svg>");
    }

    void iconFormats()
    {
        QFETCH(QString, name);
        QFETCH(QByteArray, bytes);
        QTemporaryDir dir;
        QFile file(dir.filePath(name));
        QVERIFY(file.open(QFile::WriteOnly) && file.write(bytes) == bytes.size());
        file.close();
        QCOMPARE(QIcon(file.fileName()).pixmap(16).toImage().pixelColor(8, 8), QColor(Qt::green));
        QIcon got;
        IconFiles files(16, [&](const QString &, const QIcon &icon) { got = icon; });
        files.load(file.fileName());
        QVERIFY(Detached::finished(5s));
        QCoreApplication::processEvents();
        QCOMPARE(got.pixmap(16).toImage().pixelColor(8, 8), QColor(Qt::green));
    }

    // Of several pictures in a file, the one that QIcon takes (#741, #744).
    void iconSizes_data()
    {
        struct Picture { int width, height; QRgb color; int bits; enum { Png, Dib, Damaged } kind = Png; };
        const auto ico = [](std::initializer_list<Picture> all) {
            QByteArray directory("\0\0\1\0", 4), pictures;
            const auto number = [](QByteArray &to, qsizetype value, int size) {
                for (int i = 0; i < size; ++i)
                    to += char(value >> (8 * i));
            };
            number(directory, qsizetype(all.size()), 2);
            for (const auto &picture : all) {
                QByteArray bytes("no picture");
                if (picture.kind == Picture::Png) {
                    bytes.clear();
                    QBuffer buffer(&bytes);
                    QImage image(picture.width, picture.height, QImage::Format_ARGB32);
                    image.fill(picture.color);
                    buffer.open(QIODevice::WriteOnly);
                    image.save(&buffer, "PNG");
                } else if (picture.kind == Picture::Dib) { // Only this header has the bits.
                    bytes.clear();
                    for (const auto &[value, size] : {std::pair(40, 4), {picture.width, 4}, {picture.height * 2, 4}, {1, 2}, {picture.bits, 2}})
                        number(bytes, value, size);
                    bytes.resize(40, '\0');
                    QByteArray row;
                    for (int x = 0; x < picture.width; ++x)
                        number(row, picture.color, picture.bits / 8);
                    row.resize((row.size() + 3) / 4 * 4, '\0');
                    bytes += row.repeated(picture.height) + QByteArray((picture.width + 31) / 32 * 4 * picture.height, '\0');
                }
                number(directory, picture.width, 1);
                number(directory, picture.height, 1);
                number(directory, 1 << 16, 4);
                number(directory, picture.kind == Picture::Dib ? 0 : picture.bits, 2);
                number(directory, bytes.size(), 4);
                number(directory, 6 + 16 * qsizetype(all.size()) + pictures.size(), 4);
                pictures += bytes;
            }
            return directory + pictures;
        };
        QTest::addColumn<QByteArray>("file");
        QTest::addColumn<qreal>("scale");
        QTest::addColumn<QColor>("expected");
        const QRgb red = qRgb(255, 0, 0), green = qRgb(0, 255, 0), blue = qRgb(0, 0, 255), cyan = qRgb(0, 255, 255), yellow = qRgb(255, 255, 0);
        const auto old = ico({{32, 32, red, 4}, {16, 16, red, 4}, {48, 48, cyan, 32}, {24, 24, yellow, 8},
                              {24, 24, red, 4}, {32, 32, green, 8}, {16, 16, blue, 8}, {16, 16, red, 8}});
        QTest::newRow("colours, 100 %") << old << 1. << QColor(blue);
        QTest::newRow("colours, 150 %") << old << 1.5 << QColor(yellow);
        QTest::newRow("colours, 200 %") << old << 2. << QColor(green);
        QTest::newRow("colours, 250 %") << old << 2.5 << QColor(cyan);
        QTest::newRow("colours, 400 %") << old << 4. << QColor(cyan);
        QTest::newRow("colours only in the picture") << ico({{16, 16, red, 24, Picture::Dib}, {16, 16, green, 32, Picture::Dib}}) << 1. << QColor(green);
        QTest::newRow("same width") << ico({{16, 8, red, 32}, {16, 16, green, 32}}) << 1. << QColor(green);
        QTest::newRow("narrow") << ico({{12, 32, red, 32}, {18, 18, green, 32}}) << 1. << QColor(green);
        QTest::newRow("same area") << ico({{16, 24, red, 32}, {24, 16, green, 32}}) << 1. << QColor(green);
        QTest::newRow("120 %") << ico({{19, 19, red, 32}, {20, 20, green, 32}}) << 1.2 << QColor(red);
        QTest::newRow("a damaged one") << ico({{8, 8, red, 32}, {12, 12, red, 32, Picture::Damaged}, {16, 16, green, 32}}) << 1. << QColor(green);
        // Shorter than its directory says. Must not read behind its end.
        const auto whole = ico({{16, 16, green, 32}, {32, 32, green, 32}});
        for (int size : {0, 5, 6, 13, 21, 22, 27, 37, 38, 60})
            QTest::addRow("%d bytes", size) << whole.first(size) << 1. << QColor();
    }

    void iconSizes()
    {
        QFETCH(QByteArray, file);
        QFETCH(qreal, scale);
        QFETCH(QColor, expected);
        QTemporaryDir dir;
        const auto path = dir.filePath(u"icon.ico"_s);
        QFile out(path);
        QVERIFY(out.open(QFile::WriteOnly) && out.write(file) == file.size());
        out.close();
        QIcon got;
        IconFiles files(16, [&](const QString &, const QIcon &icon) { got = icon; });
        files.setScale(scale, QHash<QString, int>());
        files.load(path);
        QVERIFY(Detached::finished(5s));
        QCoreApplication::processEvents();
        const auto center = [&](const QIcon &icon) {
            const auto image = icon.pixmap(QSize(16, 16), scale).toImage();
            return image.isNull() ? QColor() : QColor::fromRgb(image.pixel(image.rect().center()));
        };
        QCOMPARE(center(QIcon(path)), expected);
        QCOMPARE(center(got), expected);
    }

    // icon@2x.png beside icon.png is for larger scales, like with QIcon (#745).
    void iconForScale_data()
    {
        QTest::addColumn<QList<int>>("sides"); // Of icon.png, icon@2x.png and so on. 0: none, -1: damaged.
        QTest::addColumn<qreal>("scale");
        QTest::addColumn<int>("shown"); // Which of them.
        QTest::addColumn<int>("pixels"); // How large it's painted.
        const QList<int> usual{16, 32, 48}, two{16, 32, 0};
        // Like Qt, also for the scale of another screen, which can only be larger here.
        const qreal screens = qApp->devicePixelRatio();
        QTest::newRow("100 %") << usual << 1. << 0 << 16;
        QTest::newRow("150 %") << usual << 1.5 << 1 << 24;
        QTest::newRow("200 %") << usual << 2. << 1 << 32;
        QTest::newRow("250 %") << usual << 2.5 << 2 << 40;
        QTest::newRow("300 %") << usual << 3. << 2 << 48;
        QTest::newRow("300 %, only 2x") << two << 3. << 1 << 48;
        QTest::newRow("large enough") << QList<int>{128, 256, 0} << 2. << 0 << 32;
        QTest::newRow("small icon, 100 %") << QList<int>{8, 16, 0} << 1. << 0 << 8;
        QTest::newRow("only 3x, 150 %") << QList<int>{16, 0, 48} << 1.5 << (screens > 2 ? 2 : 0) << 24;
        // None for this screen: the largest for another one, not a smaller file.
        QTest::newRow("a gap, 250 %") << QList<int>{16, 32, 0, 64} << 2.5 << (screens > 3 ? 3 : 1) << 40;
        QTest::newRow("a gap, 150 %") << QList<int>{16, 0, 48, 64} << 1.5 << (screens > 3 ? 3 : screens > 2 ? 2 : 0) << 24;
        QTest::newRow("only the larger file") << QList<int>{0, 32, 0} << 2. << 1 << 32;
        if (screens > 1)
            QTest::newRow("only the larger file, 100 % beside another screen") << QList<int>{0, 32, 0} << 1. << 1 << 16;
        QTest::newRow("damaged") << QList<int>{-1, 32, 0} << 2. << 1 << 32;
        QTest::newRow("damaged 3x") << QList<int>{16, 32, -1} << 3. << 1 << 48;
        QTest::newRow("small icon, 150 %") << QList<int>{8, 16, 0} << 1.5 << 1 << 12;
        QTest::newRow("small icon") << QList<int>{8, 16, 0} << 2. << 1 << 16; // Stays small.
        QTest::newRow("2x is smaller") << QList<int>{16, 8, 0} << 2. << 0 << 32;
        QTest::newRow("2x is as large") << QList<int>{32, 32, 0} << 2. << 0 << 32;
    }

    void iconForScale()
    {
        QFETCH(QList<int>, sides);
        QFETCH(qreal, scale);
        QFETCH(int, shown);
        QFETCH(int, pixels);
        const QList<QColor> colors{Qt::red, Qt::green, Qt::blue, Qt::magenta};
        QTemporaryDir dir;
        for (int i = 0; i < sides.size(); ++i) {
            if (!sides[i])
                continue;
            const auto name = dir.filePath(i ? u"icon@%1x.png"_s.arg(i + 1) : u"icon.png"_s);
            if (sides[i] < 0) {
                QFile file(name);
                QVERIFY(file.open(QFile::WriteOnly) && file.write("no picture") > 0);
                continue;
            }
            QImage image(sides[i], sides[i], QImage::Format_ARGB32);
            image.fill(colors[i]);
            QVERIFY(image.save(name));
        }
        const auto path = dir.filePath(u"icon.png"_s);
        QIcon got;
        IconFiles files(16, [&](const QString &, const QIcon &icon) { got = icon; });
        files.setScale(scale, QHash<QString, int>());
        files.load(path);
        QVERIFY(Detached::finished(5s));
        QCoreApplication::processEvents();
        // Painted like in a table: color and size.
        const auto painted = [&](const QIcon &icon) {
            QPixmap target(QSize(32, 32) * scale);
            target.setDevicePixelRatio(scale);
            target.fill(Qt::white);
            QPainter painter(&target);
            icon.paint(&painter, QRect(0, 0, 16, 16), Qt::AlignLeft | Qt::AlignTop);
            painter.end();
            const auto image = target.toImage();
            int size = 0;
            while (size < image.width() && image.pixelColor(size, 2) != QColor(Qt::white))
                ++size;
            return std::pair(image.pixelColor(2, 2), size);
        };
        QCOMPARE(painted(got), std::pair(colors[shown], pixels));
        if (scale != qApp->devicePixelRatio())
            return;
        // And in the real table, whose style asks the icon for its size first.
        View view;
        view.page.resize(600, 300);
        view.page.show();
        auto row = rows().first();
        row.appIcon = path;
        view.page.applySample({row});
        const auto painting = [&] {
            const auto image = view.table->viewport()->grab().toImage();
            int count = 0;
            for (int y = 0; y < image.height(); ++y) {
                for (int x = 0; x < image.width(); ++x)
                    count += image.pixelColor(x, y) == colors[shown];
            }
            return count;
        };
        QTRY_COMPARE(painting(), pixels * pixels);
    }

    void iconForScaleDetails()
    {
        QTemporaryDir dir;
        const auto path = dir.filePath(u"icon.png"_s);
        QImage small(11, 11, QImage::Format_ARGB32), large(53, 53, QImage::Format_ARGB32);
        small.fill(Qt::red);
        for (int y = 0; y < 53; ++y) {
            for (int x = 0; x < 53; ++x)
                large.setPixelColor(x, y, QColor((x * 53) % 256, (y * 97) % 256, 200, (x * y * 31) % 256));
        }
        QVERIFY(small.save(path) && large.save(dir.filePath(u"icon@2x.png"_s)));
        QIcon got;
        IconFiles files(16, [&](const QString &, const QIcon &icon) { got = icon; });
        const auto load = [&] {
            files.setScale(2, QHash<QString, int>());
            files.load(path);
            QVERIFY(Detached::finished(5s));
            QCoreApplication::processEvents();
        };
        load();
        // Scaled once, to the size of the icon and not to that of the column.
        const auto expected = large.convertToFormat(QImage::Format_ARGB32_Premultiplied).scaled(22, 22, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        const auto image = got.pixmap(QSize(11, 11), 2).toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
        QCOMPARE(image.size(), expected.size());
        for (int y = 0; y < 22; ++y) {
            for (int x = 0; x < 22; ++x)
                QCOMPARE(image.pixel(x, y), expected.pixel(x, y));
        }
        // Qt's switch for these files.
        qputenv("QT_HIGHDPI_DISABLE_2X_IMAGE_LOADING", "1");
        const auto restore = qScopeGuard([] { qunsetenv("QT_HIGHDPI_DISABLE_2X_IMAGE_LOADING"); });
        load();
        QCOMPARE(got.pixmap(QSize(11, 11), 2).toImage().pixelColor(5, 5), QColor(Qt::red));
    }

    // The same pixels as from QIcon, also where it's half transparent (#740).
    void iconPixels()
    {
        QTemporaryDir dir;
        const auto path = dir.filePath(u"icon.png"_s);
        QImage image(48, 48, QImage::Format_ARGB32);
        for (int y = 0; y < 48; ++y) {
            for (int x = 0; x < 48; ++x)
                image.setPixelColor(x, y, QColor((x * 53) % 256, (y * 97) % 256, 200, (x * y * 31) % 256));
        }
        QVERIFY(image.save(path));
        for (const qreal scale : {1., 1.5, 2.}) {
            QIcon got;
            IconFiles files(16, [&](const QString &, const QIcon &icon) { got = icon; });
            files.setScale(scale, QHash<QString, int>());
            files.load(path);
            QVERIFY(Detached::finished(5s));
            QCoreApplication::processEvents();
            const auto pixels = [&](const QIcon &icon) {
                return icon.pixmap(QSize(16, 16), scale).toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
            };
            QCOMPARE(pixels(got), pixels(QIcon(path)));
        }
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
    qunsetenv("QT_HIGHDPI_DISABLE_2X_IMAGE_LOADING"); // Tested on its own.
    QApplication app(argc, argv);
    ProcessPageTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "procpage-test.moc"
